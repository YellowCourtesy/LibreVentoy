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
 * It remembers the checksum of each ISO in iso_sums.txt in partition 2, to
 * notice changes at the next start. GRUB cannot create files or make them longer,
 * so build/pack.sh makes that file with a fixed size, and this writes into the
 * sectors that it has. One sector is for one ISO: "CHECKSUM SIZE NUMBER PATH", and
 * the one with the lowest number goes first when the file is full. The checksums
 * that the installers save in partition 1 count too.
 */
#include <grub/types.h>
#include <grub/misc.h>
#include <grub/mm.h>
#include <grub/err.h>
#include <grub/dl.h>
#include <grub/file.h>
#include <grub/disk.h>
#include <grub/device.h>
#include <grub/partition.h>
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
#define SUMS_SECTOR   512
#define SUMS_COUNT    512

typedef struct menu_check
{
    int percent;                /* what is on the screen */
    int skipped;
    stickcheck_text problem;    /* SC_MAX if nothing is wrong */
    stickcheck_text origin;     /* what the list of known ISO files says, SC_MAX if nothing */
    char distro[64];
    char sha[65];               /* of this file, empty if not all of it was read */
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
    if (id == SC_ISO_SHA)
    {
        grub_snprintf(c->sha, sizeof(c->sha), "%s", arg);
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

typedef struct own_sums
{
    char *text;                 /* the content of iso_sums.txt, or NULL if it cannot be used */
    int slot;                   /* where this ISO is, or goes */
    unsigned long last;         /* the highest number */
} own_sums;

/* Read one sector of iso_sums.txt into fields. Returns 1 if there is an ISO in it. path is not copied. */
static int own_parse(const char *p, char *sha, u64 *size, unsigned long *number, const char **path, int *path_len)
{
    const char *end = p + SUMS_SECTOR - 1, *q;      /* the last byte is always a line end */
    char *after = NULL;
    u8 sum[32];

    if (p[SUMS_SECTOR - 1] != '\n' || from_hex(sum, p, 32) || p[64] != ' ' || !grub_isdigit(p[65]))
    {
        return 0;
    }
    *size = grub_strtoull(p + 65, &after, 10);
    if (!after || *after != ' ' || !grub_isdigit(after[1]))
    {
        return 0;
    }
    *number = grub_strtoul(after + 1, &after, 10);
    if (!after || *after != ' ')
    {
        return 0;
    }
    for (q = ++after; q < end && *q != '\n'; q++)
    {
    }
    grub_memcpy(sha, p, 64);
    sha[64] = 0;
    *path = after;
    *path_len = (int)(q - after);
    return *path_len > 0;
}

static grub_file_t own_open(void)
{
    const char *part = ventoy_get_env("vtoy_efi_part");
    grub_file_t file = part ? ventoy_grub_file_open(VENTOY_FILE_TYPE, "%s/" STICKCHECK_SUMS_NAME, part) : NULL;

    if (file && (file->size != SUMS_COUNT * SUMS_SECTOR || !file->device->disk))
    {
        grub_file_close(file);
        file = NULL;
    }
    return file;
}

/* What the menu saved. Returns 1 if there is a checksum for a file with this name and size. */
static int own_load(own_sums *own, const iso_entry *iso, iso_entry *saved)
{
    grub_file_t file = own_open();
    unsigned long number, lowest = ~0UL;
    const char *path;
    char sha[65];
    int i, len, used, empty = -1, oldest = 0, mine = -1, found = 0;
    u64 size;

    if (file)
    {
        own->text = grub_malloc(SUMS_COUNT * SUMS_SECTOR);
        if (own->text && grub_file_read(file, own->text, SUMS_COUNT * SUMS_SECTOR) != SUMS_COUNT * SUMS_SECTOR)
        {
            grub_free(own->text);
            own->text = NULL;
        }
        grub_file_close(file);
    }
    for (i = 0; own->text && i < SUMS_COUNT; i++)
    {
        used = own_parse(own->text + i * SUMS_SECTOR, sha, &size, &number, &path, &len);
        if (!used)
        {
            empty = empty < 0 ? i : empty;
            continue;
        }
        own->last = number > own->last ? number : own->last;
        if (number < lowest)
        {
            lowest = number;
            oldest = i;
        }
        if (mine < 0 && (int)grub_strlen(iso->path) == len && grub_memcmp(path, iso->path, len) == 0)
        {
            mine = i;
            if (size == iso->size)
            {
                grub_memcpy(saved->sha, sha, 65);
                saved->size = size;
                found = 1;
            }
        }
    }
    own->slot = mine >= 0 ? mine : empty >= 0 ? empty : oldest;
    return found;
}

static void own_read_hook(grub_disk_addr_t sector, unsigned offset, unsigned length, void *data)
{
    grub_disk_addr_t *found = (grub_disk_addr_t *)data;

    /* 0 is the start of the disk, so no file has it. */
    found[0] = found[1] == 0 && offset == 0 && length == SUMS_SECTOR ? sector : 0;
    found[1]++;
}

/* Remember the checksum. Returns 0 if it is on the stick. */
static int own_save(own_sums *own, const iso_entry *iso, const char *sha)
{
    grub_file_t file;
    grub_disk_addr_t sector[2] = { 0, 0 };
    char *data;
    int len, rc = 1;

    if (!own->text || sha[0] == 0 || grub_strchr(iso->path, '\n'))
    {
        return 1;
    }
    data = own->text + own->slot * SUMS_SECTOR;
    file = own_open();
    if (!file)
    {
        return 1;
    }
    /* Where is this sector on the disk? */
    grub_file_seek(file, (grub_off_t)own->slot * SUMS_SECTOR);
    file->read_hook = own_read_hook;
    file->read_hook_data = sector;
    len = (int)grub_file_read(file, data, SUMS_SECTOR);
    file->read_hook = 0;

    if (len == SUMS_SECTOR && sector[0] && sector[1] == 1 && !ventoy_disk_readonly(file->device->disk))
    {
        grub_memset(data, '\n', SUMS_SECTOR);
        len = grub_snprintf(data, SUMS_SECTOR, "%s %llu %lu %s", sha, (unsigned long long)iso->size, own->last + 1, iso->path);
        if (len < SUMS_SECTOR - 1)      /* else the path is too long */
        {
            data[len] = '\n';           /* instead of the 0 */
            grub_errno = GRUB_ERR_NONE;
            grub_disk_write(file->device->disk, sector[0] - grub_partition_get_start(file->device->disk->partition), 0, SUMS_SECTOR, data);
            rc = grub_errno ? 1 : 0;    /* for example a write-protected stick */
        }
    }
    grub_file_close(file);
    grub_errno = GRUB_ERR_NONE;
    return rc;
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
            grub_printf("ISO check: not in the list of known ISO files, so nothing says if it is the original. The full check of the installers also knows older Windows files\n");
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
    iso_entry iso, saved, mine;
    own_sums own;
    int has_saved, has_mine;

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
    grub_memset(&mine, 0, sizeof(mine));
    grub_memset(&own, 0, sizeof(own));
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
    has_saved = menu_saved_sum(args[0], &iso, &saved);
    has_mine = own_load(&own, &iso, &mine);
    check_iso(s, args[0], &iso, has_saved ? &saved : has_mine ? &mine : NULL);
    show_text("\n");

    /* It may be new for the installer, but the user accepted it here. */
    if (c->problem == SC_ISO_CHANGED && has_saved && has_mine && same_name(mine.sha, c->sha))
    {
        c->problem = SC_MAX;
    }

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
            if (c->sha[0] && !(has_mine && same_name(mine.sha, c->sha)))
            {
                grub_printf("ISO check: the checksum was %s for the next start\n", own_save(&own, &iso, c->sha) ? "NOT saved" : "saved");
            }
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
    /* The user knows about the change. Do not ask again until the next one. */
    if (!back && c->problem == SC_ISO_CHANGED)
    {
        own_save(&own, &iso, c->sha);
    }

end:
    grub_free(known);
    grub_free(own.text);
    grub_free(iso.path);
    grub_free(s);
    grub_free(c);
    grub_errno = GRUB_ERR_NONE;     /* a read error was shown above */
    return back ? 0 : 1;
}
