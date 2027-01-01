#pragma once
#include "remap.h"
#include "version.h"

extern Options options;
extern HICON icons[2];

BOOL startup_enabled(void);
BOOL set_startup(BOOL enable);
void apply_options(HWND window, Options next);

void panel_show(HWND window, POINT anchor);
void panel_command(HWND window, int id);
void panel_draw(HWND window, const DRAWITEMSTRUCT *item);
void panel_paint(HWND window, HDC dc);
void panel_destroy(void);
