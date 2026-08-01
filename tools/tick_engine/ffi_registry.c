#include "mirror_shared.h"
#include "mirror_abi.h" // Contains your mixel_syscall_id_t
#include <stddef.h>

static ffi_handler_t registry[SYS_MAX_FUNCTIONS] = {0};

void ffi_registry_init(void) {
    for (int i = 0; i < SYS_MAX_FUNCTIONS; i++) {
        registry[i] = NULL;
    }
}

bool ffi_register(uint32_t syscall_id, ffi_handler_t handler) {
    if (syscall_id >= SYS_MAX_FUNCTIONS || !handler) {
        return false;
    }
    registry[syscall_id] = handler;
    return true;
}

bool ffi_invoke(uvm32_state_t *vmst, uvm32_evt_t *evt) {
    uint32_t syscall_id = evt->data.syscall.code;

    if (syscall_id >= SYS_MAX_FUNCTIONS || !registry[syscall_id]) {
        return false;
    }

    registry[syscall_id](vmst, evt);
    return true;
}
