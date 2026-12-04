#include "apu.h"
#include "emu.h"
#include "bus.h"

#include <SDL2/SDL.h>
#include <string.h>

static SDL_AudioDeviceID dev;

static apu_context ctx;

static const u8 duty_table[4][8] = {
    {0, 0, 0, 0, 0, 0, 0, 1}, // 12.5%
    {1, 0, 0, 0, 0, 0, 0, 1}, // 25%
    {1, 0, 0, 0, 0, 1, 1, 1}, // 50%
    {0, 1, 1, 1, 1, 1, 1, 0}  // 75%
};

apu_context *apu_get_context() {
    return &ctx;
}

bool apu_is_ready() {
    return dev != 0;
}

void apu_reset() {
    memset(&ctx, 0, sizeof(ctx));
    ctx.enabled = true;
    ctx.num50 = 0x77;
    ctx.num51 = 0xF3;

    if (dev != 0) {
        SDL_ClearQueuedAudio(dev);
    }
}

void apu_init() {
    apu_reset();

    SDL_AudioSpec want = {0};
    want.freq = APU_SAMPLE_RATE;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = APU_BUFFER_SIZE;
    want.callback = NULL;

    dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);

    if (dev == 0) {
        printf("Audio err: %s\n", SDL_GetError());
        return;
    }

    SDL_PauseAudioDevice(dev, 0);
}

void apu_close() {
    if (dev != 0) {
        SDL_CloseAudioDevice(dev);
        dev = 0;
    }
}

u8 apu_read(u16 address) {
    if (address == 0xFF26) {
        u8 val = 0x70;
        if (ctx.enabled) val |= 0x80;
        if (ctx.ch1.enabled) val |= 0x01;
        if (ctx.ch2.enabled) val |= 0x02;
        if (ctx.ch3.enabled) val |= 0x04;
        if (ctx.ch4.enabled) val |= 0x08;
        return val;
    }

    if (BETWEEN(address, 0xFF30, 0xFF3F)) {
        return ctx.wave_ram[address - 0xFF30];
    }

    switch (address) {
        case 0xFF10: return ctx.ch1.num0 | 0x80;
        case 0xFF11: return ctx.ch1.num1 | 0x3F;
        case 0xFF12: return ctx.ch1.num2;
        case 0xFF13: return 0xFF;
        case 0xFF14: return ctx.ch1.num4 | 0xBF;
        case 0xFF16: return ctx.ch2.num1 | 0x3F;
        case 0xFF17: return ctx.ch2.num2;
        case 0xFF18: return 0xFF;
        case 0xFF19: return ctx.ch2.num4 | 0xBF;
        case 0xFF20: return 0xFF;
        case 0xFF21: return ctx.ch4.num2;
        case 0xFF22: return ctx.ch4.num3;
        case 0xFF23: return ctx.ch4.num4 | 0xBF;
        case 0xFF24: return ctx.num50;
        case 0xFF25: return ctx.num51;
        case 0xFF1A: return ctx.ch3.num0 | 0x7F;
        case 0xFF1B: return 0xFF;
        case 0xFF1C: return ctx.ch3.num2 | 0x9F;
        case 0xFF1D: return 0xFF;
        case 0xFF1E: return ctx.ch3.num4 | 0xBF;
        default:     return 0xFF;
    }
}


static void pulse_write(pulse_channel *ch, u8 reg, u8 value) {
    switch (reg) {
        case 1: // NRx1: duty + length load
            ch->num1 = value;
            ch->length_timer = 64 - (value & 0x3F);
            break;

        case 2: // NRx2: volume & envelope
            ch->num2 = value;
            ch->dac_enabled = (value & 0xF8) != 0;
            if (!ch->dac_enabled) {
                ch->enabled = false;
            }
            break;

        case 3: // NRx3: frequency low 8 bits
            ch->num3 = value;
            break;

        case 4: // NRx4: trigger, length enable, frequency high 3 bits
            ch->num4 = value;
            if (value & 0x80) { 
                ch->enabled = ch->dac_enabled;
                if (ch->length_timer == 0) {
                    ch->length_timer = 64;
                }
                u16 freq = ch->num3 | ((ch->num4 & 0x07) << 8);
                ch->freq_timer = (2048 - freq) * 4;
                ch->current_vol = (ch->num2 >> 4) & 0x0F;
                ch->env_timer = ch->num2 & 0x07;
            }
            break;
    }
}

static u16 ch1_calc_sweep_freq() {
    u8 shift = ctx.ch1.num0 & 0x07;
    u16 delta = ctx.ch1.shadow_freq >> shift;
    bool neg = (ctx.ch1.num0 & 0x08) != 0;

    u16 new_freq = neg ? (ctx.ch1.shadow_freq - delta) : (ctx.ch1.shadow_freq + delta);

    if (new_freq > 2047) {
        ctx.ch1.enabled = false;
    }

    return new_freq;
}

static u32 noise_period() {
    static const u8 divisors[8] = {8, 16, 32, 48, 64, 80, 96, 112};
    u8 shift = (ctx.ch4.num3 >> 4) & 0x0F;
    u8 div_code = ctx.ch4.num3 & 0x07;
    return (u32)divisors[div_code] << shift;
}

void apu_write(u16 address, u8 value) {
    if (address == 0xFF26) {
        bool power_on = (value & 0x80) != 0;

        if (ctx.enabled && !power_on) {
            ctx.enabled = false;
            ctx.num50 = 0;
            ctx.num51 = 0;
            memset(&ctx.ch1, 0, sizeof(ctx.ch1));
            memset(&ctx.ch2, 0, sizeof(ctx.ch2));
            memset(&ctx.ch3, 0, sizeof(ctx.ch3));
            memset(&ctx.ch4, 0, sizeof(ctx.ch4));
        } else if (!ctx.enabled && power_on) {
            ctx.enabled = true;
            ctx.fs_timer = 0;
            ctx.fs_step = 0;
        }
        return;
    }

    if (!ctx.enabled && address < 0xFF30) {
        return;
    }

    if (BETWEEN(address, 0xFF30, 0xFF3F)) {
        ctx.wave_ram[address - 0xFF30] = value;
        return;
    }

    switch (address) {
        case 0xFF10: ctx.ch1.num0 = value; break;
        case 0xFF11: pulse_write(&ctx.ch1, 1, value); break;
        case 0xFF12: pulse_write(&ctx.ch1, 2, value); break;
        case 0xFF13: pulse_write(&ctx.ch1, 3, value); break;
        case 0xFF14:
            pulse_write(&ctx.ch1, 4, value);
            if (value & 0x80) { // Initialize sweep on trigger
                u8 pace = (ctx.ch1.num0 >> 4) & 0x07;
                u8 shift = ctx.ch1.num0 & 0x07;
                ctx.ch1.shadow_freq = ctx.ch1.num3 | ((ctx.ch1.num4 & 0x07) << 8);
                ctx.ch1.sweep_timer = pace ? pace : 8;
                ctx.ch1.sweep_enabled = (pace != 0 || shift != 0);
                if (shift != 0) {
                    ch1_calc_sweep_freq();
                }
            }
            break;
        case 0xFF16: pulse_write(&ctx.ch2, 1, value); break;
        case 0xFF17: pulse_write(&ctx.ch2, 2, value); break;
        case 0xFF18: pulse_write(&ctx.ch2, 3, value); break;
        case 0xFF19: pulse_write(&ctx.ch2, 4, value); break;
        case 0xFF20:
            ctx.ch4.num1 = value;
            ctx.ch4.length_timer = 64 - (value & 0x3F);
            break;
        case 0xFF21:
            ctx.ch4.num2 = value;
            ctx.ch4.dac_enabled = (value & 0xF8) != 0;
            if (!ctx.ch4.dac_enabled) {
                ctx.ch4.enabled = false;
            }
            break;
        case 0xFF22:
            ctx.ch4.num3 = value;
            break;
        case 0xFF23:
            ctx.ch4.num4 = value;
            if (value & 0x80) { // Trigger
                ctx.ch4.enabled = ctx.ch4.dac_enabled;
                if (ctx.ch4.length_timer == 0) {
                    ctx.ch4.length_timer = 64;
                }
                ctx.ch4.freq_timer = noise_period();
                ctx.ch4.current_vol = (ctx.ch4.num2 >> 4) & 0x0F;
                ctx.ch4.env_timer = ctx.ch4.num2 & 0x07;
                ctx.ch4.lfsr = 0x7FFF;
            }
            break;

        case 0xFF24: ctx.num50 = value; break;
        case 0xFF25: ctx.num51 = value; break;
        case 0xFF1A:
            ctx.ch3.num0 = value;
            ctx.ch3.dac_enabled = (value & 0x80) != 0;
            if (!ctx.ch3.dac_enabled) {
                ctx.ch3.enabled = false;
            }
            break;
        case 0xFF1B:
            ctx.ch3.num1 = value;
            ctx.ch3.length_timer = 256 - value;
            break;
        case 0xFF1C:
            ctx.ch3.num2 = value;
            break;
        case 0xFF1D:
            ctx.ch3.num3 = value;
            break;
        case 0xFF1E:
            ctx.ch3.num4 = value;
            if (value & 0x80) { // Trigger
                ctx.ch3.enabled = ctx.ch3.dac_enabled;
                if (ctx.ch3.length_timer == 0) {
                    ctx.ch3.length_timer = 256;
                }
                u16 freq = ctx.ch3.num3 | ((ctx.ch3.num4 & 0x07) << 8);
                ctx.ch3.freq_timer = (2048 - freq) * 2;
                ctx.ch3.wave_pos = 0;
            }
            break;
    }
}

static void pulse_tick(pulse_channel *ch) {
    if (ch->freq_timer > 0) {
        ch->freq_timer--;
    }
    if (ch->freq_timer == 0) {
        u16 freq = ch->num3 | ((ch->num4 & 0x07) << 8);
        ch->freq_timer = (2048 - freq) * 4;
        ch->duty_pos = (ch->duty_pos + 1) % 8;
    }
}

static void pulse_tick_length(pulse_channel *ch) {
    if ((ch->num4 & 0x40) && ch->length_timer > 0) {
        ch->length_timer--;
        if (ch->length_timer == 0) {
            ch->enabled = false;
        }
    }
}

static void wave_tick_length() {
    if ((ctx.ch3.num4 & 0x40) && ctx.ch3.length_timer > 0) {
        ctx.ch3.length_timer--;
        if (ctx.ch3.length_timer == 0) {
            ctx.ch3.enabled = false;
        }
    }
}

static void noise_tick() {
    if (ctx.ch4.freq_timer > 0) {
        ctx.ch4.freq_timer--;
    }
    if (ctx.ch4.freq_timer == 0) {
        ctx.ch4.freq_timer = noise_period();

        u8 xor_bit = (ctx.ch4.lfsr & 1) ^ ((ctx.ch4.lfsr >> 1) & 1);
        ctx.ch4.lfsr = (ctx.ch4.lfsr >> 1) | (xor_bit << 14);

        if (ctx.ch4.num3 & 0x08) { // 7-bit width mode (metallic noise)
            ctx.ch4.lfsr = (ctx.ch4.lfsr & ~(1 << 6)) | (xor_bit << 6);
        }
    }
}

static void noise_tick_length() {
    if ((ctx.ch4.num4 & 0x40) && ctx.ch4.length_timer > 0) {
        ctx.ch4.length_timer--;
        if (ctx.ch4.length_timer == 0) {
            ctx.ch4.enabled = false;
        }
    }
}

static void noise_tick_envelope() {
    u8 period = ctx.ch4.num2 & 0x07;
    if (period == 0) {
        return;
    }
    if (ctx.ch4.env_timer > 0) {
        ctx.ch4.env_timer--;
    }
    if (ctx.ch4.env_timer == 0) {
        ctx.ch4.env_timer = period;
        bool up = (ctx.ch4.num2 & 0x08) != 0;
        if (up && ctx.ch4.current_vol < 15) {
            ctx.ch4.current_vol++;
        } else if (!up && ctx.ch4.current_vol > 0) {
            ctx.ch4.current_vol--;
        }
    }
}

static void pulse_tick_envelope(pulse_channel *ch) {
    u8 period = ch->num2 & 0x07;
    if (period == 0) {
        return;
    }
    if (ch->env_timer > 0) {
        ch->env_timer--;
    }
    if (ch->env_timer == 0) {
        ch->env_timer = period;
        bool up = (ch->num2 & 0x08) != 0;
        if (up && ch->current_vol < 15) {
            ch->current_vol++;
        } else if (!up && ch->current_vol > 0) {
            ch->current_vol--;
        }
    }
}

static float pulse_sample(pulse_channel *ch) {
    if (!ch->enabled || !ch->dac_enabled) {
        return 0.0f;
    }

    u8 duty = (ch->num1 >> 6) & 0x03;
    u8 raw = duty_table[duty][ch->duty_pos] ? ch->current_vol : 0;

    return (raw / 7.5f) - 1.0f;
}

static void apu_tick_length() {
    pulse_tick_length(&ctx.ch1);
    pulse_tick_length(&ctx.ch2);
    wave_tick_length();
    noise_tick_length();
}

static void apu_tick_sweep() {
    if (ctx.ch1.sweep_timer > 0) {
        ctx.ch1.sweep_timer--;
    }

    if (ctx.ch1.sweep_timer == 0) {
        u8 pace = (ctx.ch1.num0 >> 4) & 0x07;
        ctx.ch1.sweep_timer = pace ? pace : 8;

        if (ctx.ch1.sweep_enabled && pace > 0) {
            u16 new_freq = ch1_calc_sweep_freq();
            u8 shift = ctx.ch1.num0 & 0x07;

            if (new_freq <= 2047 && shift > 0) {
                ctx.ch1.shadow_freq = new_freq;
                ctx.ch1.num3 = new_freq & 0xFF;
                ctx.ch1.num4 = (ctx.ch1.num4 & ~0x07) | ((new_freq >> 8) & 0x07);

                // Check overflow again with the updated shadow frequency
                ch1_calc_sweep_freq();
            }
        }
    }
}

static void apu_tick_envelope() {
    pulse_tick_envelope(&ctx.ch1);
    pulse_tick_envelope(&ctx.ch2);
    noise_tick_envelope();
}

static void wave_tick() {
    if (ctx.ch3.freq_timer > 0) {
        ctx.ch3.freq_timer--;
    }
    if (ctx.ch3.freq_timer == 0) {
        u16 freq = ctx.ch3.num3 | ((ctx.ch3.num4 & 0x07) << 8);
        ctx.ch3.freq_timer = (2048 - freq) * 2; // x2, not x4!
        ctx.ch3.wave_pos = (ctx.ch3.wave_pos + 1) % 32;
    }
}

static float wave_sample() {
    if (!ctx.ch3.enabled || !ctx.ch3.dac_enabled) {
        return 0.0f;
    }

    u8 byte = ctx.wave_ram[ctx.ch3.wave_pos / 2];
    u8 sample = (ctx.ch3.wave_pos % 2 == 0) ? (byte >> 4) : (byte & 0x0F);

    // NR32 bits 6..5: 0=mute, 1=100%, 2=50%, 3=25%
    static const u8 shift_table[4] = {4, 0, 1, 2};
    u8 vol_code = (ctx.ch3.num2 >> 5) & 0x03;
    u8 raw = sample >> shift_table[vol_code];

    return (raw / 7.5f) - 1.0f;
}

static float noise_sample() {
    if (!ctx.ch4.enabled || !ctx.ch4.dac_enabled) {
        return 0.0f;
    }

    // Bit 0 of LFSR is inverted for output
    u8 raw = (!(ctx.ch4.lfsr & 1)) ? ctx.ch4.current_vol : 0;
    return (raw / 7.5f) - 1.0f;
}

static float high_pass(float in, float *capacitor) {
    float out = in - *capacitor;
    *capacitor = in - out * 0.996f;
    return out;
}

void apu_tick() {
    if (ctx.enabled) {
        pulse_tick(&ctx.ch1);
        pulse_tick(&ctx.ch2);
        wave_tick();
        noise_tick();

        ctx.fs_timer++;
        if (ctx.fs_timer >= 8192) {
            ctx.fs_timer = 0;
        
            switch (ctx.fs_step) {
                case 0:
                case 4:
                    apu_tick_length();
                    break;
                case 2:
                case 6:
                    apu_tick_length();
                    apu_tick_sweep();
                    break;
                case 7:
                    apu_tick_envelope();
                    break;
            }
        
            ctx.fs_step = (ctx.fs_step + 1) % 8;
        }
    }

    ctx.sample_timer += 1.0;

    float left = 0.0f;
    float right = 0.0f;

    if (ctx.enabled) {
        float c1 = pulse_sample(&ctx.ch1);
        float c2 = pulse_sample(&ctx.ch2);
        float c3 = wave_sample();
        float c4 = noise_sample();

        // NR51 panning: bits 4..7 = left, bits 0..3 = right
        if (ctx.num51 & 0x10) left += c1;
        if (ctx.num51 & 0x20) left += c2;
        if (ctx.num51 & 0x40) left += c3;
        if (ctx.num51 & 0x80) left += c4;

        if (ctx.num51 & 0x01) right += c1;
        if (ctx.num51 & 0x02) right += c2;
        if (ctx.num51 & 0x04) right += c3;
        if (ctx.num51 & 0x08) right += c4;

        // NR50 master volume: bits 6..4 = left (1..8), bits 2..0 = right (1..8)
        float left_vol = (((ctx.num50 >> 4) & 0x07) + 1) / 8.0f;
        float right_vol = ((ctx.num50 & 0x07) + 1) / 8.0f;

        left = (left * 0.25f) * left_vol;
        right = (right * 0.25f) * right_vol;
    }

    ctx.sample_accum_left += left;
    ctx.sample_accum_right += right;
    ctx.sample_accum_count++;

    if (ctx.sample_timer >= 4194304.0 / APU_SAMPLE_RATE) {
        ctx.sample_timer -= 4194304.0 / APU_SAMPLE_RATE;

        float out_left = ctx.sample_accum_left / (float)ctx.sample_accum_count;
        float out_right = ctx.sample_accum_right / (float)ctx.sample_accum_count;
        ctx.sample_accum_left = 0.0f;
        ctx.sample_accum_right = 0.0f;
        ctx.sample_accum_count = 0;

        // Apply high-pass filter and final master gain
        const float master_gain = 0.25f;
        out_left = high_pass(out_left, &ctx.hp_cap_left) * master_gain;
        out_right = high_pass(out_right, &ctx.hp_cap_right) * master_gain;

        ctx.sample_buf[ctx.sample_idx++] = out_left;
        ctx.sample_buf[ctx.sample_idx++] = out_right;

        if (ctx.sample_idx >= APU_BUFFER_SIZE) {
            if (dev != 0) {
                // Pace emulation to audio playback (~64ms buffer) instead of dropping samples
                u32 max_queue = APU_BUFFER_SIZE * sizeof(float) * 6;
                while (SDL_GetQueuedAudioSize(dev) > max_queue &&
                       emu_get_context()->running && !emu_get_context()->die) {
                    SDL_Delay(1);
                }
                SDL_QueueAudio(dev, ctx.sample_buf, sizeof(ctx.sample_buf));
            }
            ctx.sample_idx = 0;
        }
    }
}



