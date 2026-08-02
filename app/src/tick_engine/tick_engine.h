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
