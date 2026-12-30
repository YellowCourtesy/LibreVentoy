/******************************************************************************
 * VtoyList.h ---- the signed list of LibreVentoy's own EFI files
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef __VTOYLIST_H__
#define __VTOYLIST_H__

#define VTOY_HASH_NUM   16

/* Also in build/shim-hashes.py. The number is the version of this format. */
#define VTOY_LIST_MARK  "LibreVentoy boot file list 1"

/* The file is this and then the proof for VtoyCertCheck(). */
#define VTOY_LIST_MAX   8192
#pragma pack(1)
typedef struct
{
    CHAR8 Mark[32];
    UINT8 Hash[VTOY_HASH_NUM][32];  /* SHA-256. The first one is grubx64_real.efi. Unused ones are zero. */
} VTOY_LIST;
#pragma pack()

EFI_STATUS EFIAPI VtoyListLoad(EFI_HANDLE ImageHandle, UINTN *Check);
BOOLEAN EFIAPI VtoyListHas(CONST UINT8 *Sha256Hash, UINTN Index);

#endif
