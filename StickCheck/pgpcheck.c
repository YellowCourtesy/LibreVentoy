/******************************************************************************
 * pgpcheck.c ---- check the OpenPGP signature of a checksum file or an ISO file
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * isocheck.c includes this file, because it uses its hashes.
 *
 * It only does what the files of distributions need: RSA (RFC 8017,
 * RSASSA-PKCS1-v1_5) and Ed25519 (RFC 8032) with SHA-256 or SHA-512, in
 * signatures of version 3 and 4 (RFC 4880, and algorithm 22 of RFC 9580). The keys come from ISOCHECK_KEYS in this package, never from the
 * stick. So all it reads from the stick is the signature, and everything in
 * that may have been made to attack this program: each length is compared with
 * what is left before it is used.
 *
 * Nothing here is secret, so it does not matter how long a calculation takes.
 */
#define PGP_MAX_LIMBS   128             /* 4096 bits */
#define PGP_MIN_BITS    2048
#define PGP_MAX_SIG     (64 * 1024)
#define PGP_MAX_PACKETS 32

#include "ed25519.c"

typedef enum
{
    PGP_NONE,       /* no signature that this knows, or not from one of the keys */
    PGP_GOOD,
    PGP_BAD         /* one of the keys should have made it, but it does not fit */
} pgp_state;

/* For the signature of a whole ISO file, which is not in memory */
typedef struct pgp_iso
{
    const hash_ctx *h256;       /* after the last byte of the file, before hash_end. NULL: only find out what is needed */
    const hash512_ctx *h512;
    int need512;                /* set to 1 if a signature with one of the keys uses SHA-512 */
} pgp_iso;

/* ---------- RSA ---------- */

/* a >= b */
static int big_not_less(const u32 *a, const u32 *b, int k)
{
    while (--k >= 0)
    {
        if (a[k] != b[k])
        {
            return a[k] > b[k];
        }
    }
    return 1;
}

static void big_sub(u32 *a, const u32 *b, int k)
{
    u64 borrow = 0, t;
    int i;

    for (i = 0; i < k; i++)
    {
        t = (u64)a[i] - b[i] - borrow;
        a[i] = (u32)t;
        borrow = (t >> 32) & 1;
    }
}

/* out = a * b / 2^(32 k) mod n (Montgomery). a and b are less than n. */
static void mont_mul(u32 *out, const u32 *a, const u32 *b, const u32 *n, u32 n0, int k)
{
    u32 t[PGP_MAX_LIMBS + 2], m;
    u64 c;
    int i, j;

    memset(t, 0, sizeof(t));
    for (i = 0; i < k; i++)
    {
        c = 0;
        for (j = 0; j < k; j++)
        {
            c += (u64)a[j] * b[i] + t[j];
            t[j] = (u32)c;
            c >>= 32;
        }
        c += t[k];
        t[k] = (u32)c;
        t[k + 1] = (u32)(c >> 32);

        m = t[0] * n0;
        c = ((u64)m * n[0] + t[0]) >> 32;
        for (j = 1; j < k; j++)
        {
            c += (u64)m * n[j] + t[j];
            t[j - 1] = (u32)c;
            c >>= 32;
        }
        c += t[k];
        t[k - 1] = (u32)c;
        t[k] = t[k + 1] + (u32)(c >> 32);
    }
    if (t[k] || big_not_less(t, n, k))
    {
        big_sub(t, n, k);
    }
    memcpy(out, t, k * sizeof(u32));
}

/* big-endian bytes to words with the lowest first */
static void big_load(u32 *out, const u8 *p, int len, int k)
{
    int i;

    memset(out, 0, k * sizeof(u32));
    for (i = 0; i < len; i++)
    {
        out[i / 4] |= (u32)p[len - 1 - i] << (8 * (i % 4));
    }
}

/*
 * em = sig ^ e mod n. n has len bytes, a multiple of 4, and no 0 in front. sig
 * has sig_len bytes, up to len. Returns 0 if the numbers can be used.
 */
static int rsa_public(u8 *em, const u8 *sig, int sig_len, const u8 *mod, int len, u32 e)
{
    u32 n[PGP_MAX_LIMBS], s[PGP_MAX_LIMBS], r[PGP_MAX_LIMBS], one[PGP_MAX_LIMBS], n0 = 1;
    int i, k = len / 4, top, carry;

    if (len % 4 || k < PGP_MIN_BITS / 32 || k > PGP_MAX_LIMBS || sig_len < 1 || sig_len > len ||
        !(mod[0] & 0x80) || !(mod[len - 1] & 1) || e < 3 || !(e & 1))
    {
        return 1;
    }
    big_load(n, mod, len, k);
    big_load(s, sig, sig_len, k);
    if (big_not_less(s, n, k))
    {
        return 1;
    }

    /* n0 = -1 / n mod 2^32: each step doubles the bits that are right */
    for (i = 0; i < 5; i++)
    {
        n0 *= 2 - n[0] * n0;
    }
    n0 = 0 - n0;

    /* s * 2^(32 k) mod n, by doubling */
    for (i = 0; i < 32 * k; i++)
    {
        int j;

        for (carry = 0, j = 0; j < k; j++)
        {
            top = (int)(s[j] >> 31);
            s[j] = (s[j] << 1) | (u32)carry;
            carry = top;
        }
        if (carry || big_not_less(s, n, k))
        {
            big_sub(s, n, k);
        }
    }

    memcpy(r, s, k * sizeof(u32));
    for (i = 31; !(e >> i); i--)
    {
    }
    while (--i >= 0)
    {
        mont_mul(r, r, r, n, n0, k);
        if ((e >> i) & 1)
        {
            mont_mul(r, r, s, n, n0, k);
        }
    }
    memset(one, 0, sizeof(one));
    one[0] = 1;
    mont_mul(r, r, one, n, n0, k);
    for (i = 0; i < len; i++)
    {
        em[len - 1 - i] = (u8)(r[i / 4] >> (8 * (i % 4)));
    }
    return 0;
}

/* 1 if this is the signature of the hash. bits512: SHA-512, else SHA-256. */
static int rsa_fits(const u8 *sig, int sig_len, const u8 *mod, int len, u32 e, const u8 *hash, int bits512)
{
    /* DigestInfo from RFC 8017, section 9.2 */
    static const u8 info256[19] = { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
    static const u8 info512[19] = { 0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40 };
    u8 em[PGP_MAX_LIMBS * 4], want[PGP_MAX_LIMBS * 4];
    int size = bits512 ? 64 : 32;

    if (rsa_public(em, sig, sig_len, mod, len, e))
    {
        return 0;
    }
    /* Build all of what has to be there and compare all of it, so that nothing can hide in the padding. */
    memset(want, 0xff, len);
    want[0] = 0;
    want[1] = 1;
    want[len - size - 20] = 0;
    memcpy(want + len - size - 19, bits512 ? info512 : info256, 19);
    memcpy(want + len - size, hash, size);
    return memcmp(em, want, len) == 0;
}

/* ---------- The keys ---------- */

/*
 * ISOCHECK_KEYS has "= DISTRIBUTION" in front of the keys of each one, and
 * "KEYID EXPONENT MODULUS" in hex for each key. build/iso-keys.py makes it.
 * An Ed25519 key has the exponent 0 and its 32 bytes as the modulus.
 * Returns the bytes of the modulus, or 0. pos is where to go on, for a second
 * key with the same ID.
 */
static int key_find(const char **pos, const char **title, const u8 *id, u8 *mod, u32 *e)
{
    const char *line, *p, *next;
    u8 bytes[8];
    int len;

    for (line = *pos; line && *line; line = next)
    {
        next = strchr(line, '\n');
        next = next ? next + 1 : NULL;
        if (line[0] == '=' && line[1] == ' ')
        {
            *title = line + 2;
            continue;
        }
        if (!*title || from_hex(bytes, line, 8) || line[16] != ' ' || memcmp(bytes, id, 8) || from_hex(bytes, line + 17, 4) || line[25] != ' ')
        {
            continue;
        }
        *e = ((u32)bytes[0] << 24) | ((u32)bytes[1] << 16) | ((u32)bytes[2] << 8) | bytes[3];
        p = line + 26;
        for (len = 0; p[len] && p[len] != '\n' && p[len] != '\r'; len++)
        {
        }
        if ((*e == 0 ? len == 64 : len % 8 == 0 && len >= PGP_MIN_BITS / 4 && len <= PGP_MAX_LIMBS * 8) && from_hex(mod, p, len / 2) == 0)
        {
            *pos = next;
            return len / 2;
        }
    }
    *pos = NULL;
    return 0;
}

/* ---------- The signature ---------- */

/* The first line that begins with this text, or NULL */
static const char *line_with(const char *text, const char *begin)
{
    const char *p = text;

    while ((p = strstr(p, begin)) != NULL)
    {
        if (p == text || p[-1] == '\n')
        {
            return p;
        }
        p++;
    }
    return NULL;
}

/* Base64 between the armor lines to bytes. Returns how many. out has room for max. */
static u32 armor_read(const char *text, u8 *out, u32 max)
{
    const char *p = line_with(text, "-----BEGIN PGP SIGNATURE-----"), *line;
    u32 n = 0, bits = 0, have = 0, v;

    /* the headers end with an empty line */
    for (p = p ? strchr(p, '\n') : NULL; p; p = strchr(p, '\n'))
    {
        line = ++p;
        while (*line == ' ' || *line == '\t' || *line == '\r')
        {
            line++;
        }
        if (*line == '\n')
        {
            p = line + 1;
            break;
        }
    }
    for (; p && *p && *p != '=' && *p != '-'; p++)
    {
        if (*p >= 'A' && *p <= 'Z') v = (u32)(*p - 'A');
        else if (*p >= 'a' && *p <= 'z') v = (u32)(*p - 'a' + 26);
        else if (*p >= '0' && *p <= '9') v = (u32)(*p - '0' + 52);
        else if (*p == '+') v = 62;
        else if (*p == '/') v = 63;
        else continue;
        bits = ((bits << 6) | v) & 0xffffff;
        have += 6;
        if (have >= 8)
        {
            have -= 8;
            if (n >= max)
            {
                return 0;
            }
            out[n++] = (u8)(bits >> have);
        }
    }
    return n;
}

/* The issuer in subpackets of a signature: type 16, or the end of type 33 */
static void issuer_find(const u8 *p, u32 len, u8 *id, int *found)
{
    u32 n;

    while (len > 0)
    {
        n = *p++;
        len--;
        if (n >= 192 && n < 255)
        {
            if (len < 1)
            {
                return;
            }
            n = ((n - 192) << 8) + *p++ + 192;
            len--;
        }
        else if (n == 255)
        {
            if (len < 4)
            {
                return;
            }
            n = ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
            p += 4;
            len -= 4;
        }
        if (n < 1 || n > len)
        {
            return;
        }
        if ((p[0] & 0x7f) == 16 && n == 9)
        {
            memcpy(id, p + 1, 8);
            *found = 1;
        }
        else if ((p[0] & 0x7f) == 33 && n == 22 && p[1] == 4 && !*found)
        {
            memcpy(id, p + 14, 8);
            *found = 1;
        }
        p += n;
        len -= n;
    }
}

typedef struct pgp_hash
{
    hash_ctx h256;
    hash512_ctx h512;
    int wide;
} pgp_hash;

static void pgp_add(pgp_hash *h, const void *p, u32 n)
{
    if (h->wide)
    {
        hash512_add(&h->h512, (const u8 *)p, n);
    }
    else
    {
        hash_add(&h->h256, (const u8 *)p, n);
    }
}

/* Text counts with \r\n between the lines, and without spaces at their end (RFC 4880, 5.2.4 and 7.1). */
static void pgp_add_text(pgp_hash *h, const char *p, u32 len, int clear)
{
    u32 end, line;
    int first = 1;

    while (len > 0)
    {
        for (line = 0; line < len && p[line] != '\n'; line++)
        {
        }
        end = line;
        while (end > 0 && (p[end - 1] == '\r' || (clear && (p[end - 1] == ' ' || p[end - 1] == '\t'))))
        {
            end--;
        }
        if (!first)
        {
            pgp_add(h, "\r\n", 2);
        }
        first = 0;
        if (clear && end >= 2 && p[0] == '-' && p[1] == ' ')
        {
            pgp_add(h, p + 2, end - 2);
        }
        else
        {
            pgp_add(h, p, end);
        }
        if (line == len)
        {
            return;
        }
        p += line + 1;
        len -= line + 1;
    }
    /* It ended with a line end */
    if (!first)
    {
        pgp_add(h, "\r\n", 2);
    }
}

/* A number of a signature: 2 bytes with its bits, then its bytes. Returns how many bytes, or 0. */
static u32 mpi_read(const u8 **p, u32 *len, const u8 **number)
{
    u32 n;

    if (*len < 2)
    {
        return 0;
    }
    n = ((((u32)(*p)[0] << 8) | (*p)[1]) + 7) / 8;
    if (n > *len - 2)
    {
        return 0;
    }
    *number = *p + 2;
    *p += 2 + n;
    *len -= 2 + n;
    return n;
}

/* One signature packet. *state only changes if one of the keys has made it. */
static void pgp_packet(const u8 *p, u32 len, const char *data, u32 data_len, int clear, const char *keys, char *distro, pgp_state *state, pgp_iso *iso)
{
    u8 id[8], tail[6], hash[64], mod[PGP_MAX_LIMBS * 4], ed[64];
    const u8 *start = p, *hashed, *number, *second;
    const char *pos = keys, *title = NULL;
    u32 hashed_len, n, n2, e = 0;
    int type, algo, digest, mod_len, i, found = 0;
    pgp_hash h;

    if (len < 1)
    {
        return;
    }
    if (p[0] == 4)
    {
        if (len < 6)
        {
            return;
        }
        type = p[1];
        algo = p[2];
        digest = p[3];
        n = ((u32)p[4] << 8) | p[5];
        if (n > len - 6)
        {
            return;
        }
        hashed = start;
        hashed_len = 6 + n;
        issuer_find(p + 6, n, id, &found);
        p += hashed_len;
        len -= hashed_len;
        if (len < 2)
        {
            return;
        }
        n = ((u32)p[0] << 8) | p[1];
        if (n > len - 2)
        {
            return;
        }
        issuer_find(p + 2, n, id, &found);
        p += 2 + n;
        len -= 2 + n;
    }
    else if (p[0] == 3)
    {
        if (len < 17 || p[1] != 5)
        {
            return;
        }
        type = p[2];
        hashed = p + 2;
        hashed_len = 5;
        memcpy(id, p + 7, 8);
        found = 1;
        algo = p[15];
        digest = p[16];
        p += 17;
        len -= 17;
    }
    else
    {
        return;
    }
    /* 1 and 3: RSA. 22: Ed25519. 8 and 10: SHA-256 and SHA-512. 0 and 1: of a file, or of text. */
    if (!found || (algo != 1 && algo != 3 && algo != 22) || (digest != 8 && digest != 10) || type > 1 || (clear && type != 1) || (iso && type != 0) || len < 4)
    {
        return;
    }
    p += 2;     /* the first 2 bytes of the hash */
    len -= 2;
    n = mpi_read(&p, &len, &number);
    if (n < 1 || n > PGP_MAX_LIMBS * 4)
    {
        return;
    }
    if (algo == 22)
    {
        /* Two numbers of 32 bytes, without the 0 at their start */
        n2 = mpi_read(&p, &len, &second);
        if (n > 32 || n2 < 1 || n2 > 32)
        {
            return;
        }
        memset(ed, 0, sizeof(ed));
        memcpy(ed + 32 - n, number, n);
        memcpy(ed + 64 - n2, second, n2);
    }
    if (iso && !iso->h256)
    {
        while ((mod_len = key_find(&pos, &title, id, mod, &e)) > 0)
        {
            iso->need512 |= digest == 10;
        }
        return;
    }

    memset(&h, 0, sizeof(h));
    h.wide = digest == 10;
    hash_init(&h.h256, 1);
    hash512_init(&h.h512);
    if (iso)
    {
        if (h.wide && !iso->h512)
        {
            return;
        }
        h.h256 = *iso->h256;
        h.h512 = h.wide ? *iso->h512 : h.h512;
    }
    else if (type == 1)
    {
        pgp_add_text(&h, data, data_len, clear);
    }
    else
    {
        pgp_add(&h, data, data_len);
    }
    pgp_add(&h, hashed, hashed_len);
    if (start[0] == 4)
    {
        tail[0] = 4;
        tail[1] = 0xff;
        for (i = 0; i < 4; i++)
        {
            tail[2 + i] = (u8)(hashed_len >> (24 - 8 * i));
        }
        pgp_add(&h, tail, 6);
    }
    if (h.wide)
    {
        hash512_end(&h.h512, hash);
    }
    else
    {
        hash_end(&h.h256, hash);
    }

    while ((mod_len = key_find(&pos, &title, id, mod, &e)) > 0)
    {
        if ((e == 0) != (algo == 22))
        {
            continue;
        }
        copy_title(distro, title);
        if (e == 0 ? ed25519_fits(ed, mod, hash, h.wide ? 64 : 32) : rsa_fits(number, (int)n, mod, mod_len, e, hash, h.wide))
        {
            *state = PGP_GOOD;
            return;
        }
        *state = PGP_BAD;
    }
}

/*
 * Check the signature of data. sig is a signature file, or the same text as data
 * if the signature is inside it. Then *data and *data_len change to the part that
 * is signed, and nothing else in the file may be used. Both texts have a 0
 * at their end. distro has room for 64 bytes. With iso, it is the signature of an
 * ISO file, and data is not used.
 */
static pgp_state pgp_check(const char **data, u32 *data_len, const char *sig, u32 sig_len, const char *keys, char *distro, pgp_iso *iso)
{
    static const char begin[] = "-----BEGIN PGP SIGNED MESSAGE-----";
    pgp_state state = PGP_NONE;
    const char *p, *end;
    u8 *raw = NULL;
    const u8 *q;
    u32 len, n, left;
    int clear = 0, tag, count;

    distro[0] = 0;
    p = iso ? NULL : line_with(sig, begin);
    if (p)
    {
        /* after "Hash: ..." and an empty line, up to the signature */
        end = line_with(p, "-----BEGIN PGP SIGNATURE-----");
        for (p = strchr(p, '\n'); p && p[1] != '\n' && !(p[1] == '\r' && p[2] == '\n'); p = strchr(p + 1, '\n'))
        {
        }
        p = p ? strchr(p + 1, '\n') : NULL;
        if (!p || !end || p + 1 >= end)
        {
            return PGP_NONE;
        }
        *data = p + 1;
        *data_len = (u32)(end - *data) - 1;     /* the last line end does not count */
        clear = 1;
    }
    else if (!iso && sig == *data)
    {
        return PGP_NONE;
    }

    if (!clear && sig_len > 0 && ((u8)sig[0] & 0x80))
    {
        q = (const u8 *)sig;
        len = sig_len;
    }
    else
    {
        raw = (u8 *)malloc(PGP_MAX_SIG);
        if (!raw)
        {
            return PGP_NONE;
        }
        q = raw;
        len = armor_read(clear ? end : sig, raw, PGP_MAX_SIG);
    }

    /* The packets (RFC 4880, 4.2). One good signature is enough. */
    for (count = 0; count < PGP_MAX_PACKETS && len >= 2 && (q[0] & 0x80) && state != PGP_GOOD; count++)
    {
        if (q[0] & 0x40)
        {
            tag = q[0] & 0x3f;
            n = q[1];
            left = 2;
            if (n >= 192 && n < 224 && len >= 3)
            {
                n = ((n - 192) << 8) + q[2] + 192;
                left = 3;
            }
            else if (n == 255 && len >= 6)
            {
                n = ((u32)q[2] << 24) | ((u32)q[3] << 16) | ((u32)q[4] << 8) | q[5];
                left = 6;
            }
            else if (n >= 192)
            {
                break;
            }
        }
        else
        {
            tag = (q[0] >> 2) & 15;
            if ((q[0] & 3) == 0)
            {
                n = q[1];
                left = 2;
            }
            else if ((q[0] & 3) == 1 && len >= 3)
            {
                n = ((u32)q[1] << 8) | q[2];
                left = 3;
            }
            else if ((q[0] & 3) == 2 && len >= 5)
            {
                n = ((u32)q[1] << 24) | ((u32)q[2] << 16) | ((u32)q[3] << 8) | q[4];
                left = 5;
            }
            else
            {
                break;
            }
        }
        q += left;
        len -= left;
        if (n > len)
        {
            break;
        }
        if (tag == 2)
        {
            pgp_packet(q, n, iso ? NULL : *data, iso ? 0 : *data_len, clear, keys, distro, &state, iso);
        }
        q += n;
        len -= n;
    }
    free(raw);
    return state;
}
