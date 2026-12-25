/******************************************************************************
 * StickCheckWin.c ---- "Check Boot Files" of the Windows installer
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <Windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "resource.h"
#include "Language.h"
#include "Ventoy2Disk.h"
#include "stickcheck.h"

typedef struct CHECK_CTX
{
    HANDLE hDrive;
    BYTE *Bounce;   /* the disk is opened without buffering, which needs an aligned buffer */
    CHAR *Report;
    int Pos;
    int Len;
}CHECK_CTX;

/* unxz has no argument for the caller, so where it writes has to be here. */
static BYTE *g_CheckBuf = NULL;
static unsigned int g_CheckLen = 0;
static unsigned int g_CheckMax = 0;

static int CheckXzFlush(void *src, unsigned int size)
{
    if (size > g_CheckMax - g_CheckLen)
    {
        return -1;
    }
    memcpy(g_CheckBuf + g_CheckLen, src, size);
    g_CheckLen += size;
    return (int)size;
}

static void CheckXzError(char *x)
{
    Log("%s", x);
}

static BYTE * CheckUnxz(const CHAR *File, unsigned int Max, unsigned int *Len)
{
    int rc;
    int InLen = 0;
    int XzLen = 0;
    void *XzBuf = NULL;

    *Len = 0;
    if (ReadWholeFileToBuf(File, 0, &XzBuf, &XzLen))
    {
        return NULL;
    }

    g_CheckLen = 0;
    g_CheckMax = Max;
    g_CheckBuf = (BYTE *)malloc(Max);
    if (g_CheckBuf)
    {
        rc = unxz((unsigned char *)XzBuf, XzLen, NULL, CheckXzFlush, NULL, &InLen, CheckXzError);
        Log("unxz %s rc:%d in:%d of %d out:%u", File, rc, InLen, XzLen, g_CheckLen);
        *Len = rc ? 0 : g_CheckLen;
    }

    free(XzBuf);
    return g_CheckBuf;
}

static int CheckRead(void *ctx, unsigned long long offset, void *buf, unsigned int length)
{
    DWORD Size;
    DWORD Read;
    LARGE_INTEGER Pos;
    CHECK_CTX *Check = (CHECK_CTX *)ctx;

    Pos.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(Check->hDrive, Pos, NULL, FILE_BEGIN))
    {
        Log("SetFilePointerEx failed %u", LASTERR);
        return 1;
    }

    while (length > 0)
    {
        Read = 0;
        Size = length < SIZE_1MB ? length : SIZE_1MB;
        if (!ReadFile(Check->hDrive, Check->Bounce, Size, &Read, NULL) || Read != Size)
        {
            Log("ReadFile failed %u, %u of %u bytes", LASTERR, Read, Size);
            return 1;
        }
        memcpy(buf, Check->Bounce, Size);
        buf = (BYTE *)buf + Size;
        length -= Size;
    }
    return 0;
}

static void CheckPrint(void *ctx, const char *line)
{
    CHECK_CTX *Check = (CHECK_CTX *)ctx;
    int n = (int)strlen(line);

    Log("check: %s", line);
    if (n + 2 < Check->Len - Check->Pos)
    {
        memcpy(Check->Report + Check->Pos, line, n);
        Check->Pos += n;
        Check->Report[Check->Pos++] = '\n';
        Check->Report[Check->Pos] = 0;
    }
}

/* Returns a STICKCHECK_ value and fills Report, which has VTOY_CHECK_REPORT_LEN bytes. */
int StickCheckPhyDrive(int PhyDrive, CHAR *Report, int Len)
{
    int rc = STICKCHECK_FAILED;
    int BootLen = 0;
    unsigned int CoreLen = 0;
    unsigned int PartLen = 0;
    void *Boot = NULL;
    BYTE *Core = NULL;
    BYTE *Part = NULL;
    CHECK_CTX Ctx;

    Log("===== Check the boot files of PhyDrive %d =====", PhyDrive);

    memset(&Ctx, 0, sizeof(Ctx));
    Ctx.hDrive = INVALID_HANDLE_VALUE;
    Ctx.Len = Len - 1024;   /* room for the result */
    Ctx.Report = (CHAR *)calloc(1, Len);
    Ctx.Bounce = (BYTE *)VirtualAlloc(NULL, SIZE_1MB, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!Ctx.Report || !Ctx.Bounce)
    {
        goto end;
    }

    ReadWholeFileToBuf(VENTOY_FILE_BOOT_IMG, 0, &Boot, &BootLen);
    Core = CheckUnxz(VENTOY_FILE_STG1_IMG, SIZE_1MB, &CoreLen);
    Part = CheckUnxz(VENTOY_FILE_DISK_IMG, VENTOY_EFI_PART_SIZE, &PartLen);
    if (!Boot || BootLen != 512 || !Core || !Part)
    {
        CheckPrint(&Ctx, "The files of this package cannot be read.");
        goto end;
    }

    Ctx.hDrive = GetPhysicalHandle(PhyDrive, FALSE, FALSE, TRUE);
    if (Ctx.hDrive == INVALID_HANDLE_VALUE)
    {
        CheckPrint(&Ctx, "The disk cannot be opened.");
        goto end;
    }
    rc = stickcheck(CheckRead, CheckPrint, &Ctx, (BYTE *)Boot, Core, CoreLen, Part, PartLen);

end:
    sprintf_s(Report, Len, "%s\n\n%s", stickcheck_verdict(rc), Ctx.Report ? Ctx.Report : "Not enough memory.");
    Log("check result: %d", rc);
    CHECK_CLOSE_HANDLE(Ctx.hDrive);
    if (Ctx.Bounce)
    {
        VirtualFree(Ctx.Bounce, 0, MEM_RELEASE);
    }
    free(Ctx.Report);
    free(Boot);
    free(Core);
    free(Part);
    return rc;
}

void OnCheckStick(HWND hWnd, HWND hCombox)
{
    int rc;
    int nCurSel;
    CHAR *Report = NULL;
    HCURSOR OldCursor;
    PHY_DRIVE_INFO *pPhyDrive = NULL;

    nCurSel = (int)SendMessage(hCombox, CB_GETCURSEL, 0, 0);
    if (CB_ERR == nCurSel)
    {
        Log("Failed to get combox sel");
        return;
    }
    pPhyDrive = GetPhyDriveInfoById(nCurSel);
    Report = (CHAR *)malloc(VTOY_CHECK_REPORT_LEN);
    if (pPhyDrive && Report)
    {
        /* It reads 33 MB, so it is not worth a thread. */
        OldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));
        rc = StickCheckPhyDrive(pPhyDrive->PhyDrive, Report, VTOY_CHECK_REPORT_LEN);
        SetCursor(OldCursor);
        MessageBoxA(hWnd, Report, STICKCHECK_TITLE, MB_OK | (rc == STICKCHECK_OK ? MB_ICONINFORMATION : MB_ICONWARNING));
    }
    free(Report);
}
