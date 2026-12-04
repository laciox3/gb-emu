#pragma once

#include "common.h"

static const int SCREEN_WIDTH = 160 * 4;
static const int SCREEN_HEIGHT = 144 * 4;

void ui_init();
void ui_handle_events();
void ui_update();
void ui_render_menu();
void ui_set_window_title(const char *rom_title);
void ui_set_status_message(const char *msg);
void ui_render_menu();
void ui_set_window_title(const char *rom_title);
void ui_set_status_message(const char *msg);
