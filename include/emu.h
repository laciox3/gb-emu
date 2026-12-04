#pragma once

#include "common.h"

typedef struct {
    bool paused;
    bool running;
    bool die;
    u64 ticks;
} emu_context;

int emu_run(int argc, char **argv);
bool emu_load_rom(const char *path);
bool emu_is_rom_loaded();

emu_context *emu_get_context();

void emu_cycles(int cpu_cycles);