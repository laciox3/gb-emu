cmake_minimum_required(VERSION 4.2)
project(gb_emu C)

set(CMAKE_C_STANDARD 23)

find_package(SDL2 REQUIRED)
find_package(SDL2_ttf REQUIRED)
find_library(CHECK_LIB check REQUIRED)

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
        
        
)
target_include_directories(gb_core PUBLIC include)
target_link_libraries(gb_core PUBLIC SDL2::SDL2 SDL2_ttf::SDL2_ttf pthread)

add_executable(gb_emu main.c)
target_link_libraries(gb_emu PRIVATE gb_core)

enable_testing()
add_executable(gb_tests tests/check_gbe.c)
target_link_libraries(gb_tests PRIVATE gb_core ${CHECK_LIB})
add_test(NAME cpu_tests COMMAND gb_tests)
