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
 * It also compares the ISO with the checksums that the distributions publish, and
 * with iso_copy.bin, which has the ones that a third party copied from Microsoft,
 * see build/iso-copy.py. If nothing is wrong, it shows the result for 10 seconds.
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
#include <grub/time.h>
#include <grub/video.h>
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
#define SHOW_SECONDS  10
#define COPY_TITLE    64            /* iso_copy.bin: the name of the source, then the first 16 bytes of each SHA-256 */
#define COPY_SUM      16
#define SUMS_SECTOR   512
#define SUMS_COUNT    512

typedef struct menu_check
{
    int percent;                /* what is on the screen */
    int skipped;
    stickcheck_text problem;    /* SC_MAX if nothing is wrong */
    stickcheck_text origin;     /* what the list of known ISO files says, SC_MAX if nothing */
    int same;                   /* as at the last check */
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
    if (id == SC_ISO_SAME)
    {
        c->same = 1;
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

/* A file of partition 2, with a 0 behind it. NULL if it cannot be read. */
static char *menu_file(const char *name, u32 *size)
{
    const char *part = ventoy_get_env("vtoy_efi_part");
    grub_file_t file = part ? ventoy_grub_file_open(VENTOY_FILE_TYPE, "%s/%s", part, name) : NULL;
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
            *size = (u32)file->size;
        }
    }
    if (file)
    {
        grub_file_close(file);
    }
    return text;
}

/* If the list does not have this ISO, a third party can have its checksum. */
static void find_copy(menu_check *c)
{
    u32 size = 0, at;
    u8 sum[32];
    char *data;

    if ((c->origin != SC_ISO_NOT_LISTED && c->origin != SC_MAX) || from_hex(sum, c->sha, 32))
    {
        return;
    }
    data = menu_file("ventoy/iso_copy.bin", &size);
    for (at = COPY_TITLE; data && at + COPY_SUM <= size; at += COPY_SUM)
    {
        if (grub_memcmp(data + at, sum, COPY_SUM) == 0)
        {
            c->origin = SC_ISO_COPY;
            data[COPY_TITLE - 1] = 0;
            grub_snprintf(c->distro, sizeof(c->distro), "%s", data);
            break;
        }
    }
    grub_free(data);
    grub_errno = GRUB_ERR_NONE;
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
        case SC_ISO_COPY:
            grub_printf("ISO check: has a checksum that a third party copied from Microsoft (%s), NOT confirmed by Microsoft or a signature\n", c->distro);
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
            grub_printf("ISO check: not in the list of known ISO files, so nothing says if it is the original. The full check of the installers also knows Windows files that only have a SHA-1\n");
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

/* Print a text of the menu with arg in place of its %s. The text is no format, because it is from a file. */
static void print_text(const char *name, const char *arg)
{
    const char *text = menu_text(name), *place = grub_strstr(text, "%s");

    if (place)
    {
        while (text < place)
        {
            grub_printf("%c", *text++);
        }
        grub_printf("%s", arg);
        text = place + 2;
    }
    grub_printf("%s", text);
}

/*
 * A line in a color. vga is one of the 16 colors of VGA, and rgb is what it looks
 * like if the menu is a picture, because VGA has no orange. The palette stays changed
 * until clear_color, because GRUB can draw a part of the text again later.
 */
static struct grub_video_palette_data g_palette;
static int g_palette_vga = -1;

static void print_color(int vga, grub_uint32_t rgb, const char *text)
{
    grub_uint8_t old = grub_term_normal_color;
    struct grub_video_palette_data now = { rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255 };

    if (grub_video_get_palette(vga, 1, &g_palette) == GRUB_ERR_NONE && grub_video_set_palette(vga, 1, &now) == GRUB_ERR_NONE)
    {
        g_palette_vga = vga;
    }
    grub_term_normal_color = (old & 0xf0) | vga;
    grub_setcolorstate(GRUB_TERM_COLOR_NORMAL);
    grub_printf("%s", text);
    grub_refresh();
    grub_term_normal_color = old;
    grub_setcolorstate(GRUB_TERM_COLOR_NORMAL);
    grub_errno = GRUB_ERR_NONE;     /* a text screen has no palette */
}

/* Clear the screen, and put the color back that print_color changed. */
static void clear_color(void)
{
    grub_cls();
    if (g_palette_vga >= 0)
    {
        grub_video_set_palette(g_palette_vga, 1, &g_palette);
        g_palette_vga = -1;
        grub_errno = GRUB_ERR_NONE;
    }
}

/*
 * Nothing is wrong: show how well the ISO was verified, as "Check ISOs" does, and
 * then start it. Returns 1 if the user wants to go back.
 */
static int show_result(const menu_check *c, const char *path)
{
    /* The colors are those of isocheck_color. In VGA, 6 is brown, and 13 is magenta, as red is for what is wrong. */
    static const struct
    {
        stickcheck_text origin;
        int vga;
        grub_uint32_t rgb;
        const char *title;
        const char *note;
    } level[] =
    {
        { SC_ISO_ORIGINAL,  10, 0x50d070, "VTLANG_ISO_RESULT_ORIGINAL",  "VTLANG_ISO_NOTE_ORIGINAL" },
        { SC_ISO_DEVELOPER, 14, 0xe8d820, "VTLANG_ISO_RESULT_DEVELOPER", "VTLANG_ISO_NOTE_DEVELOPER" },
        { SC_ISO_PUBLISHED, 6,  0xffa020, "VTLANG_ISO_RESULT_PUBLISHED", "VTLANG_ISO_NOTE_PUBLISHED" },
        { SC_ISO_COPY,      13, 0xff7038, "VTLANG_ISO_RESULT_COPY",      "VTLANG_ISO_NOTE_COPY" },
        { SC_MAX,           7,  0xa8a8a8, "VTLANG_ISO_RESULT_UNKNOWN",   "VTLANG_ISO_NOTE_UNKNOWN" }
    };
    int i, key = GRUB_TERM_NO_KEY, left, shown = -1;
    grub_uint64_t now, end;

    for (i = 0; level[i].origin != SC_MAX && level[i].origin != c->origin; i++)
    {
    }
    ventoy_boot_log_pause(1);       /* log_origin wrote it already, in English */
    grub_cls();
    grub_printf("\n%s\n\n", path);
    print_color(level[i].vga, level[i].rgb, menu_text(level[i].title));
    grub_printf("\n\n- ");
    print_text(level[i].note, c->distro);
    if (c->same)
    {
        grub_printf("\n- %s", menu_text("VTLANG_ISO_NOTE_SAME"));
    }
    grub_printf("\n- SHA-256: %s\n\n%s\n\n", c->sha, menu_text("VTLANG_ISO_CHECK_STARTS"));

    while (grub_getkey_noblock() != GRUB_TERM_NO_KEY)
    {
        /* keys from before do not count */
    }
    end = grub_get_time_ms() + SHOW_SECONDS * 1000;
    while (key != GRUB_TERM_ESC && key != '\r' && key != '\n' && (now = grub_get_time_ms()) < end)
    {
        left = (int)((grub_uint32_t)(end - now + 999) / 1000);
        if (left != shown)
        {
            shown = left;
            grub_printf("\r%d ", left);
            grub_refresh();
        }
        grub_millisleep(50);
        key = grub_getkey_noblock();
    }
    clear_color();
    ventoy_boot_log_pause(0);
    return key == GRUB_TERM_ESC;
}

/*
 * vt_iso_check PARTITION PATH, for example "(hd0,1)" and "/folder/file.iso".
 * True if the user does not want to start it.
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
    u32 known_size;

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
    known = menu_file(ISOCHECK_KNOWN, &known_size);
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
            find_copy(c);
            grub_printf("ISO check: nothing wrong found\n");
            log_origin(c);
            if (c->sha[0] && !(has_mine && same_name(mine.sha, c->sha)))
            {
                grub_printf("ISO check: the checksum was %s for the next start\n", own_save(&own, &iso, c->sha) ? "NOT saved" : "saved");
            }
            back = c->sha[0] && show_result(c, iso.path);
            if (back)
            {
                grub_printf("ISO check: not started\n");
            }
        }
        goto end;
    }

    log_origin(c);
    grub_cls();
    grub_printf("\n%s\n\n", iso.path);
    print_color(12, 0xff4040, menu_text(c->problem == SC_ISO_DAMAGED ? "VTLANG_ISO_CHECK_DAMAGED" :
                                c->problem == SC_ISO_READ ? "VTLANG_ISO_CHECK_READ" :
                                c->problem == SC_ISO_OTHER ? "VTLANG_ISO_CHECK_OTHER" : "VTLANG_ISO_CHECK_CHANGED"));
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
    clear_color();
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
