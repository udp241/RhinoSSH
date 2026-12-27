#include <windows.h>

#include "putty.h"
#include "ssh.h"
#include "storage.h"
#include "putty-rc.h"
#include "rhinossh_logins.h"
#include "rhinossh_darkmode.h"

void MASKPASS(const int mode, char *password);
int GetCryptSaltFlag(void);

typedef struct {
    const char *prompt;
    wchar_t answer[256];
} Question;

static INT_PTR CALLBACK ask_proc(HWND hwnd, UINT msg, WPARAM wParam,
                                 LPARAM lParam)
{
    Question *q = (Question *)GetWindowLongPtr(hwnd, DWLP_USER);

    switch (msg) {
      case WM_INITDIALOG:
        q = (Question *)lParam;
        SetWindowLongPtr(hwnd, DWLP_USER, lParam);
        SetWindowText(hwnd, "Export logins");
        SetWindowText(FindWindowEx(hwnd, NULL, "Static", NULL), q->prompt);
        rhinossh_apply_dark_titlebar(hwnd);
        rhinossh_apply_dark_dialog(hwnd);
        return TRUE;
      case WM_CTLCOLORDLG:
      case WM_CTLCOLORSTATIC:
      case WM_CTLCOLORBTN:
      case WM_CTLCOLOREDIT:
        return (INT_PTR)rhinossh_dark_ctlcolor((HDC)wParam, (HWND)lParam, msg);
      case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            GetDlgItemTextW(hwnd, IDC_RESULT, q->answer, lenof(q->answer));
            EndDialog(hwnd, 1);
        } else if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(hwnd, 0);
        }
    }
    return FALSE;
}

static char *to_utf8(const wchar_t *text)
{
    int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *s = snewn(len, char);
    WideCharToMultiByte(CP_UTF8, 0, text, -1, s, len, NULL, NULL);
    return s;
}

static char *ask(const char *prompt)
{
    Question q = { prompt };
    char *answer = NULL;

    if (DialogBoxParam(hinst, MAKEINTRESOURCE(119), NULL, ask_proc,
                       (LPARAM)&q) == 1)
        answer = to_utf8(q.answer);
    smemclr(&q, sizeof(q));
    return answer;
}

static int say(const char *text, UINT icon)
{
    return rhinossh_msgbox(NULL, text, appname, MB_OK | icon);
}

static char *choose_passphrase(void)
{
    for (;;) {
        char *pass = ask("Choose a passphrase (8 characters or more)"), *again;

        if (!pass)
            return NULL;
        if (strlen(pass) < 8) {
            burnstr(pass);
            say("That passphrase is too short.", MB_ICONWARNING);
            continue;
        }
        again = ask("Type the passphrase again");
        if (again && !strcmp(pass, again)) {
            burnstr(again);
            return pass;
        }
        burnstr(pass);
        if (!again)
            return NULL;
        burnstr(again);
        say("Those two were not the same.", MB_ICONWARNING);
    }
}

static void put_text(strbuf *logins, const char *text)
{
    wchar_t *wide = dup_mb_to_wc(CP_ACP, 0, text);
    char *s = to_utf8(wide);

    put_stringz(logins, s);
    smemclr(wide, wcslen(wide) * sizeof(wchar_t));
    sfree(wide);
    burnstr(s);
}

static bool add_login(strbuf *logins, const char *session)
{
    settings_r *r = open_settings_r(session);
    Conf *conf = conf_new();
    char *pass;
    bool found;

    load_open_settings(r, conf);
    close_settings_r(r);
    pass = dupstr(conf_get_str(conf, CONF_password));
    MASKPASS(GetCryptSaltFlag(), pass);
    found = *pass != '\0';
    if (found) {
        put_text(logins, session);
        put_text(logins, conf_get_str(conf, CONF_host));
        put_text(logins, conf_get_str(conf, CONF_username));
        put_text(logins, pass);
    }
    burnstr(pass);
    conf_free(conf);
    return found;
}

static bool write_new(const char *path, strbuf *file)
{
    HANDLE h = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                          FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD done;
    bool ok;

    if (h == INVALID_HANDLE_VALUE)
        return false;
    ok = WriteFile(h, file->u, file->len, &done, NULL) && done == file->len;
    CloseHandle(h);
    return ok;
}

int rhinossh_export_logins(const char *path)
{
    strbuf *logins = strbuf_new_nm(), *file;
    struct sesslist sl;
    char *pass, *msg;
    int n = 0;
    bool ok;

    get_sesslist(&sl, true);
    for (int i = 0; i < sl.nsessions; i++)
        n += add_login(logins, sl.sessions[i]);
    get_sesslist(&sl, false);
    put_stringz(logins, "");

    if (!n) {
        strbuf_free(logins);
        say("None of your sessions have a saved password.", MB_ICONINFORMATION);
        return 1;
    }
    if ((pass = choose_passphrase()) == NULL) {
        strbuf_free(logins);
        return 1;
    }

    random_ref();
    file = rhino_logins_seal(ptrlen_from_strbuf(logins), pass);
    random_unref();
    burnstr(pass);
    strbuf_free(logins);

    ok = write_new(path, file);
    if (ok)
        msg = dupprintf("%d login%s saved to\n%s", n, n == 1 ? "" : "s", path);
    else
        msg = dupprintf("Could not write %s\n%s", path,
                        win_strerror(GetLastError()));
    strbuf_free(file);
    say(msg, ok ? MB_ICONINFORMATION : MB_ICONERROR);
    sfree(msg);
    return !ok;
}
