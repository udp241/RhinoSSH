#include <string.h>

#include "putty.h"
#include "ssh.h"
#include "rhinossh_logins.h"

#define MAGIC    "RhinoSSH logins 1"
#define SALT_LEN 16
#define HEAD_LEN (sizeof(MAGIC) + SALT_LEN)
#define KEY_LEN  32
#define IV_LEN   16
#define MAC_LEN  32

static strbuf *derive_keys(const void *head, const char *passphrase)
{
    strbuf *keys = strbuf_new_nm();
    argon2(Argon2id, 1 << 16, 8, 1, KEY_LEN + IV_LEN + MAC_LEN,
           ptrlen_from_asciz(passphrase), make_ptrlen(head, HEAD_LEN),
           make_ptrlen("", 0), make_ptrlen("", 0), keys);
    return keys;
}

static void crypt_body(strbuf *keys, void *body, size_t len)
{
    ssh_cipher *c = ssh_cipher_new(&ssh_aes256_sdctr);
    ssh_cipher_setkey(c, keys->u);
    ssh_cipher_setiv(c, keys->u + KEY_LEN);
    ssh_cipher_encrypt(c, body, len);
    ssh_cipher_free(c);
}

static void get_mac(strbuf *keys, const void *data, size_t len,
                    unsigned char *mac)
{
    mac_simple(&ssh_hmac_sha256,
               make_ptrlen(keys->u + KEY_LEN + IV_LEN, MAC_LEN),
               make_ptrlen(data, len), mac);
}

/* the logins are name, host, user and password strings, and an empty name
 * after the last one */
strbuf *rhino_logins_seal(ptrlen logins, const char *passphrase)
{
    strbuf *file = strbuf_new_nm(), *keys;
    unsigned char salt[SALT_LEN], mac[MAC_LEN];

    random_read(salt, SALT_LEN);
    put_data(file, MAGIC, sizeof(MAGIC));
    put_data(file, salt, SALT_LEN);
    put_datapl(file, logins);
    put_padding(file, 16 - logins.len % 16, 0);

    keys = derive_keys(file->u, passphrase);
    crypt_body(keys, file->u + HEAD_LEN, file->len - HEAD_LEN);
    get_mac(keys, file->u, file->len, mac);
    put_data(file, mac, MAC_LEN);
    strbuf_free(keys);
    return file;
}

/* returns NULL for a wrong passphrase or a damaged file */
strbuf *rhino_logins_open(ptrlen file, const char *passphrase)
{
    const unsigned char *data = file.ptr;
    unsigned char mac[MAC_LEN];
    strbuf *logins = NULL, *keys;
    size_t body;

    if (file.len < HEAD_LEN + 16 + MAC_LEN ||
        memcmp(data, MAGIC, sizeof(MAGIC)))
        return NULL;
    body = file.len - HEAD_LEN - MAC_LEN;
    if (body % 16)
        return NULL;

    keys = derive_keys(data, passphrase);
    get_mac(keys, data, HEAD_LEN + body, mac);
    if (smemeq(mac, data + HEAD_LEN + body, MAC_LEN)) {
        logins = strbuf_new_nm();
        put_data(logins, data + HEAD_LEN, body);
        crypt_body(keys, logins->u, body);
    }
    strbuf_free(keys);
    return logins;
}
