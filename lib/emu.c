#include <stdio.h>
#include "emu.h"
#include "cart.h"
#include "cpu.h"
#include "ui.h"
#include "timer.h"
#include "dma.h"
#include "ppu.h"
#include "apu.h"
#include "ram.h"

#include "pthread.h"
#include <unistd.h>

static emu_context ctx;
static pthread_t cpu_thread;
static bool thread_started = false;
static bool rom_loaded = false;

emu_context *emu_get_context() {
    return &ctx;
}

bool emu_is_rom_loaded() {
    return rom_loaded;
}

void *cpu_run(void *p) {
    ram_init();
    dma_init();
    timer_init();
    cpu_init();
    ppu_init();
    apu_reset();

    ctx.paused = false;
    ctx.ticks = 0;

    while (ctx.running) {
        if (ctx.paused) {
            delay(10);
            continue;
        }

        if (!cpu_step()) {
            printf("CPU Stopped\n");
            return 0;
        }
    }

    return 0;
}

static void stop_cpu_thread() {
    if (thread_started) {
        ctx.running = false;
        pthread_join(cpu_thread, NULL);
        thread_started = false;
    }

    if (rom_loaded && cart_need_save()) {
        cart_battery_save();
    }
}

bool emu_load_rom(const char *path) {
    stop_cpu_thread();
    rom_loaded = false;

    if (!cart_load((char *)path)) {
        printf("Failed to load ROM file: %s\n", path);
        ui_set_window_title(NULL);
        return false;
    }

    printf("Cart loaded..\n");
    rom_loaded = true;
    ctx.running = true;

    if (pthread_create(&cpu_thread, NULL, cpu_run, NULL)) {
        fprintf(stderr, "FAILED TO START MAIN CPU THREAD!\n");
        ctx.running = false;
        rom_loaded = false;
        return false;
    }

    thread_started = true;
    ui_set_window_title(cart_get_title());
    return true;
}

int emu_run(int argc, char **argv) {
    ui_init();
    apu_init();

    if (argc >= 2) {
        if (!emu_load_rom(argv[1])) {
            ui_set_status_message("Failed to load ROM. Please choose a valid .gb file.");
        }
    }

    u32 prev_frame = 0;

    while (!ctx.die) {
        ui_handle_events();

        if (rom_loaded) {
            usleep(1000);

            if (prev_frame != ppu_get_context()->current_frame) {
                ui_update();
            }

            prev_frame = ppu_get_context()->current_frame;
        } else {
            ui_render_menu();
            delay(16);
        }
    }

    stop_cpu_thread();
    cart_unload();
    apu_close();

    return 0;
}

void emu_cycles(int cpu_cycles) {

    for (int i = 0; i < cpu_cycles; i++) {
        for (int n = 0; n < 4; n++) {
            ctx.ticks++;
            timer_tick();
            ppu_tick();
            apu_tick();
        }   

        dma_tick();
    }
}