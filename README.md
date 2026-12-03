# Game Boy Emulator

A Nintendo Game Boy (DMG) emulator written from scratch in C (C23) using SDL2.

## Screenshots

![Tetris Screenshot](screenshots/tetris.png)
![Zelda Screenshot](screenshots/zelda.png)

## Features

- **CPU (Sharp SM83 / LR35902):** Full instruction set including `0xCB`-prefixed instructions, interrupts, and cycle-accurate stepping.
- **PPU (Pixel Processing Unit):** Scanline & pixel FIFO rendering pipeline supporting background, window layer, and sprites (OAM), locked to 60 FPS.
- **Memory & Cartridges:** Full Game Boy memory map, OAM DMA transfers, **MBC1** ROM/RAM banking, and battery-backed `.battery` save files.
- **Timers & Interrupts:** Hardware timer registers (`DIV`, `TIMA`, `TMA`, `TAC`) and VBlank / LCD STAT / Timer interrupts.
- **Input:** Keyboard-mapped Game Boy joypad (`0xFF00`).
- **VRAM Tile Debugger:** Secondary SDL2 window displaying live tile data from VRAM (`0x8000`).

## Controls

| Game Boy | Keyboard |
| --- | --- |
| D-Pad | Arrow Keys |
| A | `X` |
| B | `Z` |
| Start | `Enter` |
| Select | `Tab` |
| A + B + Start + Select (Save menu combo) | `S` |

## Project Structure

- `main.c` – Entry point.
- `include/` & `lib/` – Core emulator modules:
  - `emu` – Main loop, CPU thread, cycle synchronization
  - `cpu`, `cpu_fetch`, `cpu_proc`, `cpu_util`, `instruction`, `stack`, `interrupts` – CPU & instruction execution
  - `bus`, `ram`, `io`, `dma`, `timer` – Memory bus, I/O registers, DMA, timers
  - `cart` – ROM loader, MBC1 banking, battery save/load
  - `ppu`, `ppu_sm`, `ppu_pipeline`, `lcd` – Graphics state machine & pixel FIFO
  - `gamepad`, `ui` – SDL2 rendering, debug tile viewer, keyboard input

## Building & Running

### Prerequisites
- CMake (4.2+)
- C23-compatible compiler (`clang` / `gcc`)
- `SDL2` and `SDL2_ttf`

On macOS (Homebrew):
```bash
brew install sdl2 sdl2_ttf cmake
```

### Build
```bash
cmake -B build
cmake --build build
```

### Run
```bash
./build/gb_emu path/to/rom.gb
```

Battery saves are automatically stored next to the ROM file as `<rom>.gb.battery`.

## Roadmap / Not Yet Implemented

- [ ] Audio Processing Unit (APU)
- [ ] Additional Memory Bank Controllers (MBC3, MBC5)
- [ ] Game Boy Color (CGB) support

## References

- [Pan Docs](https://gbdev.io/pandocs/) – Comprehensive Game Boy technical reference
- [Game Boy CPU (SM83) Instruction Set](https://gbdev.io/gb-opcodes/optables/) – Opcode reference table
- [SDL2 Documentation](https://wiki.libsdl.org/SDL2/FrontPage) – Graphics, windowing, and input handling
- [LLD - Gameboy Emulator Development](https://www.youtube.com/playlist?list=PLVxiWMqQvhg_yk4qy2cSC3457wZJga_e5) - Youtube Game Boy Development course
