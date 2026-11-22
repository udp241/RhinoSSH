#ifndef RHINOSSH_MSGBOX_H
#define RHINOSSH_MSGBOX_H

#include <windows.h>

int rhinossh_msgbox(HWND hWnd, LPCSTR lpText, LPCSTR lpCaption, UINT uType);


#ifdef MessageBox
#undef MessageBox
#endif
#ifdef MessageBoxA
#undef MessageBoxA
#endif

#define MessageBox  rhinossh_msgbox
#define MessageBoxA rhinossh_msgbox

#endif
