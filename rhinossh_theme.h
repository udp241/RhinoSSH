#ifndef RHINOSSH_THEME_H
#define RHINOSSH_THEME_H

#ifdef _WIN32
#include <windows.h>
#endif


#define RHINO_BG_DEEP       RGB( 13,  17,  23)
#define RHINO_BG_SURFACE    RGB( 22,  27,  34)
#define RHINO_BG_EDIT       RGB( 28,  33,  40)
#define RHINO_BG_HOVER      RGB( 33,  38,  45)
#define RHINO_BG_PRESS      RGB( 11,  14,  20)
#define RHINO_BG_HEADER     RGB( 16,  20,  27)

#define RHINO_BORDER        RGB( 48,  54,  61)
#define RHINO_BORDER_SOFT   RGB( 36,  41,  47)
#define RHINO_BORDER_FOCUS  RGB( 41, 182, 246)

#define RHINO_ACCENT        RGB( 41, 182, 246)
#define RHINO_ACCENT_HOVER  RGB( 79, 195, 247)
#define RHINO_ACCENT_PRESS  RGB( 30, 136, 229)
#define RHINO_ACCENT_DIM    RGB( 20,  90, 125)

#define RHINO_TEXT          RGB(240, 246, 252)
#define RHINO_TEXT_MUTED    RGB(139, 148, 158)
#define RHINO_TEXT_DISABLED RGB( 72,  79,  88)
#define RHINO_TEXT_ON_ACCENT RGB(255, 255, 255)

#define RHINO_SUCCESS       RGB( 76, 175,  80)
#define RHINO_ERROR         RGB(244,  67,  54)
#define RHINO_WARNING       RGB(255, 152,   0)
#define RHINO_INFO          RGB( 41, 182, 246)

#define RHINO_SERIES_RED    RGB(244,  67,  54)
#define RHINO_SERIES_AMBER  RGB(255, 152,   0)
#define RHINO_SERIES_PURPLE RGB(186, 104, 200)
#define RHINO_SERIES_BLUE   RGB( 79, 195, 247)
#define RHINO_SERIES_ORANGE RGB(255, 138,  61)
#define RHINO_SERIES_GREEN  RGB( 76, 175,  80)


#define RHINO_RADIUS         6
#define RHINO_RADIUS_LARGE  10
#define RHINO_PADDING       12
#define RHINO_GAP            8

#define RHINO_BTN_HEIGHT    28
#define RHINO_BTN_HEIGHT_LG 36

#define RHINO_BORDER_THICK   1
#define RHINO_FOCUS_THICK    2


#define RHINO_FONT_UI       L"Segoe UI Variable"
#define RHINO_FONT_UI_FB    L"Segoe UI"
#define RHINO_FONT_MONO     L"Cascadia Code"
#define RHINO_FONT_MONO_FB  L"Consolas"

#define RHINO_FONT_PT       9
#define RHINO_FONT_PT_SM    8
#define RHINO_FONT_PT_LG   10
#define RHINO_FONT_PT_TITLE 12

#endif
