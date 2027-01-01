// Exercise the real panel without a tray icon, keyboard hook or writable settings.
#include "../src/panel.c"
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(e) do { if (!(e)) { fprintf(stderr, "Panel test failed: %s\n", #e); exit(1); } } while (0)
HICON icons[2];
Options options = { 0, DEFAULT_LETTERS };
static BOOL link;
BOOL startup_enabled(void) { return link; }
BOOL set_startup(BOOL enable) { link = enable; return TRUE; }
void apply_options(HWND window, Options next) { (void)window; options = next; }

static void snapshot(HWND parent, const char *path) {
    RECT r;
    GetClientRect(parent, &r);
    int w = r.right, h = r.bottom;
    REQUIRE(w == px(WIDTH) && h == px(divider()+102));
    BITMAPINFO info = { .bmiHeader = {
        .biSize = sizeof(BITMAPINFOHEADER), .biWidth = w, .biHeight = -h,
        .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB
    }};
    HDC dc = CreateCompatibleDC(NULL);
    void *bits;
    HBITMAP image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    REQUIRE(image);
    HGDIOBJ old = SelectObject(dc, image);
    panel_paint(parent, dc);
    for (int id = ENABLE; id < END; ++id) {
        HWND child = GetDlgItem(parent, id);
        REQUIRE(child);
        if (!(GetWindowLongW(child, GWL_STYLE) & WS_VISIBLE)) continue;
        RECT area;
        GetWindowRect(child, &area);
        MapWindowPoints(NULL, parent, (POINT *)&area, 2);
        REQUIRE(area.left >= 0 && area.right <= w && area.top >= 0 && area.bottom <= h);
        SetViewportOrgEx(dc, area.left, area.top, NULL);
        render(dc, area.right - area.left, area.bottom - area.top, id, false);
    }
    GdiFlush();
    DWORD off = sizeof(BITMAPFILEHEADER) + sizeof(info.bmiHeader);
    BITMAPFILEHEADER header = { .bfType = 0x4D42, .bfSize = off + 4*w*h, .bfOffBits = off };
    FILE *f = fopen(path, "wb");
    REQUIRE(f);
    REQUIRE(fwrite(&header, sizeof(header), 1, f) == 1);
    REQUIRE(fwrite(&info.bmiHeader, sizeof(info.bmiHeader), 1, f) == 1);
    REQUIRE(fwrite(bits, 4*w*h, 1, f) == 1);
    fclose(f);
    SelectObject(dc, old);
    DeleteObject(image);
    DeleteDC(dc);
}

int main(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HINSTANCE module = GetModuleHandleW(NULL);
    icons[0] = LoadIconW(module, MAKEINTRESOURCEW(101));
    icons[1] = LoadIconW(module, MAKEINTRESOURCEW(102));
    REQUIRE(icons[0] && icons[1]);
    HWND parent = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Cmd Remap test",
        WS_POPUP | WS_BORDER | WS_CLIPCHILDREN, 0, 0, 1, 1, NULL, NULL, module, NULL);
    REQUIRE(parent);
    theme(parent);
    position(parent);
    snapshot(parent, "build/all.bmp");
    panel_command(parent, TAB_KEY);
    panel_command(parent, F4_KEY);
    REQUIRE(options.flags == (KEEP_TAB | KEEP_F4));
    panel_command(parent, SOME);
    REQUIRE(selected());
    snapshot(parent, "build/selected.bmp");
    panel_command(parent, LETTER_A);
    REQUIRE(options.letters == (DEFAULT_LETTERS ^ LETTER('A')));
    panel_command(parent, RESET);
    REQUIRE(options.letters == DEFAULT_LETTERS);
    panel_command(parent, STARTUP);
    REQUIRE(startup && link);
    panel_command(parent, ENABLE);
    REQUIRE(options.flags & PAUSED);
    dpi = 144;
    theme(parent);
    panel_command(parent, ALL);
    snapshot(parent, "build/paused.bmp");
    REQUIRE(!IsWindowVisible(parent));
    panel_command(parent, QUIT);
    REQUIRE(!IsWindow(parent));
    panel_destroy();
    puts("Cmd Remap panel tests passed.");
    return 0;
}
