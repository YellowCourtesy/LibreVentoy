/******************************************************************************
 * StickCheckWin.c ---- "Check Boot Files" and "Check ISOs" of the Windows installer
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <Windows.h>
#include <commctrl.h>
#include <Richedit.h>
#include <stdio.h>
#include <stdlib.h>
#include "resource.h"
#include "Language.h"
#include "Ventoy2Disk.h"
#include "stickcheck.h"
#include "isocheck.h"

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

/* The checksums that the menu saved on the stick, for the time of an update */
static BYTE *g_KeepSums = NULL;

/* Before the first write. Later tries of an update keep them if the first one already damaged the stick. */
void KeepSumsLoad(HANDLE hDrive, int TryId)
{
    BYTE *Sums;
    CHECK_CTX Ctx;

    if (TryId == 1)
    {
        free(g_KeepSums);
        g_KeepSums = NULL;
    }

    memset(&Ctx, 0, sizeof(Ctx));
    Ctx.hDrive = hDrive;
    Ctx.Bounce = (BYTE *)VirtualAlloc(NULL, SIZE_1MB, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (Ctx.Bounce)
    {
        Sums = stickcheck_load_kept(CheckRead, &Ctx);
        if (Sums)
        {
            free(g_KeepSums);
            g_KeepSums = Sums;
        }
        VirtualFree(Ctx.Bounce, 0, MEM_RELEASE);
    }
    Log("Saved checksums and boot log: %s", g_KeepSums ? "found" : "none");
}

/* Part is the new partition 2, 32 MB */
void KeepSumsPut(BYTE *Part)
{
    if (g_KeepSums)
    {
        Log("Keep the saved checksums and the boot log, ret:%d", stickcheck_put_kept(Part, g_KeepSums));
    }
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

/* ---------- Check ISOs ---------- */

#define ISO_REPORT_LEN   262144     /* a stick can have many ISO files */
#define ISO_TIMER        1
#define ISO_ID_BAR       101
#define ISO_ID_TEXT      102

typedef struct ISO_JOB
{
    CHECK_CTX Check;        /* has to be the first, CheckPrint gets a pointer to it */
    int PhyDrive;
    int Full;
    int Shown;              /* for the command line: the percent in the file */
    volatile LONG Percent;
    volatile LONG Stop;
    HANDLE Thread;
    HMODULE RichDll;
    WCHAR *Report;          /* the result, with \r\n for the text box */
}ISO_JOB;

/* The first character of a line with a color is this one, which IsoShowReport takes out again. */
#define ISO_MARKS        6
#define ISO_MARK(Color)  ((Color) == 'r' ? 1 : (Color) == 'y' ? 2 : (Color) == 'g' ? 3 : (Color) == 'o' ? 4 : (Color) == 't' ? 6 : 5)

static void IsoPrint(void *ctx, stickcheck_text id, const char *arg)
{
    CHECK_CTX *Check = (CHECK_CTX *)ctx;
    CHAR Color = isocheck_color(id);
    WCHAR Mark;

    if (Check->Pos > 0 && isocheck_new_part(id))
    {
        CheckAdd(Check, L"\n", 1);
    }
    if (Color)
    {
        Mark = (WCHAR)ISO_MARK(Color);
        CheckAdd(Check, &Mark, 1);
    }
    CheckPrint(ctx, id, arg);
}

static int IsoProgress(void *ctx, int percent)
{
    ISO_JOB *Job = (ISO_JOB *)ctx;

    InterlockedExchange(&Job->Percent, percent);
    if (g_CLI_Mode && percent != Job->Shown)
    {
        Job->Shown = percent;
        CLI_UpdatePercent(percent * PT_FINISH / 100);
    }
    return Job->Stop ? 1 : 0;
}

/* The drive letter of partition 1, or 0. Partition 3, which the user can make, may have one too. */
static CHAR IsoDriveLetter(int PhyDrive)
{
    int i;
    UINT64 Offset;
    CHAR Letters[64] = { 0 };

    GetLettersBelongPhyDrive(PhyDrive, Letters, sizeof(Letters) - 1);
    for (i = 0; Letters[i]; i++)
    {
        Offset = 0;
        if (GetPhyDriveByLogicalDrive(Letters[i], &Offset) == PhyDrive && Offset == VENTOY_PART1_START_SECTOR * 512)
        {
            return Letters[i];
        }
    }
    return 0;
}

/* Job->Report stays NULL if there is no memory for it. */
static int IsoCheckRun(ISO_JOB *Job)
{
    int i;
    int rc = STICKCHECK_FAILED;
    CHAR Root[4] = { 0 };
    WCHAR *Text = NULL;
    WCHAR *Pos = NULL;
    WCHAR *Details = NULL;

    Log("===== Check the ISO files of PhyDrive %d (%s) =====", Job->PhyDrive, Job->Full ? "full" : "quick");

    Details = (WCHAR *)calloc(ISO_REPORT_LEN, sizeof(WCHAR));
    Text = (WCHAR *)calloc(ISO_REPORT_LEN, sizeof(WCHAR));
    Job->Report = (WCHAR *)calloc(ISO_REPORT_LEN, 2 * sizeof(WCHAR));
    if (Details && Text && Job->Report)
    {
        Job->Check.Report = Details;
        Job->Check.Pos = 0;
        Job->Check.Len = ISO_REPORT_LEN - 2048;   /* room for the result */

        Root[0] = IsoDriveLetter(Job->PhyDrive);
        Root[1] = ':';
        if (Root[0])
        {
            rc = isocheck(Root, Job->Full, IsoPrint, IsoProgress, Job);
        }
        else
        {
            IsoPrint(Job, SC_ISO_NO_PART, "");
        }

        Job->Check.Report = Text;
        Job->Check.Pos = 0;
        Job->Check.Len = ISO_REPORT_LEN;
        for (i = 0; isocheck_verdict(rc, i) != SC_MAX; i++)
        {
            IsoPrint(Job, isocheck_verdict(rc, i), "");
        }
        CheckAdd(&Job->Check, L"\n", 1);
        CheckAdd(&Job->Check, Details, (int)wcslen(Details));

        Pos = Job->Report;
        for (i = 0; Text[i]; i++)
        {
            if (Text[i] == L'\n')
            {
                *Pos++ = L'\r';
            }
            *Pos++ = Text[i];
        }
    }
    else
    {
        free(Job->Report);
        Job->Report = NULL;
    }
    free(Text);
    free(Details);
    Log("iso check result: %d", rc);
    return rc;
}

/* For the command line. Returns a STICKCHECK_ value, the report is in the log. */
int IsoCheckPhyDrive(int PhyDrive, int Full)
{
    int rc;
    ISO_JOB Job;

    memset(&Job, 0, sizeof(Job));
    Job.PhyDrive = PhyDrive;
    Job.Full = Full;
    Job.Shown = -1;
    rc = IsoCheckRun(&Job);
    free(Job.Report);
    return rc;
}

/*
 * Put the report into the text box, without the marks. Only a rich text box
 * can show colors. It counts the end of a line as one character.
 */
static void IsoShowReport(HWND hText, WCHAR *Report, BOOL Rich)
{
    WCHAR *From, *To = Report;
    LONG Pos = 0;
    int i, Mark = 0, Count = 0;
    CHARRANGE Range;
    CHARFORMATW Format;
    static const COLORREF Color[ISO_MARKS + 1] =
    {
        0, RGB(0xC6, 0x28, 0x28), RGB(0x95, 0x80, 0x00), RGB(0x1E, 0x8E, 0x3E), RGB(0xB3, 0x6B, 0x00), RGB(0x6B, 0x6B, 0x6B), RGB(0xCC, 0x44, 0x00)
    };
    struct ISO_PART { LONG Start; LONG End; int Mark; } *Part;

    for (From = Report; *From; From++)
    {
        Count += *From <= ISO_MARKS;
    }
    Part = (struct ISO_PART *)calloc(Count + 1, sizeof(struct ISO_PART));
    Count = 0;

    for (From = Report; *From; From++)
    {
        if (*From <= ISO_MARKS)
        {
            Mark = *From;
            if (Part)
            {
                Part[Count].Start = Pos;
                Part[Count].Mark = Mark;
            }
            continue;
        }
        if (*From == L'\r' && Mark)
        {
            if (Part)
            {
                Part[Count++].End = Pos;
            }
            Mark = 0;
        }
        Pos += *From != L'\n';
        *To++ = *From;
    }
    *To = 0;

    if (Rich)
    {
        SendMessage(hText, EM_EXLIMITTEXT, 0, 2 * ISO_REPORT_LEN);
    }
    SetWindowTextW(hText, Report);

    for (i = 0; Rich && Part && i < Count; i++)
    {
        Range.cpMin = Part[i].Start;
        Range.cpMax = Part[i].End;
        SendMessage(hText, EM_EXSETSEL, 0, (LPARAM)&Range);
        memset(&Format, 0, sizeof(Format));
        Format.cbSize = sizeof(Format);
        Format.dwMask = CFM_COLOR | CFM_BOLD;
        Format.dwEffects = CFE_BOLD;
        Format.crTextColor = Color[Part[i].Mark];
        SendMessage(hText, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&Format);
    }
    if (Rich)
    {
        Range.cpMin = Range.cpMax = 0;
        SendMessage(hText, EM_EXSETSEL, 0, (LPARAM)&Range);
    }
    free(Part);
}

static DWORD WINAPI IsoCheckThread(void *Param)
{
    return (DWORD)IsoCheckRun((ISO_JOB *)Param);
}

static HWND IsoControl(HWND hWnd, const WCHAR *Class, const WCHAR *Text, DWORD Style, int Id, int x, int y, int w, int h)
{
    RECT Rect;
    HWND hCtrl;

    /* dialog units to pixels */
    SetRect(&Rect, x, y, x + w, y + h);
    MapDialogRect(hWnd, &Rect);
    hCtrl = CreateWindowExW(0, Class, Text, WS_CHILD | Style, Rect.left, Rect.top, Rect.right - Rect.left, Rect.bottom - Rect.top,
        hWnd, (HMENU)(INT_PTR)Id, GetModuleHandle(NULL), NULL);
    SendMessage(hCtrl, WM_SETFONT, SendMessage(GetParent(hWnd), WM_GETFONT, 0, 0), TRUE);
    return hCtrl;
}

/* First it shows how far the check is, with a button to stop it. Then it shows the result. */
static INT_PTR CALLBACK IsoCheckProc(HWND hWnd, UINT Message, WPARAM wParam, LPARAM lParam)
{
    ISO_JOB *Job = (ISO_JOB *)GetWindowLongPtr(hWnd, DWLP_USER);

    switch (Message)
    {
        case WM_INITDIALOG:
        {
            Job = (ISO_JOB *)lParam;
            SetWindowLongPtr(hWnd, DWLP_USER, (LONG_PTR)Job);
            SetWindowTextW(hWnd, _G(Job->Full ? STR_CHECK_ISO_TITLE_FULL : STR_CHECK_ISO_TITLE_QUICK));
            /* Only from the folder of Windows. Without it, such as in WinPE, there are no colors. */
            Job->RichDll = LoadLibraryExW(L"Msftedit.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
            IsoControl(hWnd, Job->RichDll ? L"RICHEDIT50W" : L"EDIT", L"", WS_BORDER | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                ISO_ID_TEXT, 7, 7, 306, 166);
            IsoControl(hWnd, PROGRESS_CLASSW, L"", WS_VISIBLE, ISO_ID_BAR, 7, 84, 306, 12);
            IsoControl(hWnd, L"BUTTON", _G(STR_BTN_CANCEL), WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, IDCANCEL, 130, 179, 60, 14);
            SetFocus(GetDlgItem(hWnd, IDCANCEL));

            Job->Thread = CreateThread(NULL, 0, IsoCheckThread, Job, 0, NULL);
            if (Job->Thread == NULL)
            {
                Log("CreateThread failed %u", LASTERR);
                EndDialog(hWnd, 1);
                return FALSE;
            }
            SetTimer(hWnd, ISO_TIMER, 200, NULL);
            return FALSE;
        }
        case WM_TIMER:
        {
            if (Job->Thread == NULL)
            {
                return TRUE;
            }
            if (WaitForSingleObject(Job->Thread, 0) == WAIT_TIMEOUT)
            {
                SendDlgItemMessage(hWnd, ISO_ID_BAR, PBM_SETPOS, (WPARAM)Job->Percent, 0);
                return TRUE;
            }
            KillTimer(hWnd, ISO_TIMER);
            CHECK_CLOSE_HANDLE(Job->Thread);
            Job->Thread = NULL;

            ShowWindow(GetDlgItem(hWnd, ISO_ID_BAR), SW_HIDE);
            if (Job->Report)
            {
                IsoShowReport(GetDlgItem(hWnd, ISO_ID_TEXT), Job->Report, Job->RichDll != NULL);
            }
            else
            {
                SetDlgItemTextW(hWnd, ISO_ID_TEXT, _G(STR_CHECK_NO_MEMORY));
            }
            ShowWindow(GetDlgItem(hWnd, ISO_ID_TEXT), SW_SHOW);
            SetDlgItemTextW(hWnd, IDCANCEL, _G(STR_BTN_OK));
            EnableWindow(GetDlgItem(hWnd, IDCANCEL), TRUE);
            SetFocus(GetDlgItem(hWnd, IDCANCEL));
            return TRUE;
        }
        case WM_COMMAND:
        {
            /* Esc and the X of the window come here too. */
            if (LOWORD(wParam) == IDCANCEL)
            {
                if (Job->Thread)
                {
                    InterlockedExchange(&Job->Stop, 1);
                    EnableWindow(GetDlgItem(hWnd, IDCANCEL), FALSE);
                }
                else
                {
                    EndDialog(hWnd, 0);
                }
                return TRUE;
            }
            break;
        }
    }
    return FALSE;
}

void OnCheckIso(HWND hWnd, HWND hCombox, int Full)
{
    int nCurSel;
    ISO_JOB Job;
    PHY_DRIVE_INFO *pPhyDrive = NULL;
    /* An empty window of 320 x 200 dialog units. Without a menu, a class of its own and a title. */
    static const __declspec(align(4)) struct
    {
        DLGTEMPLATE Dialog;
        WORD Menu, Class, Title;
    } Template =
    {
        { WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER, 0, 0, 0, 0, 320, 200 }, 0, 0, 0
    };

    nCurSel = (int)SendMessage(hCombox, CB_GETCURSEL, 0, 0);
    if (CB_ERR == nCurSel)
    {
        Log("Failed to get combox sel");
        return;
    }
    pPhyDrive = GetPhyDriveInfoById(nCurSel);
    if (!pPhyDrive)
    {
        return;
    }

    memset(&Job, 0, sizeof(Job));
    Job.PhyDrive = pPhyDrive->PhyDrive;
    Job.Full = Full;
    if (DialogBoxIndirectParamW(GetModuleHandle(NULL), (LPCDLGTEMPLATEW)&Template, hWnd, IsoCheckProc, (LPARAM)&Job))
    {
        MessageBoxW(hWnd, _G(STR_CHECK_ISO_FAILED), _G(STR_ERROR), MB_OK | MB_ICONERROR);
    }
    if (Job.RichDll)
    {
        FreeLibrary(Job.RichDll);
    }
    free(Job.Report);
}
