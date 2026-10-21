#include "tick_engine.h"

/* Compiler may warn this is unused, but CANNOT BE REMOVED because Zephyr iterable sections needs it */
#include "tick-headers/lib/mirror_bindings.h"

#include "uvm32/uvm32.h"
#include "uvm32/uvm32_sys.h"

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/sys/iterable_sections.h>
#include <errno.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

LOG_MODULE_REGISTER(tick_engine, LOG_LEVEL_INF);

static ffi_handler_t registry[SYS_MAX_FUNCTIONS] = {0};

/* vm state is global alloc. which means only one tick engine app/instance can be run at a time */
uvm32_state_t vmst;
static bool face_resident = false;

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

bool tick_load_metadata(const char *filepath, bin_header_t *out_metadata) {
    if (filepath == NULL || out_metadata == NULL) {
        return false;
    }

    struct fs_file_t file;
    fs_file_t_init(&file);

    if (fs_open(&file, filepath, FS_O_READ) != 0) {
        return false;
    }

    ssize_t bytes_read = fs_read(&file, out_metadata, sizeof(bin_header_t));
    fs_close(&file);

    if (bytes_read != sizeof(bin_header_t)) {
        return false;
    }

    if (out_metadata->magic != 0x324D5655) {
        return false;
    }

    out_metadata->name[15] = '\0';
    out_metadata->author[15] = '\0';

    return true;
}

bool tick_load_binary(uvm32_state_t *vmst, const char *filepath) {
    struct fs_file_t file;
    struct fs_dirent dirent;

    if (fs_stat(filepath, &dirent) != 0) {
        return false;
    }

    if (dirent.size <= sizeof(bin_header_t)) {
        return false;
    }

    size_t payload_size = dirent.size - sizeof(bin_header_t);

    if (payload_size > UVM32_MEMORY_SIZE) {
        return false;
    }

    fs_file_t_init(&file);
    if (fs_open(&file, filepath, FS_O_READ) != 0) {
        return false;
    }

    bin_header_t header;
    if (fs_read(&file, &header, sizeof(bin_header_t)) != sizeof(bin_header_t)) {
        fs_close(&file);
        return false;
    }

    if (header.magic != 0x324D5655) {
        fs_close(&file);
        return false;
    }

    ssize_t bytes_read = 0;
    ssize_t total_read = 0;

    while (total_read < payload_size) {
        bytes_read = fs_read(&file, &vmst->_memory[total_read], payload_size - total_read);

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

/*
 * Runs the loaded program until it halts or fails, serving its syscalls. slice is how many
 * instructions it may run without making a syscall before it counts as hung. With a deadline
 * (uptime in ms, 0 for none) the run is abandoned when it passes it, checked at every syscall.
 * Returns 0 if the program halted, -ETIMEDOUT or -EIO otherwise.
 */
static int vm_run(uint32_t slice, int64_t deadline_ms) {
    uvm32_evt_t evt;

    while (1) {
        uvm32_run(&vmst, &evt, slice);

        switch(evt.typ) {
            case UVM32_EVT_END:
                return 0;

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

                if (deadline_ms && k_uptime_get() > deadline_ms) {
                    return -ETIMEDOUT;
                }
                break;

            case UVM32_EVT_ERR:
                LOG_INF("UVM32_EVT_ERR code: %d\n", (int)evt.data.err.errcode);
                return -EIO;

            default:
                break;
        }
    }
}

int tick_launch(const char *path) {
    /* this overwrites the VM's memory, so a resident watch face has to be loaded again later */
    face_resident = false;

    tick_registry_init();
    uvm32_init(&vmst);

    if (!tick_load_binary(&vmst, path)) {
        LOG_INF("tick_load_binary failed\n");
        return false;
    }

    vm_run(100, 0);
    return 0;
}

/*
 * Watch face runtime. A face is loaded into the VM's memory once and stays there. Every frame the
 * CPU is reset to the start of the program (the memory is left alone, so nothing is read from
 * storage) and the face runs until it halts, having drawn its frame.
 */

/* a frame is a few drawing calls, anything much longer is a face that is stuck */
#define FACE_FRAME_TIMEOUT_MS 3000
#define FACE_SLICE_INSTR 20000

#define FACE_PATH_MAX 96

static char face_path[FACE_PATH_MAX];

bool tick_face_load(const char *path) {
    if (!path || strlen(path) >= sizeof(face_path)) {
        return false;
    }

    face_resident = false;

    tick_registry_init();
    uvm32_init(&vmst);

    if (!tick_load_binary(&vmst, path)) {
        LOG_WRN("could not load face %s", path);
        face_path[0] = '\0';
        return false;
    }

    strcpy(face_path, path);
    face_resident = true;
    return true;
}

/* CPU back to the program start with a fresh stack, memory untouched */
static void vm_restart(void) {
    memset(&vmst._core, 0, sizeof(vmst._core));
    vmst._status = UVM32_STATUS_PAUSED;
    vmst._err = UVM32_ERR_NONE;
    memset(&vmst._ioevt, 0, sizeof(vmst._ioevt));
    vmst._extramDirty = false;

    vmst._core.pc = MINIRV32_RAM_IMAGE_OFFSET;
    vmst._core.regs[2] = ((MINIRV32_RAM_IMAGE_OFFSET + UVM32_MEMORY_SIZE) & ~0xF) - 16;
    vmst._core.extraflags |= 3;
#ifdef UVM32_STACK_PROTECTION
    vmst._stack_canary = (uint8_t *)NULL;
#endif
}

int tick_face_render(void) {
    if (!face_path[0]) {
        return -ENOENT;
    }

    if (face_resident) {
        vm_restart();
    } else {
        /* an app ran in between and used the memory */
        char path[FACE_PATH_MAX];

        strcpy(path, face_path);
        if (!tick_face_load(path)) {
            return -EIO;
        }
    }

    return vm_run(FACE_SLICE_INSTR, k_uptime_get() + FACE_FRAME_TIMEOUT_MS);
}
