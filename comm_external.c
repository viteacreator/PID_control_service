#include "comm_external.h"

#include "pid.h"
#include "plant.h"
#include "debug.h"

// Set to 1 to use the built-in second-order plant simulation.
#define COMM_USE_PLANT_SIM 1

#if COMM_USE_PLANT_SIM
#define SIM_PLANT_WN 1.2f
#define SIM_PLANT_ZETA 0.7f
#define SIM_PLANT_GAIN 1.0f
#define SIM_DT_MS 10

static pid_t g_pid;
static second_order_state_t g_plant_state;
static float g_output = 0.0f;
static int g_initialized = 0;

static float sim_select_ref(const sim_config_t *cfg) {
    return cfg->use_master_setpoint ? cfg->master_setpoint : cfg->setpoint;
}

static void sim_reset(const sim_config_t *cfg) {
    pid_init(&g_pid, cfg->pid.kp, cfg->pid.ki, cfg->pid.kd, cfg->act_min, cfg->act_max);
    g_plant_state.state1 = 0.0f;
    g_plant_state.state2 = 0.0f;
    g_output = 0.0f;
    g_initialized = 1;
    LOGI("SIM reset\n");
}

static void sim_step(const sim_config_t *cfg, int period_ms, float ref, float *u_out, float *u1_out, float *y_out) {
    int dt_ms = SIM_DT_MS;
    if (dt_ms < 1) dt_ms = 1;
    int steps = period_ms / dt_ms;
    if (steps < 1) steps = 1;
    float dt = dt_ms / 1000.0f;

    second_order_params_t plant = {
        .wn = SIM_PLANT_WN,
        .zeta = SIM_PLANT_ZETA,
        .gain = SIM_PLANT_GAIN
    };

    float last_u = 0.0f;
    float last_u1 = 0.0f;
    float y = g_output;

    g_pid.kp = cfg->pid.kp;
    g_pid.ki = cfg->pid.ki;
    g_pid.kd = cfg->pid.kd;
    g_pid.out_min = cfg->act_min;
    g_pid.out_max = cfg->act_max;

    for (int i = 0; i < steps; i++) {
        float feedback = cfg->allow_sens_signal ? y : 0.0f;
        float error = ref - feedback;
        float control = pid_step(&g_pid, error, dt);
        float u1 = control;
        y = plant_second_order_step(&g_plant_state, u1, &plant, dt);
        last_u = control;
        last_u1 = u1;
    }

    g_output = y;
    if (u_out) *u_out = last_u;
    if (u1_out) *u1_out = last_u1;
    if (y_out) *y_out = y;
}
#endif

int comm_get_sample(comm_sample_t *out_sample) {
    if (!out_sample) return 0;
    // TODO: replace with real transport (serial/SPI/...) in production.
#if COMM_USE_PLANT_SIM
    static int call_count = 0;
    int period_ms = 200;
    int sample_count = 0;
    sim_config_t cfg;
    critical_section_enter_blocking(&g_sim.lock);
    cfg = g_sim.cfg;
    period_ms = g_sim.acq.period_ms;
    sample_count = g_sim.acq.sample_count;
    critical_section_exit(&g_sim.lock);

    if (!g_initialized || sample_count == 0) {
        sim_reset(&cfg);
    }

    float u = 0.0f, u1 = 0.0f, y = 0.0f;
    float ref = sim_select_ref(&cfg);
    sim_step(&cfg, period_ms, ref, &u, &u1, &y);

    call_count++;
    if (call_count == 1 || (call_count % 50) == 0) {
        LOGI("comm_get_sample call=%d\n", call_count);
    }

    out_sample->r = cfg.setpoint;
    out_sample->mr = cfg.master_setpoint;
    out_sample->u = u;
    out_sample->u1 = u1;
    out_sample->y = y;
    return 1;
#else
    out_sample->r = 0.0f;
    out_sample->mr = 0.0f;
    out_sample->u = 0.0f;
    out_sample->u1 = 0.0f;
    out_sample->y = 0.0f;
    return 0;
#endif
}

int comm_get_pid(pid_params_t *out_pid) {
    if (!out_pid) return 0;
    // TODO: implement transport (serial/SPI/...) to read PID params.
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    *out_pid = g_sim.cfg.pid;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_set_pid(const pid_params_t *pid) {
    if (!pid) return 0;
    // TODO: implement transport (serial/SPI/...) to write PID params.
    (void)pid;
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.cfg.pid = *pid;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_get_switches(int *sw1, int *sw2) {
    if (!sw1 || !sw2) return 0;
    // TODO: implement transport (serial/SPI/...) to read switch states.
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    *sw1 = g_sim.cfg.use_master_setpoint ? 1 : 0;
    *sw2 = g_sim.cfg.allow_sens_signal ? 1 : 0;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_set_switches(int sw1, int sw2) {
    // TODO: implement transport (serial/SPI/...) to write switch states.
    (void)sw1;
    (void)sw2;
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.cfg.use_master_setpoint = sw1 ? 1 : 0;
    g_sim.cfg.allow_sens_signal = sw2 ? 1 : 0;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_get_actuator_limits(float *min_out, float *max_out) {
    if (!min_out || !max_out) return 0;
    // TODO: implement transport (serial/SPI/...) to read actuator limits.
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    *min_out = g_sim.cfg.act_min;
    *max_out = g_sim.cfg.act_max;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_set_actuator_limits(float min_out, float max_out) {
    // TODO: implement transport (serial/SPI/...) to write actuator limits.
    (void)min_out;
    (void)max_out;
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.cfg.act_min = min_out;
    g_sim.cfg.act_max = max_out;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_get_inputs(float *r, float *mr) {
    if (!r || !mr) return 0;
    // TODO: implement transport (serial/SPI/...) to read operator/master inputs.
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    *r = g_sim.cfg.setpoint;
    *mr = g_sim.cfg.master_setpoint;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}

int comm_set_inputs(float r, float mr) {
    // TODO: implement transport (serial/SPI/...) to write operator/master inputs.
    (void)r;
    (void)mr;
#if COMM_USE_PLANT_SIM
    critical_section_enter_blocking(&g_sim.lock);
    g_sim.cfg.setpoint = r;
    g_sim.cfg.master_setpoint = mr;
    critical_section_exit(&g_sim.lock);
    return 1;
#else
    return 0;
#endif
}
