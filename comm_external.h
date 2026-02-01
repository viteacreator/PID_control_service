#pragma once

#include "sim_state.h"

typedef struct {
    float r;
    float mr;
    float u;
    float u1;
    float y;
} comm_sample_t;

// Communication stubs to external automatic system.
// TODO: implement transport (serial/SPI/...) in each function.

int comm_get_sample(comm_sample_t *out_sample);

int comm_get_pid(pid_params_t *out_pid);
int comm_set_pid(const pid_params_t *pid);

int comm_get_switches(int *sw1, int *sw2);
int comm_set_switches(int sw1, int sw2);

int comm_get_actuator_limits(float *min_out, float *max_out);
int comm_set_actuator_limits(float min_out, float max_out);

int comm_get_inputs(float *r, float *mr);
int comm_set_inputs(float r, float mr);
