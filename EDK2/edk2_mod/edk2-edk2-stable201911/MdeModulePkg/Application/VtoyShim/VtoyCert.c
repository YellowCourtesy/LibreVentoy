/******************************************************************************
 * VtoyCert.c ---- who may sign the list of LibreVentoy's own EFI files
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * There is no private key that somebody keeps. When GitHub runs the build
 * script, it confirms to Sigstore which repository, script and approval step
 * that is. Sigstore writes this into a certificate for a key that was made a
 * moment ago and that is deleted after the build. This file checks such a
 * certificate and the signature. BearSSL does the mathematics.
 *
 * Only standard C, so that test/bootlist.py can run the same code on Linux.
 *
 * A certificate is read only after its signature was found good, apart from
 * its outermost layer. The date is not checked: the computer's clock can be
 * wrong, and the certificate is only valid for ten minutes anyway.
 */
#include <string.h>
#include "bearssl.h"
#include "VtoyCert.h"

#define TAG_BOOLEAN     0x01
#define TAG_INTEGER     0x02
#define TAG_BITSTRING   0x03
#define TAG_OCTETS      0x04
#define TAG_OID         0x06
#define TAG_UTF8        0x0C
#define TAG_SEQUENCE    0x30
#define TAG_VERSION     0xA0
#define TAG_EXTENSIONS  0xA3

#define P256_POINT      65
#define P384_POINT      97

typedef struct
{
    const unsigned char *p;
    unsigned int len;
} BYTES;

static const unsigned char gRootKey[P384_POINT] = VTOY_CERT_ROOT_KEY;

/* The contents of AlgorithmIdentifier: ecdsa-with-SHA384 (RFC 5758), and ecPublicKey with a curve (RFC 5480) */
static const unsigned char gEcdsaSha384[] = { 0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x04, 0x03, 0x03 };
static const unsigned char gKeyP384[] =
{
    0x06, 0x07, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x02, 0x01, 0x06, 0x05, 0x2B, 0x81, 0x04, 0x00, 0x22
};
static const unsigned char gKeyP256[] =
{
    0x06, 0x07, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x02, 0x01, 0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x03, 0x01, 0x07
};
/* 2.5.29.19, basicConstraints */
static const unsigned char gOidBasicConstraints[] = { 0x55, 0x1D, 0x13 };
/* 1.3.6.1.4.1.57264.1, one more number follows */
static const unsigned char gOidFulcio[] = { 0x2B, 0x06, 0x01, 0x04, 0x01, 0x83, 0xBF, 0x30, 0x01 };

static int same(BYTES a, const void *b, unsigned int len)
{
    return a.len == len && memcmp(a.p, b, len) == 0;
}

/* Take the next element from in. whole gets its tag and length too, if it is not NULL. */
static int next(BYTES *in, int tag, BYTES *out, BYTES *whole)
{
    unsigned int len, head = 2;

    if (in->len < 2 || in->p[0] != tag)
    {
        return 0;
    }

    len = in->p[1];
    if (len == 0x81 && in->len >= 3)
    {
        len = in->p[2];
        head = 3;
        if (len < 0x80)
        {
            return 0;
        }
    }
    else if (len == 0x82 && in->len >= 4)
    {
        len = ((unsigned int)in->p[2] << 8) | in->p[3];
        head = 4;
        if (len < 0x100)
        {
            return 0;
        }
    }
    else if (len >= 0x80)
    {
        return 0;
    }

    if (len > in->len - head)
    {
        return 0;
    }

    out->p = in->p + head;
    out->len = len;
    if (whole)
    {
        whole->p = in->p;
        whole->len = head + len;
    }
    in->p += head + len;
    in->len -= head + len;
    return 1;
}

/* Skip the unused-bits byte of a BIT STRING, which must be zero. */
static int bits(BYTES *in, BYTES *out)
{
    if (!next(in, TAG_BITSTRING, out, NULL) || out->len < 1 || out->p[0] != 0)
    {
        return 0;
    }
    out->p++;
    out->len--;
    return 1;
}

static int ecdsa(int curve, const unsigned char *key, unsigned int keylen,
                 const unsigned char *hash, unsigned int hashlen, BYTES sig)
{
    br_ec_public_key pk;

    pk.curve = curve;
    pk.q = (unsigned char *)key;
    pk.qlen = keylen;
    return br_ecdsa_i31_vrfy_asn1(&br_ec_prime_i31, hash, hashlen, &pk, sig.p, sig.len) == 1;
}

/* Check the signature of a certificate by a P-384 key. tbs is then the part that was signed. */
static int cert_open(BYTES cert, const unsigned char *key, BYTES *tbs)
{
    BYTES body, alg, sig, whole;
    unsigned char hash[br_sha384_SIZE];
    br_sha384_context ctx;

    if (!next(&cert, TAG_SEQUENCE, &body, NULL) || cert.len != 0 ||
        !next(&body, TAG_SEQUENCE, tbs, &whole) ||
        !next(&body, TAG_SEQUENCE, &alg, NULL) || !same(alg, gEcdsaSha384, sizeof(gEcdsaSha384)) ||
        !bits(&body, &sig) || body.len != 0)
    {
        return 0;
    }

    br_sha384_init(&ctx);
    br_sha384_update(&ctx, whole.p, whole.len);
    br_sha384_out(&ctx, hash);
    return ecdsa(BR_EC_secp384r1, key, P384_POINT, hash, sizeof(hash), sig);
}

/* Get the key and the extensions of a certificate that cert_open() accepted (RFC 5280, 4.1). */
static int cert_parse(BYTES tbs, const unsigned char *curve, unsigned int curvelen, unsigned int point, BYTES *key, BYTES *ext)
{
    BYTES part, alg;

    if (!next(&tbs, TAG_VERSION, &part, NULL) ||
        !next(&tbs, TAG_INTEGER, &part, NULL) ||    /* serial number */
        !next(&tbs, TAG_SEQUENCE, &part, NULL) ||   /* algorithm */
        !next(&tbs, TAG_SEQUENCE, &part, NULL) ||   /* issuer */
        !next(&tbs, TAG_SEQUENCE, &part, NULL) ||   /* dates */
        !next(&tbs, TAG_SEQUENCE, &part, NULL) ||   /* subject */
        !next(&tbs, TAG_SEQUENCE, &part, NULL) ||
        !next(&part, TAG_SEQUENCE, &alg, NULL) || !same(alg, curve, curvelen) ||
        !bits(&part, key) || part.len != 0 || key->len != point || key->p[0] != 4 ||
        !next(&tbs, TAG_EXTENSIONS, &part, NULL) || tbs.len != 0 ||
        !next(&part, TAG_SEQUENCE, ext, NULL) || part.len != 0)
    {
        return 0;
    }
    return 1;
}

/* Find the extension with this number. It must be there exactly once. */
static int extension(BYTES ext, const unsigned char *oid, unsigned int oidlen, BYTES *value)
{
    int found = 0;
    BYTES one, id, critical, data;

    while (ext.len)
    {
        if (!next(&ext, TAG_SEQUENCE, &one, NULL) || !next(&one, TAG_OID, &id, NULL))
        {
            return 0;
        }
        if (one.len && one.p[0] == TAG_BOOLEAN && !next(&one, TAG_BOOLEAN, &critical, NULL))
        {
            return 0;
        }
        if (!next(&one, TAG_OCTETS, &data, NULL) || one.len != 0)
        {
            return 0;
        }
        if (same(id, oid, oidlen))
        {
            *value = data;
            found++;
        }
    }
    return found == 1;
}

/* Has Sigstore's extension with this number the text? With prefix, more can follow. */
static int claim(BYTES ext, unsigned char number, const char *text, int prefix)
{
    BYTES data, value;
    unsigned int len = (unsigned int)strlen(text);
    unsigned char oid[sizeof(gOidFulcio) + 1];

    memcpy(oid, gOidFulcio, sizeof(gOidFulcio));
    oid[sizeof(gOidFulcio)] = number;
    if (!extension(ext, oid, sizeof(oid), &data) || !next(&data, TAG_UTF8, &value, NULL) || data.len != 0)
    {
        return 0;
    }
    if (prefix && value.len > len)
    {
        value.len = len;
    }
    return same(value, text, len);
}

/* May the owner of this certificate sign other ones? */
static int is_ca(BYTES ext)
{
    BYTES data, body, ca;

    return extension(ext, gOidBasicConstraints, sizeof(gOidBasicConstraints), &data) &&
           next(&data, TAG_SEQUENCE, &body, NULL) && data.len == 0 &&
           next(&body, TAG_BOOLEAN, &ca, NULL) && ca.len == 1 && ca.p[0] == 0xFF;
}

static int piece(BYTES *in, BYTES *out)
{
    if (in->len < 2)
    {
        return 0;
    }
    out->len = ((unsigned int)in->p[0] << 8) | in->p[1];
    out->p = in->p + 2;
    if (out->len == 0 || out->len > in->len - 2)
    {
        return 0;
    }
    in->p += 2 + out->len;
    in->len -= 2 + out->len;
    return 1;
}

int VtoyCertCheck(const unsigned char *Message, unsigned int MessageLen, const unsigned char *Proof, unsigned int ProofLen)
{
    BYTES in, sig, leaf, middle, tbs, key, ext;
    unsigned char hash[br_sha256_SIZE];
    br_sha256_context ctx;

    in.p = Proof;
    in.len = ProofLen;
    if (!piece(&in, &sig) || !piece(&in, &leaf) || !piece(&in, &middle) || in.len != 0)
    {
        return 1;
    }

    /* Sigstore's main certificate signed the middle one, which may sign others. */
    if (!cert_open(middle, gRootKey, &tbs))
    {
        return 2;
    }
    if (!cert_parse(tbs, gKeyP384, sizeof(gKeyP384), P384_POINT, &key, &ext) || !is_ca(ext))
    {
        return 3;
    }

    /* The middle one signed the certificate of the build. */
    if (!cert_open(leaf, key.p, &tbs))
    {
        return 4;
    }
    if (!cert_parse(tbs, gKeyP256, sizeof(gKeyP256), P256_POINT, &key, &ext))
    {
        return 5;
    }

    if (!claim(ext, 8, VTOY_CERT_ISSUER, 0))
    {
        return 6;
    }
    if (!claim(ext, 9, VTOY_CERT_WORKFLOW, 1))
    {
        return 7;
    }
    if (!claim(ext, 11, VTOY_CERT_RUNNER, 0))
    {
        return 8;
    }
    if (!claim(ext, 15, VTOY_CERT_REPOSITORY, 0))
    {
        return 9;
    }
    if (!claim(ext, 23, VTOY_CERT_ENVIRONMENT, 0))
    {
        return 10;
    }

    /* The key in that certificate signed the message. */
    br_sha256_init(&ctx);
    br_sha256_update(&ctx, Message, MessageLen);
    br_sha256_out(&ctx, hash);
    return ecdsa(BR_EC_secp256r1, key.p, P256_POINT, hash, sizeof(hash), sig) ? 0 : 11;
}
