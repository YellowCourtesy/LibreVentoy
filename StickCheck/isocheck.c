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
 * checksum of its own, none is known or saved, and no checksum file is next to
 * it. No message may claim more.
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
#include <time.h>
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
#define MAX_NEAR_FILE (1024 * 1024)         /* a checksum file next to an ISO */
#define MAX_NEAR      64                    /* of them, for one ISO */
#define META_SIZE     8192                  /* squashfs: SQUASHFS_METADATA_SIZE */

typedef struct hash_ctx
{
    int sha;            /* 1: SHA-256, 0: MD5, 2: SHA-1 */
    u32 h[8];
    u64 len;
    u8 buf[64];
} hash_ctx;

typedef struct hash512_ctx
{
    u64 h[8];
    u64 len;
    u8 buf[128];
} hash512_ctx;

/* The checksums of a whole ISO, in hex. Empty if it was not needed. */
typedef struct iso_sums
{
    char md5[33];
    char sha1[41];
    char sha256[65];
    char sha512[129];
} iso_sums;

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
    int windows;        /* it can be a Windows ISO of Microsoft */
    int looked_inside;  /* something apart from the length was checked */

    const char *known;  /* the content of ISOCHECK_KNOWN, or NULL */
#ifndef ISOCHECK_GRUB
    const char *keys;   /* the content of ISOCHECK_KEYS, or NULL */
    const char *newer;  /* the content of ISOCHECK_NEWER, or NULL */
    const char *date;   /* of ISOCHECK_KNOWN, as day/month/year */
    char today[16];     /* as year-month-day */
    iso_list *beside;   /* all checksum files of the stick */
#endif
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

/* ---------- SHA-256 (FIPS 180-4), SHA-1 (RFC 3174) and MD5 (RFC 1321) ---------- */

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

static void sha1_block(u32 *h, const u8 *p)
{
    u32 w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], t;
    int i;

    for (i = 0; i < 16; i++, p += 4)
    {
        w[i] = ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
    }
    for (; i < 80; i++)
    {
        t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
        w[i] = ROL(t, 1);
    }
    for (i = 0; i < 80; i++)
    {
        t = ROL(a, 5) + e + w[i] + (i < 20 ? ((b & c) | (~b & d)) + 0x5a827999 : i < 40 ? (b ^ c ^ d) + 0x6ed9eba1 :
                                    i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8f1bbcdc : (b ^ c ^ d) + 0xca62c1d6);
        e = d;
        d = c;
        c = ROL(b, 30);
        b = a;
        a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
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
    static const u32 md5_h[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };    /* SHA-1 has the fifth one too */

    memset(c, 0, sizeof(hash_ctx));
    c->sha = sha;
    memcpy(c->h, sha == 1 ? sha_h : md5_h, sha == 1 ? sizeof(sha_h) : sizeof(md5_h));
}

static void hash_block(hash_ctx *c, const u8 *p)
{
    if (c->sha == 1)
    {
        sha_block(c->h, p);
    }
    else if (c->sha)
    {
        sha1_block(c->h, p);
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

/* out has 32 bytes for SHA-256, 20 for SHA-1 and 16 for MD5 */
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
    for (i = 0; i < (c->sha == 1 ? 32 : c->sha ? 20 : 16); i++)
    {
        out[i] = (u8)(c->h[i / 4] >> (c->sha ? 24 - 8 * (i % 4) : 8 * (i % 4)));
    }
}

/* ---------- SHA-512 (FIPS 180-4) ---------- */

static const u64 g_sha512_k[80] =
{
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
    0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
};

#define ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

static void sha512_block(u64 *h, const u8 *p)
{
    u64 w[80], s[8], t1, t2;
    int i;

    for (i = 0; i < 16; i++, p += 8)
    {
        w[i] = ((u64)p[0] << 56) | ((u64)p[1] << 48) | ((u64)p[2] << 40) | ((u64)p[3] << 32) |
               ((u64)p[4] << 24) | ((u64)p[5] << 16) | ((u64)p[6] << 8) | p[7];
    }
    for (; i < 80; i++)
    {
        w[i] = w[i - 16] + (ROR64(w[i - 15], 1) ^ ROR64(w[i - 15], 8) ^ (w[i - 15] >> 7)) +
               w[i - 7] + (ROR64(w[i - 2], 19) ^ ROR64(w[i - 2], 61) ^ (w[i - 2] >> 6));
    }
    memcpy(s, h, sizeof(s));
    for (i = 0; i < 80; i++)
    {
        t1 = s[7] + (ROR64(s[4], 14) ^ ROR64(s[4], 18) ^ ROR64(s[4], 41)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + g_sha512_k[i] + w[i];
        t2 = (ROR64(s[0], 28) ^ ROR64(s[0], 34) ^ ROR64(s[0], 39)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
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

static void hash512_init(hash512_ctx *c)
{
    static const u64 h[8] =
    {
        0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
        0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
    };

    memset(c, 0, sizeof(hash512_ctx));
    memcpy(c->h, h, sizeof(h));
}

static void hash512_add(hash512_ctx *c, const u8 *p, u32 n)
{
    u32 have = (u32)(c->len % 128), part;

    c->len += n;
    if (have)
    {
        part = n < 128 - have ? n : 128 - have;
        memcpy(c->buf + have, p, part);
        p += part;
        n -= part;
        if (have + part < 128)
        {
            return;
        }
        sha512_block(c->h, c->buf);
    }
    for (; n >= 128; p += 128, n -= 128)
    {
        sha512_block(c->h, p);
    }
    memcpy(c->buf, p, n);
}

/* out has 64 bytes */
static void hash512_end(hash512_ctx *c, u8 *out)
{
    static const u8 pad[128] = { 0x80 };
    u64 bits = c->len * 8;
    u8 len[16];
    int i;

    /* The length has 128 bits. No file needs the upper half. */
    hash512_add(c, pad, 1 + (u32)((239 - c->len % 128) % 128));
    for (i = 0; i < 16; i++)
    {
        len[i] = i < 8 ? 0 : (u8)(bits >> (120 - 8 * i));
    }
    hash512_add(c, len, 16);
    for (i = 0; i < 64; i++)
    {
        out[i] = (u8)(c->h[i / 8] >> (56 - 8 * (i % 8)));
    }
}

static void to_hex(char *out, const u8 *p, int n)
{
    static const char digit[] = "0123456789abcdef";
    int i;

    for (i = 0; i < n; i++)
    {
        out[i * 2] = digit[p[i] >> 4];
        out[i * 2 + 1] = digit[p[i] & 15];
    }
    out[n * 2] = 0;
}

/* How many hex digits there are, up to 129 */
static int hex_len(const char *p)
{
    int n = 0;

    while (n < 129 && ((*p >= '0' && *p <= '9') || (lower(*p) >= 'a' && lower(*p) <= 'f')))
    {
        n++;
        p++;
    }
    return n;
}

/* The checksum with this many hex digits, or NULL if it is not known */
static const char *sum_of_len(const iso_sums *sums, int len)
{
    const char *sum = len == 32 ? sums->md5 : len == 64 ? sums->sha256 : len == 128 ? sums->sha512 : "";

    return sum[0] ? sum : NULL;
}

/* 1 if the line begins with this checksum */
static int sum_is(const char *line, const char *sum)
{
    while (*sum && lower(*line) == *sum)
    {
        line++;
        sum++;
    }
    return *sum == 0;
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

/* If text is in name */
static int has_text(const char *name, const char *text)
{
    size_t i;

    for (; *name; name++)
    {
        for (i = 0; text[i] && lower(name[i]) == text[i]; i++)
        {
        }
        if (!text[i])
        {
            return 1;
        }
    }
    return 0;
}

/* Files like SHA256SUMS, sha256sum.txt, x.iso.sha512, Fedora-43-CHECKSUM or x.iso.DIGESTS */
static int is_sum_file(const char *name, u64 size)
{
    return size > 0 && size <= MAX_NEAR_FILE && !ends_with(name, ".gpg") && !ends_with(name, ".sign") && !ends_with(name, ".sig") &&
           !same_name(name, ISOCHECK_SUM_NAME) &&
           (has_text(name, "sha256") || has_text(name, "sha512") || has_text(name, "checksum") || has_text(name, "digests") ||
            has_text(name, "md5sum") || ends_with(name, ".md5"));
}

/* A file or folder of the stick was found. Returns the path of a folder that has to be searched, or NULL. */
static char *found_name(iso_list *list, iso_list *beside, const char *dir, const char *name, int is_dir, u64 size, long long mtime)
{
    size_t len = strlen(dir) + strlen(name) + 2;
    iso_entry *entry;
    char *path;

    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || len > MAX_PATH_LEN)
    {
        return NULL;
    }
    if (is_dir ? (same_name(name, "System Volume Information") || same_name(name, "$RECYCLE.BIN") || strncmp(name, ".Trash", 6) == 0) :
                 ((!ends_with(name, ".iso") && !(beside && is_sum_file(name, size))) || strncmp(name, "._", 2) == 0))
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
    list = ends_with(name, ".iso") ? list : beside;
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

/* Find the ISO files, and the checksum files if beside is not NULL. Links are not followed.
 * Returns 0 if the folder could be opened. */
static int find_isos(iso_list *list, iso_list *beside, const char *root, const char *dir, int depth)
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
        sub = found_name(list, beside, dir, name, (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0,
                         ((u64)data.nFileSizeHigh << 32) | data.nFileSizeLow, (long long)(time / 10000000) - 11644473600LL);
        if (sub && depth < MAX_DEPTH)
        {
            find_isos(list, beside, root, sub, depth + 1);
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
        sub = found_name(list, beside, dir, e->d_name, S_ISDIR(st.st_mode) ? 1 : 0, (u64)st.st_size, (long long)st.st_mtime);
        if (sub && depth < MAX_DEPTH)
        {
            find_isos(list, beside, root, sub, depth + 1);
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

static int field_has(const u8 *field, int len, const char *text)
{
    int i, n = (int)strlen(text);

    for (i = 0; i + n <= len; i++)
    {
        if (memcmp(field + i, text, n) == 0)
        {
            return 1;
        }
    }
    return 0;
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
            /* Microsoft's ISO files of Server 2012 R2 to 2025 and Windows 11 have both in the fields for the publisher and the program */
            s->windows = field_has(b + 8, 694, "MICROSOFT") || field_has(b + 8, 694, "CDIMAGE");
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

/* Read all of the ISO. Returns 0 if everything could be read. The checksums are complete then. md5 is for the one inside the ISO, and the others can be NULL. */
static int read_all(check_state *s, hash_ctx *md5, hash_ctx *sha, hash512_ctx *sha512, hash_ctx *whole_md5, hash_ctx *sha1)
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
        if (sha512)
        {
            hash512_add(sha512, f->buf, f->buf_len);
        }
        if (sha1)
        {
            hash_add(sha1, f->buf, f->buf_len);
        }
        if (whole_md5)
        {
            hash_add(whole_md5, f->buf, f->buf_len);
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

/* The first one that fits the checksum says the most. The KNOWN_OTHER ones are last, and there the last one says the most: known_find compares them. */
typedef enum
{
    KNOWN_NOT,          /* not in the list */
    KNOWN_SIGNED,       /* the checksum is in the list, and its signature was verified when the list was made */
    KNOWN_DEVELOPER,    /* the same, but it was the signature of a developer with a personal key */
    KNOWN_PUBLISHED,    /* the checksum is in the list, without a signature */
    KNOWN_COPY,         /* the same, but from a third party's copy of what the maker publishes */
    KNOWN_OTHER,        /* a file with this name is in the list, but with another checksum, without a signature */
    KNOWN_OTHER_DEVELOPER,  /* the same, and a developer signed that checksum with a personal key */
    KNOWN_OTHER_SIGNED  /* the same, and the distribution signed that checksum */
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

static const char *base_name(const char *path)
{
    const char *name = path;

    for (; *path; path++)
    {
        name = *path == '/' ? path + 1 : name;
    }
    return name;
}

static void copy_title(char *out, const char *title)
{
    int i;

    for (i = 0; title && i < 63 && title[i] && title[i] != '\n' && title[i] != '\r'; i++)
    {
        out[i] = title[i];
    }
    out[i] = 0;
}

/*
 * Look for a checksum. "= DISTRIBUTION" is a line in front of its files, and
 * each file is "CHECKSUM FLAG NAME". FLAG is S (signed), D (signed by a
 * developer with a personal key), U or t (from a copy of a third party, whose
 * names are not compared. Some of these only have a SHA-1), and a small letter if other files can
 * have the same name. Most are SHA-256. SHA-512 and
 * MD5 are there for the distributions that publish nothing else, and only
 * calculated for files with a name from the list, see known_needs. distro has
 * room for 64 bytes. by_sha1 gets 1 if the checksum that fits is a SHA-1.
 */
static known_state known_find(const char *list, const iso_sums *sums, const char *path, char *distro, int *by_sha1)
{
    const char *line, *next, *sum, *title = NULL, *found = NULL, *name = base_name(path);
    known_state state = KNOWN_NOT, now;
    int len;
    char flag;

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
        len = hex_len(line);
        sum = len == 40 && sums->sha1[0] ? sums->sha1 : sum_of_len(sums, len);
        if (!sum || line[len] != ' ' || !line[len + 1] || line[len + 2] != ' ')
        {
            continue;
        }
        flag = line[len + 1];
        if (sum_is(line, sum))
        {
            now = lower(flag) == 's' ? KNOWN_SIGNED : lower(flag) == 'd' ? KNOWN_DEVELOPER : lower(flag) == 't' ? KNOWN_COPY : KNOWN_PUBLISHED;
            if (state == KNOWN_NOT || now < state || state >= KNOWN_OTHER)
            {
                state = now;
                found = title;
                *by_sha1 = len == 40;
            }
            if (state == KNOWN_SIGNED)
            {
                break;
            }
        }
        else if ((flag == 'S' || flag == 'D' || flag == 'U') && (state == KNOWN_NOT || state >= KNOWN_OTHER))
        {
            now = flag == 'S' ? KNOWN_OTHER_SIGNED : flag == 'D' ? KNOWN_OTHER_DEVELOPER : KNOWN_OTHER;
            if (now > state && line_is(line + len + 3, name))
            {
                state = now;
                found = title;
            }
        }
    }
    copy_title(distro, found);
    return state;
}

/* Which checksums the list has for a file with this name, apart from SHA-256 */
static void known_needs(const char *list, const char *path, int *sha512, int *md5)
{
    const char *line, *next, *name = base_name(path);
    int len;

    for (line = list; line; line = next)
    {
        next = strchr(line, '\n');
        next = next ? next + 1 : NULL;
        len = hex_len(line);
        if ((len == 128 || len == 32) && line[len] == ' ' && line[len + 1] && line[len + 2] == ' ' && line_is(line + len + 3, name))
        {
            *(len == 128 ? sha512 : md5) = 1;
        }
    }
}

#ifndef ISOCHECK_GRUB
static char *package_read(const char *name)
{
    FILE *f = fopen(name, "rb");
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

/* The rest of the line, without its end */
static void copy_line(char *out, const char *line, int size)
{
    int i;

    for (i = 0; i < size - 1 && line[i] && line[i] != '\n' && line[i] != '\r'; i++)
    {
        out[i] = line[i];
    }
    out[i] = 0;
}

/*
 * Say if the list has a newer file of the same kind, and until when this version
 * has updates. The checksum decides what file it is, and not its name.
 * ISOCHECK_NEWER has blocks: "> NEWER FILES", "! YEAR-MONTH-DAY", and then the
 * names for which that is true.
 */
static void newer_say(check_state *s, const iso_sums *sums)
{
    const char *line, *next, *p, *after, *sum, *files, *until;
    char name[256], text[512];
    int len;

    for (line = s->newer ? s->known : NULL; line; line = next)
    {
        next = strchr(line, '\n');
        next = next ? next + 1 : NULL;
        len = hex_len(line);
        sum = sum_of_len(sums, len);
        if (!sum || !sum_is(line, sum) || line[len] != ' ' || !line[len + 1] || line[len + 2] != ' ')
        {
            continue;
        }
        copy_line(name, line + len + 3, sizeof(name));
        files = until = "";
        for (p = s->newer; p; p = after)
        {
            after = strchr(p, '\n');
            after = after ? after + 1 : NULL;
            if (p[0] == '>' && p[1] == ' ')
            {
                files = p + 2;
                until = "";
            }
            else if (p[0] == '!' && p[1] == ' ')
            {
                until = p + 2;
            }
            else if (line_is(p, name))
            {
                copy_line(text, files, sizeof(text));
                say(s, text[0] ? SC_ISO_NEWER : SC_ISO_NEWEST, text[0] ? text : s->date);
                copy_line(text, until, 11);
                if (strlen(text) == 10)
                {
                    sprintf(name, "%.2s/%.2s/%.4s", text + 8, text + 5, text);
                    say(s, strcmp(text, s->today) < 0 ? SC_ISO_EOL : SC_ISO_SUPPORT, name);
                }
                return;
            }
        }
    }
}

#include "pgpcheck.c"

/* ---------- The checksum files next to an ISO ---------- */

typedef enum
{
    NEAR_NOT,           /* no checksum file says something about this ISO */
    NEAR_FITS,          /* one has its checksum, but no signature that this knows confirms that file */
    NEAR_DIFFERENT,     /* one has another checksum for its name */
    NEAR_FORGED,        /* the signature of one that has its name or checksum is wrong */
    NEAR_SIGNED_OTHER,  /* one that is signed has another checksum for its name */
    NEAR_SIGNED         /* one that is signed has its checksum */
} near_state;           /* a higher one counts more */

typedef struct near_file
{
    const char *path;
    char *text;
    char *sig;
    const char *data;   /* the part of text or sig that counts */
    u32 len;
    pgp_state state;
    char distro[64];
} near_file;

static char *near_read(const char *root, const char *path, u32 *len)
{
    iso_file f;
    char *text = NULL;

    if (file_open(&f, root, path) == 0 && f.size > 0 && f.size <= MAX_NEAR_FILE)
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
            *len = (u32)f.size;
        }
    }
    file_close(&f);
    return text;
}

/*
 * One line of a checksum file: "CHECKSUM  NAME", "CHECKSUM *NAME", "SHA256
 * (NAME) = CHECKSUM", or only the checksum. Returns how many hex digits it has,
 * or 0. *name is NULL if there is no name, and has no 0 at its end.
 */
static int near_line(const char *line, const char *end, const char **sum, const char **name, int *name_len)
{
    const char *p, *a, *b;
    int len;

    while (end > line && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
    {
        end--;
    }
    while (line < end && (*line == ' ' || *line == '\t'))
    {
        line++;
    }
    len = hex_len(line);
    a = b = NULL;
    if ((len == 32 || len == 64 || len == 128) && (line + len == end || line[len] == ' ' || line[len] == '\t'))
    {
        *sum = line;
        for (p = line + len; p < end && (*p == ' ' || *p == '\t'); p++)
        {
        }
        if (p < end && *p == '*')
        {
            p++;
        }
        a = p;
        b = end;
    }
    else
    {
        for (p = line; p < end && *p != '('; p++)
        {
        }
        for (a = p + 1, b = end; b > a && b[-1] != '='; b--)
        {
        }
        if (p >= end || b <= a)
        {
            return 0;
        }
        for (p = b; p < end && *p == ' '; p++)
        {
        }
        len = hex_len(p);
        if ((len != 32 && len != 64 && len != 128) || p + len != end)
        {
            return 0;
        }
        *sum = p;
        for (b--; b > a && *b != ')'; b--)
        {
        }
    }
    for (p = a; p < b; p++)
    {
        if (*p == '/' || *p == '\\')
        {
            a = p + 1;
        }
    }
    *name = a < b ? a : NULL;
    *name_len = (int)(b - a);
    return len;
}

static int near_name_is(const char *name, int len, const char *want)
{
    int i;

    for (i = 0; i < len && want[i] && lower(name[i]) == lower(want[i]); i++)
    {
    }
    return i == len && !want[i];
}

/* What one file says about the ISO. The longest kind of checksum counts, because it is the best. */
static near_state near_compare(const near_file *beside, const iso_sums *sums, const char *iso)
{
    const char *line, *next, *stop = beside->data + beside->len, *sum, *name, *own;
    int len, name_len, fits = 0, differs = 0;

    for (line = beside->data; line < stop; line = next + 1)
    {
        next = (const char *)memchr(line, '\n', stop - line);
        next = next ? next : stop;
        len = near_line(line, next, &sum, &name, &name_len);
        own = len ? sum_of_len(sums, len) : NULL;
        if (!own)
        {
            continue;
        }
        if (sum_is(sum, own))
        {
            fits = len > fits ? len : fits;
        }
        /* Only a checksum: it is for this ISO if the file has its name, like "x.iso.sha256". */
        else if (name ? near_name_is(name, name_len, iso) : has_text(beside->path, ".iso"))
        {
            differs = len > differs ? len : differs;
        }
    }
    if (!fits && !differs)
    {
        return NEAR_NOT;
    }
    if (beside->state == PGP_BAD)
    {
        return NEAR_FORGED;
    }
    if (fits >= differs)
    {
        return beside->state == PGP_GOOD ? NEAR_SIGNED : NEAR_FITS;
    }
    return beside->state == PGP_GOOD ? NEAR_SIGNED_OTHER : NEAR_DIFFERENT;
}

/* If this checksum file can say something about this ISO: it is in the same folder, and not for another ISO. */
static int near_belongs(const char *path, const char *iso)
{
    const char *name = base_name(path), *iso_name = base_name(iso);
    size_t i;

    if (name - path != iso_name - iso || strncmp(path, iso, name - path))
    {
        return 0;
    }
    if (!has_text(name, ".iso"))
    {
        return 1;
    }
    for (i = 0; iso_name[i] && lower(name[i]) == lower(iso_name[i]); i++)
    {
    }
    return !iso_name[i];
}

/* Read the checksum files for this ISO and check their signatures. Returns how many. */
static int near_load(check_state *s, const char *root, const char *iso, near_file *beside, int *sha512, int *md5)
{
    static const char *const ends[] = { ".gpg", ".sign", ".asc", ".sig" };
    char path[MAX_PATH_LEN + 8];
    const char *line, *next, *sum, *name;
    char *dot;
    near_file *n;
    int i, k, len, name_len, count = 0;
    u32 sig_len = 0;

    for (i = 0; s->beside && i < s->beside->count && count < MAX_NEAR; i++)
    {
        n = beside + count;
        n->path = s->beside->entry[i].path;
        if (!near_belongs(n->path, iso) || !(n->text = near_read(root, n->path, &n->len)))
        {
            continue;
        }
        count++;
        n->data = n->text;
        if (s->keys)
        {
            n->state = pgp_check(&n->data, &n->len, n->text, n->len, s->keys, n->distro, NULL);
        }
        /* "SHA256SUMS.gpg", and "sha256sum.gpg" for "sha256sum.txt" */
        for (k = 0; s->keys && k < 8 && n->state == PGP_NONE && n->data == n->text; k++)
        {
            strcpy(path, n->path);
            dot = strrchr(path, '.');
            if (k >= 4)
            {
                if (!dot || strchr(dot, '/') || ends_with(path, ".iso"))
                {
                    break;
                }
                *dot = 0;
                /* "x.iso.sig" is the signature of the ISO and not of "x.iso.sha256" */
                if (ends_with(path, ".iso"))
                {
                    break;
                }
            }
            strcat(path, ends[k % 4]);
            if (same_name(path, n->path))
            {
                continue;
            }
            free(n->sig);
            n->sig = near_read(root, path, &sig_len);
            if (n->sig)
            {
                n->state = pgp_check(&n->data, &n->len, n->sig, sig_len, s->keys, n->distro, NULL);
            }
        }
        for (line = n->data; line < n->data + n->len; line = next + 1)
        {
            next = (const char *)memchr(line, '\n', n->data + n->len - line);
            next = next ? next : n->data + n->len;
            len = near_line(line, next, &sum, &name, &name_len);
            if (len == 128 || len == 32)
            {
                *(len == 128 ? sha512 : md5) = 1;
            }
        }
    }
    return count;
}

/*
 * The signature of the ISO file itself, such as "x.iso.sig". Returns its text, or
 * NULL if there is none. path has room for MAX_PATH_LEN + 8 bytes. The first one
 * with a known key counts, else the first one.
 */
static char *own_load(check_state *s, const char *root, const char *iso, char *path, u32 *len, int *sha512)
{
    static const char *const ends[] = { ".sig", ".asc", ".gpg", ".sign" };
    char *text = NULL;
    int i;

    for (i = 0; s->keys && i < 4 && !text; i++)
    {
        strcpy(path, iso);
        strcat(path, ends[i]);
        text = near_read(root, path, len);
        if (text)
        {
            pgp_iso need = { NULL, NULL, 0 };
            char distro[64];

            pgp_check(NULL, NULL, text, *len, s->keys, distro, &need);
            *sha512 |= need.need512;
        }
    }
    return text;
}

static void near_free(near_file *beside, int count)
{
    while (count-- > 0)
    {
        free(beside[count].text);
        free(beside[count].sig);
    }
    free(beside);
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
    char distro[64];
    known_state known = KNOWN_NOT;
    int i, rc = 0, sums = 0, sums_bad = 0;
    u64 length, before = s->done;
    int need512 = 0, need_md5 = 0, need_sha1 = 0, by_sha1 = 0;
    u8 sum[64];
    hash_ctx sha, md5, whole_md5, sha1;
    hash512_ctx sha512;
    iso_sums own;
    stickcheck_text level;
#ifndef ISOCHECK_GRUB
    near_file *beside = NULL;
    const near_file *best = NULL;
    near_state state, near_best = NEAR_NOT;
    int near_count = 0;
    char *own_sig = NULL, own_path[MAX_PATH_LEN + 8], own_distro[64];
    u32 own_len = 0;
    pgp_state own_state = PGP_NONE;
#endif

    memset(&own, 0, sizeof(own));
    s->inner = (inner_file *)calloc(MAX_INNER, sizeof(inner_file));
    s->inner_count = 0;
    s->dir_sectors = 0;
    s->pvd = 0;
    s->has_iso_md5 = 0;
    s->looked_inside = 0;
    s->windows = 0;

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
        hash_init(&whole_md5, 0);
        hash_init(&sha1, 2);
        hash512_init(&sha512);
        known_needs(s->known, iso->path, &need512, &need_md5);
#ifndef ISOCHECK_GRUB
        /* The list only has SHA-1 for old files of Windows, and the menu does not have those. */
        need_sha1 = s->known && (s->windows || !s->pvd || has_text(base_name(iso->path), "win"));
        beside = (near_file *)calloc(MAX_NEAR, sizeof(near_file));
        near_count = beside ? near_load(s, root, iso->path, beside, &need512, &need_md5) : 0;
        own_sig = own_load(s, root, iso->path, own_path, &own_len, &need512);
#endif
        if (read_all(s, &md5, &sha, need512 ? &sha512 : NULL, need_md5 ? &whole_md5 : NULL, need_sha1 ? &sha1 : NULL))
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

#ifndef ISOCHECK_GRUB
        if (own_sig)
        {
            pgp_iso whole = { &sha, need512 ? &sha512 : NULL, 0 };

            own_state = pgp_check(NULL, NULL, own_sig, own_len, s->keys, own_distro, &whole);
        }
#endif
        hash_end(&sha, sum);
        to_hex(iso->sha, sum, 32);
        strcpy(own.sha256, iso->sha);
        if (need512)
        {
            hash512_end(&sha512, sum);
            to_hex(own.sha512, sum, 64);
        }
        if (need_md5)
        {
            hash_end(&whole_md5, sum);
            to_hex(own.md5, sum, 16);
        }
        if (need_sha1)
        {
            hash_end(&sha1, sum);
            to_hex(own.sha1, sum, 20);
        }

        /* A published checksum says more than the one of the last check, which may be of another file. */
        known = known_find(s->known, &own, iso->path, distro, &by_sha1);
#ifndef ISOCHECK_GRUB
        /* What the package knows counts more than an old file next to the ISO. But a new signed one can know more. */
        for (i = 0; i < near_count && (known == KNOWN_NOT || known >= KNOWN_OTHER); i++)
        {
            state = near_compare(beside + i, &own, base_name(iso->path));
            if (state > near_best)
            {
                near_best = state;
                best = beside + i;
            }
        }
        if (own_state == PGP_GOOD)
        {
            /* It covers each byte of this file, so nothing else can say more. */
            known = KNOWN_NOT;
        }
        else if (own_state == PGP_BAD && known != KNOWN_SIGNED && near_best != NEAR_SIGNED)
        {
            say(s, SC_ISO_FILE_FORGED, iso->path);
            say(s, SC_ISO_FILE_FORGED_NOTE, base_name(own_path));
            say(s, SC_ISO_SHA, iso->sha);
            iso->sha[0] = 0;
            rc = 1;
            goto end;
        }
        else if (near_best == NEAR_SIGNED)
        {
            known = KNOWN_NOT;
        }
        else if (near_best == NEAR_SIGNED_OTHER && known == KNOWN_NOT)
        {
            known = KNOWN_OTHER_SIGNED;
            strcpy(distro, best->distro);
        }
        else if (known == KNOWN_NOT && (near_best == NEAR_DIFFERENT || near_best == NEAR_FORGED))
        {
            say(s, near_best == NEAR_FORGED ? SC_ISO_FORGED : SC_ISO_NEAR_OTHER, iso->path);
            say(s, near_best == NEAR_FORGED ? SC_ISO_FORGED_NOTE : SC_ISO_NEAR_OTHER_NOTE, base_name(best->path));
            say(s, SC_ISO_SHA, iso->sha);
            iso->sha[0] = 0;
            rc = 1;
            goto end;
        }
#endif
        if (known >= KNOWN_OTHER)
        {
            say(s, SC_ISO_OTHER, iso->path);
            say(s, SC_ISO_OTHER_NOTE, distro);
            say(s, known == KNOWN_OTHER_SIGNED ? SC_ISO_OTHER_SIGNED : known == KNOWN_OTHER_DEVELOPER ? SC_ISO_OTHER_DEVELOPER : SC_ISO_OTHER_UNSIGNED, "");
            say(s, SC_ISO_SHA, iso->sha);
            iso->sha[0] = 0;
            rc = 1;
            goto end;
        }

        /* Another size or time means that the user replaced the file. The menu does not know the time. */
#ifdef ISOCHECK_GRUB
        if (known == KNOWN_NOT && saved && !same_name(saved->sha, iso->sha))
#else
        if (known == KNOWN_NOT && near_best == NEAR_NOT && own_state != PGP_GOOD && saved && saved->size == iso->size && same_time(saved->mtime, iso->mtime) && !same_name(saved->sha, iso->sha))
#endif
        {
            say(s, SC_ISO_CHANGED, iso->path);
            say(s, SC_ISO_SHA, iso->sha);
            iso->sha[0] = 0;
            rc = 1;
            goto end;
        }
    }

    level = SC_ISO_FINE;
#ifndef ISOCHECK_GRUB
    if (s->full)
    {
        level = own_state == PGP_GOOD || near_best == NEAR_SIGNED || known == KNOWN_SIGNED ? SC_ISO_IS_ORIGINAL :
                known == KNOWN_DEVELOPER ? SC_ISO_IS_DEVELOPER : known == KNOWN_PUBLISHED ? SC_ISO_IS_PUBLISHED : known == KNOWN_COPY ? SC_ISO_IS_COPY : SC_ISO_IS_UNKNOWN;
    }
#endif
    if (length == 0 && (level == SC_ISO_FINE || level == SC_ISO_IS_UNKNOWN))
    {
        say(s, SC_ISO_UNKNOWN, iso->path);
        rc = 2;
    }
    else
    {
        say(s, level, iso->path);
        if (sums)
        {
            say(s, SC_ISO_SUMS_FIT, "");
        }
        else if (length && !s->looked_inside)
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
#ifndef ISOCHECK_GRUB
        if (own_sig && own_state != PGP_GOOD)
        {
            say(s, own_state == PGP_BAD ? SC_ISO_FILE_WRONG : SC_ISO_FILE_UNKNOWN, base_name(own_path));
        }
        if (own_state == PGP_GOOD)
        {
            say(s, SC_ISO_FILE_SIGNED, own_distro);
        }
        else if (near_best == NEAR_SIGNED)
        {
            say(s, SC_ISO_NEAR_SIGNED, best->distro);
        }
        else if (near_best == NEAR_FITS)
        {
            say(s, SC_ISO_NEAR_FITS, base_name(best->path));
        }
        else
#endif
        if (s->known)
        {
            say(s, known == KNOWN_SIGNED ? SC_ISO_ORIGINAL : known == KNOWN_DEVELOPER ? SC_ISO_DEVELOPER : known == KNOWN_PUBLISHED ? SC_ISO_PUBLISHED : known == KNOWN_COPY ? SC_ISO_COPY : SC_ISO_NOT_LISTED, distro);
            if (by_sha1 && known == KNOWN_COPY)
            {
                say(s, SC_ISO_SHA1, own.sha1);
            }
        }
#ifndef ISOCHECK_GRUB
        newer_say(s, &own);
#endif
        say(s, SC_ISO_SHA, iso->sha);
    }

end:
#ifndef ISOCHECK_GRUB
    near_free(beside, near_count);
    free(own_sig);
#endif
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
/*
 * The lines about the ISO files are kept until the end, to show the worst first:
 * red, grey, red-orange, orange, yellow, green, see isocheck_color.
 */
#define LEVELS 6

typedef struct report_line
{
    stickcheck_text id;
    int part;           /* number of the ISO file */
    int level;          /* the same for all lines of a part */
    char *arg;
} report_line;

typedef struct report
{
    report_line *line;
    int count;
    int max;
    int part;
    int files[LEVELS];
    stickcheck_print_pf print;      /* where it goes in the end */
    isocheck_progress_pf progress;
    void *ctx;
} report;

static int report_level(stickcheck_text id)
{
    switch (isocheck_color(id))
    {
        case 'r': return 0;
        case 't': return 2;
        case 'o': return 3;
        case 'y': return 4;
        case 'g': return 5;
        default: return 1;
    }
}

/* The first line about an ISO file says its level. */
static void report_print(void *ctx, stickcheck_text id, const char *arg)
{
    report *r = (report *)ctx;
    report_line *line;
    int first = r->count == 0 || r->line[r->count - 1].part != r->part;

    if (r->count == r->max)
    {
        line = (report_line *)realloc(r->line, (r->max + 256) * sizeof(report_line));
        if (!line)
        {
            r->print(r->ctx, id, arg);      /* in the wrong place, but not lost */
            return;
        }
        r->line = line;
        r->max += 256;
    }
    line = r->line + r->count;
    line->arg = (char *)malloc(strlen(arg) + 1);
    if (!line->arg)
    {
        r->print(r->ctx, id, arg);
        return;
    }
    strcpy(line->arg, arg);
    line->id = id;
    line->part = r->part;
    line->level = first ? report_level(id) : r->line[r->count - 1].level;
    if (first)
    {
        r->files[line->level]++;
    }
    r->count++;
}

static int report_progress(void *ctx, int percent)
{
    report *r = (report *)ctx;

    return r->progress ? r->progress(r->ctx, percent) : 0;
}

static void report_end(report *r, int full)
{
    static const stickcheck_text name[LEVELS] = { SC_ISO_COUNT_BAD, SC_ISO_COUNT_UNKNOWN, SC_ISO_COUNT_COPY, SC_ISO_COUNT_PUBLISHED, SC_ISO_COUNT_DEVELOPER, SC_ISO_COUNT_ORIGINAL };
    char number[16];
    int i, level;

    /* The quick check does not look where a file is from. */
    for (level = 0; full && level < LEVELS; level++)
    {
        sprintf(number, "%d", r->files[level]);
        r->print(r->ctx, name[level], number);
    }
    for (level = 0; level < LEVELS; level++)
    {
        for (i = 0; i < r->count; i++)
        {
            if (r->line[i].level == level)
            {
                r->print(r->ctx, r->line[i].id, r->line[i].arg);
            }
        }
    }
    for (i = 0; i < r->count; i++)
    {
        free(r->line[i].arg);
    }
    free(r->line);
}

/* The date of this computer, but not before the one of the list, in case its clock is wrong. */
static void today_set(char *today, const char *list_date)
{
    time_t now = time(NULL);
    struct tm *t = gmtime(&now);
    char list[16] = "";

    if (strlen(list_date) == 10)
    {
        sprintf(list, "%.4s-%.2s-%.2s", list_date + 6, list_date + 3, list_date);
    }
    if (!t || t->tm_year < 0 || t->tm_year > 8000 || strftime(today, 16, "%Y-%m-%d", t) == 0 || strcmp(today, list) < 0)
    {
        strcpy(today, list);
    }
}

int isocheck(const char *root, int full, stickcheck_print_pf print, isocheck_progress_pf progress, void *ctx)
{
    int i, rc, bad = 0;
    char *known = NULL, *keys = NULL, *newer = NULL, date[16];
    iso_list isos, saved, beside;
    iso_entry *entry, *old;
    check_state s;
    report lines;

    memset(&isos, 0, sizeof(isos));
    memset(&saved, 0, sizeof(saved));
    memset(&beside, 0, sizeof(beside));
    memset(&s, 0, sizeof(s));
    memset(&lines, 0, sizeof(lines));
    lines.print = print;
    lines.progress = progress;
    lines.ctx = ctx;
    s.print = report_print;
    s.progress = report_progress;
    s.ctx = &lines;
    s.full = full;

    if (find_isos(&isos, full ? &beside : NULL, root, "", 0))
    {
        print(ctx, SC_ISO_NO_PART, "");
        list_free(&isos);
        list_free(&beside);
        return STICKCHECK_FAILED;
    }
    if (isos.count == 0)
    {
        print(ctx, SC_ISO_NONE, "");
        list_free(&isos);
        list_free(&beside);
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
        known = package_read(ISOCHECK_KNOWN);
        keys = package_read(ISOCHECK_KEYS);
        s.known = known;
        newer = package_read(ISOCHECK_NEWER);
        isocheck_list_date(date);
        s.keys = keys;
        s.newer = newer;
        s.date = date;
        today_set(s.today, date);
        s.beside = &beside;
    }

    for (i = 0; i < isos.count && !s.stop; i++)
    {
        entry = isos.entry + i;
        old = list_find(&saved, entry->path);
        lines.part = i;
        rc = check_iso(&s, root, entry, old);
        bad += rc == 1;
    }
    report_end(&lines, full);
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
    list_free(&beside);
    free(known);
    free(keys);
    free(newer);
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
        case SC_ISO_NEAR_OTHER:
        case SC_ISO_FORGED:
        case SC_ISO_FILE_FORGED:
        case SC_ISO_READ:
        case SC_ISO_NOT_SAVED:
        case SC_ISO_COUNT_BAD:
            return 'r';
        case SC_ISO_FAILED:
        case SC_ISO_NO_PART:
        case SC_ISO_NONE:
        case SC_ISO_STOPPED:
        case SC_ISO_UNKNOWN:
        case SC_ISO_FINE:
        case SC_ISO_IS_UNKNOWN:
        case SC_ISO_COUNT_UNKNOWN:
            return 'n';
        case SC_ISO_IS_PUBLISHED:
        case SC_ISO_COUNT_PUBLISHED:
        case SC_ISO_EOL:
            return 'o';
        case SC_ISO_IS_COPY:
        case SC_ISO_COUNT_COPY:
            return 't';
        case SC_ISO_IS_DEVELOPER:
        case SC_ISO_COUNT_DEVELOPER:
            return 'y';
        case SC_ISO_IS_ORIGINAL:
        case SC_ISO_COUNT_ORIGINAL:
            return 'g';
        default:
            return 0;
    }
}

int isocheck_new_part(stickcheck_text id)
{
    switch (id)
    {
        case SC_ISO_SAVED:
        case SC_ISO_OK:
            return 1;
        case SC_ISO_EOL:
        case SC_ISO_COUNT_UNKNOWN:
        case SC_ISO_COUNT_COPY:
        case SC_ISO_COUNT_PUBLISHED:
        case SC_ISO_COUNT_DEVELOPER:
        case SC_ISO_COUNT_ORIGINAL:
            return 0;
        default:
            return isocheck_color(id) != 0;
    }
}
#endif
