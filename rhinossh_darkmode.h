#ifndef RHINOSSH_DARKMODE_H
#define RHINOSSH_DARKMODE_H

#include <windows.h>
#include "rhinossh_theme.h"
#include "rhinossh_msgbox.h"


void   rhinossh_darkmode_init(void);


void   rhinossh_apply_dark_titlebar(HWND hwnd);


void   rhinossh_apply_dark_dialog(HWND hwnd);


HBRUSH rhinossh_dark_ctlcolor(HDC hdc, HWND hwndCtl, UINT msg);


int    rhinossh_is_dark_mode(void);


void   rhinossh_register_breathing_border(HWND hwnd);
void   rhinossh_unregister_breathing_border(HWND hwnd);


#define RHINO_BG_COLOR      RHINO_BG_DEEP
#define RHINO_BG_LIGHTER    RHINO_BG_SURFACE
#define RHINO_TEXT_COLOR    RHINO_TEXT


#endif
