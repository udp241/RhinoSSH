#ifndef RHINOSSH_SIDEBAR_H
#define RHINOSSH_SIDEBAR_H

#include <windows.h>


#define IDC_RHINO_SIDEBAR_BASE  6000
#define IDC_RHINO_CONNECT       6001


void rhinossh_sidebar_create(HWND dialog, HWND treeview, HWND tv_label,
                             HFONT font);


void rhinossh_sidebar_destroy(void);


HWND rhinossh_sidebar_get_hwnd(void);


void rhinossh_sidebar_toggle_collapse(void);

#endif
