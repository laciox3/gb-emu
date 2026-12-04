#include "ui.h"
#include "emu.h"
#include "bus.h"
#include "ppu.h"
#include "gamepad.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <math.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#endif

SDL_Window *sdlWindow;
SDL_Renderer *sdlRenderer;
SDL_Texture *sdlTexture;
SDL_Surface *screen;

SDL_Window *sdlDebugWindow;
SDL_Renderer *sdlDebugRenderer;
SDL_Texture *sdlDebugTexture;
SDL_Surface *debugScreen;

static int scale = 4;
static bool show_debug_window = false;

static float dpi_scale = 1.0f;

static TTF_Font *font_main_regular = NULL;
static TTF_Font *font_sub = NULL;

static SDL_Texture *drop_icon_tex_normal = NULL;
static SDL_Texture *drop_icon_tex_hover = NULL;
static int drop_icon_logical_size = 136;

static SDL_Cursor *cursor_arrow = NULL;
static SDL_Cursor *cursor_hand = NULL;

static int mouse_x = 0;
static int mouse_y = 0;
static char status_message[256] = {0};

// Logical hit area covering both the dashed square and the caption below it
static const SDL_Rect click_zone_rect = {180, 166, 280, 226};

static TTF_Font *open_ttc_style(const char *path, int pt_size, const char *wanted_style) {
    for (long idx = 0; idx < 16; idx++) {
        TTF_Font *f = TTF_OpenFontIndex(path, pt_size, idx);
        if (!f) {
            break;
        }
        const char *style = TTF_FontFaceStyleName(f);
        if (style && strstr(style, wanted_style) &&
            !strstr(style, "Italic") && !strstr(style, "Oblique")) {
            return f;
        }
        TTF_CloseFont(f);
    }
    return NULL;
}

static void load_ui_fonts() {
    int main_pt = (int)roundf(27.0f * dpi_scale);
    int sub_pt = (int)roundf(13.0f * dpi_scale);

#ifdef __APPLE__
    const char *hn = "/System/Library/Fonts/HelveticaNeue.ttc";
    font_main_regular = open_ttc_style(hn, main_pt, "Regular");
    font_sub = open_ttc_style(hn, sub_pt, "Regular");

    if (!font_main_regular) {
        font_main_regular = TTF_OpenFont("/System/Library/Fonts/Helvetica.ttc", main_pt);
    }
    if (!font_sub) {
        font_sub = TTF_OpenFont("/System/Library/Fonts/Helvetica.ttc", sub_pt);
    }
#elif defined(_WIN32)
    font_main_regular = TTF_OpenFont("C:/Windows/Fonts/segoeui.ttf", main_pt);
    font_sub = TTF_OpenFont("C:/Windows/Fonts/segoeui.ttf", sub_pt);

    if (!font_main_regular) {
        font_main_regular = TTF_OpenFont("C:/Windows/Fonts/arial.ttf", main_pt);
    }
    if (!font_sub) {
        font_sub = TTF_OpenFont("C:/Windows/Fonts/arial.ttf", sub_pt);
    }
#else
    static const char *reg_paths[] = {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        NULL
    };

    for (int i = 0; reg_paths[i] != NULL; i++) {
        font_main_regular = TTF_OpenFont(reg_paths[i], main_pt);
        if (font_main_regular) {
            font_sub = TTF_OpenFont(reg_paths[i], sub_pt);
            break;
        }
    }
#endif
}

static float sdf_rounded_box(float x, float y, float hx, float hy, float r) {
    float qx = fabsf(x) - (hx - r);
    float qy = fabsf(y) - (hy - r);
    return hypotf(fmaxf(qx, 0.0f), fmaxf(qy, 0.0f)) + fminf(fmaxf(qx, qy), 0.0f) - r;
}

static float sdf_gb_body(float x, float y, float hx, float hy, float r_norm, float r_br) {
    float r = (x > 0.0f && y > 0.0f) ? r_br : r_norm;
    float qx = fabsf(x) - (hx - r);
    float qy = fabsf(y) - (hy - r);
    return hypotf(fmaxf(qx, 0.0f), fmaxf(qy, 0.0f)) + fminf(fmaxf(qx, qy), 0.0f) - r;
}

// Pre-renders an anti-aliased AppCleaner-style rounded dashed square + monochrome Game Boy icon
static SDL_Texture *create_drop_icon_texture(u8 gray) {
    int px_size = (int)roundf((float)drop_icon_logical_size * dpi_scale);
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, px_size, px_size, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) {
        return NULL;
    }

    const float half_frame = 58.0f;
    const float frame_r = 16.0f;
    const float straight_len = half_frame - frame_r;
    const float quarter_perim = 2.0f * straight_len + 0.5f * 3.14159265f * frame_r;
    const float period = quarter_perim / 4.0f; // 3 straight dashes per side + 1 curved corner dash
    const float stroke_half = 1.75f;
    const float half_dash_core = 0.28f * period - stroke_half;

    u32 *pixels = (u32 *)surf->pixels;
    int pitch_px = surf->pitch / 4;

    for (int py = 0; py < px_size; py++) {
        for (int px = 0; px < px_size; px++) {
            // Convert physical pixel center to logical coordinates centered at (0, 0)
            float x = ((px + 0.5f) / dpi_scale) - (drop_icon_logical_size * 0.5f);
            float y = ((py + 0.5f) / dpi_scale) - (drop_icon_logical_size * 0.5f);

            // 1. Rounded dashed outer square (exact D4 symmetry)
            float d_box = sdf_rounded_box(x, y, half_frame, half_frame, frame_r);
            float ax = fabsf(x);
            float ay = fabsf(y);
            float u = 0.0f;
            if (ax <= straight_len && ay >= ax) {
                u = ax;
            } else if (ay <= straight_len && ax > ay) {
                u = quarter_perim - ay;
            } else {
                float theta = atan2f(ax - straight_len, ay - straight_len);
                u = straight_len + theta * frame_r;
            }

            float phase = fmodf(u + 0.5f * period, period) - 0.5f * period;
            float d_dash = hypotf(d_box, fmaxf(fabsf(phase) - half_dash_core, 0.0f)) - stroke_half;

            // 2. Minimalist Game Boy DMG silhouette in the center
            float d_gb = sdf_gb_body(x, y, 23.0f, 31.0f, 4.2f, 11.5f);

            // Screen cutout
            float d_screen = sdf_gb_body(x, y + 10.5f, 16.5f, 12.0f, 2.5f, 5.0f);

            // D-Pad '+' cutout
            float d_dpad_h = sdf_rounded_box(x + 10.5f, y - 13.0f, 6.4f, 2.1f, 0.8f);
            float d_dpad_v = sdf_rounded_box(x + 10.5f, y - 13.0f, 2.1f, 6.4f, 0.8f);
            float d_dpad = fminf(d_dpad_h, d_dpad_v);

            // B and A circular button cutouts
            float d_btn_b = hypotf(x - 7.0f, y - 15.0f) - 3.2f;
            float d_btn_a = hypotf(x - 14.2f, y - 11.2f) - 3.2f;

            // Select & Start angled pill cutouts
            float ca = 0.9063f, sa = 0.4226f; // 25 deg
            float sx1 = (x + 3.2f) * ca - (y - 23.8f) * sa;
            float sy1 = (x + 3.2f) * sa + (y - 23.8f) * ca;
            float sx2 = (x - 3.2f) * ca - (y - 23.8f) * sa;
            float sy2 = (x - 3.2f) * sa + (y - 23.8f) * ca;
            float d_sel = sdf_rounded_box(sx1, sy1, 2.6f, 0.9f, 0.8f);
            float d_sta = sdf_rounded_box(sx2, sy2, 2.6f, 0.9f, 0.8f);

            float cutouts = fminf(fminf(d_screen, d_dpad), fminf(fminf(d_btn_b, d_btn_a), fminf(d_sel, d_sta)));
            float d_icon = fmaxf(d_gb, -cutouts);

            float d_final = fminf(d_dash, d_icon);
            float cov = fminf(fmaxf(0.5f - d_final * dpi_scale, 0.0f), 1.0f);
            u8 alpha = (u8)roundf(cov * 255.0f);

            pixels[py * pitch_px + px] = ((u32)alpha << 24) | ((u32)gray << 16) | ((u32)gray << 8) | (u32)gray;
        }
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_Texture *tex = SDL_CreateTextureFromSurface(sdlRenderer, surf);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_FreeSurface(surf);
    return tex;
}

void ui_set_window_title(const char *rom_title) {
    if (!sdlWindow) {
        return;
    }

    if (rom_title && rom_title[0] != '\0') {
        char title[128];
        snprintf(title, sizeof(title), "gb_emu — %s", rom_title);
        SDL_SetWindowTitle(sdlWindow, title);
    } else {
        SDL_SetWindowTitle(sdlWindow, "gb_emu");
    }
}

void ui_set_status_message(const char *msg) {
    if (msg) {
        snprintf(status_message, sizeof(status_message), "%s", msg);
    } else {
        status_message[0] = '\0';
    }
}

void ui_init() {
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    printf("SDL INIT\n");
    TTF_Init();
    printf("TTF INIT\n");

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    sdlWindow = SDL_CreateWindow(
        "gb_emu",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        SCREEN_WIDTH,
        SCREEN_HEIGHT,
        SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI
    );
    sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, SDL_RENDERER_ACCELERATED);
    SDL_SetRenderDrawBlendMode(sdlRenderer, SDL_BLENDMODE_BLEND);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    SDL_RaiseWindow(sdlWindow);

    int out_w = SCREEN_WIDTH, out_h = SCREEN_HEIGHT;
    SDL_GetRendererOutputSize(sdlRenderer, &out_w, &out_h);
    dpi_scale = (float)out_w / (float)SCREEN_WIDTH;
    if (dpi_scale < 1.0f) {
        dpi_scale = 1.0f;
    }

    load_ui_fonts();
    drop_icon_tex_normal = create_drop_icon_texture(136); // #888888 matte grey (matches AppCleaner)
    drop_icon_tex_hover = create_drop_icon_texture(182);  // #B6B6B6 subtle hover highlight

    cursor_arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    cursor_hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);

    screen = SDL_CreateRGBSurface(0, SCREEN_WIDTH, SCREEN_HEIGHT, 32,
        0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);

    sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
        SCREEN_WIDTH, SCREEN_HEIGHT);

    if (show_debug_window) {
        SDL_CreateWindowAndRenderer(16 * 8 * scale, 32 * 8 * scale, 0, &sdlDebugWindow, &sdlDebugRenderer);

        debugScreen = SDL_CreateRGBSurface(0, (16 * 8 * scale) + (16 * scale),
            (32 * 8 * scale) + (64 * scale), 32,
            0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);

        sdlDebugTexture = SDL_CreateTexture(sdlDebugRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
            (16 * 8 * scale) + (16 * scale), (32 * 8 * scale) + (64 * scale));

        int x, y;
        SDL_GetWindowPosition(sdlWindow, &x, &y);
        SDL_SetWindowPosition(sdlDebugWindow, x + SCREEN_WIDTH + 10, y);
    }
}

void delay(u32 ms) {
    SDL_Delay(ms);
}

u32 get_ticks() {
    return SDL_GetTicks();
}

static unsigned long tile_colors[4] = {0xFFFFFFFF, 0xFFAAAAAA, 0xFF555555, 0xFF000000};

void display_tile(SDL_Surface *surface, u16 startLocation, u16 tileNum, int x, int y) {
    SDL_Rect rc;

    for (int tileY = 0; tileY < 16; tileY += 2) {
        u8 b1 = bus_read(startLocation + (tileNum * 16) + tileY);
        u8 b2 = bus_read(startLocation + (tileNum * 16) + tileY + 1);

        for (int bit = 7; bit >= 0; bit--) {
            u8 hi = !!(b2 & (1 << bit)) << 1;
            u8 lo = !!(b1 & (1 << bit));
            u8 color = hi | lo;

            rc.x = x + ((7 - bit) * scale);
            rc.y = y + ((tileY / 2) * scale);
            rc.w = scale;
            rc.h = scale;
            SDL_FillRect(surface, &rc, tile_colors[color]);
        }
    }
}

void update_dbg_window() {
    int xDraw = 0;
    int yDraw = 0;
    int tileNum = 0;

    SDL_Rect rc;
    rc.x = 0;
    rc.y = 0;
    rc.w = debugScreen->w;
    rc.h = debugScreen->h;
    SDL_FillRect(debugScreen, &rc, 0xFF111111);

    u16 addr = 0x8000;

    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 16; x++) {
            display_tile(debugScreen, addr, tileNum, xDraw + (x * scale), yDraw + (y * scale));
            xDraw += 8 * scale;
            tileNum++;
        }

        yDraw += 8 * scale;
        xDraw = 0;
    }

    SDL_UpdateTexture(sdlDebugTexture, NULL, debugScreen->pixels, debugScreen->pitch);
    SDL_RenderClear(sdlDebugRenderer);
    SDL_RenderCopy(sdlDebugRenderer, sdlDebugTexture, NULL, NULL);
    SDL_RenderPresent(sdlDebugRenderer);
}

void ui_update() {
    SDL_Rect rc;
    rc.x = rc.y = 0;
    rc.w = rc.h = 2048;

    u32 *videoBuffer = ppu_get_context()->video_buffer;

    for (int line_num = 0; line_num < YRES; line_num++) {
        for (int x = 0; x < XRES; x++) {
            rc.x = x * scale;
            rc.y = line_num * scale;
            rc.w = rc.h = scale;

            SDL_FillRect(screen, &rc, videoBuffer[(line_num * XRES) + x]);
        }
    }

    SDL_UpdateTexture(sdlTexture, NULL, screen->pixels, screen->pitch);
    SDL_RenderClear(sdlRenderer);
    SDL_RenderCopy(sdlRenderer, sdlTexture, NULL, NULL);
    SDL_RenderPresent(sdlRenderer);

    if (show_debug_window) {
        update_dbg_window();
    }
}

static bool point_in_rect(int px, int py, SDL_Rect r) {
    return px >= r.x && px < (r.x + r.w) && py >= r.y && py < (r.y + r.h);
}

static int render_text_phys(TTF_Font *font, const char *text, int phys_x, int phys_y, SDL_Color color) {
    if (!font || !text || text[0] == '\0') {
        return 0;
    }

    SDL_Surface *surf = TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) {
        return 0;
    }

    int w = surf->w;
    SDL_Texture *tex = SDL_CreateTextureFromSurface(sdlRenderer, surf);
    if (tex) {
        SDL_Rect dst = {phys_x, phys_y, surf->w, surf->h};
        SDL_RenderCopy(sdlRenderer, tex, NULL, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
    return w;
}

static void render_text_centered_logical(TTF_Font *font, const char *text, float log_cx, float log_y, SDL_Color color) {
    if (!font || !text || text[0] == '\0') {
        return;
    }

    int w = 0, h = 0;
    TTF_SizeUTF8(font, text, &w, &h);
    int phys_x = (int)roundf(log_cx * dpi_scale) - w / 2;
    int phys_y = (int)roundf(log_y * dpi_scale);
    render_text_phys(font, text, phys_x, phys_y, color);
}

void ui_render_menu() {
    bool hovered = point_in_rect(mouse_x, mouse_y, click_zone_rect);

    if (cursor_hand && cursor_arrow) {
        SDL_SetCursor(hovered ? cursor_hand : cursor_arrow);
    }

    // Matte dark grey background (#2A2A2A — matches AppCleaner)
    SDL_SetRenderDrawColor(sdlRenderer, 42, 42, 42, 255);
    SDL_RenderClear(sdlRenderer);

    // Centered rounded dashed square + monochrome Game Boy icon
    SDL_Texture *icon_tex = hovered ? drop_icon_tex_hover : drop_icon_tex_normal;
    if (icon_tex) {
        int phys_w = (int)roundf((float)drop_icon_logical_size * dpi_scale);
        int phys_cx = (int)roundf((SCREEN_WIDTH * 0.5f) * dpi_scale);
        int phys_cy = (int)roundf(236.0f * dpi_scale);
        SDL_Rect dst = {phys_cx - phys_w / 2, phys_cy - phys_w / 2, phys_w, phys_w};
        SDL_RenderCopy(sdlRenderer, icon_tex, NULL, &dst);
    }

    SDL_Color text_col = hovered ? (SDL_Color){245, 245, 245, 255} : (SDL_Color){228, 228, 228, 255};
    render_text_centered_logical(font_main_regular, "Drop your ROM here", SCREEN_WIDTH * 0.5f, 328.0f, text_col);
    render_text_centered_logical(font_sub, "or click to browse", SCREEN_WIDTH * 0.5f, 368.0f, text_col);

    // Optional error message near bottom
    if (status_message[0] != '\0') {
        SDL_Color err_col = {224, 108, 117, 255};
        render_text_centered_logical(font_sub, status_message, SCREEN_WIDTH * 0.5f, 516.0f, err_col);
    }

    SDL_RenderPresent(sdlRenderer);
}

static bool open_native_file_dialog(char *out_path, size_t max_len) {
    out_path[0] = '\0';

#ifdef _WIN32
    OPENFILENAMEA ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = NULL;
    ofn.lpstrFile = out_path;
    ofn.nMaxFile = (DWORD)max_len;
    ofn.lpstrFilter = "Game Boy ROMs (*.gb)\0*.gb\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrTitle = "Select a Game Boy ROM (.gb)";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    return GetOpenFileNameA(&ofn) != 0;
#elif defined(__APPLE__)
    FILE *fp = popen(
        "osascript -e 'POSIX path of (choose file with prompt \"Select a Game Boy ROM (.gb):\")' 2>/dev/null",
        "r"
    );
    if (!fp) {
        return false;
    }

    if (fgets(out_path, (int)max_len, fp) == NULL) {
        pclose(fp);
        return false;
    }

    int status = pclose(fp);
    size_t len = strlen(out_path);
    while (len > 0 && (out_path[len - 1] == '\n' || out_path[len - 1] == '\r')) {
        out_path[--len] = '\0';
    }
    return status == 0 && len > 0;
#else
    FILE *fp = popen(
        "zenity --file-selection --title=\"Select a Game Boy ROM (.gb)\" --file-filter=\"Game Boy ROMs (*.gb) | *.gb *.GB\" 2>/dev/null "
        "|| kdialog --getopenfilename . \"*.gb *.GB|Game Boy ROMs\" 2>/dev/null",
        "r"
    );
    if (!fp) {
        return false;
    }

    if (fgets(out_path, (int)max_len, fp) == NULL) {
        pclose(fp);
        return false;
    }

    int status = pclose(fp);
    size_t len = strlen(out_path);
    while (len > 0 && (out_path[len - 1] == '\n' || out_path[len - 1] == '\r')) {
        out_path[--len] = '\0';
    }
    return status == 0 && len > 0;
#endif
}

static void try_load_rom_path(const char *path) {
    memset(gamepad_get_state(), 0, sizeof(gamepad_state));

    if (cursor_arrow) {
        SDL_SetCursor(cursor_arrow);
    }

    if (emu_load_rom(path)) {
        ui_set_status_message(NULL);
    } else {
        size_t len = strlen(path);
        if (len >= 4 && (strcmp(path + len - 4, ".zip") == 0 || strcmp(path + len - 4, ".ZIP") == 0)) {
            ui_set_status_message("Extract the .zip archive first and drop the .gb file");
        } else {
            ui_set_status_message("Invalid file — please select a Game Boy (.gb) ROM");
        }
    }

    SDL_RaiseWindow(sdlWindow);
}

static void trigger_open_rom_dialog() {
    memset(gamepad_get_state(), 0, sizeof(gamepad_state));

    char chosen_path[1024];
    if (open_native_file_dialog(chosen_path, sizeof(chosen_path))) {
        try_load_rom_path(chosen_path);
    } else {
        SDL_RaiseWindow(sdlWindow);
    }
}

void ui_on_key(bool down, u32 key_code) {
    switch (key_code) {
        case SDLK_z: gamepad_get_state()->b = down; break;
        case SDLK_x: gamepad_get_state()->a = down; break;
        case SDLK_RETURN: gamepad_get_state()->start = down; break;
        case SDLK_TAB: gamepad_get_state()->select = down; break;
        case SDLK_UP: gamepad_get_state()->up = down; break;
        case SDLK_DOWN: gamepad_get_state()->down = down; break;
        case SDLK_LEFT: gamepad_get_state()->left = down; break;
        case SDLK_RIGHT: gamepad_get_state()->right = down; break;
        case SDLK_s:
            gamepad_get_state()->a = down;
            gamepad_get_state()->b = down;
            gamepad_get_state()->start = down;
            gamepad_get_state()->select = down;
            break;
    }
}

void ui_handle_events() {
    SDL_Event e;
    while (SDL_PollEvent(&e) > 0) {
        if (e.type == SDL_QUIT) {
            emu_get_context()->die = true;
        }

        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE) {
            emu_get_context()->die = true;
        }

        if (e.type == SDL_MOUSEMOTION) {
            mouse_x = e.motion.x;
            mouse_y = e.motion.y;
        }

        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            if (!emu_is_rom_loaded() && point_in_rect(e.button.x, e.button.y, click_zone_rect)) {
                trigger_open_rom_dialog();
            }
        }

        if (e.type == SDL_DROPFILE) {
            if (e.drop.file) {
                try_load_rom_path(e.drop.file);
                SDL_free(e.drop.file);
            }
        }

        if (e.type == SDL_KEYDOWN) {
            bool cmd_or_ctrl = (e.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0;
            if (e.key.keysym.sym == SDLK_o && (cmd_or_ctrl || !emu_is_rom_loaded())) {
                trigger_open_rom_dialog();
                continue;
            }

            if (!emu_is_rom_loaded() && e.key.keysym.sym == SDLK_RETURN) {
                trigger_open_rom_dialog();
                continue;
            }

            if (emu_is_rom_loaded()) {
                ui_on_key(true, e.key.keysym.sym);
            }
        }

        if (e.type == SDL_KEYUP && emu_is_rom_loaded()) {
            ui_on_key(false, e.key.keysym.sym);
        }
    }
}
