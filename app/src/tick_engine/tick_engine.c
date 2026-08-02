#include "tick_engine.h"

/* Compiler may warn this is unused, but CANNOT BE REMOVED because Zephyr iterable sections needs it */
#include "tick-headers/lib/mirror_bindings.h"

#include "uvm32/uvm32.h"
#include "uvm32/uvm32_sys.h"

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/sys/iterable_sections.h>
#include <stddef.h>
#include <stdbool.h>

LOG_MODULE_REGISTER(tick_engine, LOG_LEVEL_INF);

static ffi_handler_t registry[SYS_MAX_FUNCTIONS] = {0};

/* vm state is global alloc. which means only one tick engine app/instance can be run at a time */
uvm32_state_t vmst;

void tick_registry_init(void) {
    for (int i = 0; i < SYS_MAX_FUNCTIONS; i++) {
        registry[i] = NULL;
    }

    STRUCT_SECTION_FOREACH(ffi_registration, reg) {
        tick_registry_add(reg);
    }
}

bool tick_registry_add(struct ffi_registration *reg) {
    if (reg->syscall_id >= SYS_MAX_FUNCTIONS || !reg->handler) {
        return false;
    }
    registry[reg->syscall_id] = reg->handler;
    return true;
}

bool tick_registry_invoke(uvm32_state_t *vmst, uvm32_evt_t *evt) {
    uint32_t syscall_id = evt->data.syscall.code;

    if (syscall_id >= SYS_MAX_FUNCTIONS || !registry[syscall_id]) {
        return false;
    }

    registry[syscall_id](vmst, evt);
    return true;
}

bool uvm32_load_from_lfs(uvm32_state_t *vmst, const char *filepath) {
    struct fs_file_t file;
    struct fs_dirent dirent;

    if (fs_stat(filepath, &dirent) != 0) {
        return false;
    }

    if (dirent.size > UVM32_MEMORY_SIZE) {
        return false;
    }

    fs_file_t_init(&file);
    if (fs_open(&file, filepath, FS_O_READ) != 0) {
        return false;
    }

    ssize_t bytes_read = 0;
    ssize_t total_read = 0;

    while (total_read < dirent.size) {
        bytes_read = fs_read(&file, &vmst->_memory[total_read], dirent.size - total_read);

        if (bytes_read <= 0) {
            fs_close(&file);
            return false;
        }
        total_read += bytes_read;
    }

    fs_close(&file);

    #ifdef UVM32_STACK_PROTECTION
    vmst->_stack_canary = (uint8_t *)NULL;
    #endif

    return true;
}

int tick_launch(char *path) {
    uvm32_evt_t evt;
    bool isrunning = true;

    tick_registry_init();
    uvm32_init(&vmst);

    if (!uvm32_load_from_lfs(&vmst, path)) return 1;

    while(isrunning) {
        uvm32_run(&vmst, &evt, 100);

        switch(evt.typ) {
            case UVM32_EVT_END:
                isrunning = false;
                break;

            case UVM32_EVT_SYSCALL:
                if (evt.data.syscall.code >= UVM32_SYSCALL_HALT) {
                    switch(evt.data.syscall.code) {
                        case UVM32_SYSCALL_YIELD:
                            // Do nothing, just loop back around
                            break;
                        default:
                            LOG_INF("unhandled syscall 0x%08x\n", evt.data.syscall.code);
                            break;
                    }
                } else {
                    if (!tick_registry_invoke(&vmst, &evt)) {
                        LOG_INF("invalid FFI 0x%08x\n", evt.data.syscall.code);
                    }
                }
                break;

            case UVM32_EVT_ERR:
                LOG_INF("UVM32_EVT_ERR code: %d\n", (int)evt.data.err.errcode);
                isrunning = false;
                break;

            default:
                break;
        }
    }

    printk("exit VM\n");

    return 0;
}
