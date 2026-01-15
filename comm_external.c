#include "comm_external.h"

// Set to 1 to enable dummy values for UI testing on Pico without hardware.
#define COMM_USE_MOCK 1

#if COMM_USE_MOCK
#include <math.h>
#include <stdlib.h>
#include "pico/stdlib.h"

static float mock_phase = 0.0f;

static void mock_update(comm_sample_t *s) {
    float noise = ((float)(rand() % 100) / 100.0f) - 0.5f;
    mock_phase += 0.1f;
    s->r = 1.0f;
    s->mr = 1.0f;
    s->u = 0.6f * sinf(mock_phase) + noise * 0.1f;
    s->u1 = s->u;
    s->y = 0.8f * sinf(mock_phase * 0.6f) + noise * 0.05f;
}
#endif

int comm_get_sample(comm_sample_t *out_sample) {
    if (!out_sample) return 0;
    // TODO: implement transport (serial/SPI/...) to read r, mr, u, u1, y.
#if COMM_USE_MOCK
    mock_update(out_sample);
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
#if COMM_USE_MOCK
    out_pid->kp = 0.8f;
    out_pid->ki = 0.2f;
    out_pid->kd = 0.05f;
    return 1;
#else
    return 0;
#endif
}

int comm_set_pid(const pid_params_t *pid) {
    if (!pid) return 0;
    // TODO: implement transport (serial/SPI/...) to write PID params.
    (void)pid;
#if COMM_USE_MOCK
    return 1;
#else
    return 0;
#endif
}

int comm_get_switches(int *sw1, int *sw2) {
    if (!sw1 || !sw2) return 0;
    // TODO: implement transport (serial/SPI/...) to read switch states.
#if COMM_USE_MOCK
    *sw1 = 0;
    *sw2 = 1;
    return 1;
#else
    return 0;
#endif
}

int comm_set_switches(int sw1, int sw2) {
    // TODO: implement transport (serial/SPI/...) to write switch states.
    (void)sw1;
    (void)sw2;
#if COMM_USE_MOCK
    return 1;
#else
    return 0;
#endif
}

int comm_get_actuator_limits(float *min_out, float *max_out) {
    if (!min_out || !max_out) return 0;
    // TODO: implement transport (serial/SPI/...) to read actuator limits.
#if COMM_USE_MOCK
    *min_out = -100.0f;
    *max_out = 100.0f;
    return 1;
#else
    return 0;
#endif
}

int comm_set_actuator_limits(float min_out, float max_out) {
    // TODO: implement transport (serial/SPI/...) to write actuator limits.
    (void)min_out;
    (void)max_out;
#if COMM_USE_MOCK
    return 1;
#else
    return 0;
#endif
}

int comm_get_inputs(float *r, float *mr) {
    if (!r || !mr) return 0;
    // TODO: implement transport (serial/SPI/...) to read operator/master inputs.
#if COMM_USE_MOCK
    *r = 1.0f;
    *mr = 1.0f;
    return 1;
#else
    return 0;
#endif
}

int comm_set_inputs(float r, float mr) {
    // TODO: implement transport (serial/SPI/...) to write operator/master inputs.
    (void)r;
    (void)mr;
#if COMM_USE_MOCK
    return 1;
#else
    return 0;
#endif
}
