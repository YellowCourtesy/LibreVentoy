/******************************************************************************
 * VtoyCert.h ---- who may sign the list of LibreVentoy's own EFI files
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * build/shim-hashes.py reads the values from this file.
 */
#ifndef __VTOYCERT_H__
#define __VTOYCERT_H__

/*
 * The certificate must have these values. Their numbers are described in
 * https://github.com/sigstore/fulcio/blob/main/docs/oid-info.md
 */
/* 1.3.6.1.4.1.57264.1.8: who told Sigstore about the build */
#define VTOY_CERT_ISSUER        "https://token.actions.githubusercontent.com"
/* 1.3.6.1.4.1.57264.1.9: the build script. The certificate has a branch after it. */
#define VTOY_CERT_WORKFLOW      "https://github.com/YellowCourtesy/LibreVentoy/.github/workflows/ci.yml@refs/heads/"
/* 1.3.6.1.4.1.57264.1.11: a computer of GitHub, not one of the user */
#define VTOY_CERT_RUNNER        "github-hosted"
/* 1.3.6.1.4.1.57264.1.15: the number of the repository, which a new one with the same name does not get */
#define VTOY_CERT_REPOSITORY    "1510870379"
/* 1.3.6.1.4.1.57264.1.23: the approval step */
#define VTOY_CERT_ENVIRONMENT   "signing"

/*
 * Public key of Sigstore's main certificate (P-384, valid until 2031-10-05).
 * SHA-256 of the certificate: 3ba7b6cc4e95469d4d334b49cb257ad8537076fa84b0ca87ff4ecfe6a54680c1
 * From https://fulcio.sigstore.dev/api/v2/trustBundle, and the same in
 * targets/trusted_root.json of https://github.com/sigstore/root-signing
 */
#define VTOY_CERT_ROOT_KEY { \
    0x04, 0xfb, 0x5d, 0xe1, 0x53, 0xe2, 0xb6, 0xf7, 0x3d, 0x01, 0xb0, 0x4b, \
    0x82, 0x1a, 0x8e, 0xd2, 0xe4, 0xdf, 0xf3, 0xa5, 0x9e, 0x98, 0x1a, 0x9e, \
    0x06, 0x81, 0x72, 0x56, 0x29, 0xb1, 0x80, 0x6b, 0xe6, 0x2f, 0xb8, 0xca, \
    0x70, 0x74, 0xed, 0xc7, 0x9b, 0xdc, 0xb3, 0xf4, 0x38, 0x83, 0x99, 0x77, \
    0x17, 0xb1, 0x5f, 0xaf, 0x5c, 0xe6, 0x25, 0x6e, 0xc8, 0x94, 0x50, 0xf8, \
    0x7c, 0xf4, 0xe7, 0x28, 0xbe, 0x50, 0x5d, 0xee, 0x05, 0x60, 0x25, 0x1e, \
    0x98, 0x92, 0xe6, 0xc8, 0x74, 0xf8, 0x7d, 0x86, 0x1c, 0x4e, 0xd2, 0x5e, \
    0xb9, 0x35, 0x10, 0x2e, 0x66, 0xd5, 0x3a, 0xf5, 0xf4, 0xbf, 0x60, 0x83, \
    0xdd, \
}

/*
 * Did LibreVentoy's build script sign this message? The proof is, each with
 * its length in two bytes, high byte first: the signature (ECDSA with P-256
 * and SHA-256), the certificate for its key, and the certificate of Sigstore
 * that signed that one. Returns 0 if everything fits. Other numbers say which
 * check failed.
 */
int VtoyCertCheck(const unsigned char *Message, unsigned int MessageLen, const unsigned char *Proof, unsigned int ProofLen);

#endif
