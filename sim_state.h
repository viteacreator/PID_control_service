#pragma once

#include <stdint.h>
#include "pico/sync.h"

typedef enum {
    PLANT_FIRST_ORDER = 0,
    PLANT_SECOND_ORDER = 1
} plant_model_t;

typedef struct {
    float kp;
    float ki;
    float kd;
} pid_params_t;

typedef struct {
    plant_model_t model;
    float gain;
    float tau;
    float wn;
    float zeta;
    int dead_time_ms;
} plant_params_t;

typedef struct {
    float setpoint;
    float master_setpoint;
    int use_master_setpoint; // flag: use master setpoint if non-zero
    int allow_sens_signal; // flag: allow sensor feedback if non-zero
    int dt_ms; // Simulation time step in milliseconds
    pid_params_t pid;
    plant_params_t plant;
    int act_inject; // flag: actuator inject mode if non-zero
    int act_absorb; // flag: actuator absorb mode if non-zero
    float act_min;
    float act_max;
    int running; // flag: simulation running if non-zero
} sim_config_t;

typedef struct {
    float time_s; // Elapsed simulation time in seconds
    float setpoint; // Current active setpoint
    float control; // Current controller output
    float actuator; // Current actuator value after limits
    float output; // Current plant output
} sim_runtime_t;

typedef enum {
    PHASE_IDLE = 0,
    PHASE_ACQ_RUNNING = 1,
    PHASE_ACQ_DONE = 2,
    PHASE_IDENT_RUNNING = 3,
    PHASE_IDENT_DONE = 4,
    PHASE_TUNE_RUNNING = 5,
    PHASE_TUNE_DONE = 6,
    PHASE_ERROR = 7
} process_phase_t;

typedef enum {
    ERR_NONE = 0,
    ERR_ACQ_TIMEOUT = 1
} error_code_t;

typedef enum {
    INPUT_SIGNAL_R = 0,
    INPUT_SIGNAL_MR = 1,
    INPUT_SIGNAL_U = 2,
    INPUT_SIGNAL_U1 = 3
} input_signal_t;

typedef enum {
    MODEL_FIRST = 0,
    MODEL_SECOND = 1,
    MODEL_ADVANCED = 2
} model_type_t;

typedef enum {
    TUNE_METHOD_ZN = 0,
    TUNE_METHOD_SM = 1,
    TUNE_METHOD_OPT = 2,
    TUNE_METHOD_COUNT = 3
} tune_method_t;

#define MAX_SAMPLES 200
#define TUNE_RESPONSE_LEN 160

typedef struct {
    int running;
    int target_count;
    int sample_count;
    int period_ms;
    uint64_t next_sample_us;
    int fail_count;
    float t[MAX_SAMPLES];
    float r[MAX_SAMPLES];
    float mr[MAX_SAMPLES];
    float u[MAX_SAMPLES];
    float u1[MAX_SAMPLES];
    float y[MAX_SAMPLES];
} acq_state_t;

typedef struct {
    int running;
    int done;
    input_signal_t input;
    int has_first;
    int has_second;
    int has_advanced;
    float first_a;
    float first_b;
    float first_gain;
    float first_tau;
    float first_mse;
    float second_a1;
    float second_a2;
    float second_b1;
    float second_b2;
    float second_gain;
    float second_mse;
    float adv_gain;
    float adv_tau;
    float adv_delay_s;
    float adv_mse;
    float yhat_first[MAX_SAMPLES];
    float yhat_second[MAX_SAMPLES];
    float yhat_adv[MAX_SAMPLES];
} ident_state_t;

typedef struct {
    int running;
    int done;
    model_type_t model;
    int method_ready[TUNE_METHOD_COUNT];
    pid_params_t method_pid[TUNE_METHOD_COUNT];
    float response_ref[TUNE_RESPONSE_LEN];
    float response_old[TUNE_RESPONSE_LEN];
    float response_method[TUNE_METHOD_COUNT][TUNE_RESPONSE_LEN];
} tuning_state_t;

typedef struct {
    critical_section_t lock; // iteresting lock for thread-safe access
    sim_config_t cfg; // simulation configuration parameters
    sim_runtime_t rt; // real-time simulation data
    int reset_requested; // flag: reset requested by external controller
    process_phase_t phase;
    error_code_t error;
    pid_params_t pid_old;
    int pid_old_valid;
    acq_state_t acq;
    ident_state_t ident;
    tuning_state_t tune;
} sim_state_t;

extern sim_state_t g_sim;

/** Initialize shared simulation state and its lock. */
void sim_state_init(void);
/** Set operator (UI) setpoint. */
void sim_state_set_setpoint(float setpoint);
/** Get operator (UI) setpoint. */
float sim_state_get_setpoint(void);
/** Set master setpoint from external controller. */
void master_setpoint_set(float m_setpoint);
/** Get master setpoint from external controller. */
float master_setpoint_get(void);
/** Select whether to use master setpoint as active reference. */
void sim_state_set_use_master_setpoint(int use_master);
/** Get whether master setpoint is active. */
int sim_state_get_use_master_setpoint(void);
/** Enable/disable sensor feedback signal in the control loop. */
void sim_state_set_allow_sens_signal(int allow);
/** Get whether sensor feedback is enabled. */
int sim_state_get_allow_sens_signal(void);
/** Update PID parameters from external controller. */
void sim_state_set_pid(const pid_params_t *pid);
/** Read current PID parameters. */
pid_params_t sim_state_get_pid(void);
