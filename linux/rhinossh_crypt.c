#include <errno.h>
#include <fcntl.h>
#include <sys/random.h>
#include <unistd.h>

#include "putty.h"
#include "ssh.h"
#include "storage.h"

#define MAGIC "rhino:"

/* the session files are no use to anyone without this key */
static bool load_key(unsigned char *key)
{
    char *dir = config_dir(), *path = dupcat(dir, "/passwordkey"), *err;
    int fd = open(path, O_RDONLY);
    bool ok;

    if (fd < 0 && errno == ENOENT) {
        if ((err = make_dir_path(dir, 0700)) != NULL)
            sfree(err);
        fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd >= 0) {
            ok = getrandom(key, 32, 0) == 32 && write(fd, key, 32) == 32;
            close(fd);
            if (!ok)
                unlink(path);
        }
        fd = open(path, O_RDONLY);
    }
    ok = fd >= 0 && read(fd, key, 32) == 32;
    if (fd >= 0)
        close(fd);
    sfree(dir);
    sfree(path);
    return ok;
}

static bool crypt_buf(unsigned char *iv, unsigned char *data, int len)
{
    unsigned char key[32];
    ssh_cipher *c;

    if (!load_key(key))
        return false;
    c = ssh_cipher_new(&ssh_aes256_sdctr);
    ssh_cipher_setkey(c, key);
    ssh_cipher_setiv(c, iv);
    ssh_cipher_encrypt(c, data, len);
    ssh_cipher_free(c);
    smemclr(key, sizeof(key));
    return true;
}

char *rhino_encrypt(const char *password)
{
    strbuf *sb = strbuf_new_nm();
    char *ret = NULL;

    if (*password) {
        put_padding(sb, 16, 0);
        put_fmt(sb, MAGIC "%s", password);
        put_padding(sb, 16 - sb->len % 16, 0);
        if (getrandom(sb->u, 16, 0) == 16 &&
            crypt_buf(sb->u, sb->u + 16, sb->len - 16))
            ret = strbuf_to_str(base64_encode_sb(ptrlen_from_strbuf(sb), 0));
    }
    strbuf_free(sb);
    return ret ? ret : dupstr("");
}

char *rhino_decrypt(const char *saved)
{
    strbuf *sb = base64_decode_sb(ptrlen_from_asciz(saved));
    char *ret = NULL;

    if (sb->len >= 32 && sb->len % 16 == 0 &&
        crypt_buf(sb->u, sb->u + 16, sb->len - 16) &&
        !strncmp(sb->s + 16, MAGIC, strlen(MAGIC)))
        ret = dupstr(sb->s + 16 + strlen(MAGIC));
    smemclr(sb->u, sb->len);
    strbuf_free(sb);
    return ret ? ret : dupstr("");
}
