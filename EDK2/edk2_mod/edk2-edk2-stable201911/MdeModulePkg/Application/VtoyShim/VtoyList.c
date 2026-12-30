/******************************************************************************
 * VtoyList.c ---- the signed list of LibreVentoy's own EFI files
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The user accepts the hash of this loader once. To let the same loader start
 * later versions, the hashes of the other EFI files are not in it, but in
 * EFI/BOOT/fbx64.lst next to it. VtoyCert.c checks that LibreVentoy's build
 * made that list. The computer knows nothing about this, so such a list means
 * nothing to any other program.
 */
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <VtoyList.h>
#include <VtoyCert.h>

/* The functions of the C library that VtoyCert.c and BearSSL use. EDK2 has no C library. */
void *memcpy(void *Dst, const void *Src, UINTN Len) { return CopyMem(Dst, Src, Len); }
void *memmove(void *Dst, const void *Src, UINTN Len) { return CopyMem(Dst, Src, Len); }
void *memset(void *Dst, int Value, UINTN Len) { return SetMem(Dst, Len, (UINT8)Value); }
int memcmp(const void *A, const void *B, UINTN Len) { return (int)CompareMem(A, B, Len); }
UINTN strlen(const char *Str) { return AsciiStrLen(Str); }

STATIC UINT8 gVtoyListFile[VTOY_LIST_MAX + 1];
STATIC BOOLEAN gVtoyListValid = FALSE;

STATIC EFI_STATUS ReadList(EFI_HANDLE ImageHandle, UINTN *Size)
{
    EFI_STATUS Status;
    EFI_FILE_PROTOCOL *Root = NULL;
    EFI_FILE_PROTOCOL *File = NULL;
    EFI_LOADED_IMAGE_PROTOCOL *Li = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs = NULL;

    Status = gBS->HandleProtocol(ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Li);
    if (EFI_ERROR(Status))
    {
        return Status;
    }
    Status = gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
    if (EFI_ERROR(Status))
    {
        return Status;
    }
    Status = Fs->OpenVolume(Fs, &Root);
    if (EFI_ERROR(Status))
    {
        return Status;
    }

    Status = Root->Open(Root, &File, L"\\EFI\\BOOT\\fbx64.lst", EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR(Status))
    {
        *Size = sizeof(gVtoyListFile);
        Status = File->Read(File, Size, gVtoyListFile);
        if (!EFI_ERROR(Status) && (*Size <= sizeof(VTOY_LIST) || *Size > VTOY_LIST_MAX))
        {
            Status = EFI_BAD_BUFFER_SIZE;
        }
        File->Close(File);
    }
    Root->Close(Root);

    return Status;
}

/* Read and check the list. Check is then the number of the check that failed. */
EFI_STATUS EFIAPI VtoyListLoad(EFI_HANDLE ImageHandle, UINTN *Check)
{
    UINTN Size = 0;
    EFI_STATUS Status;
    CONST CHAR8 Mark[32] = VTOY_LIST_MARK;

    *Check = 0;
    gVtoyListValid = FALSE;

    Status = ReadList(ImageHandle, &Size);
    if (EFI_ERROR(Status))
    {
        return Status;
    }

    /* The mark is part of what is signed, so a signature for anything else does not fit. */
    if (CompareMem(gVtoyListFile, Mark, sizeof(Mark)) != 0)
    {
        return EFI_UNSUPPORTED;
    }

    *Check = VtoyCertCheck(gVtoyListFile, sizeof(VTOY_LIST), gVtoyListFile + sizeof(VTOY_LIST), (UINT32)(Size - sizeof(VTOY_LIST)));
    if (*Check != 0)
    {
        return EFI_SECURITY_VIOLATION;
    }

    gVtoyListValid = TRUE;
    return EFI_SUCCESS;
}

/* Is this hash the entry Index of the list? */
BOOLEAN EFIAPI VtoyListHas(CONST UINT8 *Sha256Hash, UINTN Index)
{
    UINTN i;
    UINT8 Used = 0;
    UINT8 Diff = 0;
    CONST VTOY_LIST *List = (CONST VTOY_LIST *)gVtoyListFile;

    if (!gVtoyListValid || Index >= VTOY_HASH_NUM)
    {
        return FALSE;
    }

    for (i = 0; i < 32; i++)
    {
        Used |= List->Hash[Index][i];
        Diff |= List->Hash[Index][i] ^ Sha256Hash[i];
    }

    return (Used != 0 && Diff == 0) ? TRUE : FALSE;
}
