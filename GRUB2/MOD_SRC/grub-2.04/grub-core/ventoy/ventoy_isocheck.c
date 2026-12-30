/******************************************************************************
 * ventoy_isocheck.c ---- check an ISO file before the menu starts it
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The check is the full one of "Check ISOs" in the installers, from the same
 * source: build/recipes/grub.sh copies isocheck.c from StickCheck to this
 * folder. This file has what GRUB needs around it.
 *
 * It also compares the ISO with the checksums that the distributions publish. An
 * ISO that is not in that list starts without a message.
 *
 * GRUB cannot create files, so this only reads the checksums that the
 * installers save, and never adds one.
 */
#include <grub/types.h>
#include <grub/misc.h>
#include <grub/mm.h>
#include <grub/err.h>
#include <grub/dl.h>
#include <grub/file.h>
#include <grub/env.h>
#include <grub/term.h>
#include <grub/command.h>
#include <grub/extcmd.h>
#include <grub/ventoy.h>
#include "ventoy_def.h"

GRUB_MOD_LICENSE ("GPLv3+");

#undef memcpy
#undef memset
#undef memcmp
#define size_t        grub_size_t
#define malloc        grub_malloc
#define free          grub_free
#define calloc(n, m)  grub_zalloc((n) * (m))
#define memcpy        grub_memcpy
#define memset        grub_memset
#define memcmp        grub_memcmp
#define strlen        grub_strlen
#define strcpy        grub_strcpy
#define strncmp       grub_strncmp
#define strchr        grub_strchr
#define strstr        grub_strstr
#define strtoul       grub_strtoul
#define snprintf      grub_snprintf

#define ISOCHECK_GRUB
#include "isocheck.c"

#define MAX_DETAILS   8

typedef struct menu_check
{
    int percent;                /* what is on the screen */
    int skipped;
    stickcheck_text problem;    /* SC_MAX if nothing is wrong */
    stickcheck_text origin;     /* what the list of known ISO files says, SC_MAX if nothing */
    char distro[64];
    int details;
    char detail[MAX_DETAILS][MAX_SHOW + 1];
} menu_check;

/* Show something that does not belong in the boot log. */
static void show_text(const char *text)
{
    ventoy_boot_log_pause(1);
    grub_xputs(text);
    ventoy_boot_log_pause(0);
    grub_refresh();
}

static void menu_check_print(void *ctx, stickcheck_text id, const char *arg)
{
    menu_check *c = (menu_check *)ctx;

    if (id == SC_ISO_DAMAGED || id == SC_ISO_READ || id == SC_ISO_CHANGED || id == SC_ISO_OTHER)
    {
        c->problem = id;
    }
    else if (id == SC_ISO_ORIGINAL || id == SC_ISO_PUBLISHED || id == SC_ISO_NOT_LISTED || id == SC_ISO_OTHER_SIGNED || id == SC_ISO_OTHER_UNSIGNED ||
             id == SC_ISO_DEVELOPER || id == SC_ISO_OTHER_DEVELOPER)
    {
        c->origin = id;
    }
    else if ((id == SC_ISO_INSIDE || id == SC_ISO_SUM || id == SC_ISO_OTHER_NOTE) && c->details < MAX_DETAILS)
    {
        grub_snprintf(c->detail[c->details++], MAX_SHOW + 1, id == SC_ISO_OTHER_NOTE ? "(%s)" : "%s", arg);
    }
    if (id == SC_ISO_ORIGINAL || id == SC_ISO_DEVELOPER || id == SC_ISO_PUBLISHED || id == SC_ISO_OTHER_NOTE)
    {
        grub_snprintf(c->distro, sizeof(c->distro), "%s", arg);
    }
}

static int menu_check_progress(void *ctx, int percent)
{
    menu_check *c = (menu_check *)ctx;
    char text[16];

    if (grub_getkey_noblock() == GRUB_TERM_ESC)
    {
        c->skipped = 1;
        return 1;
    }
    if (percent != c->percent)
    {
        c->percent = percent;
        grub_snprintf(text, sizeof(text), "\r%d%% ", percent);
        show_text(text);
    }
    return 0;
}

/*
 * Find the checksum that the last full check of an installer saved. Returns 1
 * if there is one for a file with this name and size. For the format see
 * sums_load in isocheck.c.
 */
static int menu_saved_sum(const char *root, const iso_entry *iso, iso_entry *saved)
{
    char *text = sums_read(root);
    char *line, *next;
    u64 size = 0;
    u8 sum[32];
    int found = 0;

    for (line = text; line && !found; line = next)
    {
        next = grub_strchr(line, '\n');
        if (next)
        {
            *next++ = 0;
        }
        cut_line(line);
        if (line[0] == '#')
        {
            size = line[1] == ' ' && grub_isdigit(line[2]) ? grub_strtoull(line + 2, NULL, 10) : 0;
            continue;
        }
        if (size == iso->size && grub_strlen(line) > 66 && from_hex(sum, line, 32) == 0 && line[64] == ' ' &&
            same_name(line + 66, iso->path))
        {
            grub_memcpy(saved->sha, line, 64);
            saved->sha[64] = 0;
            saved->size = size;
            found = 1;
        }
        size = 0;
    }
    grub_free(text);
    return found;
}

/* The list of published checksums is in partition 2. NULL if it cannot be read. */
static char *menu_known(void)
{
    const char *part = ventoy_get_env("vtoy_efi_part");
    grub_file_t file = part ? ventoy_grub_file_open(VENTOY_FILE_TYPE, "%s/" ISOCHECK_KNOWN, part) : NULL;
    char *text = NULL;

    if (file && file->size < MAX_SUM_FILE)
    {
        text = grub_malloc(file->size + 1);
        if (text && grub_file_read(file, text, file->size) != (grub_ssize_t)file->size)
        {
            grub_free(text);
            text = NULL;
        }
        if (text)
        {
            text[file->size] = 0;
        }
    }
    if (file)
    {
        grub_file_close(file);
    }
    return text;
}

/* For the boot log, so it is in English: how sure it is that this is the original. */
static void log_origin(const menu_check *c)
{
    switch (c->origin)
    {
        case SC_ISO_ORIGINAL:
            grub_printf("ISO check: original file, the checksum was signed by %s\n", c->distro);
            break;
        case SC_ISO_DEVELOPER:
            grub_printf("ISO check: has the checksum that %s publishes, signed by a developer with a personal key, NOT with the key of the distribution\n", c->distro);
            break;
        case SC_ISO_PUBLISHED:
            grub_printf("ISO check: has the checksum that %s publishes, NOT confirmed by a signature\n", c->distro);
            break;
        case SC_ISO_OTHER_SIGNED:
            grub_printf("ISO check: not the original, the checksum from %s is another one and was signed\n", c->distro);
            break;
        case SC_ISO_OTHER_DEVELOPER:
            grub_printf("ISO check: not the original, the checksum from %s is another one and was signed by a developer with a personal key\n", c->distro);
            break;
        case SC_ISO_OTHER_UNSIGNED:
            grub_printf("ISO check: not the original, the checksum from %s is another one, NOT confirmed by a signature\n", c->distro);
            break;
        case SC_ISO_NOT_LISTED:
            grub_printf("ISO check: not in the list of known ISO files, so nothing says if it is the original\n");
            break;
        default:
            break;
    }
}

static const char *menu_text(const char *name)
{
    const char *text = ventoy_get_vmenu_title(name);

    return text ? text : name;
}

/*
 * vt_iso_check PARTITION PATH, for example "(hd0,1)" and "/folder/file.iso".
 * True if something is wrong with the ISO and the user does not want to start it.
 */
grub_err_t ventoy_cmd_iso_check(grub_extcmd_context_t ctxt, int argc, char **args)
{
    int i, key, back = 0;
    const char *val = ventoy_get_env("VTOY_ISO_CHECK");
    const char *path;
    char *known = NULL;
    grub_file_t file;
    check_state *s = NULL;
    menu_check *c = NULL;
    iso_entry iso, saved;

    (void)ctxt;

    if (argc != 2 || (val && val[0] == '0'))
    {
        return 1;
    }
    for (path = args[1]; *path == '/'; path++)
    {
    }

    grub_memset(&iso, 0, sizeof(iso));
    grub_memset(&saved, 0, sizeof(saved));
    s = grub_zalloc(sizeof(check_state));
    c = grub_zalloc(sizeof(menu_check));
    iso.path = grub_strdup(path);
    file = ventoy_grub_file_open(VENTOY_FILE_TYPE, "%s/%s", args[0], path);
    if (!s || !c || !iso.path || !file)
    {
        if (file)
        {
            grub_file_close(file);
        }
        goto end;       /* the start itself says what is wrong */
    }
    iso.size = file->size;
    grub_file_close(file);

    c->percent = -1;
    c->problem = SC_MAX;
    c->origin = SC_MAX;
    s->print = menu_check_print;
    s->progress = menu_check_progress;
    s->ctx = c;
    s->full = 1;
    s->total = iso.size;
    known = menu_known();
    s->known = known;

    show_text("\n");
    show_text(menu_text("VTLANG_ISO_CHECK_RUNS"));
    show_text("\n\n");
    check_iso(s, args[0], &iso, menu_saved_sum(args[0], &iso, &saved) ? &saved : NULL);
    show_text("\n");

    if (c->problem == SC_MAX)
    {
        /* English, because it is there for the boot log */
        if (c->skipped)
        {
            grub_printf("ISO check: skipped at %d%%\n", c->percent < 0 ? 0 : c->percent);
        }
        else
        {
            grub_printf("ISO check: nothing wrong found\n");
            log_origin(c);
        }
        goto end;
    }

    log_origin(c);
    grub_cls();
    grub_printf("\n%s\n\n", iso.path);
    grub_setcolorstate(GRUB_TERM_COLOR_HIGHLIGHT);
    grub_printf("%s", menu_text(c->problem == SC_ISO_DAMAGED ? "VTLANG_ISO_CHECK_DAMAGED" :
                                c->problem == SC_ISO_READ ? "VTLANG_ISO_CHECK_READ" :
                                c->problem == SC_ISO_OTHER ? "VTLANG_ISO_CHECK_OTHER" : "VTLANG_ISO_CHECK_CHANGED"));
    grub_setcolorstate(GRUB_TERM_COLOR_NORMAL);
    grub_printf("\n\n");
    for (i = 0; i < c->details; i++)
    {
        grub_printf("  %s\n", c->detail[i]);
    }
    if (c->problem == SC_ISO_OTHER)
    {
        grub_printf("\n%s\n", menu_text(c->origin == SC_ISO_OTHER_SIGNED ? "VTLANG_ISO_CHECK_SIGNED" :
                                        c->origin == SC_ISO_OTHER_DEVELOPER ? "VTLANG_ISO_CHECK_DEVELOPER" : "VTLANG_ISO_CHECK_UNSIGNED"));
    }
    grub_printf("\n%s\n", menu_text("VTLANG_ISO_CHECK_KEYS"));
    grub_refresh();

    while (grub_getkey_noblock() != GRUB_TERM_NO_KEY)
    {
        /* keys from before the question do not count */
    }
    do
    {
        key = grub_getkey();
    } while (key != GRUB_TERM_ESC && key != '\r' && key != '\n');
    back = key == GRUB_TERM_ESC;
    grub_printf("%s\n", back ? "Not started" : "Started anyway");

end:
    grub_free(known);
    grub_free(iso.path);
    grub_free(s);
    grub_free(c);
    grub_errno = GRUB_ERR_NONE;     /* a read error was shown above */
    return back ? 0 : 1;
}
