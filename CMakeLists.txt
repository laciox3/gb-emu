cmake_minimum_required(VERSION 3.21)
project(gb_emu C)

set(CMAKE_C_STANDARD 23)

find_package(SDL2 REQUIRED)
find_package(SDL2_ttf REQUIRED)

add_library(gb_core STATIC
        include/emu.h
        include/bus.h
        include/cart.h
        include/common.h
        include/cpu.h
        include/ppu.h
        include/timer.h
        include/stack.h
        include/instructions.h
        include/ram.h
        include/interrupts.h
        include/ui.h
        include/io.h
        include/dbg.h
        include/dma.h
        include/lcd.h
        include/ppu_sm.h
        include/gamepad.h
        include/apu.h
        lib/bus.c
        lib/cart.c
        lib/cpu.c
        lib/emu.c
        lib/ppu.c
        lib/timer.c
        lib/stack.c
        lib/instruction.c
        lib/cpu_util.c
        lib/cpu_proc.c
        lib/cpu_fetch.c
        lib/ram.c
        lib/interrupts.c
        lib/ui.c
        lib/io.c
        lib/dbg.c
        lib/dma.c
        lib/lcd.c
        lib/ppu_sm.c
        lib/ppu_pipeline.c
        lib/gamepad.c
        lib/apu.c
        
        
)
target_include_directories(gb_core PUBLIC include)
target_link_libraries(gb_core PUBLIC SDL2::SDL2 SDL2_ttf::SDL2_ttf pthread)
if(WIN32)
    target_link_libraries(gb_core PUBLIC comdlg32)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(gb_core PUBLIC m)
endif()

add_executable(gb_emu main.c)
target_link_libraries(gb_emu PRIVATE gb_core)
if(WIN32)
    target_link_options(gb_emu PRIVATE $<$<CONFIG:Release>:-mwindows>)
endif()

