#ifndef RHINOSSH_SETTINGS_H
#define RHINOSSH_SETTINGS_H

#include <windows.h>


#define RHINO_SETTINGS_TERMINAL    0
#define RHINO_SETTINGS_WINDOW      1
#define RHINO_SETTINGS_CONNECTION  2
#define RHINO_SETTINGS_SSH_AUTH    3
#define RHINO_SETTINGS_LOGGING     4
#define RHINO_SETTINGS_COLOURS     5
#define RHINO_SETTINGS_PROXY       6
#define RHINO_SETTINGS_APPEARANCE  7
#define RHINO_SETTINGS_BEHAVIOUR   8
#define RHINO_SETTINGS_URLS        9
#define RHINO_SETTINGS_AUTOMATION  10
#define RHINO_SETTINGS_ADVANCED    11
#define RHINO_SETTINGS_COUNT       12


void rhinossh_settings_create(HWND dialog, HFONT font, void *conf,
                              int x, int y, int w, int h);


void rhinossh_settings_switch_view(int view);


void rhinossh_settings_hide(void);


BOOL rhinossh_settings_is_visible(void);


void rhinossh_settings_save_current_view(void);


void rhinossh_settings_destroy(void);


HWND rhinossh_settings_get_hwnd(void);

#endif
