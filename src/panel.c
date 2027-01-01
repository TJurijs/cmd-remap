#include "app.h"
#include <dwmapi.h>
#include <shlobj.h>

enum {
    ENABLE = 10, ALL, SOME, TAB_KEY, F4_KEY, RESET, STARTUP, QUIT,
    LETTER_A, END = LETTER_A + 26
};
enum { WIDTH = 352 };
static POINT origin;
static int dpi = 96;
static HFONT title, body, small, bold;
static bool startup;
static WCHAR layout[] = L"QWERTYUIOPASDFGHJKLZXCVBNM";
static COLORREF bg, text, muted, line, track, accent, tint, inactive, active;

static bool selected(void) { return (options.flags & SELECTED) != 0; }
static int divider(void) { return selected() ? 292 : 258; }
static int px(int n) { return MulDiv(n, dpi, 96); }

static HFONT font(int size, int weight) {
    return CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

void panel_destroy(void) {
    DeleteObject(title);
    DeleteObject(body);
    DeleteObject(small);
    DeleteObject(bold);
}

static void theme(HWND window) {
    DWORD light = 1, len = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &len);
    bg       = light ? RGB(255,255,255) : RGB(32,34,40);
    text     = light ? RGB(23,29,44)    : RGB(248,249,252);
    muted    = light ? RGB(85,96,116)   : RGB(184,191,207);
    line     = light ? RGB(226,230,238) : RGB(61,65,75);
    track    = light ? RGB(239,242,248) : RGB(49,52,61);
    accent   = light ? RGB(57,78,214)   : RGB(164,184,255);
    tint     = light ? RGB(229,234,255) : RGB(52,65,114);
    active   = light ? RGB(58,80,219)   : RGB(76,100,232);
    inactive = light ? RGB(133,143,161) : RGB(102,110,128);
    BOOL dark = !light;
    DwmSetWindowAttribute(window, 20 /* immersive dark */, &dark, sizeof(dark));
    int rounded = 2;
    DwmSetWindowAttribute(window, 33 /* corner preference */, &rounded, sizeof(rounded));
    panel_destroy();
    title = font(19, FW_SEMIBOLD);
    bold = font(14, FW_SEMIBOLD);
    body = font(14, FW_NORMAL);
    small = font(13, FW_NORMAL);
}

static void box(HDC dc, COLORREF color, int x, int y, int w, int h, int r) {
    SetDCBrushColor(dc, color);
    if (r) RoundRect(dc, x, y, x + w, y + h, 2 * r, 2 * r);
    else PatBlt(dc, x, y, w, h, PATCOPY);
}

static void label(HDC dc, HFONT f, COLORREF ink, const WCHAR *str,
                  int x, int y, int w, int h, UINT align) {
    RECT rect = { x, y, x+w, y+h };
    SelectObject(dc, f);
    SetTextColor(dc, ink);
    DrawTextW(dc, str, -1, &rect, DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | align);
}

static void toggle(HDC dc, int y, bool on) {
    box(dc, on ? active : inactive, 272, y, 40, 22, 11);
    box(dc, RGB(255,255,255), on ? 293 : 275, y+3, 16, 16, 8);
}

// Coordinates in the artwork are 96-DPI units. Drawing at double resolution
// keeps small keycaps and switch edges smooth without a graphics runtime.
static void artwork(HDC dc, int id, bool pressed) {
    if (!id) {
        int y = divider();
        box(dc, line, 0, 75, WIDTH, 1, 0);
        box(dc, track, 20, 92, 312, 38, 9);
        if (selected()) {
            label(dc, small, muted, L"Use Ctrl with these letters", 20, 139, 232, 34, DT_LEFT);
        }
        box(dc, line, 20, y, 312, 1, 0);
        box(dc, track, 0, y+56, WIDTH, 46, 0);
        label(dc, small, muted, L"Cmd Remap  " APP_VERSION, 20, y+56, 200, 46, DT_LEFT);
    } else if (id == ENABLE) {
        bool on = !(options.flags & PAUSED);
        DrawIconEx(dc, 0, 11, icons[!on], 36, 36, 0, NULL, DI_NORMAL);
        label(dc, title, text, L"Cmd Remap", 48, 4, 210, 26, DT_LEFT);
        label(dc, small, muted, on ? L"Left Alt  \u2192  Ctrl" : L"Remapping paused",
              48, 29, 215, 21, DT_LEFT);
        toggle(dc, 18, on);
    } else if (id == ALL || id == SOME) {
        bool current = selected() == (id == SOME);
        box(dc, track, 0, 0, 153, 32, 0);
        if (current || pressed) box(dc, pressed ? tint : bg, 0, 0, 153, 32, 7);
        label(dc, current ? bold : body, current ? accent : muted,
              id == ALL ? L"All keys" : L"Selected keys", 0, 0, 153, 32, DT_CENTER);
    } else if (id == TAB_KEY || id == F4_KEY) {
        bool tab = id == TAB_KEY;
        label(dc, bold, text, tab ? L"Keep Alt + Tab" : L"Keep Alt + F4",
              0, 5, 245, 22, DT_LEFT);
        label(dc, small, muted, tab ? L"Switch between apps" : L"Close the active window",
              0, 27, 245, 20, DT_LEFT);
        toggle(dc, 16, options.flags & (tab ? KEEP_TAB : KEEP_F4));
    } else if (id == STARTUP) {
        label(dc, bold, text, L"Start with Windows", 0, 3, 245, 22, DT_LEFT);
        label(dc, small, muted, L"Open quietly in the tray at sign-in", 0, 25, 265, 20, DT_LEFT);
        toggle(dc, 14, startup);
    } else if (id == RESET || id == QUIT) {
        if (id == QUIT) box(dc, track, 0, 0, 88, 34, 0);
        label(dc, bold, pressed ? muted : accent, id == QUIT ? L"Quit" : L"Reset",
              0, 0, 88, 34, DT_RIGHT);
    } else {
        WCHAR letter[] = { (WCHAR)('A' + id - LETTER_A), 0 };
        bool chosen = options.letters & LETTER(letter[0]);
        box(dc, pressed ? tint : chosen ? active : track, 0, 0, 28, 30, 6);
        label(dc, bold, chosen && !pressed ? RGB(255,255,255) : text,
              letter, 0, 0, 28, 30, DT_CENTER);
    }
}

static void render(HDC target, int width, int height, int id, bool pressed) {
    HDC dc = CreateCompatibleDC(target);
    HBITMAP buffer = CreateCompatibleBitmap(target, 2*width, 2*height);
    HGDIOBJ old = SelectObject(dc, buffer);
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetBkMode(dc, TRANSPARENT);
    SetDCBrushColor(dc, (id == ALL || id == SOME || id == QUIT) ? track : bg);
    PatBlt(dc, 0, 0, 2*width, 2*height, PATCOPY);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 96, 96, NULL);
    SetViewportExtEx(dc, 2*dpi, 2*dpi, NULL);
    artwork(dc, id, pressed);
    SetMapMode(dc, MM_TEXT);
    SetStretchBltMode(target, HALFTONE);
    SetBrushOrgEx(target, 0, 0, NULL);
    StretchBlt(target, 0, 0, width, height, dc, 0, 0, 2*width, 2*height, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(buffer);
    DeleteDC(dc);
}

void panel_paint(HWND window, HDC dc) {
    RECT r;
    GetClientRect(window, &r);
    render(dc, r.right, r.bottom, 0, false);
}

void panel_draw(HWND window, const DRAWITEMSTRUCT *item) {
    RECT r = item->rcItem;
    render(item->hDC, r.right, r.bottom, (int)item->CtlID, item->itemState & ODS_SELECTED);
    if ((item->itemState & ODS_FOCUS) && !(SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
        DrawFocusRect(item->hDC, &r);
}

static void button(HWND parent, int id, LPCWSTR name, int x, int y, int w, int h, bool visible) {
    HWND child = GetDlgItem(parent, id);
    if (!child)
        child = CreateWindowW(L"BUTTON", name, WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                              0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    else SetWindowTextW(child, name);
    SetWindowPos(child, NULL, px(x), px(y), px(w), px(h),
                 SWP_NOZORDER | SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

static void layout_panel(HWND window) {
    bool some = selected();
    button(window, ENABLE, (options.flags & PAUSED) ? L"Resume remapping" : L"Pause remapping",
           20, 9, 312, 58, true);
    button(window, ALL, L"All keys", 23, 95, 153, 32, true);
    button(window, SOME, L"Selected keys", 176, 95, 153, 32, true);
    button(window, TAB_KEY, L"Keep Alt + Tab", 20, 139, 312, 54, !some);
    button(window, F4_KEY, L"Keep Alt + F4", 20, 195, 312, 54, !some);
    button(window, RESET, L"Reset to default letters", 244, 139, 88, 34, some);
    for (int i = 0; i < 26; ++i) {
        WCHAR key[] = { layout[i], 0 };
        int row = i < 10 ? 0 : i < 19 ? 1 : 2;
        int col = i - (row == 0 ? 0 : row == 1 ? 10 : 19);
        button(window, LETTER_A + key[0] - 'A', key,
               22 + col*31 + (row == 0 ? 0 : row == 1 ? 16 : 47), 178+row*35, 28, 30, some);
    }
    button(window, STARTUP, L"Start with Windows", 20, divider()+3, 312, 50, true);
    button(window, QUIT, L"Quit Cmd Remap", 244, divider()+62, 88, 34, true);
}

static void position(HWND window) {
    MONITORINFO m = { .cbSize = sizeof(m) };
    GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTONEAREST), &m);
    RECT work = m.rcWork;
    RECT bounds = { 0, 0, px(WIDTH), px(divider()+102) };
    AdjustWindowRectExForDpi(&bounds, WS_POPUP | WS_BORDER, FALSE, WS_EX_TOOLWINDOW, dpi);
    int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
    int x = min(origin.x - w/2, work.right - w - px(8));
    int y = min(origin.y - h - px(8), work.bottom - h - px(8));
    SetWindowPos(window, HWND_TOPMOST, max(x, work.left + px(8)), max(y, work.top + px(8)),
                 w, h, SWP_NOACTIVATE);
    layout_panel(window);
    RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void panel_show(HWND window, POINT anchor) {
    origin = anchor;
    startup = startup_enabled();
    // Move the hidden owner first so Windows supplies the target monitor's DPI.
    SetWindowPos(window, NULL, anchor.x, anchor.y, 1, 1, SWP_NOACTIVATE | SWP_NOZORDER);
    dpi = (int)GetDpiForWindow(window);
    theme(window);
    position(window);
    ShowWindow(window, SW_SHOWNORMAL);
    SetForegroundWindow(window);
    SendMessageW(window, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
    SetFocus(GetDlgItem(window, ENABLE));
}

void panel_command(HWND window, int id) {
    Options next = options;
    switch (id) {
        case ENABLE:  next.flags ^= PAUSED; break;
        case ALL:     next.flags &= ~SELECTED; break;
        case SOME:    next.flags |= SELECTED; break;
        case TAB_KEY: next.flags ^= KEEP_TAB; break;
        case F4_KEY:  next.flags ^= KEEP_F4; break;
        case RESET:   next.letters = DEFAULT_LETTERS; break;
        case STARTUP:
            if (!set_startup(!startup))
                MessageBoxW(window, L"Windows could not update the Startup shortcut.",
                            L"Cmd Remap", MB_OK | MB_ICONWARNING);
            startup = startup_enabled();
            InvalidateRect(GetDlgItem(window, STARTUP), NULL, FALSE);
            return;
        case QUIT: DestroyWindow(window); return;
        default:
            if (id < LETTER_A || id >= END) return;
            next.letters ^= LETTER('A' + id - LETTER_A);
    }
    if (next.flags == options.flags && next.letters == options.letters) return;
    apply_options(window, next);
    position(window);
}
