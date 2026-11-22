#ifndef RHINOSSH_MODERNUI_H
#define RHINOSSH_MODERNUI_H

#include <windows.h>


void modernui_apply_flat_buttons(HWND hwnd);


BOOL modernui_draw_button(DRAWITEMSTRUCT *dis);


#define IDC_QCHOST     5001
#define IDC_QCPORT     5002
#define IDC_QCCONNECT  5003
#define IDC_QCLABEL    5004


int modernui_create_quickconnect(HWND hwnd, HINSTANCE hinst, HFONT font);


BOOL modernui_get_quickconnect(HWND hwnd, char *host, int hostlen, int *port);


#define IDC_SIDEBAR_TOGGLE  5010


void modernui_create_sidebar_toggle(HWND hwnd, HINSTANCE hinst, HFONT font);


int modernui_toggle_sidebar(HWND hwnd, HWND treeview_hwnd);


BOOL modernui_sidebar_collapsed(void);

#endif
