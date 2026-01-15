#pragma once

#include "sim_state.h"

// Offline workflow: acquire samples -> identify model -> tune PID -> apply or restore.
void analysis_worker_init(void);
void analysis_worker_tick(void);
void analysis_worker_start(void);

// Data acquisition control
int analysis_start_acquisition(int target_count, int period_ms);
void analysis_stop_acquisition(void);
void analysis_reset_acquisition(void);

// Model identification control
int analysis_start_identification(input_signal_t input);
int analysis_start_tuning(model_type_t model, int methods_mask);

// PID parameter management
int analysis_cache_pid(void);
int analysis_apply_pid(tune_method_t method);
int analysis_restore_pid(void);
