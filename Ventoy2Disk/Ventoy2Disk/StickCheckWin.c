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
    WCHAR *Report;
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

static void CheckAdd(CHECK_CTX *Check, const WCHAR *Text, int n)
{
    if (n < Check->Len - Check->Pos)
    {
        memcpy(Check->Report + Check->Pos, Text, n * sizeof(WCHAR));
        Check->Pos += n;
        Check->Report[Check->Pos] = 0;
    }
}

/* Arg is always ASCII. */
static void CheckAddA(CHECK_CTX *Check, const CHAR *Text)
{
    WCHAR c;

    for (; *Text; Text++)
    {
        c = (WCHAR)*Text;
        CheckAdd(Check, &c, 1);
    }
}

static void CheckPrint(void *ctx, stickcheck_text id, const char *arg)
{
    CHECK_CTX *Check = (CHECK_CTX *)ctx;
    /* The texts have the same order as in stickcheck.h. NULL without a window. */
    const WCHAR *Text = _G((enum STR_ID)(STR_CHECK_TITLE + id));
    const WCHAR *Place;
    CHAR Line[STICKCHECK_LINE_LEN];

    stickcheck_english(Line, id, arg);
    Log("check: %s", Line);

    if (Text == NULL || *Text == 0)
    {
        CheckAddA(Check, Line);
    }
    else
    {
        Place = wcsstr(Text, L"%s");
        if (Place)
        {
            CheckAdd(Check, Text, (int)(Place - Text));
            CheckAddA(Check, arg);
            Text = Place + 2;
        }
        CheckAdd(Check, Text, (int)wcslen(Text));
    }
    CheckAdd(Check, L"\n", 1);
}

/* Returns a STICKCHECK_ value and fills Report, which has room for VTOY_CHECK_REPORT_LEN characters. */
int StickCheckPhyDrive(int PhyDrive, WCHAR *Report, int Len)
{
    int i;
    int rc = STICKCHECK_FAILED;
    int BootLen = 0;
    unsigned int CoreLen = 0;
    unsigned int PartLen = 0;
    void *Boot = NULL;
    WCHAR *Details = NULL;
    BYTE *Core = NULL;
    BYTE *Part = NULL;
    CHECK_CTX Ctx;

    Log("===== Check the boot files of PhyDrive %d =====", PhyDrive);

    memset(&Ctx, 0, sizeof(Ctx));
    Ctx.hDrive = INVALID_HANDLE_VALUE;
    Ctx.Len = Len - 1024;   /* room for the result */
    Ctx.Report = Details = (WCHAR *)calloc(Len, sizeof(WCHAR));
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
        CheckPrint(&Ctx, SC_PACKAGE_DAMAGED, "");
        goto end;
    }

    Ctx.hDrive = GetPhysicalHandle(PhyDrive, FALSE, FALSE, TRUE);
    if (Ctx.hDrive == INVALID_HANDLE_VALUE)
    {
        CheckPrint(&Ctx, SC_DISK_UNREADABLE, "");
        goto end;
    }
    rc = stickcheck(CheckRead, CheckPrint, &Ctx, (BYTE *)Boot, Core, CoreLen, Part, PartLen);
    if (stickcheck_save_log(CheckRead, &Ctx, STICKCHECK_LOG_NAME) == 0)
    {
        CheckPrint(&Ctx, SC_LOG_SAVED, STICKCHECK_LOG_NAME);
    }

end:
    Ctx.Pos = 0;
    Ctx.Len = Len;
    Ctx.Report = Report;
    for (i = 0; stickcheck_verdict(rc, i) != SC_MAX; i++)
    {
        CheckPrint(&Ctx, stickcheck_verdict(rc, i), "");
    }
    CheckAdd(&Ctx, L"\n", 1);
    if (Details && Ctx.Bounce)
    {
        CheckAdd(&Ctx, Details, (int)wcslen(Details));
    }
    else
    {
        CheckPrint(&Ctx, SC_NO_MEMORY, "");
    }
    Log("check result: %d", rc);
    CHECK_CLOSE_HANDLE(Ctx.hDrive);
    if (Ctx.Bounce)
    {
        VirtualFree(Ctx.Bounce, 0, MEM_RELEASE);
    }
    free(Details);
    free(Boot);
    free(Core);
    free(Part);
    return rc;
}

void OnCheckStick(HWND hWnd, HWND hCombox)
{
    int rc;
    int nCurSel;
    WCHAR *Report = NULL;
    HCURSOR OldCursor;
    PHY_DRIVE_INFO *pPhyDrive = NULL;

    nCurSel = (int)SendMessage(hCombox, CB_GETCURSEL, 0, 0);
    if (CB_ERR == nCurSel)
    {
        Log("Failed to get combox sel");
        return;
    }
    pPhyDrive = GetPhyDriveInfoById(nCurSel);
    Report = (WCHAR *)malloc(VTOY_CHECK_REPORT_LEN * sizeof(WCHAR));
    if (pPhyDrive && Report)
    {
        /* It reads 33 MB, so it is not worth a thread. */
        OldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));
        rc = StickCheckPhyDrive(pPhyDrive->PhyDrive, Report, VTOY_CHECK_REPORT_LEN);
        SetCursor(OldCursor);
        MessageBoxW(hWnd, Report, _G(STR_CHECK_TITLE), MB_OK | (rc == STICKCHECK_OK ? MB_ICONINFORMATION : MB_ICONWARNING));
    }
    free(Report);
}
