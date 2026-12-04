# gb_emu

An open-source emulator for the Game Boy (DMG), written from scratch in C (C23) using SDL2.

## Features

- **CPU (Sharp SM83 / LR35902):** Full instruction set including `0xCB`-prefixed instructions, interrupts, and cycle-accurate stepping.
- **PPU (Pixel Processing Unit):** Scanline & pixel FIFO rendering pipeline supporting background, window layer, and sprites (OAM), locked to 60 FPS.
- **APU (Audio Processing Unit):** 4-channel stereo audio (Pulse 1 with sweep, Pulse 2, Wave RAM, LFSR Noise), 512 Hz frame sequencer, `NR50`/`NR51` stereo mixer, and DMG high-pass filter via SDL2 Audio.
- **Memory & Cartridges:** Full Game Boy memory map, OAM DMA transfers, **MBC1** ROM/RAM banking, and battery-backed `.battery` save files.
- **Timers & Interrupts:** Hardware timer registers (`DIV`, `TIMA`, `TMA`, `TAC`) and VBlank / LCD STAT / Timer interrupts.
- **Input & UI:** Keyboard-mapped joypad (`0xFF00`), drag-and-drop ROM loading, and native OS file picker.

## Controls

| Game Boy | Keyboard |
| --- | --- |
| D-Pad | Arrow Keys |
| A | `X` |
| B | `Z` |
| Start | `Enter` |
| Select | `Tab` |
| A + B + Start + Select (Save menu combo) | `S` |
| Open / Switch ROM | `Cmd + O` (macOS) / `Ctrl + O` (Windows/Linux) |

## Project Structure

- `main.c` – Entry point.
- `include/` & `lib/` – Core emulator modules:
  - `emu` – Main loop, CPU thread, cycle synchronization
  - `cpu`, `cpu_fetch`, `cpu_proc`, `cpu_util`, `instruction`, `stack`, `interrupts` – CPU & instruction execution
  - `bus`, `ram`, `io`, `dma`, `timer` – Memory bus, I/O registers, DMA, timers
  - `cart` – ROM loader, MBC1 banking, battery save/load
  - `ppu`, `ppu_sm`, `ppu_pipeline`, `lcd` – Graphics state machine & pixel FIFO
  - `apu` – 4-channel stereo audio, frame sequencer, SDL2 audio streaming
  - `gamepad`, `ui` – SDL2 rendering, debug tile viewer, keyboard input

## Running & Building

### Quick Start (Pre-built Releases)
1. Download the archive for your OS from **[Releases](../../releases)** and extract it.
   - *macOS:* Contains a standalone **`gb_emu.app`** bundle (no Homebrew required). If Gatekeeper blocks the unsigned app on first launch, run `xattr -cr gb_emu.app` once (or allow it in *System Settings → Privacy & Security*).
2. Open **`gb_emu.app`** (macOS), **`gb_emu.exe`** (Windows), or **`gb_emu`** (Linux).
3. **Drag & drop** any `.gb` ROM file directly onto the window, or **click the drop zone** (or press `Cmd + O` / `Ctrl + O`) to browse and select a ROM from disk.

Battery saves are automatically stored next to the ROM file as `<rom>.gb.battery`.

---

### Building from Source

#### Prerequisites
- CMake (3.21+)
- C23-compatible compiler (`clang` / `gcc`)
- `SDL2` and `SDL2_ttf`

##### macOS (Homebrew)
```bash
brew install sdl2 sdl2_ttf cmake
```

##### Linux
**Ubuntu / Debian:**
```bash
sudo apt update
sudo apt install build-essential cmake libsdl2-dev libsdl2-ttf-dev
```

**Arch Linux:**
```bash
sudo pacman -S base-devel cmake sdl2 sdl2_ttf
```

##### Windows (MSYS2 UCRT64)
Install [MSYS2](https://www.msys2.org/), open the **MSYS2 UCRT64** terminal, and install the toolchain and dependencies:
```bash
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_ttf
```

#### Build
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Then open `build/gb_emu` (`build/gb_emu.exe` on Windows) and drop or select a `.gb` ROM.

## Roadmap / Not Yet Implemented

- [x] Audio Processing Unit (APU)
- [ ] Additional Memory Bank Controllers (MBC3, MBC5)
- [ ] Game Boy Color (CGB) support

## References

- [Pan Docs](https://gbdev.io/pandocs/) – Comprehensive Game Boy technical reference
- [Game Boy CPU (SM83) Instruction Set](https://gbdev.io/gb-opcodes/optables/) – Opcode reference table
- [SDL2 Documentation](https://wiki.libsdl.org/SDL2/FrontPage) – Graphics, windowing, and input handling
- [LLD - Gameboy Emulator Development](https://www.youtube.com/playlist?list=PLVxiWMqQvhg_yk4qy2cSC3457wZJga_e5) - Youtube Game Boy Development course

## Legal

Game Boy is a trademark of Nintendo Co., Ltd. This project is not affiliated with, endorsed, or sponsored by Nintendo. No copyrighted game ROMs or proprietary boot ROMs are included in this repository.
