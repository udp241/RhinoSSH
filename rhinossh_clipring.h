#ifndef RHINOSSH_CLIPRING_H
#define RHINOSSH_CLIPRING_H

#include <windows.h>

#define CLIPRING_MAX_ENTRIES  20
#define CLIPRING_MAX_TEXTLEN  4096
#define CLIPRING_PREVIEW_LEN  80

void clipring_init(void);
void clipring_add(const wchar_t *text, int len);
int  clipring_count(void);


int  clipring_show_picker(HWND parent);


const wchar_t *clipring_get(int index, int *out_len);

#endif
