#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdarg.h>

#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#include "lwip/tcp.h"

#include "debug.h"
#include "sim_state.h"
#include "analysis_worker.h"
#include "comm_external.h"
#include "ui_page.h"

#define HTTP_PORT 80

/** Decode URL query strings so messages show correctly. */
static void url_decode(char *dst, size_t dst_len, const char *src) {
    size_t di = 0;
    for (size_t si = 0; src[si] != '\0' && di + 1 < dst_len; si++) {
        if (src[si] == '%' && src[si + 1] && src[si + 2] &&
            isxdigit((unsigned char)src[si + 1]) &&
            isxdigit((unsigned char)src[si + 2])) {
            char hex[3] = { src[si + 1], src[si + 2], '\0' };
            dst[di++] = (char)strtoul(hex, NULL, 16);
            si += 2;
        } else if (src[si] == '+') {
            dst[di++] = ' ';
        } else {
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
}

/** Extract a float query parameter from the URL. */
static int get_query_float(const char *path, const char *key, float *out) {
    const char *q = strchr(path, '?');
    if (!q) return 0;
    q++;
    size_t key_len = strlen(key);
    while (*q) {
        if (strncmp(q, key, key_len) == 0 && q[key_len] == '=') {
            *out = (float)atof(q + key_len + 1);
            return 1;
        }
        q = strchr(q, '&');
        if (!q) break;
        q++;
    }
    return 0;
}

/** Extract an int query parameter from the URL. */
static int get_query_int(const char *path, const char *key, int *out) {
    const char *q = strchr(path, '?');
    if (!q) return 0;
    q++;
    size_t key_len = strlen(key);
    while (*q) {
        if (strncmp(q, key, key_len) == 0 && q[key_len] == '=') {
            *out = atoi(q + key_len + 1);
            return 1;
        }
        q = strchr(q, '&');
        if (!q) break;
        q++;
    }
    return 0;
}

/** Extract a string query parameter from the URL. */
static int get_query_string(const char *path, const char *key, char *out, size_t out_len) {
    const char *q = strchr(path, '?');
    if (!q) return 0;
    q++;
    size_t key_len = strlen(key);
    while (*q) {
        if (strncmp(q, key, key_len) == 0 && q[key_len] == '=') {
            const char *val = q + key_len + 1;
            const char *end = strchr(val, '&');
            size_t len = end ? (size_t)(end - val) : strlen(val);
            if (len >= out_len) len = out_len - 1;
            strncpy(out, val, len);
            out[len] = '\0';
            return 1;
        }
        q = strchr(q, '&');
        if (!q) break;
        q++;
    }
    return 0;
}

static void json_append(char *out, size_t out_len, size_t *off, const char *fmt, ...) {
    if (*off >= out_len) return;
    va_list args;
    va_start(args, fmt);
    int wrote = vsnprintf(out + *off, out_len - *off, fmt, args);
    va_end(args);
    if (wrote < 0) return;
    *off += (size_t)wrote;
    if (*off > out_len) *off = out_len;
}

static const char *phase_name(process_phase_t phase) {
    switch (phase) {
        case PHASE_ACQ_RUNNING: return "acq_running";
        case PHASE_ACQ_DONE: return "acq_done";
        case PHASE_IDENT_RUNNING: return "ident_running";
        case PHASE_IDENT_DONE: return "ident_done";
        case PHASE_TUNE_RUNNING: return "tune_running";
        case PHASE_TUNE_DONE: return "tune_done";
        case PHASE_ERROR: return "error";
        default: return "idle";
    }
}

static const char *error_name(error_code_t err) {
    switch (err) {
        case ERR_ACQ_TIMEOUT: return "acq_timeout";
        default: return "none";
    }
}

/** Build the JSON response for current state. */
static void build_state_json(char *out, size_t out_len) {
    sim_state_t snap;
    critical_section_enter_blocking(&g_sim.lock);
    snap = g_sim;
    critical_section_exit(&g_sim.lock);

    snprintf(out, out_len,
        "{"
        "\"phase\":\"%s\","
        "\"acq_running\":%d,"
        "\"acq_count\":%d,"
        "\"acq_target\":%d,"
        "\"acq_period_ms\":%d,"
        "\"ident_done\":%d,"
        "\"tune_done\":%d,"
        "\"error\":\"%s\","
        "\"error_code\":%d"
        "}",
        phase_name(snap.phase),
        snap.acq.running,
        snap.acq.sample_count,
        snap.acq.target_count,
        snap.acq.period_ms,
        snap.ident.done,
        snap.tune.done,
        error_name(snap.error),
        (int)snap.error);
}

static void build_config_json(char *out, size_t out_len, int ok) {
    sim_state_t snap;
    critical_section_enter_blocking(&g_sim.lock);
    snap = g_sim;
    critical_section_exit(&g_sim.lock);

    size_t off = 0;
    json_append(out, out_len, &off,
        "{"
        "\"ok\":%d,"
        "\"r\":%.3f,"
        "\"mr\":%.3f,"
        "\"sw1\":%d,"
        "\"sw2\":%d,"
        "\"kp\":%.4f,"
        "\"ki\":%.4f,"
        "\"kd\":%.4f,"
        "\"dt\":%d,"
        "\"act_min\":%.2f,"
        "\"act_max\":%.2f,"
        "\"pid_old_valid\":%d",
        ok,
        snap.cfg.setpoint,
        snap.cfg.master_setpoint,
        snap.cfg.use_master_setpoint,
        snap.cfg.allow_sens_signal,
        snap.cfg.pid.kp,
        snap.cfg.pid.ki,
        snap.cfg.pid.kd,
        snap.cfg.dt_ms,
        snap.cfg.act_min,
        snap.cfg.act_max,
        snap.pid_old_valid);

    if (snap.pid_old_valid) {
        json_append(out, out_len, &off,
            ",\"pid_old\":{\"kp\":%.4f,\"ki\":%.4f,\"kd\":%.4f,\"dt\":%d}",
            snap.pid_old.kp, snap.pid_old.ki, snap.pid_old.kd, snap.cfg.dt_ms);
    }
    json_append(out, out_len, &off, "}");
}

static void build_acq_json(char *out, size_t out_len) {
    sim_state_t snap;
    critical_section_enter_blocking(&g_sim.lock);
    snap = g_sim;
    critical_section_exit(&g_sim.lock);

    size_t off = 0;
    json_append(out, out_len, &off, "{");
    json_append(out, out_len, &off, "\"count\":%d,", snap.acq.sample_count);

    json_append(out, out_len, &off, "\"t\":[");
    for (int i = 0; i < snap.acq.sample_count; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.acq.t[i]);
    }
    json_append(out, out_len, &off, "],\"r\":[");
    for (int i = 0; i < snap.acq.sample_count; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.acq.r[i]);
    }
    json_append(out, out_len, &off, "],\"mr\":[");
    for (int i = 0; i < snap.acq.sample_count; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.acq.mr[i]);
    }
    json_append(out, out_len, &off, "],\"u\":[");
    for (int i = 0; i < snap.acq.sample_count; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.acq.u[i]);
    }
    json_append(out, out_len, &off, "],\"u1\":[");
    for (int i = 0; i < snap.acq.sample_count; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.acq.u1[i]);
    }
    json_append(out, out_len, &off, "],\"y\":[");
    for (int i = 0; i < snap.acq.sample_count; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.acq.y[i]);
    }
    json_append(out, out_len, &off, "]}");
}

static void build_ident_json(char *out, size_t out_len) {
    sim_state_t snap;
    critical_section_enter_blocking(&g_sim.lock);
    snap = g_sim;
    critical_section_exit(&g_sim.lock);

    size_t off = 0;
    json_append(out, out_len, &off,
        "{"
        "\"status\":\"%s\","
        "\"input\":%d",
        snap.ident.done ? "done" : (snap.ident.running ? "running" : "idle"),
        (int)snap.ident.input);

    if (snap.ident.has_first) {
        json_append(out, out_len, &off,
            ",\"first\":{\"gain\":%.4f,\"tau\":%.4f,\"a\":%.4f,\"b\":%.4f,\"mse\":%.5f,\"yhat\":[",
            snap.ident.first_gain,
            snap.ident.first_tau,
            snap.ident.first_a,
            snap.ident.first_b,
            snap.ident.first_mse);
        for (int i = 0; i < snap.acq.sample_count; i++) {
            json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.ident.yhat_first[i]);
        }
        json_append(out, out_len, &off, "]}");
    }
    if (snap.ident.has_second) {
        json_append(out, out_len, &off,
            ",\"second\":{\"gain\":%.4f,\"a1\":%.4f,\"a2\":%.4f,\"b1\":%.4f,\"b2\":%.4f,\"mse\":%.5f,\"yhat\":[",
            snap.ident.second_gain,
            snap.ident.second_a1,
            snap.ident.second_a2,
            snap.ident.second_b1,
            snap.ident.second_b2,
            snap.ident.second_mse);
        for (int i = 0; i < snap.acq.sample_count; i++) {
            json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.ident.yhat_second[i]);
        }
        json_append(out, out_len, &off, "]}");
    }
    if (snap.ident.has_advanced) {
        json_append(out, out_len, &off,
            ",\"advanced\":{\"gain\":%.4f,\"tau\":%.4f,\"delay\":%.4f,\"mse\":%.5f,\"yhat\":[",
            snap.ident.adv_gain,
            snap.ident.adv_tau,
            snap.ident.adv_delay_s,
            snap.ident.adv_mse);
        for (int i = 0; i < snap.acq.sample_count; i++) {
            json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.ident.yhat_adv[i]);
        }
        json_append(out, out_len, &off, "]}");
    }
    json_append(out, out_len, &off, "}");
}

static void build_tune_json(char *out, size_t out_len) {
    sim_state_t snap;
    critical_section_enter_blocking(&g_sim.lock);
    snap = g_sim;
    critical_section_exit(&g_sim.lock);

    size_t off = 0;
    json_append(out, out_len, &off,
        "{"
        "\"status\":\"%s\","
        "\"model\":%d",
        snap.tune.done ? "done" : (snap.tune.running ? "running" : "idle"),
        (int)snap.tune.model);

    json_append(out, out_len, &off, ",\"methods\":{");
    int first = 1;
    for (int i = 0; i < TUNE_METHOD_COUNT; i++) {
        if (!snap.tune.method_ready[i]) continue;
        const char *name = (i == TUNE_METHOD_ZN) ? "simc" : (i == TUNE_METHOD_SM) ? "sm" : "opt";
        json_append(out, out_len, &off,
            "%s\"%s\":{\"kp\":%.4f,\"ki\":%.4f,\"kd\":%.4f}",
            first ? "" : ",",
            name,
            snap.tune.method_pid[i].kp,
            snap.tune.method_pid[i].ki,
            snap.tune.method_pid[i].kd);
        first = 0;
    }
    json_append(out, out_len, &off, "}");

    json_append(out, out_len, &off, ",\"response\":{");
    json_append(out, out_len, &off, "\"ref\":[");
    for (int i = 0; i < TUNE_RESPONSE_LEN; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.tune.response_ref[i]);
    }
    json_append(out, out_len, &off, "],\"old\":[");
    for (int i = 0; i < TUNE_RESPONSE_LEN; i++) {
        json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.tune.response_old[i]);
    }
    json_append(out, out_len, &off, "]");
    for (int m = 0; m < TUNE_METHOD_COUNT; m++) {
        if (!snap.tune.method_ready[m]) continue;
        const char *name = (m == TUNE_METHOD_ZN) ? "simc" : (m == TUNE_METHOD_SM) ? "sm" : "opt";
        json_append(out, out_len, &off, ",\"%s\":[", name);
        for (int i = 0; i < TUNE_RESPONSE_LEN; i++) {
            json_append(out, out_len, &off, "%s%.3f", (i ? "," : ""), snap.tune.response_method[m][i]);
        }
        json_append(out, out_len, &off, "]");
    }
    json_append(out, out_len, &off, "}}");
}

/** Build the HTML UI from the embedded page template. */
static void build_page(char *out, size_t out_len) {
    snprintf(out, out_len, "%s", UI_PAGE);
}
typedef struct {
    struct tcp_pcb *pcb;
    size_t header_len;
    size_t body_len;
    size_t offset;
    int active;
    char header[256];
    char body[32768];
} http_response_t;

static http_response_t g_resp;

/** Send as much as possible; continue via tcp_sent when more buffer is available. */
static int http_send_more(http_response_t *r) {
    while (r->offset < r->header_len + r->body_len) {
        u16_t snd = tcp_sndbuf(r->pcb);
        if (snd == 0) {
            return 0;
        }
        size_t to_write = r->header_len + r->body_len - r->offset;
        if (to_write > snd) to_write = snd;
        if (to_write > 256) to_write = 256;

        const char *src;
        size_t src_off;
        if (r->offset < r->header_len) {
            src = r->header;
            src_off = r->offset;
        } else {
            src = r->body;
            src_off = r->offset - r->header_len;
        }
        size_t avail = (src == r->header) ? (r->header_len - src_off) : (r->body_len - src_off);
        if (to_write > avail) to_write = avail;

        err_t err = tcp_write(r->pcb, src + src_off, to_write, TCP_WRITE_FLAG_COPY);
        if (err != ERR_OK) {
            LOGW("tcp_write failed: %d (offset=%u)\n", err, (unsigned)r->offset);
            return 0;
        }
        r->offset += to_write;
    }
    return 1;
}

static err_t http_sent(void *arg, struct tcp_pcb *tpcb, u16_t len) {
    (void)len;
    http_response_t *r = (http_response_t *)arg;
    if (!r || r->pcb != tpcb) {
        return ERR_OK;
    }
    if (http_send_more(r)) {
        tcp_output(tpcb);
    }
    if (r->offset >= r->header_len + r->body_len) {
        tcp_close(tpcb);
        r->active = 0;
    }
    return ERR_OK;
}

static err_t http_poll(void *arg, struct tcp_pcb *tpcb) {
    http_response_t *r = (http_response_t *)arg;
    if (!r || r->pcb != tpcb) {
        return ERR_OK;
    }
    if (http_send_more(r)) {
        tcp_output(tpcb);
    }
    if (r->offset >= r->header_len + r->body_len) {
        tcp_close(tpcb);
        r->active = 0;
    }
    return ERR_OK;
}

static void http_err(void *arg, err_t err) {
    (void)err;
    http_response_t *r = (http_response_t *)arg;
    if (r) {
        r->active = 0;
    }
}

/** Send a small 503 response if the server is busy. */
static void http_send_busy(struct tcp_pcb *tpcb) {
    const char *msg =
        "HTTP/1.1 503 Busy\r\n"
        "Content-Type: text/plain\r\n"
        "Content-Length: 12\r\n"
        "Connection: close\r\n\r\n"
        "Server busy";
    tcp_write(tpcb, msg, strlen(msg), TCP_WRITE_FLAG_COPY);
    tcp_output(tpcb);
    tcp_close(tpcb);
}

/** Handle an incoming TCP packet and return the HTML or JSON response. */
static err_t http_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err) {
    (void)arg;
    (void)err;
    if (!p) {
        tcp_close(tpcb);
        return ERR_OK;
    }

    static char req[512];

    size_t len = pbuf_copy_partial(p, req, sizeof(req) - 1, 0);
    tcp_recved(tpcb, p->tot_len);
    req[len] = '\0';
    pbuf_free(p);

    const char *path = "/";
    if (strncmp(req, "GET ", 4) == 0) {
        char *start = req + 4;
        char *space = strchr(start, ' ');
        if (space) {
            *space = '\0';
            path = start;
        }
    }

    LOGI("HTTP GET %s\n", path);
    if (strncmp(path, "/api/", 5) == 0) {
        LOGD("HTTP API request\n");
    }

    const char *content_type = "text/html";

    if (g_resp.active) {
        LOGW("HTTP busy, rejecting request\n");
        http_send_busy(tpcb);
        return ERR_OK;
    }

    if (strncmp(path, "/api/state", 10) == 0) {
        build_state_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/config/get", 15) == 0) {
        pid_params_t pid;
        float r = 0.0f, mr = 0.0f;
        int sw1 = 0, sw2 = 0;
        float act_min = 0.0f, act_max = 0.0f;
        int ok = 1;

        if (!comm_get_pid(&pid)) ok = 0;
        if (!comm_get_inputs(&r, &mr)) ok = 0;
        if (!comm_get_switches(&sw1, &sw2)) ok = 0;
        if (!comm_get_actuator_limits(&act_min, &act_max)) ok = 0;

        if (ok) {
            critical_section_enter_blocking(&g_sim.lock);
            g_sim.cfg.pid = pid;
            g_sim.cfg.setpoint = r;
            g_sim.cfg.master_setpoint = mr;
            g_sim.cfg.use_master_setpoint = sw1 ? 1 : 0;
            g_sim.cfg.allow_sens_signal = sw2 ? 1 : 0;
            g_sim.cfg.act_min = act_min;
            g_sim.cfg.act_max = act_max;
            if (!g_sim.pid_old_valid) {
                g_sim.pid_old = pid;
                g_sim.pid_old_valid = 1;
            }
            critical_section_exit(&g_sim.lock);
        }
        build_config_json(g_resp.body, sizeof(g_resp.body), ok);
        content_type = "application/json";
    } else if (strncmp(path, "/api/config/set", 15) == 0) {
        sim_config_t cfg;
        int sw1, sw2;
        int ok = 1;
        float value;
        int ivalue;

        critical_section_enter_blocking(&g_sim.lock);
        cfg = g_sim.cfg;
        critical_section_exit(&g_sim.lock);

        if (get_query_float(path, "r", &value)) cfg.setpoint = value;
        if (get_query_float(path, "mr", &value)) cfg.master_setpoint = value;
        if (get_query_int(path, "sw1", &ivalue)) cfg.use_master_setpoint = ivalue ? 1 : 0;
        if (get_query_int(path, "sw2", &ivalue)) cfg.allow_sens_signal = ivalue ? 1 : 0;
        if (get_query_float(path, "kp", &value)) cfg.pid.kp = value;
        if (get_query_float(path, "ki", &value)) cfg.pid.ki = value;
        if (get_query_float(path, "kd", &value)) cfg.pid.kd = value;
        if (get_query_int(path, "dt", &ivalue)) cfg.dt_ms = ivalue;
        if (get_query_float(path, "act_min", &value)) cfg.act_min = value;
        if (get_query_float(path, "act_max", &value)) cfg.act_max = value;

        if (!comm_set_pid(&cfg.pid)) ok = 0;
        if (!comm_set_inputs(cfg.setpoint, cfg.master_setpoint)) ok = 0;
        sw1 = cfg.use_master_setpoint ? 1 : 0;
        sw2 = cfg.allow_sens_signal ? 1 : 0;
        if (!comm_set_switches(sw1, sw2)) ok = 0;
        if (!comm_set_actuator_limits(cfg.act_min, cfg.act_max)) ok = 0;

        critical_section_enter_blocking(&g_sim.lock);
        g_sim.cfg = cfg;
        critical_section_exit(&g_sim.lock);

        build_config_json(g_resp.body, sizeof(g_resp.body), ok);
        content_type = "application/json";
    } else if (strncmp(path, "/api/acq/start", 14) == 0) {
        int count = 100;
        int period = 200;
        get_query_int(path, "count", &count);
        get_query_int(path, "period", &period);
        analysis_start_acquisition(count, period);
        build_state_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/acq/stop", 13) == 0) {
        analysis_stop_acquisition();
        build_state_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/acq/reset", 14) == 0) {
        analysis_reset_acquisition();
        build_state_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/acq/data", 13) == 0) {
        build_acq_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/ident/start", 16) == 0) {
        char input[8] = {0};
        input_signal_t sel = INPUT_SIGNAL_R;
        if (get_query_string(path, "input", input, sizeof(input))) {
            if (strcmp(input, "mr") == 0) sel = INPUT_SIGNAL_MR;
            else if (strcmp(input, "u") == 0) sel = INPUT_SIGNAL_U;
            else if (strcmp(input, "u1") == 0) sel = INPUT_SIGNAL_U1;
        }
        analysis_start_identification(sel);
        build_ident_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/ident/result", 17) == 0) {
        build_ident_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/tune/start", 15) == 0) {
        char model[12] = {0};
        char methods[32] = {0};
        model_type_t sel = MODEL_FIRST;
        int mask = 0;
        if (get_query_string(path, "model", model, sizeof(model))) {
            if (strcmp(model, "second") == 0) sel = MODEL_SECOND;
            else if (strcmp(model, "advanced") == 0) sel = MODEL_ADVANCED;
        }
        if (get_query_string(path, "methods", methods, sizeof(methods))) {
            if (strstr(methods, "simc") || strstr(methods, "zn")) mask |= (1 << TUNE_METHOD_ZN);
            if (strstr(methods, "sm")) mask |= (1 << TUNE_METHOD_SM);
            if (strstr(methods, "opt")) mask |= (1 << TUNE_METHOD_OPT);
        }
        if (mask == 0) mask = (1 << TUNE_METHOD_ZN);
        analysis_start_tuning(sel, mask);
        build_tune_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/tune/result", 16) == 0) {
        build_tune_json(g_resp.body, sizeof(g_resp.body));
        content_type = "application/json";
    } else if (strncmp(path, "/api/pid/cache", 14) == 0) {
        int ok = analysis_cache_pid();
        build_config_json(g_resp.body, sizeof(g_resp.body), ok);
        content_type = "application/json";
    } else if (strncmp(path, "/api/pid/apply", 14) == 0) {
        char method[8] = {0};
        tune_method_t sel = TUNE_METHOD_ZN;
        int ok = 0;
        if (get_query_string(path, "method", method, sizeof(method))) {
            if (strcmp(method, "simc") == 0 || strcmp(method, "zn") == 0) sel = TUNE_METHOD_ZN;
            else if (strcmp(method, "sm") == 0) sel = TUNE_METHOD_SM;
            else if (strcmp(method, "opt") == 0) sel = TUNE_METHOD_OPT;
        }
        ok = analysis_apply_pid(sel);
        build_config_json(g_resp.body, sizeof(g_resp.body), ok);
        content_type = "application/json";
    } else if (strncmp(path, "/api/pid/restore", 16) == 0) {
        int ok = analysis_restore_pid();
        build_config_json(g_resp.body, sizeof(g_resp.body), ok);
        content_type = "application/json";
    } else {
        build_page(g_resp.body, sizeof(g_resp.body));
    }

    g_resp.body_len = strlen(g_resp.body);
    if (g_resp.body_len >= sizeof(g_resp.body) - 1) {
        LOGW("HTTP response truncated: %d bytes\n", (int)g_resp.body_len);
    }
    g_resp.header_len = (size_t)snprintf(g_resp.header, sizeof(g_resp.header),
             "HTTP/1.1 200 OK\r\n"
             "Content-Type: %s\r\n"
             "Content-Length: %d\r\n"
             "Connection: close\r\n\r\n",
             content_type, (int)g_resp.body_len);

    g_resp.pcb = tpcb;
    g_resp.offset = 0;
    g_resp.active = 1;
    tcp_arg(tpcb, &g_resp);
    tcp_sent(tpcb, http_sent);
    tcp_err(tpcb, http_err);
    tcp_poll(tpcb, http_poll, 4);

    if (http_send_more(&g_resp)) {
        tcp_output(tpcb);
    } else {
        LOGW("HTTP send pending (sndbuf empty)\n");
    }
    return ERR_OK;
}

/** Accept a new TCP connection and install the receive callback. */
static err_t http_accept(void *arg, struct tcp_pcb *newpcb, err_t err) {
    (void)arg;
    (void)err;
    tcp_recv(newpcb, http_recv);
    return ERR_OK;
}

/** Create the TCP listener for the web UI on port 80. */
bool start_http_server(void) {
    cyw43_arch_lwip_begin();
    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (!pcb) {
        cyw43_arch_lwip_end();
        return false;
    }
    if (tcp_bind(pcb, NULL, HTTP_PORT) != ERR_OK) {
        tcp_close(pcb);
        cyw43_arch_lwip_end();
        return false;
    }
    struct tcp_pcb *listen_pcb = tcp_listen_with_backlog(pcb, 4);
    if (!listen_pcb) {
        tcp_close(pcb);
        cyw43_arch_lwip_end();
        return false;
    }
    pcb = listen_pcb;
    tcp_accept(pcb, http_accept);
    cyw43_arch_lwip_end();
    return true;
}







