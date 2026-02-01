#include <math.h>
#include <stdlib.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"

#include "analysis_worker.h"
#include "comm_external.h"
#include "debug.h"

enum { ACQ_FAIL_MAX = 10 };

// Static buffers to keep core1 stack usage low.
static float g_u[MAX_SAMPLES];
static float g_y[MAX_SAMPLES];
static ident_state_t g_ident_snapshot;
static float g_fopdt_buffer[MAX_SAMPLES];
static float g_candidate[MAX_SAMPLES];
static float g_delay_buffer[MAX_SAMPLES];
static float g_step[TUNE_RESPONSE_LEN];
static float g_resp[TUNE_RESPONSE_LEN];
static float g_cost_response[TUNE_RESPONSE_LEN];
static float g_response_ref[TUNE_RESPONSE_LEN];
static float g_response_old[TUNE_RESPONSE_LEN];
static float g_response_method[TUNE_METHOD_COUNT][TUNE_RESPONSE_LEN];
static pid_params_t g_method_pid[TUNE_METHOD_COUNT];
static int g_method_ready[TUNE_METHOD_COUNT];

static float randf(float min, float max) {
    return min + (max - min) * ((float)rand() / (float)RAND_MAX);
}

static float compute_mse(const float *y, const float *yhat, int n) {
    if (n <= 0) return 0.0f;
    float sum = 0.0f;
    for (int i = 0; i < n; i++) {
        float e = y[i] - yhat[i];
        sum += e * e;
    }
    return sum / (float)n;
}

static void simulate_first_order(const float *u, int n, float a, float b, float y0, float *yhat) {
    if (n <= 0) return;
    yhat[0] = y0;
    for (int k = 1; k < n; k++) {
        yhat[k] = a * yhat[k - 1] + b * u[k - 1];
    }
}

static int fit_first_order(const float *u, const float *y, int n, float ts,
                           float *a, float *b, float *gain, float *tau, float *mse,
                           float *yhat) {
    if (n < 3) return 0;
    float sYY = 0.0f, sYU = 0.0f, sUU = 0.0f, sYk = 0.0f, sUk = 0.0f;
    for (int k = 1; k < n; k++) {
        float y1 = y[k - 1];
        float u1 = u[k - 1];
        float yk = y[k];
        sYY += y1 * y1;
        sYU += y1 * u1;
        sUU += u1 * u1;
        sYk += y1 * yk;
        sUk += u1 * yk;
    }
    float det = sYY * sUU - sYU * sYU;
    if (fabsf(det) < 1e-6f) return 0;
    *a = (sYk * sUU - sUk * sYU) / det;
    *b = (sUk * sYY - sYk * sYU) / det;
    simulate_first_order(u, n, *a, *b, y[0], yhat);
    *mse = compute_mse(y, yhat, n);
    if (*a > 0.0f && *a < 1.0f) *tau = -ts / logf(*a);
    else *tau = ts;
    if (fabsf(1.0f - *a) > 1e-6f) *gain = *b / (1.0f - *a);
    else *gain = 0.0f;
    return 1;
}

static int solve_4x4(float m[4][4], float v[4], float out[4]) {
    float a[4][4];
    float b[4];
    for (int i = 0; i < 4; i++) {
        b[i] = v[i];
        for (int j = 0; j < 4; j++) a[i][j] = m[i][j];
    }

    for (int col = 0; col < 4; col++) {
        int pivot = col;
        for (int row = col + 1; row < 4; row++) {
            if (fabsf(a[row][col]) > fabsf(a[pivot][col])) pivot = row;
        }
        if (fabsf(a[pivot][col]) < 1e-7f) return 0;
        if (pivot != col) {
            for (int k = 0; k < 4; k++) {
                float tmp = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = tmp;
            }
            float tv = b[col];
            b[col] = b[pivot];
            b[pivot] = tv;
        }
        float diag = a[col][col];
        for (int k = col; k < 4; k++) a[col][k] /= diag;
        b[col] /= diag;
        for (int r = 0; r < 4; r++) {
            if (r == col) continue;
            float factor = a[r][col];
            for (int c = col; c < 4; c++) a[r][c] -= factor * a[col][c];
            b[r] -= factor * b[col];
        }
    }

    for (int i = 0; i < 4; i++) out[i] = b[i];
    return 1;
}

static void simulate_second_order(const float *u, int n, float a1, float a2, float b1, float b2,
                                  float y0, float y1, float *yhat) {
    if (n <= 0) return;
    yhat[0] = y0;
    if (n > 1) yhat[1] = y1;
    for (int k = 2; k < n; k++) {
        yhat[k] = a1 * yhat[k - 1] + a2 * yhat[k - 2] + b1 * u[k - 1] + b2 * u[k - 2];
    }
}

static int fit_second_order(const float *u, const float *y, int n,
                            float *a1, float *a2, float *b1, float *b2,
                            float *gain, float *mse, float *yhat) {
    if (n < 5) return 0;
    float m[4][4] = {0};
    float v[4] = {0};

    for (int k = 2; k < n; k++) {
        float x0 = y[k - 1];
        float x1 = y[k - 2];
        float x2 = u[k - 1];
        float x3 = u[k - 2];
        float yk = y[k];
        float xs[4] = {x0, x1, x2, x3};
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) m[i][j] += xs[i] * xs[j];
            v[i] += xs[i] * yk;
        }
    }

    float params[4];
    if (!solve_4x4(m, v, params)) return 0;
    *a1 = params[0];
    *a2 = params[1];
    *b1 = params[2];
    *b2 = params[3];

    simulate_second_order(u, n, *a1, *a2, *b1, *b2, y[0], y[1], yhat);
    *mse = compute_mse(y, yhat, n);
    float denom = 1.0f - *a1 - *a2;
    *gain = (fabsf(denom) > 1e-6f) ? (*b1 + *b2) / denom : 0.0f;
    return 1;
}

static void simulate_fopdt(const float *u, int n, float gain, float tau, int delay_samples,
                           float y0, float ts, float *yhat) {
    float y_prev = y0;
    float alpha = ts / fmaxf(tau, ts);
    float *buffer = g_fopdt_buffer;
    int buf_len = delay_samples + 1;
    if (buf_len < 1) buf_len = 1;
    if (buf_len > MAX_SAMPLES) buf_len = MAX_SAMPLES;
    for (int i = 0; i < buf_len; i++) buffer[i] = 0.0f;
    int idx = 0;

    for (int k = 0; k < n; k++) {
        float u_delayed = buffer[idx];
        buffer[idx] = u[k];
        idx = (idx + 1) % buf_len;
        y_prev = y_prev + alpha * (gain * u_delayed - y_prev);
        yhat[k] = y_prev;
    }
}

static float estimate_gain(const float *u, const float *y, int n) {
    int span = (int)(0.1f * n);
    if (span < 1) span = 1;
    float u0 = 0.0f, u1 = 0.0f, y0 = 0.0f, y1 = 0.0f;
    for (int i = 0; i < span; i++) {
        u0 += u[i];
        y0 += y[i];
        u1 += u[n - 1 - i];
        y1 += y[n - 1 - i];
    }
    u0 /= span; y0 /= span; u1 /= span; y1 /= span;
    float du = u1 - u0;
    if (fabsf(du) < 1e-6f) return 1.0f;
    return (y1 - y0) / du;
}

static int fit_advanced(const float *u, const float *y, int n, float ts,
                        float *gain, float *tau, float *delay_s, float *mse, float *yhat) {
    if (n < 5) return 0;
    float guess_gain = estimate_gain(u, y, n);
    float k_min = guess_gain * 0.4f;
    float k_max = guess_gain * 1.6f;
    if (k_min > k_max) {
        float tmp = k_min; k_min = k_max; k_max = tmp;
    }
    if (fabsf(k_max - k_min) < 1e-6f) {
        k_min = -1.0f; k_max = 1.0f;
    }
    float tau_min = ts;
    float tau_max = fmaxf(ts * 2.0f, ts * n * 0.3f);
    int max_delay = n / 5;
    if (max_delay > 20) max_delay = 20;

    float best_mse = 1e9f;
    float best_gain = 0.0f;
    float best_tau = ts;
    int best_delay = 0;

    for (int i = 0; i < 60; i++) {
        float g = randf(k_min, k_max);
        float t = randf(tau_min, tau_max);
        int d = (int)randf(0.0f, (float)(max_delay + 1));
        simulate_fopdt(u, n, g, t, d, y[0], ts, g_candidate);
        float c_mse = compute_mse(y, g_candidate, n);
        if (c_mse < best_mse) {
            best_mse = c_mse;
            best_gain = g;
            best_tau = t;
            best_delay = d;
            for (int k = 0; k < n; k++) yhat[k] = g_candidate[k];
        }
    }

    *gain = best_gain;
    *tau = best_tau;
    *delay_s = best_delay * ts;
    *mse = best_mse;
    return 1;
}

static void estimate_fopdt_from_response(const float *y, int n, float ts,
                                         float *gain, float *tau, float *delay) {
    if (n < 5) {
        *gain = 1.0f; *tau = ts; *delay = 0.0f; return;
    }
    float y0 = y[0];
    int span = (int)(0.1f * n);
    if (span < 1) span = 1;
    float y_final = 0.0f;
    for (int i = 0; i < span; i++) y_final += y[n - 1 - i];
    y_final /= span;
    float g = y_final - y0;
    if (fabsf(g) < 1e-6f) g = 1.0f;
    float y_delay = y0 + 0.02f * g;
    float y_tau = y0 + 0.632f * g;
    int delay_idx = -1;
    int tau_idx = -1;
    for (int k = 0; k < n; k++) {
        if (delay_idx < 0 && ((g >= 0.0f && y[k] >= y_delay) || (g < 0.0f && y[k] <= y_delay))) {
            delay_idx = k;
        }
        if (tau_idx < 0 && ((g >= 0.0f && y[k] >= y_tau) || (g < 0.0f && y[k] <= y_tau))) {
            tau_idx = k;
            break;
        }
    }
    if (delay_idx < 0) delay_idx = 0;
    if (tau_idx < 0) tau_idx = n - 1;
    *delay = delay_idx * ts;
    *tau = fmaxf(ts, (tau_idx - delay_idx) * ts);
    *gain = g;
}

static void simulate_closed_loop(model_type_t type, const ident_state_t *ident,
                                 const pid_params_t *pid, float ts, float *y_out) {
    float integral = 0.0f;
    float prev_error = 0.0f;
    float y1 = 0.0f, y2 = 0.0f;
    float u1 = 0.0f, u2 = 0.0f;
    int delay_samples = 0;
    float fopdt_gain = ident->adv_gain;
    float fopdt_tau = ident->adv_tau;
    if (type == MODEL_FIRST) {
        fopdt_gain = ident->first_gain;
        fopdt_tau = ident->first_tau;
    }
    if (type == MODEL_SECOND) {
        float response[TUNE_RESPONSE_LEN] = {0};
        float step[TUNE_RESPONSE_LEN];
        float fopdt_delay = 0.0f;
        for (int i = 0; i < TUNE_RESPONSE_LEN; i++) step[i] = 1.0f;
        simulate_second_order(step, TUNE_RESPONSE_LEN,
                              ident->second_a1, ident->second_a2,
                              ident->second_b1, ident->second_b2,
                              0.0f, 0.0f, response);
        estimate_fopdt_from_response(response, TUNE_RESPONSE_LEN, ts,
                                     &fopdt_gain, &fopdt_tau, &fopdt_delay);
    }

    if (type == MODEL_ADVANCED) {
        delay_samples = (int)fmaxf(0.0f, ident->adv_delay_s / ts);
    }
    float *buffer = g_delay_buffer;
    int buf_len = delay_samples + 1;
    if (buf_len < 1) buf_len = 1;
    if (buf_len > MAX_SAMPLES) buf_len = MAX_SAMPLES;
    for (int i = 0; i < buf_len; i++) buffer[i] = 0.0f;
    int idx = 0;

    for (int k = 0; k < TUNE_RESPONSE_LEN; k++) {
        float setpoint = 1.0f;
        float error = setpoint - y1;
        integral += error * ts;
        float derivative = (error - prev_error) / ts;
        float control = pid->kp * error + pid->ki * integral + pid->kd * derivative;

        float next = 0.0f;
        if (type == MODEL_FIRST) {
            next = ident->first_a * y1 + ident->first_b * u1;
        } else if (type == MODEL_SECOND) {
            next = ident->second_a1 * y1 + ident->second_a2 * y2 +
                   ident->second_b1 * u1 + ident->second_b2 * u2;
        } else {
            float u_delayed = buffer[idx];
            buffer[idx] = control;
            idx = (idx + 1) % buf_len;
            float alpha = ts / fmaxf(fopdt_tau, ts);
            next = y1 + alpha * (fopdt_gain * u_delayed - y1);
        }

        y_out[k] = next;
        y2 = y1;
        y1 = next;
        u2 = u1;
        u1 = control;
        prev_error = error;
    }
}

static float pid_cost(model_type_t type, const ident_state_t *ident, const pid_params_t *pid, float ts) {
    simulate_closed_loop(type, ident, pid, ts, g_cost_response);
    float cost = 0.0f;
    for (int i = 0; i < TUNE_RESPONSE_LEN; i++) {
        float err = 1.0f - g_cost_response[i];
        cost += err * err;
        if (g_cost_response[i] > 1.1f) cost += (g_cost_response[i] - 1.1f) * 10.0f;
    }
    return cost;
}

static void tune_simc(float gain, float tau, float delay, float ts, pid_params_t *out) {
    if (fabsf(gain) < 1e-6f) gain = 1.0f;
    float d = fmaxf(delay, ts);
    float lambda = fmaxf(2.0f * d, 0.5f * tau);
    float kp = tau / (gain * (lambda + d));
    float ti = tau + d / 2.0f;
    float td = (tau * d) / (2.0f * tau + d);
    out->kp = kp;
    out->ki = kp / ti;
    out->kd = kp * td;
}

static void tune_sm(float gain, float tau, float delay, float ts, pid_params_t *out) {
    if (fabsf(gain) < 1e-6f) gain = 1.0f;
    float d = fmaxf(delay, ts);
    float lambda = fmaxf(3.0f * d, tau);
    float kp = tau / (gain * (lambda + d));
    float ti = tau + d / 2.0f;
    float td = (tau * d) / (2.0f * tau + d);
    out->kp = kp;
    out->ki = kp / ti;
    out->kd = kp * td;
}

static void tune_heuristic(model_type_t type, const ident_state_t *ident,
                           const pid_params_t *base, float ts, pid_params_t *out) {
    pid_params_t best = *base;
    float best_cost = pid_cost(type, ident, &best, ts);
    for (int i = 0; i < 40; i++) {
        pid_params_t cand;
        cand.kp = base->kp * randf(0.5f, 1.5f);
        cand.ki = base->ki * randf(0.5f, 1.5f);
        cand.kd = base->kd * randf(0.5f, 1.5f);
        float cost = pid_cost(type, ident, &cand, ts);
        if (cost < best_cost) {
            best_cost = cost;
            best = cand;
        }
    }
    *out = best;
}

void analysis_worker_init(void) {
    srand(1);
}

static void core1_main(void) {
    LOGI("core1 started\n");
    while (true) {
        analysis_worker_tick();
        sleep_ms(5);
    }
}

void analysis_worker_start(void) {
    multicore_launch_core1(core1_main);
}

void analysis_worker_tick(void) {
    static int tick_heartbeat = 0;
    static int acq_heartbeat = 0;
    if (++tick_heartbeat >= 200) {
        int running = 0;
        int phase = 0;
        int count = 0;
        uint64_t next_us = 0;
        critical_section_enter_blocking(&g_sim.lock);
        running = g_sim.acq.running;
        phase = g_sim.phase;
        count = g_sim.acq.sample_count;
        next_us = g_sim.acq.next_sample_us;
        critical_section_exit(&g_sim.lock);
        LOGI("core1 tick run=%d phase=%d count=%d next=%llu\n",
             running, phase, count, (unsigned long long)next_us);
        tick_heartbeat = 0;
    }

    uint64_t now_us = time_us_64();
    int do_acq = 0;
    int do_ident = 0;
    int do_tune = 0;
    int n = 0;
    int period_ms = 200;
    input_signal_t input = INPUT_SIGNAL_R;
    model_type_t model = MODEL_FIRST;
    int methods_mask = 0;
    pid_params_t base_pid;
    pid_params_t pid_old_snapshot;
    int has_pid_old = 0;
    ident_state_t *ident_snapshot = &g_ident_snapshot;

    critical_section_enter_blocking(&g_sim.lock);
    if (g_sim.acq.running && g_sim.phase == PHASE_ACQ_RUNNING) {
        if (++acq_heartbeat >= 200) {
            LOGI("ACQ state phase=%d count=%d next=%llu now=%llu\n",
                 (int)g_sim.phase,
                 g_sim.acq.sample_count,
                 (unsigned long long)g_sim.acq.next_sample_us,
                 (unsigned long long)now_us);
            acq_heartbeat = 0;
        }
        if (g_sim.acq.sample_count == 0 || now_us >= g_sim.acq.next_sample_us) {
            do_acq = 1;
            period_ms = g_sim.acq.period_ms;
            g_sim.acq.next_sample_us = now_us + (uint64_t)period_ms * 1000u;
        }
    }
    if (g_sim.ident.running && g_sim.phase == PHASE_IDENT_RUNNING) {
        do_ident = 1;
        n = g_sim.acq.sample_count;
        input = g_sim.ident.input;
        period_ms = g_sim.acq.period_ms;
        *ident_snapshot = g_sim.ident;
        for (int i = 0; i < n; i++) {
            g_y[i] = g_sim.acq.y[i];
            switch (input) {
                case INPUT_SIGNAL_MR: g_u[i] = g_sim.acq.mr[i]; break;
                case INPUT_SIGNAL_U: g_u[i] = g_sim.acq.u[i]; break;
                case INPUT_SIGNAL_U1: g_u[i] = g_sim.acq.u1[i]; break;
                default: g_u[i] = g_sim.acq.r[i]; break;
            }
        }
        g_sim.ident.running = 0;
    }
    if (g_sim.tune.running && g_sim.phase == PHASE_TUNE_RUNNING) {
        do_tune = 1;
        period_ms = g_sim.acq.period_ms;
        model = g_sim.tune.model;
        methods_mask = 0;
        for (int i = 0; i < TUNE_METHOD_COUNT; i++) {
            if (g_sim.tune.method_ready[i]) methods_mask |= (1 << i);
        }
        *ident_snapshot = g_sim.ident;
        has_pid_old = g_sim.pid_old_valid;
        pid_old_snapshot = g_sim.pid_old;
        base_pid = has_pid_old ? pid_old_snapshot : g_sim.cfg.pid;
        g_sim.tune.running = 0;
    }
    critical_section_exit(&g_sim.lock);

    if (do_acq) {
        LOGI("ACQ tick now=%llu next=%llu\n",
             (unsigned long long)now_us,
             (unsigned long long)(now_us + (uint64_t)period_ms * 1000u));
        comm_sample_t sample;
        if (comm_get_sample(&sample)) {
            critical_section_enter_blocking(&g_sim.lock);
            g_sim.acq.fail_count = 0;
            g_sim.error = ERR_NONE;
            int idx = g_sim.acq.sample_count;
            if (idx < MAX_SAMPLES) {
                g_sim.acq.t[idx] = (float)idx * (period_ms / 1000.0f);
                g_sim.acq.r[idx] = sample.r;
                g_sim.acq.mr[idx] = sample.mr;
                g_sim.acq.u[idx] = sample.u;
                g_sim.acq.u1[idx] = sample.u1;
                g_sim.acq.y[idx] = sample.y;
                g_sim.acq.sample_count++;
            }
            if (g_sim.acq.sample_count == 1 || (g_sim.acq.sample_count % 10) == 0) {
                LOGI("ACQ sample_count=%d\n", g_sim.acq.sample_count);
            }
            if (g_sim.acq.sample_count >= g_sim.acq.target_count) {
                g_sim.acq.running = 0;
                g_sim.phase = PHASE_ACQ_DONE;
            }
            critical_section_exit(&g_sim.lock);
        } else {
            critical_section_enter_blocking(&g_sim.lock);
            g_sim.acq.fail_count++;
            if (g_sim.acq.fail_count >= ACQ_FAIL_MAX) {
                g_sim.acq.running = 0;
                g_sim.phase = PHASE_ERROR;
                g_sim.error = ERR_ACQ_TIMEOUT;
            }
            critical_section_exit(&g_sim.lock);
        }
    }

    if (do_ident) {
        if (n >= 5) {
            float ts = period_ms / 1000.0f;
            ident_snapshot->has_first = fit_first_order(g_u, g_y, n, ts,
                &ident_snapshot->first_a, &ident_snapshot->first_b,
                &ident_snapshot->first_gain, &ident_snapshot->first_tau,
                &ident_snapshot->first_mse, ident_snapshot->yhat_first);

            ident_snapshot->has_second = fit_second_order(g_u, g_y, n,
                &ident_snapshot->second_a1, &ident_snapshot->second_a2,
                &ident_snapshot->second_b1, &ident_snapshot->second_b2,
                &ident_snapshot->second_gain, &ident_snapshot->second_mse,
                ident_snapshot->yhat_second);

            ident_snapshot->has_advanced = fit_advanced(g_u, g_y, n, ts,
                &ident_snapshot->adv_gain, &ident_snapshot->adv_tau,
                &ident_snapshot->adv_delay_s, &ident_snapshot->adv_mse,
                ident_snapshot->yhat_adv);
        }
        critical_section_enter_blocking(&g_sim.lock);
        g_sim.ident = *ident_snapshot;
        g_sim.ident.done = 1;
        g_sim.phase = PHASE_IDENT_DONE;
        critical_section_exit(&g_sim.lock);
    }

    if (do_tune) {
        float ts = period_ms / 1000.0f;
        float gain = 1.0f, tau = ts, delay = 0.0f;

        if (model == MODEL_FIRST && ident_snapshot->has_first) {
            gain = ident_snapshot->first_gain;
            tau = ident_snapshot->first_tau;
        } else if (model == MODEL_ADVANCED && ident_snapshot->has_advanced) {
            gain = ident_snapshot->adv_gain;
            tau = ident_snapshot->adv_tau;
            delay = ident_snapshot->adv_delay_s;
        } else if (model == MODEL_SECOND && ident_snapshot->has_second) {
            float step[TUNE_RESPONSE_LEN];
            for (int i = 0; i < TUNE_RESPONSE_LEN; i++) step[i] = 1.0f;
            simulate_second_order(step, TUNE_RESPONSE_LEN,
                                  ident_snapshot->second_a1, ident_snapshot->second_a2,
                                  ident_snapshot->second_b1, ident_snapshot->second_b2,
                                  0.0f, 0.0f, g_resp);
            estimate_fopdt_from_response(g_resp, TUNE_RESPONSE_LEN, ts, &gain, &tau, &delay);
        }
        for (int i = 0; i < TUNE_METHOD_COUNT; i++) g_method_ready[i] = 0;
        for (int i = 0; i < TUNE_RESPONSE_LEN; i++) g_response_ref[i] = 1.0f;
        simulate_closed_loop(model, ident_snapshot, &base_pid, ts, g_response_old);

        for (int m = 0; m < TUNE_METHOD_COUNT; m++) {
            if (!(methods_mask & (1 << m))) continue;
            pid_params_t pid = base_pid;
            if (m == TUNE_METHOD_ZN) {
                tune_simc(gain, tau, delay, ts, &pid);
            } else if (m == TUNE_METHOD_SM) {
                tune_sm(gain, tau, delay, ts, &pid);
            } else {
                pid_params_t seed = base_pid;
                tune_sm(gain, tau, delay, ts, &seed);
                tune_heuristic(model, ident_snapshot, &seed, ts, &pid);
            }
            g_method_pid[m] = pid;
            g_method_ready[m] = 1;
            simulate_closed_loop(model, ident_snapshot, &pid, ts, g_response_method[m]);
        }

        critical_section_enter_blocking(&g_sim.lock);
        g_sim.tune.model = model;
        for (int i = 0; i < TUNE_METHOD_COUNT; i++) {
            g_sim.tune.method_ready[i] = g_method_ready[i];
            g_sim.tune.method_pid[i] = g_method_pid[i];
            for (int k = 0; k < TUNE_RESPONSE_LEN; k++) {
                g_sim.tune.response_method[i][k] = g_response_method[i][k];
            }
        }
        for (int i = 0; i < TUNE_RESPONSE_LEN; i++) {
            g_sim.tune.response_ref[i] = g_response_ref[i];
            g_sim.tune.response_old[i] = g_response_old[i];
        }
        g_sim.tune.done = 1;
        g_sim.phase = PHASE_TUNE_DONE;
        critical_section_exit(&g_sim.lock);
    }
}

int analysis_start_acquisition(int target_count, int period_ms) {
    if (target_count < 10) target_count = 10;
    if (target_count > MAX_SAMPLES) target_count = MAX_SAMPLES;
    if (period_ms < 10) period_ms = 10;

    critical_section_enter_blocking(&g_sim.lock);
    g_sim.acq.running = 1;
    g_sim.acq.target_count = target_count;
    g_sim.acq.sample_count = 0;
    g_sim.acq.period_ms = period_ms;
    g_sim.acq.next_sample_us = 0;
    g_sim.acq.fail_count = 0;
    g_sim.error = ERR_NONE;
    g_sim.ident.running = 0;
    g_sim.ident.done = 0;
    g_sim.tune.running = 0;
    g_sim.tune.done = 0;
    g_sim.phase = PHASE_ACQ_RUNNING;
    critical_section_exit(&g_sim.lock);
    LOGI("ACQ start count=%d period=%d run=%d phase=%d next=%llu\n",
         target_count,
         period_ms,
         g_sim.acq.running,
         (int)g_sim.phase,
         (unsigned long long)g_sim.acq.next_sample_us);
    return 1;
}

void analysis_stop_acquisition(void) {
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.acq.running = 0;
    g_sim.phase = PHASE_ACQ_DONE;
    critical_section_exit(&g_sim.lock);
}

void analysis_reset_acquisition(void) {
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.acq.running = 0;
    g_sim.acq.sample_count = 0;
    g_sim.acq.fail_count = 0;
    g_sim.ident.running = 0;
    g_sim.ident.done = 0;
    g_sim.tune.running = 0;
    g_sim.tune.done = 0;
    g_sim.phase = PHASE_IDLE;
    g_sim.error = ERR_NONE;
    critical_section_exit(&g_sim.lock);
}

int analysis_start_identification(input_signal_t input) {
    critical_section_enter_blocking(&g_sim.lock);
    if (g_sim.phase != PHASE_ACQ_DONE || g_sim.acq.sample_count < 5) {
        critical_section_exit(&g_sim.lock);
        return 0;
    }
    g_sim.ident.running = 1;
    g_sim.ident.done = 0;
    g_sim.ident.input = input;
    g_sim.ident.has_first = 0;
    g_sim.ident.has_second = 0;
    g_sim.ident.has_advanced = 0;
    g_sim.tune.done = 0;
    g_sim.phase = PHASE_IDENT_RUNNING;
    critical_section_exit(&g_sim.lock);
    return 1;
}

int analysis_start_tuning(model_type_t model, int methods_mask) {
    critical_section_enter_blocking(&g_sim.lock);
    if (!g_sim.ident.done) {
        critical_section_exit(&g_sim.lock);
        return 0;
    }
    if ((model == MODEL_FIRST && !g_sim.ident.has_first) ||
        (model == MODEL_SECOND && !g_sim.ident.has_second) ||
        (model == MODEL_ADVANCED && !g_sim.ident.has_advanced)) {
        critical_section_exit(&g_sim.lock);
        return 0;
    }
    g_sim.tune.running = 1;
    g_sim.tune.done = 0;
    g_sim.tune.model = model;
    for (int i = 0; i < TUNE_METHOD_COUNT; i++) {
        g_sim.tune.method_ready[i] = (methods_mask & (1 << i)) ? 1 : 0;
    }
    g_sim.phase = PHASE_TUNE_RUNNING;
    critical_section_exit(&g_sim.lock);
    return 1;
}

int analysis_cache_pid(void) {
    pid_params_t pid;
    if (!comm_get_pid(&pid)) return 0;
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.pid_old = pid;
    g_sim.pid_old_valid = 1;
    critical_section_exit(&g_sim.lock);
    return 1;
}

int analysis_apply_pid(tune_method_t method) {
    if (method < 0 || method >= TUNE_METHOD_COUNT) return 0;
    critical_section_enter_blocking(&g_sim.lock);
    if (!g_sim.tune.method_ready[method]) {
        critical_section_exit(&g_sim.lock);
        return 0;
    }
    pid_params_t pid = g_sim.tune.method_pid[method];
    critical_section_exit(&g_sim.lock);
    if (!comm_set_pid(&pid)) return 0;
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.cfg.pid = pid;
    critical_section_exit(&g_sim.lock);
    return 1;
}

int analysis_restore_pid(void) {
    critical_section_enter_blocking(&g_sim.lock);
    if (!g_sim.pid_old_valid) {
        critical_section_exit(&g_sim.lock);
        return 0;
    }
    pid_params_t pid = g_sim.pid_old;
    critical_section_exit(&g_sim.lock);
    if (!comm_set_pid(&pid)) return 0;
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.cfg.pid = pid;
    critical_section_exit(&g_sim.lock);
    return 1;
}
