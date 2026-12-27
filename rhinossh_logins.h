#ifndef RHINOSSH_LOGINS_H
#define RHINOSSH_LOGINS_H

strbuf *rhino_logins_seal(ptrlen logins, const char *passphrase);
strbuf *rhino_logins_open(ptrlen file, const char *passphrase);

int rhinossh_export_logins(const char *path);

#endif
