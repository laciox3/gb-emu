#pragma once

#include "common.h"

#define APU_SAMPLE_RATE 48000
#define APU_BUFFER_SIZE 1024

typedef struct {
    bool enabled;
    bool dac_enabled;

    // NR21..NR24 registers
    u8 num1; // bits 7..6: duty, bits 5..0: length load
    u8 num2; // bits 7..4: initial volume (0..15)
    u8 num3; // frequency low 8 bits
    u8 num4; // bit 7: trigger, bit 6: length enable, bits 2..0: freq high 3 bits

    u16 freq_timer; 
    u8 duty_pos;    

    u8 length_timer;

    u8 current_vol; // 0..15
    u8 env_timer;

    // Sweep (Channel 1 only, NR10)
    u8 num0; 
    u16 shadow_freq;
    u8 sweep_timer;
    bool sweep_enabled;
} pulse_channel;

typedef struct {
    bool enabled;
    bool dac_enabled;

    // NR30..NR34 registers
    u8 num0; // bit 7: DAC enable
    u8 num1; // length load (0..255)
    u8 num2; // bits 6..5: volume code (0=mute, 1=100%, 2=50%, 3=25%)
    u8 num3; // frequency low 8 bits
    u8 num4; // bit 7: trigger, bit 6: length enable, bits 2..0: freq high 3 bits

    u16 freq_timer;   // reloads to (2048 - freq) * 2 T-cycles
    u8 wave_pos;      // sample index 0..31
    u16 length_timer; // must be u16 (max length is 256!)
} wave_channel;

typedef struct {
    bool enabled;
    bool dac_enabled;

    // NR41..NR44 registers
    u8 num1; // bits 5..0: length load (0..63)
    u8 num2; // bits 7..4: init volume, bit 3: env direction, bits 2..0: env period
    u8 num3; // bits 7..4: clock shift, bit 3: width mode (1=7-bit, 0=15-bit), bits 2..0: divisor code
    u8 num4; // bit 7: trigger, bit 6: length enable

    u32 freq_timer; // must be u32 (max period is 112 << 15 = 3,670,016!)
    u16 lfsr;       // 15-bit Linear Feedback Shift Register (0x7FFF on trigger)
    u8 length_timer;
    u8 current_vol; // 0..15
    u8 env_timer;
} noise_channel;

typedef struct {
    double sample_timer;
    float sample_buf[APU_BUFFER_SIZE];
    int sample_idx;
    float sample_accum_left;
    float sample_accum_right;
    int sample_accum_count;

    u16 fs_timer;
    u8 fs_step;

    u8 num50;
    u8 num51;
    bool enabled; 

    pulse_channel ch1;
    pulse_channel ch2;
    wave_channel ch3;
    noise_channel ch4;

    u8 wave_ram[16];

    // High-pass filter capacitors (removes DC offset / clicking)
    float hp_cap_left;
    float hp_cap_right;
} apu_context;

void apu_init();
void apu_reset();
void apu_close();
void apu_tick();
bool apu_is_ready();

u8 apu_read(u16 address);
void apu_write(u16 address, u8 value);

apu_context *apu_get_context();
