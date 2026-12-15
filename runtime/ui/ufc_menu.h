// Options menu (Switch, ZR). See ufc_menu.cpp.
#pragma once
#include <stddef.h>

void ufc_menu_init(void);
void ufc_menu_draw(bool *open, int tab_step, bool back_pressed);
int ufc_menu_fps_mode(void);  // 0 off, 1 fps, 2 fps + cpu + gpu
void ufc_menu_overlay_text(char *out, size_t n, int fps);
