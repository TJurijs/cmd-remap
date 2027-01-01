#include "app.h"
#include <shellapi.h>
#include <wtsapi32.h>
#include <objbase.h>

#define TRAY_EVENT (WM_APP + 1)
#define OPEN_PANEL (WM_APP + 2)
#define SETTINGS L"Software\\CmdRemap"
#define WINDOW_CLASS L"CmdRemap.Tray.1"

Options options = { 0, DEFAULT_LETTERS };
HICON icons[2];
static Remap keys;
static HHOOK hook;
static NOTIFYICONDATAW tray;
static UINT taskbarCreated;
static unsigned trayRetries;
static bool trayReady;
enum { TRAY_RETRY = 1 };

UINT emit_keys(UINT count, INPUT *events) {
    return SendInput(count, events, sizeof(INPUT));
}

static LRESULT CALLBACK keyboard(int code, WPARAM message, LPARAM data) {
    if (code == HC_ACTION && translate(&keys, &options, (const KBDLLHOOKSTRUCT *)data))
        return 1;
    return CallNextHookEx(NULL, code, message, data);
}

static void show_panel(HWND window) {
    RECT rect;
    NOTIFYICONIDENTIFIER icon = { .cbSize = sizeof(icon), .hWnd = window, .uID = 1 };
    POINT anchor;
    if (SUCCEEDED(Shell_NotifyIconGetRect(&icon, &rect))) {
        anchor.x = (rect.left + rect.right) / 2;
        anchor.y = rect.top;
    } else GetCursorPos(&anchor);
    panel_show(window, anchor);
}

static BOOL update_icon(DWORD action) {
    bool paused = (options.flags & PAUSED) != 0;
    tray.hIcon = icons[paused];
    lstrcpyW(tray.szTip, paused ? L"Cmd Remap  \u00b7  Paused" :
             (options.flags & SELECTED) ? L"Cmd Remap  \u00b7  Selected keys" :
             L"Cmd Remap  \u00b7  Left Alt \u2192 Ctrl");
    if (!Shell_NotifyIconW(action, &tray)) return FALSE;
    if (action == NIM_ADD) {
        tray.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &tray);
    }
    return TRUE;
}

static void stop_mapping(void) {
    if (hook) UnhookWindowsHookEx(hook);
    hook = NULL;
    release_ctrl(&keys);
}

static void start_mapping(HWND window) {
    if (hook || !trayReady || (options.flags & PAUSED)) return;
    // A previous synthetic key-up can be blocked while the desktop is locked.
    // Do not mistake its leftover state for the user's physical Ctrl key.
    if (keys.releasePending) release_ctrl(&keys);
    else keys.leftCtrl = (GetAsyncKeyState(VK_LCONTROL) & 0x8000) != 0;
    hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, GetModuleHandleW(NULL), 0);
    if (!hook) {
        options.flags |= PAUSED;
        MessageBoxW(window, L"Windows could not start remapping. Use the tray switch to retry.",
                    L"Cmd Remap", MB_OK | MB_ICONERROR);
    }
}

static void register_tray(HWND window) {
    // Explorer may still be starting at sign-in. Never remap without a tray
    // control, and keep the retry timer off during normal operation.
    KillTimer(window, TRAY_RETRY);
    if (update_icon(NIM_ADD) || update_icon(NIM_MODIFY)) {
        trayReady = true;
        start_mapping(window);
        update_icon(NIM_MODIFY);
    } else if (++trayRetries >= 20 || !SetTimer(window, TRAY_RETRY, 1000, NULL)) {
        MessageBoxW(window, L"Windows could not add the tray icon. Remapping is off.",
                    L"Cmd Remap", MB_OK | MB_ICONERROR);
        DestroyWindow(window);
    }
}

void apply_options(HWND window, Options next) {
    if (next.flags & PAUSED) stop_mapping();
    else if (keys.altHeld) release_ctrl(&keys);
    options = next;
    start_mapping(window);
    update_icon(NIM_MODIFY);
    if (RegSetKeyValueW(HKEY_CURRENT_USER, SETTINGS, L"Options", REG_BINARY,
                        &options, sizeof(options)) != ERROR_SUCCESS)
        MessageBoxW(window, L"These changes will last until you quit. Windows could not save them.",
                    L"Cmd Remap", MB_OK | MB_ICONWARNING);
}

static LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case TRAY_EVENT:
        if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT || LOWORD(lp) == WM_CONTEXTMENU)
            show_panel(window);
        return 0;
    case OPEN_PANEL:
        show_panel(window);
        return 0;
    case WM_TIMER:
        if (wp == TRAY_RETRY && !trayReady) register_tray(window);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) ShowWindow(window, SW_HIDE);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) ShowWindow(window, SW_HIDE);
        else if (HIWORD(wp) == BN_CLICKED) panel_command(window, LOWORD(wp));
        return 0;
    case WM_DRAWITEM:
        panel_draw(window, (const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        panel_paint(window, dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK) stop_mapping();
        if (wp == WTS_SESSION_UNLOCK) {
            start_mapping(window);
            update_icon(NIM_MODIFY);
        }
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) stop_mapping();
        if (wp == PBT_APMRESUMEAUTOMATIC) {
            start_mapping(window);
            update_icon(NIM_MODIFY);
        }
        return TRUE;
    case WM_ENDSESSION:
        if (wp) stop_mapping();
        return 0;
    case WM_DESTROY:
        stop_mapping();
        Shell_NotifyIconW(NIM_DELETE, &tray);
        WTSUnRegisterSessionNotification(window);
        panel_destroy();
        PostQuitMessage(0);
        return 0;
    default:
        if (msg == taskbarCreated && taskbarCreated) {
            stop_mapping();
            trayReady = false;
            trayRetries = 0;
            register_tray(window);
            return 0;
        }
        return DefWindowProcW(window, msg, wp, lp);
    }
}

static int run(void) {
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool quiet = argv && argc == 2 && !lstrcmpiW(argv[1], L"-startup");
    LocalFree(argv);
    HANDLE instance = CreateMutexW(NULL, FALSE, L"Local\\CmdRemap.UserInterface.1");
    if (!instance) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(WINDOW_CLASS, NULL);
        if (existing && !quiet) PostMessageW(existing, OPEN_PANEL, 0, 0);
        return 0;
    }

    Options saved;
    DWORD size = sizeof(saved);
    if (RegGetValueW(HKEY_CURRENT_USER, SETTINGS, L"Options", RRF_RT_REG_BINARY,
                     NULL, &saved, &size) == ERROR_SUCCESS && size == sizeof(saved))
        options = saved;

    HINSTANCE module = GetModuleHandleW(NULL);
    icons[0] = LoadIconW(module, MAKEINTRESOURCEW(101));
    icons[1] = LoadIconW(module, MAKEINTRESOURCEW(102));
    WNDCLASSW cls = {
        .style = CS_DROPSHADOW, .lpfnWndProc = window_proc, .hInstance = module,
        .hIcon = icons[0], .hCursor = LoadCursorW(NULL, IDC_ARROW), .lpszClassName = WINDOW_CLASS
    };
    if (!RegisterClassW(&cls)) return 1;
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, WINDOW_CLASS, L"Cmd Remap",
        WS_POPUP | WS_BORDER | WS_CLIPCHILDREN, 0, 0, 1, 1, NULL, NULL, module, NULL);
    if (!window) return 1;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    tray.cbSize = sizeof(tray);
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    tray.uCallbackMessage = TRAY_EVENT;
    WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
    register_tray(window);
    if (!quiet && IsWindow(window)) show_panel(window);
    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
            ShowWindow(window, SW_HIDE);
            continue;
        }
        if (IsWindowVisible(window) && IsDialogMessageW(window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    CloseHandle(instance);
    return 0;
}

void mainCRTStartup(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int result = run();
    if (SUCCEEDED(hr)) CoUninitialize();
    ExitProcess((UINT)result);
}
