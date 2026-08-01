#pragma once

#include <stdbool.h>
#include "tick_engine/uvm32.h"

typedef void (*ffi_handler_t)(uvm32_state_t *vmst, uvm32_evt_t *evt);

void ffi_registry_init(void);
bool ffi_register(uint32_t syscall_id, ffi_handler_t handler);
bool ffi_invoke(uvm32_state_t *vmst, uvm32_evt_t *evt);
