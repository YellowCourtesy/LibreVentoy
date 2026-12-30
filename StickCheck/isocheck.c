/******************************************************************************
 * isocheck.c ---- look for damaged ISO files on a stick
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A copy that was not finished often has the right size, because the file system
 * reserves the space first. So the length alone says little. What helps: the
 * tables of a squashfs image, in which most Linux ISOs keep their system, are
 * at its end. This checks them with the rules that Linux uses to mount one.
 *
 * What it cannot see: a wrong byte somewhere in the middle, when the ISO has no
 * checksum of its own and none was saved. No message may claim more.
 *
 * What is on the stick may have been made to mislead this program, so nothing
 * in it is trusted.
 */
#ifdef ISOCHECK_GRUB
/* The boot menu includes this file, see ventoy_isocheck.c in GRUB2. It has its own functions for files. */
#elif defined(_WIN32)
#define _CRT_SECURE_NO_WARNINGS
#include <Windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifndef ISOCHECK_GRUB
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#include "isocheck.h"

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

#define SECTOR        2048
#define BLOCK         (1024 * 1024)         /* how much is read at once */
#define NO_BLOCK      (~(u64)0)
#define MAX_ISOS      4096
#define MAX_INNER     4096                  /* files inside one ISO */
#define MIN_INNER     (1024 * 1024)         /* smaller ones are not looked at */
#define MAX_DEPTH     16
#define MAX_PATH_LEN  1024
#define MAX_SHOW      400                   /* stickcheck.h: an argument is shorter than 512 */
#define MAX_DIR_SECT  65536                 /* for all folders of one ISO, against endless ones */
#define MAX_SUM_FILE  (16 * 1024 * 1024)
#define META_SIZE     8192                  /* squashfs: SQUASHFS_METADATA_SIZE */

typedef struct hash_ctx
{
    int sha;            /* 1: SHA-256, 0: MD5 */
    u32 h[8];
    u64 len;
    u8 buf[64];
} hash_ctx;

typedef struct iso_file
{
#ifdef ISOCHECK_GRUB
    grub_file_t file;
#elif defined(_WIN32)
    HANDLE handle;
#else
    int fd;
#endif
    u64 size;
    u8 *buf;            /* one block of the file */
    u64 buf_block;
    u32 buf_len;
    int bad;            /* a read error */
} iso_file;

typedef struct inner_file
{
    char *path;
    u64 off;
    u64 len;
    int split;          /* not in one piece */
    int has_md5;
    u8 want[16];
    hash_ctx md5;
} inner_file;

typedef struct iso_entry
{
    char *path;         /* from the root of the partition, with "/" */
    u64 size;
    long long mtime;
    char sha[65];
    int old;            /* from the saved list, and not checked again */
} iso_entry;

typedef struct iso_list
{
    iso_entry *entry;
    int count;
    int max;
} iso_list;

typedef struct check_state
{
    stickcheck_print_pf print;
    isocheck_progress_pf progress;
    void *ctx;
    int full;
    u64 done;
    u64 total;
    int stop;

    /* the ISO that is being checked */
    iso_file file;
    inner_file *inner;
    int inner_count;
    int dir_sectors;
    u64 pvd;            /* where the primary volume descriptor is, or 0 */
    int has_iso_md5;
    u8 iso_md5[16];
    u64 iso_md5_len;
    int looked_inside;  /* something apart from the length was checked */

    const char *known;  /* the content of ISOCHECK_KNOWN, or NULL */
} check_state;

static u32 get16(const u8 *p) { return p[0] | ((u32)p[1] << 8); }
static u32 get32(const u8 *p) { return get16(p) | (get16(p + 2) << 16); }
static u64 get64(const u8 *p) { return get32(p) | ((u64)get32(p + 4) << 32); }

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int same_name(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b))
    {
        a++;
        b++;
    }
    return lower(*a) == lower(*b);
}

static int ends_with(const char *name, const char *end)
{
    size_t a = strlen(name), b = strlen(end);

    return a >= b && same_name(name + a - b, end);
}

/* Take the end of a line from Windows away. */
static void cut_line(char *line)
{
    while (*line && *line != '\r')
    {
        line++;
    }
    *line = 0;
}

/* ---------- SHA-256 (FIPS 180-4) and MD5 (RFC 1321) ---------- */

static const u32 g_sha_k[64] =
{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
    0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
    0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
    0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
    0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static const u32 g_md5_t[64] =
{
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
    0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
    0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
    0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
    0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
    0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
    0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
    0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
    0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void sha_block(u32 *h, const u8 *p)
{
    u32 w[64], s[8], t1, t2;
    int i;

    for (i = 0; i < 16; i++, p += 4)
    {
        w[i] = ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
    }
    for (; i < 64; i++)
    {
        w[i] = w[i - 16] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3)) +
               w[i - 7] + (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10));
    }
    memcpy(s, h, sizeof(s));
    for (i = 0; i < 64; i++)
    {
        t1 = s[7] + (ROR(s[4], 6) ^ ROR(s[4], 11) ^ ROR(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + g_sha_k[i] + w[i];
        t2 = (ROR(s[0], 2) ^ ROR(s[0], 13) ^ ROR(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        s[7] = s[6];
        s[6] = s[5];
        s[5] = s[4];
        s[4] = s[3] + t1;
        s[3] = s[2];
        s[2] = s[1];
        s[1] = s[0];
        s[0] = t1 + t2;
    }
    for (i = 0; i < 8; i++)
    {
        h[i] += s[i];
    }
}

static void md5_block(u32 *h, const u8 *p)
{
    static const u8 shift[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
    u32 a = h[0], b = h[1], c = h[2], d = h[3], f, t;
    int i, g;

    for (i = 0; i < 64; i++)
    {
        switch (i / 16)
        {
            case 0:  f = (b & c) | (~b & d); g = i; break;
            case 1:  f = (d & b) | (~d & c); g = (5 * i + 1) % 16; break;
            case 2:  f = b ^ c ^ d;          g = (3 * i + 5) % 16; break;
            default: f = c ^ (b | ~d);       g = (7 * i) % 16; break;
        }
        t = d;
        d = c;
        c = b;
        f += a + g_md5_t[i] + get32(p + g * 4);
        b += ROL(f, shift[i / 16][i % 4]);
        a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
}

static void hash_init(hash_ctx *c, int sha)
{
    static const u32 sha_h[8] =
    {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c,
        0x1f83d9ab, 0x5be0cd19
    };
    static const u32 md5_h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };

    memset(c, 0, sizeof(hash_ctx));
    c->sha = sha;
    memcpy(c->h, sha ? sha_h : md5_h, sha ? sizeof(sha_h) : sizeof(md5_h));
}

static void hash_block(hash_ctx *c, const u8 *p)
{
    if (c->sha)
    {
        sha_block(c->h, p);
    }
    else
    {
        md5_block(c->h, p);
    }
}

static void hash_add(hash_ctx *c, const u8 *p, u32 n)
{
    u32 have = (u32)(c->len % 64), part;

    c->len += n;
    if (have)
    {
        part = n < 64 - have ? n : 64 - have;
        memcpy(c->buf + have, p, part);
        p += part;
        n -= part;
        if (have + part < 64)
        {
            return;
        }
        hash_block(c, c->buf);
    }
    for (; n >= 64; p += 64, n -= 64)
    {
        hash_block(c, p);
    }
    memcpy(c->buf, p, n);
}

/* out has 32 bytes for SHA-256 and 16 for MD5 */
static void hash_end(hash_ctx *c, u8 *out)
{
    static const u8 pad[64] = { 0x80 };
    u64 bits = c->len * 8;
    u8 len[8];
    int i;

    hash_add(c, pad, 1 + (u32)((119 - c->len % 64) % 64));
    for (i = 0; i < 8; i++)
    {
        len[i] = (u8)(bits >> (c->sha ? 56 - 8 * i : 8 * i));
    }
    hash_add(c, len, 8);
    for (i = 0; i < (c->sha ? 32 : 16); i++)
    {
        out[i] = (u8)(c->h[i / 4] >> (c->sha ? 24 - 8 * (i % 4) : 8 * (i % 4)));
    }
}

/* Read n bytes from 2 * n hex digits. Returns 0 if they are all there. */
static int from_hex(u8 *out, const char *p, int n)
{
    int i, v = 0;
    char c;

    for (i = 0; i < 2 * n; i++)
    {
        c = lower(p[i]);
        if (c >= '0' && c <= '9')
        {
            v = v * 16 + c - '0';
        }
        else if (c >= 'a' && c <= 'f')
        {
            v = v * 16 + c - 'a' + 10;
        }
        else
        {
            return 1;
        }
        if (i % 2)
        {
            out[i / 2] = (u8)v;
            v = 0;
        }
    }
    return 0;
}

/* ---------- Files of the stick ---------- */

#ifdef ISOCHECK_GRUB
static int file_open(iso_file *f, const char *root, const char *path)
{
    memset(f, 0, sizeof(iso_file));
    f->buf_block = NO_BLOCK;
    f->buf = (u8 *)malloc(BLOCK);
    f->file = f->buf ? ventoy_grub_file_open(VENTOY_FILE_TYPE, "%s/%s", root, path) : NULL;
    if (!f->file)
    {
        return 1;
    }
    f->size = f->file->size;
    return 0;
}

static void file_close(iso_file *f)
{
    if (f->file)
    {
        grub_file_close(f->file);
    }
    free(f->buf);
    f->file = NULL;
    f->buf = NULL;
}
#else
#ifdef _WIN32
/* "F:" and "a/b.iso" to \\?\F:\a\b.iso, which may be longer than 260 characters. Free it. */
static WCHAR *wide_path(const char *root, const char *path)
{
    size_t len = strlen(root) + strlen(path) + 8;
    char *text = (char *)malloc(len);
    WCHAR *wide = (WCHAR *)malloc(len * sizeof(WCHAR));
    char *p;

    if (text && wide)
    {
        sprintf(text, "\\\\?\\%s\\%s", root, path);
        for (p = text; *p; p++)
        {
            if (*p == '/')
            {
                *p = '\\';
            }
        }
        if (MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, (int)len) == 0)
        {
            free(wide);
            wide = NULL;
        }
    }
    else
    {
        free(wide);
        wide = NULL;
    }
    free(text);
    return wide;
}
#endif

static int file_open(iso_file *f, const char *root, const char *path)
{
#ifdef _WIN32
    LARGE_INTEGER size;
    WCHAR *wide = wide_path(root, path);
#else
    struct stat st;
    char full[MAX_PATH_LEN * 2];
#endif

    memset(f, 0, sizeof(iso_file));
    f->buf_block = NO_BLOCK;
#ifdef _WIN32
    f->handle = INVALID_HANDLE_VALUE;
    f->buf = (u8 *)VirtualAlloc(NULL, BLOCK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (wide && f->buf)
    {
        /* Without buffering, so that it reads the stick and not the copy in memory. */
        f->handle = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, NULL);
    }
    free(wide);
    if (f->handle == INVALID_HANDLE_VALUE || !GetFileSizeEx(f->handle, &size))
    {
        return 1;
    }
    f->size = (u64)size.QuadPart;
#else
    f->fd = -1;
    f->buf = (u8 *)malloc(BLOCK);
    if (!f->buf || snprintf(full, sizeof(full), "%s/%s", root, path) >= (int)sizeof(full))
    {
        return 1;
    }
    f->fd = open(full, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (f->fd < 0 || fstat(f->fd, &st) || !S_ISREG(st.st_mode))
    {
        return 1;
    }
    f->size = (u64)st.st_size;
    /* Forget the copy in memory, so that it reads the stick. What is not written yet has to be first. */
    fsync(f->fd);
    posix_fadvise(f->fd, 0, 0, POSIX_FADV_DONTNEED);
#endif
    return 0;
}

static void file_close(iso_file *f)
{
#ifdef _WIN32
    if (f->handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle(f->handle);
    }
    if (f->buf)
    {
        VirtualFree(f->buf, 0, MEM_RELEASE);
    }
#else
    if (f->fd >= 0)
    {
        close(f->fd);
    }
    free(f->buf);
#endif
    f->buf = NULL;
}
#endif

/* Get a block of the file into f->buf. Returns 0 if all of it that exists could be read. */
static int file_block(iso_file *f, u64 block)
{
    u64 off = block * BLOCK;
    u32 want, have = 0;
#ifdef ISOCHECK_GRUB
    grub_ssize_t n;
#elif defined(_WIN32)
    LARGE_INTEGER pos;
    DWORD n = 0;
#else
    ssize_t n;
#endif

    if (block == f->buf_block)
    {
        return 0;
    }
    f->buf_block = NO_BLOCK;
    if (off >= f->size)
    {
        return 1;
    }
    want = f->size - off < BLOCK ? (u32)(f->size - off) : BLOCK;

#ifdef ISOCHECK_GRUB
    grub_file_seek(f->file, off);
    n = grub_file_read(f->file, f->buf, want);
    have = n < 0 ? 0 : (u32)n;
#elif defined(_WIN32)
    /* Always a whole block, because reading without buffering needs whole sectors. */
    pos.QuadPart = (LONGLONG)off;
    if (SetFilePointerEx(f->handle, pos, NULL, FILE_BEGIN) && ReadFile(f->handle, f->buf, BLOCK, &n, NULL))
    {
        have = n < want ? n : want;
    }
#else
    while (have < want)
    {
        n = pread(f->fd, f->buf + have, want - have, (off_t)(off + have));
        if (n < 0 && errno == EINTR)
        {
            continue;
        }
        if (n <= 0)
        {
            break;
        }
        have += (u32)n;
    }
#endif
    if (have != want)
    {
        f->bad = 1;
        return 1;
    }
    f->buf_len = have;
    f->buf_block = block;
    return 0;
}

static int file_read(iso_file *f, u64 off, void *out, u32 n)
{
    u32 at, part;

    if (off > f->size || n > f->size - off)
    {
        return 1;
    }
    while (n > 0)
    {
        if (file_block(f, off / BLOCK))
        {
            return 1;
        }
        at = (u32)(off % BLOCK);
        part = n < f->buf_len - at ? n : f->buf_len - at;
        memcpy(out, f->buf + at, part);
        out = (u8 *)out + part;
        off += part;
        n -= part;
    }
    return 0;
}

#ifndef ISOCHECK_GRUB
static iso_entry *list_add(iso_list *list, const char *path)
{
    iso_entry *entry;
    int max;

    if (list->count >= list->max)
    {
        max = list->max ? list->max * 2 : 64;
        if (max > 4 * MAX_ISOS)
        {
            return NULL;
        }
        entry = (iso_entry *)realloc(list->entry, max * sizeof(iso_entry));
        if (!entry)
        {
            return NULL;
        }
        list->entry = entry;
        list->max = max;
    }
    entry = list->entry + list->count;
    memset(entry, 0, sizeof(iso_entry));
    entry->path = (char *)malloc(strlen(path) + 1);
    if (!entry->path)
    {
        return NULL;
    }
    strcpy(entry->path, path);
    list->count++;
    return entry;
}

static void list_free(iso_list *list)
{
    int i;

    for (i = 0; i < list->count; i++)
    {
        free(list->entry[i].path);
    }
    free(list->entry);
    memset(list, 0, sizeof(iso_list));
}

static iso_entry *list_find(iso_list *list, const char *path)
{
    int i;

    for (i = 0; i < list->count; i++)
    {
        if (strcmp(list->entry[i].path, path) == 0)
        {
            return list->entry + i;
        }
    }
    return NULL;
}

static int list_order(const void *a, const void *b)
{
    return strcmp(((const iso_entry *)a)->path, ((const iso_entry *)b)->path);
}

/* A file or folder of the stick was found. Returns the path of a folder that has to be searched, or NULL. */
static char *found_name(iso_list *list, const char *dir, const char *name, int is_dir, u64 size, long long mtime)
{
    size_t len = strlen(dir) + strlen(name) + 2;
    iso_entry *entry;
    char *path;

    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || len > MAX_PATH_LEN)
    {
        return NULL;
    }
    if (is_dir ? (same_name(name, "System Volume Information") || same_name(name, "$RECYCLE.BIN") || strncmp(name, ".Trash", 6) == 0) :
                 (!ends_with(name, ".iso") || strncmp(name, "._", 2) == 0))
    {
        return NULL;
    }
    path = (char *)malloc(len);
    if (!path)
    {
        return NULL;
    }
    sprintf(path, "%s%s%s", dir, dir[0] ? "/" : "", name);
    if (is_dir)
    {
        return path;
    }
    if (list->count < MAX_ISOS)
    {
        entry = list_add(list, path);
        if (entry)
        {
            entry->size = size;
            entry->mtime = mtime;
        }
    }
    free(path);
    return NULL;
}

/* Find the ISO files. Links are not followed. Returns 0 if the folder could be opened. */
static int find_isos(iso_list *list, const char *root, const char *dir, int depth)
{
    char *sub;
#ifdef _WIN32
    HANDLE find;
    WIN32_FIND_DATAW data;
    WCHAR *wide;
    char pattern[MAX_PATH_LEN + 4];
    char name[MAX_PATH * 4];
    u64 time;

    sprintf(pattern, "%s%s*", dir, dir[0] ? "/" : "");
    wide = wide_path(root, pattern);
    if (!wide)
    {
        return 1;
    }
    find = FindFirstFileW(wide, &data);
    free(wide);
    if (find == INVALID_HANDLE_VALUE)
    {
        return 1;
    }
    do
    {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, name, sizeof(name), NULL, NULL) == 0)
        {
            continue;
        }
        /* 100 ns since 1601 to seconds since 1970 */
        time = ((u64)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime;
        sub = found_name(list, dir, name, (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0,
                         ((u64)data.nFileSizeHigh << 32) | data.nFileSizeLow, (long long)(time / 10000000) - 11644473600LL);
        if (sub && depth < MAX_DEPTH)
        {
            find_isos(list, root, sub, depth + 1);
        }
        free(sub);
    } while (FindNextFileW(find, &data));
    FindClose(find);
#else
    DIR *d;
    struct dirent *e;
    struct stat st;
    char full[MAX_PATH_LEN * 2];

    if (snprintf(full, sizeof(full), "%s/%s", root, dir) >= (int)sizeof(full))
    {
        return 1;
    }
    d = opendir(full);
    if (!d)
    {
        return 1;
    }
    while ((e = readdir(d)) != NULL)
    {
        if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) || (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)))
        {
            continue;
        }
        sub = found_name(list, dir, e->d_name, S_ISDIR(st.st_mode) ? 1 : 0, (u64)st.st_size, (long long)st.st_mtime);
        if (sub && depth < MAX_DEPTH)
        {
            find_isos(list, root, sub, depth + 1);
        }
        free(sub);
    }
    closedir(d);
#endif
    return 0;
}
#endif

/* ---------- Output ---------- */

/* Names end up in windows and on a web page, so characters with a meaning there are left out. */
static void say(check_state *s, stickcheck_text id, const char *arg)
{
    char show[MAX_SHOW + 1];
    size_t len = strlen(arg);
    int n = 0;
    u8 c;

    if (len > MAX_SHOW)
    {
        arg += len - MAX_SHOW;
    }
    for (; *arg; arg++)
    {
        c = (u8)*arg;
        if (c >= 0x80 && c < 0xC0)
        {
            continue;       /* the rest of a UTF-8 character */
        }
        show[n++] = (c >= ' ' && c < 127 && !strchr("\\\"<>&|%'", c)) ? (char)c : '?';
    }
    show[n] = 0;
    s->print(s->ctx, id, show);
}

/* Returns 1 if the check has to stop. */
static int step(check_state *s, u64 bytes)
{
    int percent = 0;

    s->done += bytes;
    if (s->total)
    {
#ifdef ISOCHECK_GRUB
        /* GRUB has no 64-bit division on 32-bit computers. */
        percent = s->done >= s->total ? 100 : (int)grub_divmod64(s->done * 100, s->total, NULL);
#else
        percent = s->done >= s->total ? 100 : (int)(s->done * 100 / s->total);
#endif
    }
    if (!s->stop && s->progress && s->progress(s->ctx, percent))
    {
        s->stop = 1;
    }
    return s->stop;
}

/* ---------- Inside an ISO ---------- */

static void inner_free(check_state *s)
{
    int i;

    for (i = 0; i < s->inner_count; i++)
    {
        free(s->inner[i].path);
    }
    free(s->inner);
    s->inner = NULL;
    s->inner_count = 0;
}

/* The name from an entry of a folder: the one of Rock Ridge if there is one, else that of ISO 9660. */
static void entry_name(const u8 *e, u32 len, char *name)
{
    u32 n = e[32], at = 33 + n + (n % 2 ? 0 : 1), out = 0, i, part;

    while (at + 4 <= len && e[at + 2] >= 4 && at + e[at + 2] <= len)
    {
        part = e[at + 2];
        /* "NM": flags in byte 4, 2 and 4 are "." and ".." */
        if (e[at] == 'N' && e[at + 1] == 'M' && part > 5 && (e[at + 4] & 6) == 0 && out + part - 5 < 256)
        {
            memcpy(name + out, e + at + 5, part - 5);
            out += part - 5;
        }
        at += part;
    }
    if (out == 0)
    {
        for (i = 0; i < n && e[33 + i] != ';'; i++)
        {
            name[out++] = (char)e[33 + i];
        }
        if (out > 0 && name[out - 1] == '.')
        {
            out--;
        }
    }
    name[out] = 0;
}

/* Collect the larger files of an ISO 9660 file system (ECMA-119, chapter 9.1). */
static void iso_folder(check_state *s, u64 off, u64 size, const char *dir, int depth)
{
    u8 *data;
    const u8 *e;
    char *path = NULL;
    char name[260];
    u32 at, len;
    u64 start, bytes;
    inner_file *file, *more = NULL;     /* more: other pieces of this file follow */

    data = (u8 *)malloc(SECTOR + MAX_PATH_LEN);
    if (!data)
    {
        return;
    }
    path = (char *)data + SECTOR;

    for (; size >= SECTOR && !s->stop; off += SECTOR, size -= SECTOR)
    {
        if (++s->dir_sectors > MAX_DIR_SECT || file_read(&s->file, off, data, SECTOR))
        {
            break;
        }
        for (at = 0; at + 34 <= SECTOR && data[at] >= 34; at += len)
        {
            e = data + at;
            len = e[0];
            if (at + len > SECTOR || 33u + e[32] > len)
            {
                break;
            }
            if (e[32] == 1 && e[33] <= 1)
            {
                continue;       /* this folder and the one above */
            }
            start = (u64)get32(e + 2) * SECTOR;
            bytes = get32(e + 10);
            entry_name(e, len, name);
            if (strlen(dir) + strlen(name) + 2 > MAX_PATH_LEN)
            {
                continue;
            }
            snprintf(path, MAX_PATH_LEN, "%s%s%s", dir, dir[0] ? "/" : "", name);

            if (e[25] & 0x02)
            {
                more = NULL;
                if (depth < MAX_DEPTH)
                {
                    iso_folder(s, start, bytes, path, depth + 1);
                }
                continue;
            }

            if (more)
            {
                /* A file above 4 GB has several entries. */
                if (more->off + more->len != start)
                {
                    more->split = 1;
                }
                more->len += bytes;
                if (!(e[25] & 0x80))
                {
                    more = NULL;
                }
                continue;
            }
            if ((bytes < MIN_INNER && !same_name(path, "md5sum.txt")) || s->inner_count >= MAX_INNER)
            {
                continue;
            }
            file = s->inner + s->inner_count;
            memset(file, 0, sizeof(inner_file));
            file->path = (char *)malloc(strlen(path) + 1);
            if (!file->path)
            {
                continue;
            }
            strcpy(file->path, path);
            file->off = start;
            file->len = bytes;
            s->inner_count++;
            if (e[25] & 0x80)
            {
                more = file;
            }
        }
    }
    free(data);
}

/*
 * One of the tables of squashfs that are lists of 8-byte pointers to blocks
 * with up to 8 KB of entries. The rules are those of Linux when it mounts the
 * image (fs/squashfs: xattr_id.c, id.c, export.c, fragment.c).
 *
 * at: where the list is, count: number of entries, size: bytes of each entry,
 * limit: what follows the list, exact: it has to follow directly,
 * blocks_end: where the last block ends. first gets the first pointer.
 */
static int squashfs_table(check_state *s, u64 base, u64 at, u64 count, u32 size, u64 limit, int exact, u64 blocks_end, u64 *first)
{
    u64 blocks = (count * size + META_SIZE - 1) / META_SIZE;
    u64 i, start, end;
    u8 *list;
    u8 head[2];
    u32 len;
    int rc = 1;

    if (blocks == 0 || at >= limit || blocks * 8 > limit - at || (exact && blocks * 8 != limit - at))
    {
        return 1;
    }
    /* count has 32 bits and an entry 16 bytes or less, so this is 64 MB or less. */
    list = (u8 *)malloc((size_t)blocks * 8);
    if (!list)
    {
        s->stop = 1;    /* out of memory says nothing about the ISO */
        return 1;
    }
    if (file_read(&s->file, base + at, list, (u32)(blocks * 8)))
    {
        goto end;
    }
    for (i = 0; i < blocks; i++)
    {
        start = get64(list + i * 8);
        end = i + 1 < blocks ? get64(list + i * 8 + 8) : blocks_end;
        if (start >= end || end > limit || end - start > META_SIZE + 2 || file_read(&s->file, base + start, head, 2))
        {
            goto end;
        }
        /* A block starts with its length. The highest bit says that it is not compressed. */
        len = get16(head) & 0x7FFF;
        if (len == 0 || len > end - start - 2)
        {
            goto end;
        }
    }
    *first = get64(list);
    rc = 0;

end:
    free(list);
    return rc;
}

/* The tables of files and folders are blocks one after the other, without a list. */
static int squashfs_chain(check_state *s, u64 base, u64 at, u64 end)
{
    u8 head[2];
    u32 len, n = 0;

    while (at < end)
    {
        if (file_read(&s->file, base + at, head, 2))
        {
            return 1;
        }
        len = get16(head) & 0x7FFF;
        if (len == 0 || len > META_SIZE || (++n % 4096 == 0 && step(s, 0)))
        {
            return !s->stop;
        }
        at += 2 + len;
    }
    return at != end;
}

/* Returns 1 if this squashfs image is damaged. See struct squashfs_super_block in fs/squashfs/squashfs_fs.h of Linux. */
static int squashfs_damaged(check_state *s, const inner_file *file)
{
    u8 b[96], x[16];
    u64 used, next, first, ids, xattrs, inodes, folders, fragments, lookup, xattr_start = 0;
    u32 block_size, block_log;

    if (file_read(&s->file, file->off, b, sizeof(b)))
    {
        return 1;
    }
    block_size = get32(b + 12);
    block_log = get16(b + 22);
    if (get16(b + 28) != 4)
    {
        return 0;       /* an old format with another layout */
    }
    s->looked_inside = 1;

    used = get64(b + 40);
    ids = get64(b + 48);
    xattrs = get64(b + 56);
    inodes = get64(b + 64);
    folders = get64(b + 72);
    fragments = get64(b + 80);
    lookup = get64(b + 88);
    if (used > file->len || block_log > 20 || block_size != 1u << block_log)
    {
        return 1;
    }

    next = used;
    if (xattrs != ~(u64)0)
    {
        if (xattrs >= used || used - xattrs < 16 || file_read(&s->file, file->off + xattrs, x, 16) ||
            squashfs_table(s, file->off, xattrs + 16, get32(x + 8), 16, used, 1, xattrs, &first))
        {
            return 1;   /* Linux: "unable to read xattr id index table" */
        }
        xattr_start = get64(x);
        if (xattr_start >= first)
        {
            return 1;
        }
        next = xattr_start;
    }
    if (squashfs_table(s, file->off, ids, get16(b + 26), 4, next, 1, ids, &next))
    {
        return 1;
    }
    if (lookup != ~(u64)0 && squashfs_table(s, file->off, lookup, get32(b + 4), 8, next, 1, lookup, &next))
    {
        return 1;
    }
    if (get32(b + 16) && squashfs_table(s, file->off, fragments, get32(b + 16), 16, next, 0, fragments, &next))
    {
        return 1;
    }
    if (folders > next || inodes >= folders)
    {
        return 1;
    }
    return squashfs_chain(s, file->off, inodes, folders) || squashfs_chain(s, file->off, folders, next);
}

static int all_zero(const u8 *p, u32 n)
{
    while (n > 0 && *p == 0)
    {
        p++;
        n--;
    }
    return n == 0;
}

/* Returns 1 if this file inside the ISO is a system image and damaged. */
static int inner_damaged(check_state *s, const inner_file *file)
{
    u8 b[4096];
    u32 bits;

    if (file->split || file->len < sizeof(b) || file->off > s->file.size || file->len > s->file.size - file->off)
    {
        return 0;
    }
    if (file_read(&s->file, file->off, b, sizeof(b)))
    {
        return 1;
    }
    if (memcmp(b, "hsqs", 4) == 0)
    {
        return squashfs_damaged(s, file);
    }
    /* struct erofs_super_block in fs/erofs/erofs_fs.h of Linux, 1 KB after the start */
    if (get32(b + 1024) == 0xE0F5E1E2)
    {
        bits = b[1024 + 12];
        return bits < 9 || bits > 16 || ((u64)get32(b + 1024 + 36) << bits) > file->len;
    }
    /* The space was reserved, but nothing was written. */
    return all_zero(b, sizeof(b)) && (ends_with(file->path, "squashfs.img") || ends_with(file->path, ".squashfs") ||
           ends_with(file->path, ".sfs") || ends_with(file->path, "rootfs.img"));
}

/* The checksum that implantisomd5 writes into an ISO, which Fedora and others use. See utilities.c of isomd5sum. */
static void find_iso_md5(check_state *s, const u8 *pvd, u64 length)
{
    char text[513];
    const char *sum, *skip;
    u64 sectors;

    memcpy(text, pvd + 883, 512);
    text[512] = 0;
    sum = strstr(text, "ISO MD5SUM = ");
    skip = strstr(text, "SKIPSECTORS = ");
    if (!sum || !skip || strlen(sum) < 13 + 32 || from_hex(s->iso_md5, sum + 13, 16))
    {
        return;
    }
    sectors = strtoul(skip + 14, NULL, 10);
    if (sectors < length / SECTOR)
    {
        s->has_iso_md5 = 1;
        s->iso_md5_len = length - sectors * SECTOR;
    }
}

/*
 * How long the ISO has to be, from its own data. 0 if this is not a known kind
 * of image. Many ISOs are both ISO 9660 and UDF.
 */
static u64 iso_length(check_state *s)
{
    u8 b[SECTOR];
    u64 length = 0, end, volume;
    u32 i, count;

    /* ISO 9660: the primary volume descriptor, ECMA-119 chapter 8.4 */
    for (i = 16; i < 48; i++)
    {
        if (file_read(&s->file, (u64)i * SECTOR, b, SECTOR) || memcmp(b + 1, "CD001", 5) || b[0] == 255)
        {
            break;
        }
        if (b[0] == 1 && get16(b + 128) == SECTOR)
        {
            s->pvd = (u64)i * SECTOR;
            length = (u64)get32(b + 80) * SECTOR;
            find_iso_md5(s, b, length);
            /* Only names, places and sizes, so a damaged one is no reason to stop. */
            iso_folder(s, (u64)get32(b + 156 + 2) * SECTOR, get32(b + 156 + 10), "", 0);
            break;
        }
    }

    /* UDF: the anchor in sector 256 leads to the partition descriptor, ECMA-167 chapter 3/10 */
    if (file_read(&s->file, 256 * SECTOR, b, SECTOR) == 0 && get16(b) == 2 && get32(b + 12) == 256)
    {
        volume = get32(b + 20);
        count = get32(b + 16) / SECTOR;
        for (i = 0; i < count && i < 64; i++)
        {
            if (file_read(&s->file, (volume + i) * SECTOR, b, SECTOR) || get32(b + 12) != volume + i || get16(b) == 8)
            {
                break;
            }
            if (get16(b) == 5)
            {
                end = ((u64)get32(b + 188) + get32(b + 192)) * SECTOR;
                length = end > length ? end : length;
            }
        }
    }
    return length;
}

/* Debian, Ubuntu and others have a list "md5sum.txt" in the ISO. */
static void read_md5_list(check_state *s)
{
    inner_file *list = NULL;
    char *text, *line, *next, *name;
    u8 sum[16];
    int i;

    for (i = 0; i < s->inner_count && !list; i++)
    {
        if (same_name(s->inner[i].path, "md5sum.txt"))
        {
            list = s->inner + i;
        }
    }
    if (!list || list->split || list->len > MAX_SUM_FILE)
    {
        return;
    }
    text = (char *)malloc((size_t)list->len + 1);
    if (!text || file_read(&s->file, list->off, text, (u32)list->len))
    {
        free(text);
        return;
    }
    text[list->len] = 0;

    /* "0123456789abcdef0123456789abcdef  ./folder/file" */
    for (line = text; line; line = next)
    {
        next = strchr(line, '\n');
        if (next)
        {
            *next++ = 0;
        }
        cut_line(line);
        if (strlen(line) < 35 || from_hex(sum, line, 16) || line[32] != ' ')
        {
            continue;
        }
        name = line + 34;
        if (strncmp(name, "./", 2) == 0)
        {
            name += 2;
        }
        for (i = 0; i < s->inner_count; i++)
        {
            /* The small ones are left out, because some of them are changed after the list was made. */
            if (s->inner[i].len >= MIN_INNER && !s->inner[i].split && same_name(s->inner[i].path, name))
            {
                s->inner[i].has_md5 = 1;
                memcpy(s->inner[i].want, sum, 16);
                hash_init(&s->inner[i].md5, 0);
                break;
            }
        }
    }
    free(text);
}

/* Add the part of data that lies between start and end. off is where data begins. */
static void hash_range(hash_ctx *c, const u8 *data, u32 n, u64 off, u64 start, u64 end)
{
    u64 a = off > start ? off : start;
    u64 b = off + n < end ? off + n : end;

    if (a < b)
    {
        hash_add(c, data + (a - off), (u32)(b - a));
    }
}

/* Read all of the ISO. Returns 0 if everything could be read. The checksums are complete then. sha can be NULL. */
static int read_all(check_state *s, hash_ctx *sha, hash_ctx *md5)
{
    static const u8 blank[] = "                                ";     /* 32 spaces */
    iso_file *f = &s->file;
    u64 block, off, data = s->pvd + 883, a;
    int i;

    for (block = 0; block * BLOCK < f->size; block++)
    {
        off = block * BLOCK;
        if (file_block(f, block))
        {
            return 1;
        }
        if (sha)
        {
            hash_add(sha, f->buf, f->buf_len);
        }
        if (s->has_iso_md5)
        {
            /* The place of the checksum itself counts as 512 spaces. It is in the first block. */
            hash_range(md5, f->buf, f->buf_len, off, 0, data < s->iso_md5_len ? data : s->iso_md5_len);
            for (a = data; block == 0 && a < data + 512; a += 32)
            {
                hash_add(md5, blank, 32);
            }
            hash_range(md5, f->buf, f->buf_len, off, data + 512, s->iso_md5_len);
        }
        for (i = 0; i < s->inner_count; i++)
        {
            if (s->inner[i].has_md5)
            {
                hash_range(&s->inner[i].md5, f->buf, f->buf_len, off, s->inner[i].off, s->inner[i].off + s->inner[i].len);
            }
        }
        if (step(s, f->buf_len))
        {
            return 1;
        }
    }
    return 0;
}

/* ---------- The saved checksums ---------- */

static char *sums_read(const char *root)
{
    iso_file f;
    char *text = NULL;

    if (file_open(&f, root, ISOCHECK_SUM_DIR "/" ISOCHECK_SUM_NAME) == 0 && f.size < MAX_SUM_FILE)
    {
        text = (char *)malloc((size_t)f.size + 1);
        if (text && file_read(&f, 0, text, (u32)f.size))
        {
            free(text);
            text = NULL;
        }
        if (text)
        {
            text[f.size] = 0;
        }
    }
    file_close(&f);
    return text;
}

#ifndef ISOCHECK_GRUB
/*
 * For each ISO a line "# SIZE TIME" and one that sha256sum reads,
 * "CHECKSUM  PATH". sha256sum leaves out the lines with "#".
 */
static void sums_load(iso_list *list, const char *root)
{
    char *text = sums_read(root);
    char *line, *next;
    iso_entry *entry;
    u64 size = 0;
    long long mtime = 0;
    u8 sum[32];

    for (line = text; line; line = next)
    {
        next = strchr(line, '\n');
        if (next)
        {
            *next++ = 0;
        }
        cut_line(line);
        if (line[0] == '#')
        {
            if (sscanf(line, "# %llu %lld", &size, &mtime) != 2)
            {
                size = 0;
            }
            continue;
        }
        if (strlen(line) > 66 && from_hex(sum, line, 32) == 0 && line[64] == ' ' && (line[65] == ' ' || line[65] == '*') && size)
        {
            entry = list_add(list, line + 66);
            if (entry)
            {
                memcpy(entry->sha, line, 64);
                entry->sha[64] = 0;
                entry->size = size;
                entry->mtime = mtime;
                entry->old = 1;
            }
        }
        size = 0;
    }
    free(text);
}

/* Returns 0 if all of it is on the stick. */
static int sums_write(const char *root, const char *text, size_t len)
{
#ifdef _WIN32
    WCHAR *dir = wide_path(root, ISOCHECK_SUM_DIR);
    WCHAR *temp = wide_path(root, ISOCHECK_SUM_DIR "/" ISOCHECK_SUM_NAME ".new");
    WCHAR *name = wide_path(root, ISOCHECK_SUM_DIR "/" ISOCHECK_SUM_NAME);
    HANDLE h = INVALID_HANDLE_VALUE;
    DWORD n = 0;
    int rc = 1;

    if (dir && temp && name)
    {
        CreateDirectoryW(dir, NULL);
        h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (h != INVALID_HANDLE_VALUE)
    {
        rc = (WriteFile(h, text, (DWORD)len, &n, NULL) && n == len && FlushFileBuffers(h)) ? 0 : 1;
        CloseHandle(h);
        if (rc == 0 && !MoveFileExW(temp, name, MOVEFILE_REPLACE_EXISTING))
        {
            rc = 1;
        }
        if (rc)
        {
            DeleteFileW(temp);
        }
    }
    free(dir);
    free(temp);
    free(name);
    return rc;
#else
    /* This often runs as root, so a link on the stick may not lead anywhere else. */
    int rc = 1, top, dir = -1, fd = -1;
    size_t pos = 0;
    ssize_t n;

    top = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (top < 0)
    {
        return 1;
    }
    mkdirat(top, ISOCHECK_SUM_DIR, 0755);
    dir = openat(top, ISOCHECK_SUM_DIR, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir >= 0)
    {
        unlinkat(dir, ISOCHECK_SUM_NAME ".new", 0);
        fd = openat(dir, ISOCHECK_SUM_NAME ".new", O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
    }
    if (fd >= 0)
    {
        while (pos < len && ((n = write(fd, text + pos, len - pos)) > 0 || (n < 0 && errno == EINTR)))
        {
            pos += n > 0 ? (size_t)n : 0;
        }
        rc = (pos == len && fsync(fd) == 0) ? 0 : 1;
        rc = close(fd) ? 1 : rc;
        if (rc || renameat(dir, ISOCHECK_SUM_NAME ".new", dir, ISOCHECK_SUM_NAME))
        {
            unlinkat(dir, ISOCHECK_SUM_NAME ".new", 0);
            rc = 1;
        }
        fsync(dir);
    }
    if (dir >= 0)
    {
        close(dir);
    }
    close(top);
    return rc;
#endif
}

static int sums_save(iso_list *list, const char *root)
{
    static const char head[] =
        "# Checksums of the ISO files on this stick, saved by \"Check ISOs\" of LibreVentoy.\n"
        "# To check them without it, in the folder above this one:\n"
        "# sha256sum -c " ISOCHECK_SUM_DIR "/" ISOCHECK_SUM_NAME "\n";
    size_t max = sizeof(head), pos;
    char *text;
    int i, rc;

    for (i = 0; i < list->count; i++)
    {
        max += strlen(list->entry[i].path) + 128;
    }
    text = (char *)malloc(max);
    if (!text)
    {
        return 1;
    }
    strcpy(text, head);
    pos = sizeof(head) - 1;
    for (i = 0; i < list->count; i++)
    {
        /* sha256sum writes names with these in another way */
        if (list->entry[i].sha[0] && !strpbrk(list->entry[i].path, "\\\r\n"))
        {
            pos += sprintf(text + pos, "# %llu %lld\n%s  %s\n", list->entry[i].size, list->entry[i].mtime,
                           list->entry[i].sha, list->entry[i].path);
        }
    }
    rc = sums_write(root, text, pos);
    free(text);
    return rc;
}

/* Windows and Linux can show the time of the same file with another time zone, and FAT rounds it to 2 seconds. */
static int same_time(long long a, long long b)
{
    long long d = a > b ? a - b : b - a;

    return d <= 14 * 3600 + 2 && (d % 900 <= 2 || d % 900 >= 898);
}
#endif

/* ---------- The checksums that the distributions publish ---------- */

typedef enum
{
    KNOWN_NOT,          /* not in the list */
    KNOWN_SIGNED,       /* the checksum is in the list, and its signature was verified when the list was made */
    KNOWN_PUBLISHED,    /* the checksum is in the list, without a signature */
    KNOWN_OTHER         /* a file with this name is in the list, but with another checksum */
} known_state;

/* 1 if the text up to the end of the line is this name */
static int line_is(const char *line, const char *name)
{
    while (*name && lower(*line) == lower(*name))
    {
        line++;
        name++;
    }
    return *name == 0 && (*line == '\n' || *line == '\r' || *line == 0);
}

/*
 * Look for a checksum. "= DISTRIBUTION" is a line in front of its files, and
 * each file is "CHECKSUM FLAG NAME". FLAG is S (signed) or U, and a small
 * letter if other files can have the same name. distro has room for 64 bytes.
 */
static known_state known_find(const char *list, const char *sha, const char *path, char *distro)
{
    const char *line, *next, *title = NULL, *found = NULL, *name = path;
    known_state state = KNOWN_NOT;
    int i;

    for (; *path; path++)
    {
        name = *path == '/' ? path + 1 : name;
    }
    for (line = list; line; line = next)
    {
        next = strchr(line, '\n');
        next = next ? next + 1 : NULL;
        if (line[0] == '=' && line[1] == ' ')
        {
            title = line + 2;
            continue;
        }
        if (line[0] == '#' || !title)
        {
            continue;
        }
        for (i = 0; i < 64 && line[i] == sha[i]; i++)
        {
        }
        if (i == 64 && line[64] == ' ')
        {
            state = lower(line[65]) == 's' ? KNOWN_SIGNED : KNOWN_PUBLISHED;
            found = title;
            if (state == KNOWN_SIGNED)
            {
                break;
            }
            continue;
        }
        for (; i < 67 && line[i] && line[i] != '\n'; i++)
        {
        }
        if (state == KNOWN_NOT && i == 67 && (line[65] == 'S' || line[65] == 'U') && line_is(line + 67, name))
        {
            state = KNOWN_OTHER;
            found = title;
        }
    }
    for (i = 0; found && i < 63 && found[i] && found[i] != '\n' && found[i] != '\r'; i++)
    {
        distro[i] = found[i];
    }
    distro[found ? i : 0] = 0;
    return state;
}

#ifndef ISOCHECK_GRUB
static char *known_read(void)
{
    FILE *f = fopen(ISOCHECK_KNOWN, "rb");
    char *text = NULL;
    size_t len;

    if (f)
    {
        text = (char *)malloc(MAX_SUM_FILE);
        if (text)
        {
            len = fread(text, 1, MAX_SUM_FILE - 1, f);
            text[len] = 0;
        }
        fclose(f);
    }
    return text;
}

void isocheck_list_date(char *date)
{
    static const char key[] = "# Updated: ";     /* build/iso-hashes.py writes it with year-month-day */
    char line[256];
    const char *p;
    int i, n;
    FILE *f = fopen(ISOCHECK_KNOWN, "rb");

    date[0] = 0;
    if (!f)
    {
        return;
    }
    for (n = 0; n < 9 && !date[0] && fgets(line, sizeof(line), f); n++)
    {
        if (strncmp(line, key, sizeof(key) - 1))
        {
            continue;
        }
        p = line + sizeof(key) - 1;
        for (i = 0; i < 10 && (i == 4 || i == 7 ? p[i] == '-' : p[i] >= '0' && p[i] <= '9'); i++)
        {
        }
        if (i == 10)
        {
            sprintf(date, "%.2s/%.2s/%.4s", p + 8, p + 5, p);
        }
    }
    fclose(f);
}
#endif

/* ---------- One ISO ---------- */

/*
 * Returns 0 if nothing is wrong, 1 if it is damaged or changed, and 2 if it
 * is no kind of image that this knows or the check was stopped. saved is what
 * the last full check found, or NULL.
 */
static int check_iso(check_state *s, const char *root, iso_entry *iso, iso_entry *saved)
{
    static const char digit[] = "0123456789abcdef";
    char distro[64];
    known_state known = KNOWN_NOT;
    int i, rc = 0, sums = 0, sums_bad = 0;
    u64 length, before = s->done;
    u8 sum[32];
    hash_ctx sha, md5;

    s->inner = (inner_file *)calloc(MAX_INNER, sizeof(inner_file));
    s->inner_count = 0;
    s->dir_sectors = 0;
    s->pvd = 0;
    s->has_iso_md5 = 0;
    s->looked_inside = 0;

    if (file_open(&s->file, root, iso->path) || !s->inner)
    {
        say(s, SC_ISO_READ, iso->path);
        rc = 1;
        goto end;
    }

    length = iso_length(s);
    if (s->file.bad)
    {
        say(s, SC_ISO_READ, iso->path);
        rc = 1;
        goto end;
    }
    /* the first 17 sectors have to be there in any case */
    if (s->file.size < 17 * SECTOR || length > s->file.size)
    {
        say(s, SC_ISO_DAMAGED, iso->path);
        say(s, SC_ISO_SHORT, "");
        rc = 1;
        goto end;
    }

    for (i = 0; i < s->inner_count && !s->stop; i++)
    {
        if (inner_damaged(s, s->inner + i) && !s->stop)
        {
            if (rc == 0)
            {
                say(s, s->file.bad ? SC_ISO_READ : SC_ISO_DAMAGED, iso->path);
                rc = 1;
            }
            if (s->file.bad)
            {
                break;
            }
            say(s, SC_ISO_INSIDE, s->inner[i].path);
        }
    }
    if (rc || s->stop)
    {
        goto end;       /* it needs a new copy anyway */
    }

    if (s->full)
    {
        read_md5_list(s);
        hash_init(&sha, 1);
        hash_init(&md5, 0);
#ifdef ISOCHECK_GRUB
        /* The menu only needs it to compare, and does not wait for it otherwise. */
        if (read_all(s, saved || s->known ? &sha : NULL, &md5))
#else
        if (read_all(s, &sha, &md5))
#endif
        {
            if (!s->stop)
            {
                say(s, SC_ISO_READ, iso->path);
                rc = 1;
            }
            goto end;
        }

        if (s->has_iso_md5)
        {
            hash_end(&md5, sum);
            sums++;
            if (memcmp(sum, s->iso_md5, 16))
            {
                say(s, SC_ISO_DAMAGED, iso->path);
                say(s, SC_ISO_SUM, "ISO MD5SUM");
                sums_bad++;
            }
        }
        for (i = 0; i < s->inner_count; i++)
        {
            if (s->inner[i].has_md5)
            {
                hash_end(&s->inner[i].md5, sum);
                sums++;
                if (memcmp(sum, s->inner[i].want, 16))
                {
                    if (sums_bad++ == 0)
                    {
                        say(s, SC_ISO_DAMAGED, iso->path);
                    }
                    if (sums_bad <= 5)
                    {
                        say(s, SC_ISO_SUM, s->inner[i].path);
                    }
                }
            }
        }
        if (sums_bad)
        {
            rc = 1;
            goto end;
        }

        hash_end(&sha, sum);
        for (i = 0; i < 32; i++)
        {
            iso->sha[i * 2] = digit[sum[i] >> 4];
            iso->sha[i * 2 + 1] = digit[sum[i] & 15];
        }
        iso->sha[64] = 0;

        /* A published checksum says more than the one of the last check, which may be of another file. */
        known = known_find(s->known, iso->sha, iso->path, distro);
        if (known == KNOWN_OTHER)
        {
            say(s, SC_ISO_OTHER, iso->path);
            say(s, SC_ISO_OTHER_NOTE, distro);
            say(s, SC_ISO_SHA, iso->sha);
            iso->sha[0] = 0;
            rc = 1;
            goto end;
        }

        /* Another size or time means that the user replaced the file. The menu does not know the time. */
#ifdef ISOCHECK_GRUB
        if (known == KNOWN_NOT && saved && !same_name(saved->sha, iso->sha))
#else
        if (known == KNOWN_NOT && saved && saved->size == iso->size && same_time(saved->mtime, iso->mtime) && !same_name(saved->sha, iso->sha))
#endif
        {
            say(s, SC_ISO_CHANGED, iso->path);
            say(s, SC_ISO_SHA, iso->sha);
            iso->sha[0] = 0;
            rc = 1;
            goto end;
        }
    }

    if (length == 0)
    {
        say(s, SC_ISO_UNKNOWN, iso->path);
        rc = 2;
    }
    else
    {
        say(s, SC_ISO_FINE, iso->path);
        if (sums)
        {
            say(s, SC_ISO_SUMS_FIT, "");
        }
        else if (!s->looked_inside)
        {
            say(s, SC_ISO_LENGTH, "");
        }
    }
    if (s->full)
    {
        if (saved && same_name(saved->sha, iso->sha))
        {
            say(s, SC_ISO_SAME, "");
        }
        if (s->known)
        {
            say(s, known == KNOWN_SIGNED ? SC_ISO_ORIGINAL : known == KNOWN_PUBLISHED ? SC_ISO_PUBLISHED : SC_ISO_NOT_LISTED, distro);
        }
        say(s, SC_ISO_SHA, iso->sha);
    }

end:
    file_close(&s->file);
    inner_free(s);
    if (!s->stop)
    {
        s->done = before;
        step(s, s->full ? iso->size : 1);
    }
    return s->stop ? 2 : rc;
}

#ifndef ISOCHECK_GRUB
int isocheck(const char *root, int full, stickcheck_print_pf print, isocheck_progress_pf progress, void *ctx)
{
    int i, rc, bad = 0;
    char *known = NULL;
    iso_list isos, saved;
    iso_entry *entry, *old;
    check_state s;

    memset(&isos, 0, sizeof(isos));
    memset(&saved, 0, sizeof(saved));
    memset(&s, 0, sizeof(s));
    s.print = print;
    s.progress = progress;
    s.ctx = ctx;
    s.full = full;

    if (find_isos(&isos, root, "", 0))
    {
        print(ctx, SC_ISO_NO_PART, "");
        list_free(&isos);
        return STICKCHECK_FAILED;
    }
    if (isos.count == 0)
    {
        print(ctx, SC_ISO_NONE, "");
        list_free(&isos);
        return STICKCHECK_FAILED;
    }
    qsort(isos.entry, isos.count, sizeof(iso_entry), list_order);
    for (i = 0; i < isos.count; i++)
    {
        s.total += full ? isos.entry[i].size : 1;
    }
    if (full)
    {
        sums_load(&saved, root);
        known = known_read();
        s.known = known;
    }

    for (i = 0; i < isos.count && !s.stop; i++)
    {
        entry = isos.entry + i;
        old = list_find(&saved, entry->path);
        rc = check_iso(&s, root, entry, old);
        bad += rc == 1;
    }
    if (s.stop)
    {
        print(ctx, SC_ISO_STOPPED, "");
    }

    if (full)
    {
        /* Without a new checksum, because it is damaged, changed or was not reached, the old one stays. */
        for (i = 0; i < isos.count; i++)
        {
            entry = isos.entry + i;
            old = entry->sha[0] ? NULL : list_find(&saved, entry->path);
            if (old)
            {
                strcpy(entry->sha, old->sha);
                entry->size = old->size;
                entry->mtime = old->mtime;
            }
        }
        if (sums_save(&isos, root))
        {
            print(ctx, SC_ISO_NOT_SAVED, "");
        }
        else
        {
            print(ctx, SC_ISO_SAVED, ISOCHECK_SUM_DIR "/" ISOCHECK_SUM_NAME);
        }
    }

    list_free(&isos);
    list_free(&saved);
    free(known);
    return bad ? STICKCHECK_DIFFERENT : s.stop ? STICKCHECK_FAILED : STICKCHECK_OK;
}

stickcheck_text isocheck_verdict(int result, int line)
{
    switch (result)
    {
        case STICKCHECK_OK:
            return line == 0 ? SC_ISO_OK : line == 1 ? SC_ISO_OK_NOTE : SC_MAX;
        case STICKCHECK_DIFFERENT:
            return line == 0 ? SC_ISO_BAD : line == 1 ? SC_ISO_BAD_NOTE : SC_MAX;
        default:
            return line == 0 ? SC_ISO_FAILED : SC_MAX;
    }
}

char isocheck_color(stickcheck_text id)
{
    switch (id)
    {
        case SC_ISO_BAD:
        case SC_ISO_DAMAGED:
        case SC_ISO_CHANGED:
        case SC_ISO_OTHER:
            return 'r';
        case SC_ISO_FAILED:
        case SC_ISO_NO_PART:
        case SC_ISO_NONE:
        case SC_ISO_STOPPED:
        case SC_ISO_READ:
        case SC_ISO_UNKNOWN:
        case SC_ISO_NOT_SAVED:
            return 'y';
        case SC_ISO_OK:
        case SC_ISO_FINE:
            return 'g';
        default:
            return 0;
    }
}

int isocheck_new_part(stickcheck_text id)
{
    return isocheck_color(id) || id == SC_ISO_SAVED;
}
#endif
