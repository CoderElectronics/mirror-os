#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/iterable_sections.h>
#include "uvm32/uvm32.h"

typedef void (*ffi_handler_t)(uvm32_state_t *vmst, uvm32_evt_t *evt);

struct ffi_registration {
    uint32_t syscall_id;
    ffi_handler_t handler;
};

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t icon[18];
    char name[16];
    char author[16];
} bin_header_t;
#pragma pack(pop)

#define REGISTER_FFI(id, fn) \
    STRUCT_SECTION_ITERABLE(ffi_registration, ffi_##id) = { \
        .syscall_id = id, \
        .handler = fn \
    }

void tick_registry_init(void);
bool tick_registry_add(struct ffi_registration *reg);
bool tick_registry_invoke(uvm32_state_t *vmst, uvm32_evt_t *evt);
bool tick_load_metadata(const char *filepath, bin_header_t *out_metadata);
bool tick_load_binary(uvm32_state_t *vmst, const char *filepath);
int tick_launch(const char *path);

/*
 * Watch face runtime. tick_face_load() reads a face into the VM's memory, where it stays.
 * tick_face_render() then draws one frame: it restarts the program from its first instruction
 * without touching that memory (no file access, so it is cheap) and runs it until it halts. A face
 * is therefore one frame of drawing that ends. Globals the face writes keep their values from frame
 * to frame, since the memory is not reloaded.
 *
 * Running an app with tick_launch() uses the same memory, tick_face_render() notices and loads the
 * face again by itself.
 *
 * tick_face_load() returns false if the file is not a valid face (the previous face is gone).
 * tick_face_render() returns 0 when the frame finished, -ENOENT if no face is loaded, -ETIMEDOUT
 * if the face ran past a second, -EIO if it crashed.
 */
bool tick_face_load(const char *path);
int tick_face_render(void);
