#pragma once
#include <stdbool.h>
#include <stdint.h>

// A generation separates scans across BLE, diagnostics and lost input.
// Only the main input consumer acknowledges releases.
uint32_t dd_input_epoch(void);
void dd_request_release(void);
bool dd_take_release(void);
bool dd_testing(void);
