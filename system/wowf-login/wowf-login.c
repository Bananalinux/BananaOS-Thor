/*
 * wowf-login: the WoW Forever sign-in, saved encrypted on the device and handed to the client for one start
 * (docs/WOWF-LOGIN.md). The client reads _forever_/login.txt ("email\npassword\n") beside its exe when its login
 * screen appears; this tool writes that file into a per-run shadow _forever_ and deletes it again.
 *
 *   wowf-login save [--pin]          the sign-in from the tty (echo off for the password and PIN), or from stdin
 *                                    lines (email, password[, PIN]) when stdin isn't a tty (the menu's prompt)
 *   wowf-login forget                the saved sign-in and the device key, gone
 *   wowf-login status                "none", "saved" or "saved-pin" (exit 0 saved, 3 none)
 *   wowf-login shadow REAL SHADOW    SHADOW: a folder of links to each entry of the real _forever_ (not login.txt)
 *   wowf-login write SHADOW [--pid P] [--grace S] [--cap S] [--long-cap S] [--no-watch]
 *                                    SHADOW/login.txt (0600, O_EXCL), then a watcher deletes it (below)
 *   wowf-login long SHADOW           the client is downloading before its login screen: the cap is --long-cap
 *   wowf-login clear SHADOW          SHADOW/login.txt deleted now (in the world, the game's exit, a launcher start)
 *
 * The watcher deletes login.txt: --grace s (20) after the client's first read (inotify IN_CLOSE_NOWRITE), when --pid
 * exits, at --cap s (300) after writing (--long-cap, 1800, once "long" was called), or when "clear" removed it.
 * Exit status: 0 done, 1 usage or I/O error, 3 nothing saved, 4 refused (wrong key or PIN, tampered or truncated
 * store: nothing written), 5 a PIN is needed and none was given.
 *
 * Secrets: read from the tty or stdin only (never argv or the environment), kept in locked memory and wiped, never
 * printed or logged. The process isn't dumpable and has no core file.
 * Store: magic "WOWFLOGN" | version 1 | flags (1: PIN) | salt (16) | nonce (12) | AES-256-GCM(ciphertext) | tag (16),
 * AAD = magic + version + flags. Key = HKDF-SHA256(device key [|| scrypt(PIN, salt, N=2^15, r=8, p=1)], salt,
 * "wowf-login-v1"). Device key: 32 random bytes, a file of its own (0600) outside the game folder.
 * Times: CLOCK_BOOTTIME (a sleep counts).
 * Host tests: WOWF_LOGIN_STORE, WOWF_LOGIN_KEY (paths, never secrets). system/tests/wowf-login-test.sh.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>

#define STORE_DEFAULT "/storage/wow-forever/secure/login.v1"
#define KEY_DEFAULT "/storage/.config/wowf-login.key"
#define LOGIN "login.txt"
#define LONG_MARK ".wowf-login.long"
#define MAGIC "WOWFLOGN"
#define MAGIC_LEN 8
#define VERSION 1
#define FLAG_PIN 1
#define HDR_LEN (MAGIC_LEN + 2)
#define SALT_LEN 16
#define NONCE_LEN 12
#define TAG_LEN 16
#define KEY_LEN 32
#define FIELD_MAX 512
#define PT_MAX (2 * FIELD_MAX + 2)
#define STORE_MAX (HDR_LEN + SALT_LEN + NONCE_LEN + PT_MAX + TAG_LEN)

enum { E_OK = 0, E_ERR = 1, E_NONE = 3, E_REFUSED = 4, E_NOPIN = 5 };

/* the secrets: one locked page, wiped on every way out */
struct secrets {
    char email[FIELD_MAX + 1], pass[FIELD_MAX + 1], pin[FIELD_MAX + 1], check[FIELD_MAX + 1];
    unsigned char pt[PT_MAX + 16], dkey[KEY_LEN], ikm[2 * KEY_LEN], key[KEY_LEN];
};
static struct secrets *S;

static void wipe(void) { if (S) OPENSSL_cleanse(S, sizeof *S); }

static void die_quiet(int code) { wipe(); exit(code); }

static void msg(const char *s) { fprintf(stderr, "wowf-login: %s\n", s); }

static const char *store_path(void) { const char *p = getenv("WOWF_LOGIN_STORE"); return p && *p ? p : STORE_DEFAULT; }
static const char *key_path(void) { const char *p = getenv("WOWF_LOGIN_KEY"); return p && *p ? p : KEY_DEFAULT; }

static void on_signal(int sig);

static void harden(void)
{
    struct rlimit r = { 0, 0 };
    setrlimit(RLIMIT_CORE, &r);
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    umask(077);
    S = mmap(NULL, sizeof *S, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (S == MAP_FAILED) { msg("no memory"); exit(E_ERR); }
    mlock(S, sizeof *S);                       /* (best effort: kept out of swap when the limit allows it) */
    madvise(S, sizeof *S, MADV_DONTDUMP);
    atexit(wipe);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    int sigs[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
    for (unsigned i = 0; i < sizeof sigs / sizeof *sigs; i++) sigaction(sigs[i], &sa, NULL);
}

/* ---- input: the tty with echo off, or stdin lines ---- */

static int read_line(int fd, char *buf, size_t max)
{
    size_t n = 0;
    int too_long = 0;
    for (;;) {
        char c;
        ssize_t r = read(fd, &c, 1);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) { if (n == 0 && !too_long) return -1; break; }
        if (c == '\n') break;
        if (n < max) buf[n++] = c; else too_long = 1;
    }
    if (n && buf[n - 1] == '\r') n--;
    buf[n] = 0;
    if (too_long) return -2;
    return (int)n;
}

/* Ctrl-C, a hang-up or a kill at a prompt: the tty's echo back, the secrets wiped, then the signal's own end */
static struct termios saved_tty;
static volatile sig_atomic_t tty_quiet;
static void on_signal(int sig)
{
    if (tty_quiet) tcsetattr(0, TCSANOW, &saved_tty);
    if (S) OPENSSL_cleanse(S, sizeof *S);
    signal(sig, SIG_DFL);
    raise(sig);
}

static int prompt(const char *what, char *buf, int echo)
{
    int tty = isatty(0), r;
    struct termios quiet;
    if (tty) {
        fprintf(stderr, "%s: ", what);
        fflush(stderr);
        if (!echo && tcgetattr(0, &saved_tty) == 0) {
            quiet = saved_tty;
            quiet.c_lflag &= ~(ECHO | ECHOE | ECHOK | ECHONL);
            tty_quiet = 1;
            tcsetattr(0, TCSAFLUSH, &quiet);
            r = read_line(0, buf, FIELD_MAX);
            tcsetattr(0, TCSAFLUSH, &saved_tty);
            tty_quiet = 0;
            fputc('\n', stderr);
            return r;
        }
    }
    return read_line(0, buf, FIELD_MAX);
}

/* a field fit for login.txt: not empty, no control characters (a newline would split it) */
static int field_ok(const char *s)
{
    if (!*s) return 0;
    for (; *s; s++) if ((unsigned char)*s < 0x20 || *s == 0x7f) return 0;
    return 1;
}

/* ---- files ---- */

static int read_all(int fd, unsigned char *buf, size_t max, size_t *len)
{
    size_t n = 0;
    for (;;) {
        ssize_t r = read(fd, buf + n, max - n);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) return -1;
        if (r == 0) break;
        n += (size_t)r;
        if (n == max) { unsigned char c; if (read(fd, &c, 1) > 0) return -2; break; }
    }
    *len = n;
    return 0;
}

static int write_all(int fd, const void *p, size_t len)
{
    const unsigned char *b = p;
    while (len) {
        ssize_t w = write(fd, b, len);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        b += w; len -= (size_t)w;
    }
    return 0;
}

/* a file of ours that no one else may read: regular, ours, no group/other bits */
static int private_file(int fd)
{
    struct stat st;
    return fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == geteuid() && !(st.st_mode & 077);
}

static int dir_of(const char *path, char *out)
{
    size_t n = strlen(path);
    if (n >= PATH_MAX) return -1;
    memcpy(out, path, n + 1);
    char *s = strrchr(out, '/');
    if (!s) { strcpy(out, "."); return 0; }
    if (s == out) s[1] = 0; else *s = 0;
    return 0;
}

/* the store's folder: made 0700 (its parent too, 0755, when missing), and kept 0700 */
static int secure_dir(const char *path)
{
    char d[PATH_MAX], p[PATH_MAX];
    struct stat st;
    if (dir_of(path, d)) return -1;
    if (dir_of(d, p) == 0 && stat(p, &st) != 0) {
        if (mkdir(p, 0755) != 0 && errno != EEXIST) return -1;
        chmod(p, 0755);
    }
    if (mkdir(d, 0700) != 0 && errno != EEXIST) return -1;
    if (lstat(d, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid()) return -1;
    if ((st.st_mode & 0777) != 0700 && chmod(d, 0700) != 0) return -1;
    return 0;
}

/* the device key: read, or (create != 0) made once from the system's random source */
static int device_key(int create)
{
    const char *kp = key_path();
    int fd = open(kp, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    size_t len;
    if (fd < 0 && errno == ENOENT && create) {
        char d[PATH_MAX], tmp[PATH_MAX + 16];
        if (dir_of(kp, d) || (mkdir(d, 0700) != 0 && errno != EEXIST)) { msg("the key's folder can't be made"); return E_ERR; }
        if (RAND_priv_bytes(S->dkey, KEY_LEN) != 1) { msg("no random bytes"); return E_ERR; }
        snprintf(tmp, sizeof tmp, "%s.%ld", kp, (long)getpid());
        fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0 || write_all(fd, S->dkey, KEY_LEN) || fsync(fd) || close(fd)) { unlink(tmp); msg("the device key can't be written"); return E_ERR; }
        /* (link, not rename: a key made at the same time by another run wins, and both use that one) */
        if (link(tmp, kp) != 0 && errno != EEXIST) { unlink(tmp); msg("the device key can't be written"); return E_ERR; }
        unlink(tmp);
        fd = open(kp, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    }
    if (fd < 0) { if (errno == ENOENT) return E_NONE; msg("the device key can't be read"); return E_ERR; }
    if (!private_file(fd)) { close(fd); msg("the device key isn't a private file (0600, ours): not used"); return E_ERR; }
    int r = read_all(fd, S->dkey, KEY_LEN, &len);
    close(fd);
    if (r || len != KEY_LEN) { msg("the device key is damaged"); return E_REFUSED; }
    return E_OK;
}

/* ---- crypto (OpenSSL's libcrypto: ROCKNIX ships libcrypto.so.3) ---- */

static int derive(const unsigned char *salt, int with_pin)
{
    size_t ikm_len = KEY_LEN, klen = KEY_LEN;
    int ok = 0;
    memcpy(S->ikm, S->dkey, KEY_LEN);
    if (with_pin) {
        if (EVP_PBE_scrypt(S->pin, strlen(S->pin), salt, SALT_LEN, 1 << 15, 8, 1, 64ull << 20, S->ikm + KEY_LEN, KEY_LEN) != 1)
            return -1;
        ikm_len += KEY_LEN;
    }
    EVP_PKEY_CTX *c = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, NULL);
    if (c && EVP_PKEY_derive_init(c) > 0 && EVP_PKEY_CTX_set_hkdf_md(c, EVP_sha256()) > 0 &&
        EVP_PKEY_CTX_set1_hkdf_salt(c, salt, SALT_LEN) > 0 && EVP_PKEY_CTX_set1_hkdf_key(c, S->ikm, (int)ikm_len) > 0 &&
        EVP_PKEY_CTX_add1_hkdf_info(c, (const unsigned char *)"wowf-login-v1", 13) > 0 &&
        EVP_PKEY_derive(c, S->key, &klen) > 0 && klen == KEY_LEN)
        ok = 1;
    EVP_PKEY_CTX_free(c);
    OPENSSL_cleanse(S->ikm, sizeof S->ikm);
    return ok ? 0 : -1;
}

static int gcm(int enc, const unsigned char *aad, const unsigned char *nonce, const unsigned char *in, int inlen,
               unsigned char *out, unsigned char *tag)
{
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    int n, f, ok = 0;
    if (c && EVP_CipherInit_ex(c, EVP_aes_256_gcm(), NULL, NULL, NULL, enc) == 1 &&
        EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, NONCE_LEN, NULL) == 1 &&
        EVP_CipherInit_ex(c, NULL, NULL, S->key, nonce, enc) == 1 &&
        EVP_CipherUpdate(c, NULL, &n, aad, HDR_LEN) == 1 &&
        EVP_CipherUpdate(c, out, &n, in, inlen) == 1 &&
        (enc || EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, TAG_LEN, tag) == 1) &&
        EVP_CipherFinal_ex(c, out + n, &f) == 1 &&
        (!enc || EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, TAG_LEN, tag) == 1))
        ok = 1;
    EVP_CIPHER_CTX_free(c);
    OPENSSL_cleanse(S->key, sizeof S->key);
    return ok ? 0 : -1;
}

/* ---- commands ---- */

static int read_pin_twice(void)
{
    int r = prompt("PIN", S->pin, 0);
    if (r < 0 || !field_ok(S->pin)) { msg("no PIN given"); return E_ERR; }
    if (isatty(0)) {
        if (prompt("PIN again", S->check, 0) < 0 || strcmp(S->pin, S->check) != 0) { msg("the PINs differ"); return E_ERR; }
    }
    return E_OK;
}

static int cmd_save(int with_pin)
{
    unsigned char out[STORE_MAX], *p = out;
    const char *sp = store_path();
    int r;
    if (prompt("E-mail", S->email, 1) < 0 || !field_ok(S->email)) { msg("no e-mail given (one line, at most 512 bytes)"); return E_ERR; }
    if (prompt("Password", S->pass, 0) < 0 || !field_ok(S->pass)) { msg("no password given (one line, at most 512 bytes)"); return E_ERR; }
    if (isatty(0) && (prompt("Password again", S->check, 0) < 0 || strcmp(S->pass, S->check) != 0)) { msg("the passwords differ"); return E_ERR; }
    if (with_pin && (r = read_pin_twice()) != E_OK) return r;
    int n = snprintf((char *)S->pt, sizeof S->pt, "%s\n%s\n", S->email, S->pass);
    OPENSSL_cleanse(S->email, sizeof S->email);
    OPENSSL_cleanse(S->pass, sizeof S->pass);
    OPENSSL_cleanse(S->check, sizeof S->check);
    if ((r = device_key(1)) != E_OK) return r == E_NONE ? E_ERR : r;
    memcpy(p, MAGIC, MAGIC_LEN);
    p[MAGIC_LEN] = VERSION;
    p[MAGIC_LEN + 1] = with_pin ? FLAG_PIN : 0;
    unsigned char *salt = out + HDR_LEN, *nonce = salt + SALT_LEN, *ct = nonce + NONCE_LEN, *tag = ct + n;
    if (RAND_bytes(salt, SALT_LEN) != 1 || RAND_bytes(nonce, NONCE_LEN) != 1) { msg("no random bytes"); return E_ERR; }
    if (derive(salt, with_pin) || gcm(1, out, nonce, S->pt, n, ct, tag)) { msg("encryption failed"); return E_ERR; }
    OPENSSL_cleanse(S->pt, sizeof S->pt);
    OPENSSL_cleanse(S->pin, sizeof S->pin);
    if (secure_dir(sp)) { msg("the store's folder can't be made private (0700, ours)"); return E_ERR; }
    char tmp[PATH_MAX + 16];
    snprintf(tmp, sizeof tmp, "%s.new%ld", sp, (long)getpid());
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0 || write_all(fd, out, (size_t)(tag + TAG_LEN - out)) || fsync(fd) || close(fd) || rename(tmp, sp)) {
        unlink(tmp); msg("the store can't be written"); return E_ERR;
    }
    char d[PATH_MAX];
    if (dir_of(sp, d) == 0 && (fd = open(d, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) >= 0) { fsync(fd); close(fd); }
    fprintf(stderr, "wowf-login: saved%s\n", with_pin ? " (with a PIN)" : "");
    return E_OK;
}

/* the store read and checked; flags out. E_NONE when there is none */
static int load(unsigned char *buf, size_t *len)
{
    int fd = open(store_path(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) { if (errno == ENOENT) return E_NONE; msg("the store can't be read"); return E_ERR; }
    if (!private_file(fd)) { close(fd); msg("the store isn't a private file (0600, ours): not used"); return E_ERR; }
    int r = read_all(fd, buf, STORE_MAX, len);
    close(fd);
    if (r || *len < HDR_LEN + SALT_LEN + NONCE_LEN + 4 + TAG_LEN || memcmp(buf, MAGIC, MAGIC_LEN) || buf[MAGIC_LEN] != VERSION ||
        (buf[MAGIC_LEN + 1] & ~FLAG_PIN)) {
        msg("the store is damaged or of another version: refused");
        return E_REFUSED;
    }
    return E_OK;
}

static int cmd_status(void)
{
    unsigned char buf[STORE_MAX];
    size_t len;
    int r = load(buf, &len);
    if (r == E_NONE) { puts("none"); return E_NONE; }
    if (r) return r;
    puts(buf[MAGIC_LEN + 1] & FLAG_PIN ? "saved-pin" : "saved");
    return E_OK;
}

/* deleted, its bytes overwritten first (best effort on ext4; the file only ever lives a few seconds) */
static void shred_at(int dfd, const char *name)
{
    int fd = openat(dfd, name, O_WRONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat st;
    if (fd >= 0) {
        if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= PT_MAX) {
            unsigned char z[PT_MAX] = { 0 };
            write_all(fd, z, (size_t)st.st_size);
            fdatasync(fd);
        }
        close(fd);
    }
    unlinkat(dfd, name, 0);
}

/* the shadow folder: a real folder of ours, not writable by others, not a link */
static int open_shadow(const char *dir)
{
    int dfd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat st;
    if (dfd < 0 || fstat(dfd, &st) || st.st_uid != geteuid() || (st.st_mode & 022)) {
        if (dfd >= 0) close(dfd);
        msg("the shadow folder isn't a folder of ours closed to others");
        return -1;
    }
    return dfd;
}

static int cmd_clear(const char *dir)
{
    int dfd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dfd < 0) return errno == ENOENT ? E_OK : E_ERR;
    shred_at(dfd, LOGIN);
    unlinkat(dfd, LONG_MARK, 0);
    close(dfd);
    return E_OK;
}

static int cmd_long(const char *dir)
{
    int dfd = open_shadow(dir);
    if (dfd < 0) return E_ERR;
    int fd = openat(dfd, LONG_MARK, O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    close(dfd);
    if (fd < 0) { msg("the mark can't be written"); return E_ERR; }
    close(fd);
    return E_OK;
}

/* (CLOCK_BOOTTIME: the time the handheld sleeps counts toward the cap and the grace) */
static double now(void) { struct timespec t; clock_gettime(CLOCK_BOOTTIME, &t); return t.tv_sec + t.tv_nsec / 1e9; }

/* the launcher gone: no such process, or a zombie its parent hasn't reaped yet */
static int gone(pid_t pid)
{
    char path[64], buf[512];
    if (kill(pid, 0) != 0 && errno == ESRCH) return 1;
    snprintf(path, sizeof path, "/proc/%ld/stat", (long)pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = 0;
    char *p = strrchr(buf, ')');
    return p && p[1] == ' ' && (p[2] == 'Z' || p[2] == 'X');
}

static void watch(int dfd, int ino, ino_t inode, pid_t pid, double grace, double cap, double long_cap)
{
    double start = now(), deadline = -1;
    struct pollfd pf = { ino, POLLIN, 0 };
    for (;;) {
        struct stat st;
        if (fstatat(dfd, LOGIN, &st, AT_SYMLINK_NOFOLLOW) != 0 || st.st_ino != inode) return;   /* cleared */
        double t = now();
        int is_long = faccessat(dfd, LONG_MARK, F_OK, AT_SYMLINK_NOFOLLOW) == 0;
        if ((deadline >= 0 && t >= deadline) || t - start >= (is_long ? long_cap : cap) ||
            (pid > 0 && gone(pid)))
            break;
        if (poll(&pf, 1, 250) > 0) {
            char ev[4096] __attribute__((aligned(8)));
            ssize_t n = read(ino, ev, sizeof ev);
            for (char *e = ev; n > 0 && e < ev + n; e += sizeof(struct inotify_event) + ((struct inotify_event *)e)->len) {
                uint32_t m = ((struct inotify_event *)e)->mask;
                if ((m & IN_CLOSE_NOWRITE) && deadline < 0) deadline = now() + grace;
                if (m & (IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED)) return;
            }
        }
    }
    shred_at(dfd, LOGIN);
    unlinkat(dfd, LONG_MARK, 0);
}

static int cmd_write(const char *dir, pid_t pid, double grace, double cap, double long_cap, int no_watch)
{
    unsigned char buf[STORE_MAX];
    size_t len;
    int r, dfd;
    if ((dfd = open_shadow(dir)) < 0) return E_ERR;
    /* (a login.txt left by a crash goes first: the new one is made with O_EXCL) */
    shred_at(dfd, LOGIN);
    unlinkat(dfd, LONG_MARK, 0);
    if ((r = load(buf, &len)) != E_OK) { close(dfd); return r; }
    int with_pin = buf[MAGIC_LEN + 1] & FLAG_PIN;
    if (with_pin) {
        r = prompt("PIN", S->pin, 0);
        if (r == -2) { close(dfd); msg("refused: the PIN is too long"); return E_REFUSED; }
        if (r < 0 || !*S->pin) { close(dfd); msg("a PIN is needed"); return E_NOPIN; }
    }
    if ((r = device_key(0)) != E_OK) { close(dfd); if (r == E_NONE) { msg("no device key: the store can't be opened"); return E_REFUSED; } return r; }
    unsigned char *salt = buf + HDR_LEN, *nonce = salt + SALT_LEN, *ct = nonce + NONCE_LEN;
    int ctlen = (int)(len - (size_t)(ct - buf) - TAG_LEN);
    unsigned char *tag = ct + ctlen;
    if (derive(salt, with_pin)) { close(dfd); msg("key derivation failed"); return E_ERR; }
    OPENSSL_cleanse(S->pin, sizeof S->pin);
    OPENSSL_cleanse(S->dkey, sizeof S->dkey);
    if (gcm(0, buf, nonce, ct, ctlen, S->pt, tag)) {
        OPENSSL_cleanse(S->pt, sizeof S->pt);
        close(dfd);
        msg(with_pin ? "refused: wrong PIN, another device's key, or a damaged store" : "refused: another device's key, or a damaged store");
        return E_REFUSED;
    }
    int fd = openat(dfd, LOGIN, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0 || write_all(fd, S->pt, (size_t)ctlen) || close(fd)) {
        OPENSSL_cleanse(S->pt, sizeof S->pt);
        shred_at(dfd, LOGIN);
        close(dfd);
        msg("login.txt can't be written");
        return E_ERR;
    }
    OPENSSL_cleanse(S->pt, sizeof S->pt);
    if (no_watch) { close(dfd); return E_OK; }
    /* the watch is in place before this returns: a client started right after can't read unseen */
    struct stat st;
    int ino = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    char path[PATH_MAX];
    snprintf(path, sizeof path, "/proc/self/fd/%d/" LOGIN, dfd);
    if (ino < 0 || fstatat(dfd, LOGIN, &st, AT_SYMLINK_NOFOLLOW) ||
        inotify_add_watch(ino, path, IN_CLOSE_NOWRITE | IN_DELETE_SELF | IN_MOVE_SELF) < 0) {
        shred_at(dfd, LOGIN); close(dfd); msg("can't watch login.txt: deleted"); return E_ERR;
    }
    pid_t w = fork();
    if (w < 0) { shred_at(dfd, LOGIN); close(dfd); msg("can't start the watcher: deleted"); return E_ERR; }
    if (w > 0) { close(ino); close(dfd); return E_OK; }
    /* the watcher: on its own, holding no secret (the plaintext was wiped above) */
    setsid();
    if (chdir("/") != 0) _exit(0);
    signal(SIGHUP, SIG_IGN);
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); if (nul > 2) close(nul); }
    munmap(S, sizeof *S);
    S = NULL;
    watch(dfd, ino, st.st_ino, pid, grace, cap, long_cap);
    _exit(0);
}

static int cmd_forget(void)
{
    int r = 0;
    if (unlink(store_path()) != 0 && errno != ENOENT) r = 1;
    /* (the key too: a copy of the store kept anywhere opens nothing afterwards) */
    if (unlink(key_path()) != 0 && errno != ENOENT) r = 1;
    if (r) { msg("couldn't delete everything"); return E_ERR; }
    fputs("wowf-login: forgotten\n", stderr);
    return E_OK;
}

/* the per-run shadow _forever_: a link to each entry of the real one, login.txt and the mark left out */
static int cmd_shadow(const char *real, const char *shadow)
{
    char rp[PATH_MAX], target[PATH_MAX * 2];
    struct stat st;
    if (!realpath(real, rp) || stat(rp, &st) || !S_ISDIR(st.st_mode)) { msg("the game's _forever_ isn't a folder"); return E_ERR; }
    char parent[PATH_MAX];
    if (mkdir(shadow, 0700) != 0 && errno == ENOENT && dir_of(shadow, parent) == 0) { mkdir(parent, 0700); mkdir(shadow, 0700); }
    if (stat(shadow, &st) != 0) { msg("the shadow folder can't be made"); return E_ERR; }
    int sfd = open_shadow(shadow);
    if (sfd < 0) return E_ERR;
    /* an earlier run's links go (what the client made there itself stays) */
    DIR *d = fdopendir(dup(sfd));
    struct dirent *e;
    if (!d) { close(sfd); return E_ERR; }
    while ((e = readdir(d))) {
        if (fstatat(sfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISLNK(st.st_mode)) unlinkat(sfd, e->d_name, 0);
    }
    closedir(d);
    shred_at(sfd, LOGIN);
    unlinkat(sfd, LONG_MARK, 0);
    if (!(d = opendir(rp))) { close(sfd); msg("the game's _forever_ can't be read"); return E_ERR; }
    int r = E_OK;
    while ((e = readdir(d))) {
        const char *n = e->d_name;
        if (!strcmp(n, ".") || !strcmp(n, "..") || !strcmp(n, LONG_MARK)) continue;
        if (!strcmp(n, LOGIN)) { msg("the game folder has a login.txt of its own: not linked (delete it)"); continue; }
        if (fstatat(sfd, n, &st, AT_SYMLINK_NOFOLLOW) == 0) continue;   /* the client's own file from a run before */
        snprintf(target, sizeof target, "%s/%s", rp, n);
        if (symlinkat(target, sfd, n) != 0) { r = E_ERR; msg("a link can't be made"); }
    }
    closedir(d);
    close(sfd);
    return r;
}

static void usage(void)
{
    fputs("usage: wowf-login save [--pin] | forget | status | shadow REAL SHADOW | long SHADOW | clear SHADOW\n"
          "       wowf-login write SHADOW [--pid PID] [--grace S] [--cap S] [--long-cap S] [--no-watch]\n", stderr);
    exit(E_ERR);
}

/* a number of seconds: plain digits (and a fraction), 0 to 86400; nothing empty, nan or inf */
static double num(const char *s)
{
    char *end;
    if (!s || !*s || strspn(s, "0123456789.") != strlen(s)) usage();
    double v = strtod(s, &end);
    if (end == s || *end || !(v >= 0 && v <= 86400)) usage();
    return v;
}

static pid_t pid_arg(const char *s)
{
    char *end;
    if (!s || !*s || strspn(s, "0123456789") != strlen(s)) usage();
    long v = strtol(s, &end, 10);
    if (*end || v < 1 || v > 4194304) usage();
    return (pid_t)v;
}

int main(int argc, char **argv)
{
    if (argc < 2) usage();
    harden();
    const char *c = argv[1];
    if (!strcmp(c, "save")) {
        if (argc > 3 || (argc == 3 && strcmp(argv[2], "--pin"))) usage();
        die_quiet(cmd_save(argc == 3));
    }
    if (!strcmp(c, "forget") && argc == 2) die_quiet(cmd_forget());
    if (!strcmp(c, "status") && argc == 2) die_quiet(cmd_status());
    if (!strcmp(c, "shadow") && argc == 4) die_quiet(cmd_shadow(argv[2], argv[3]));
    if (!strcmp(c, "long") && argc == 3) die_quiet(cmd_long(argv[2]));
    if (!strcmp(c, "clear") && argc == 3) die_quiet(cmd_clear(argv[2]));
    if (!strcmp(c, "write") && argc >= 3) {
        pid_t pid = 0;
        double grace = 20, cap = 300, long_cap = 1800;
        int no_watch = 0;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--pid")) pid = pid_arg(i + 1 < argc ? argv[++i] : NULL);
            else if (!strcmp(argv[i], "--grace")) grace = num(i + 1 < argc ? argv[++i] : NULL);
            else if (!strcmp(argv[i], "--cap")) cap = num(i + 1 < argc ? argv[++i] : NULL);
            else if (!strcmp(argv[i], "--long-cap")) long_cap = num(i + 1 < argc ? argv[++i] : NULL);
            else if (!strcmp(argv[i], "--no-watch")) no_watch = 1;
            else usage();
        }
        die_quiet(cmd_write(argv[2], pid, grace, cap, long_cap, no_watch));
    }
    usage();
    return E_ERR;
}
