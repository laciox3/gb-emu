#include <stdio.h>

#include "emu.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int show) {
    (void)hInst;
    (void)hPrev;
    (void)cmdLine;
    (void)show;
    return emu_run(__argc, __argv);
}
#endif

int main(int argc, char **argv) {
    return emu_run(argc, argv);
}
