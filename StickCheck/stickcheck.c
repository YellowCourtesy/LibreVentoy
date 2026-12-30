/******************************************************************************
 * stickcheck.c ---- compare the boot files of a stick with the install package
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The installers write three things to a stick (INSTALL/tool/VentoyWorker.sh):
 *   1. boot.img into sector 0
 *   2. core.img after the partition table, at sector 1 (MBR) or 34 (GPT)
 *   3. ventoy.disk.img, a FAT16 file system, into partition 2
 * This reads them back and compares them. It never writes.
 *
 * Partition 2 is compared file by file, because computers change some bytes of
 * a file system as soon as they mount it. What is on the stick may have been
 * made to mislead this program, so nothing in it is trusted.
 */
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stickcheck.h"

typedef unsigned char u8;
typedef unsigned int u32;

#define SECTOR       512
#define HEAD_SIZE    (2048 * SECTOR)            /* everything before partition 1 */
#define PART_SIZE    (32u * 1024 * 1024)
#define MAX_FILES    8192
#define MAX_DEPTH    16
#define MAX_PATH_LEN 512
#define MAX_REPORT   40
#define LOG_SLOTS    16                        /* these three as in ventoy_bootlog.c */
#define LOG_SLOT_LEN 32768
#define LOG_MARK     "=== LibreVentoy start "
#define SUMS_SIZE    262144                    /* as in build/pack.sh */
#define CLUSTER_END  0xFFF8                    /* from here on: the last cluster of a file (FAT16) */

typedef struct sc_file
{
    char *path;         /* long name if there is one, else the short one */
    u8 shortname[11];
    int dir;
    int match;
    u32 cluster;
    u32 size;
} sc_file;

typedef struct sc_fs
{
    const u8 *img;
    u32 fat;            /* offsets in bytes */
    u32 fat_len;
    u32 root;
    u32 root_entries;
    u32 data;
    u32 cluster_size;
    u32 clusters;       /* number of the last cluster + 1 */
    u32 budget;         /* clusters of folders still to read, against endless ones */
    sc_file *file;
    int count;
} sc_fs;

typedef struct sc_report
{
    stickcheck_print_pf print;
    void *ctx;
    int different;
} sc_report;

static u32 get16(const u8 *p) { return p[0] | ((u32)p[1] << 8); }
static u32 get32(const u8 *p) { return get16(p) | (get16(p + 2) << 16); }

static char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static int same_name(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b))
    {
        a++;
        b++;
    }
    return upper(*a) == upper(*b);
}

static int starts_with(const char *path, const char *prefix)
{
    while (*prefix)
    {
        if (upper(*path++) != upper(*prefix++))
        {
            return 0;
        }
    }
    return *path == 0 || *path == '/';
}

static void say(sc_report *r, stickcheck_text id, const char *arg)
{
    r->print(r->ctx, id, strlen(arg) < MAX_PATH_LEN ? arg : "...");
}

static void say_number(sc_report *r, stickcheck_text id, int number)
{
    char arg[16];

    sprintf(arg, "%d", number);
    say(r, id, arg);
}

static void differs(sc_report *r, stickcheck_text id, const char *arg)
{
    if (r->different++ < MAX_REPORT)
    {
        say(r, id, arg);
    }
}

static int fs_open(sc_fs *fs, const u8 *img)
{
    u32 reserved, fats, fat_sectors, root_sectors, total;

    memset(fs, 0, sizeof(sc_fs));
    fs->img = img;

    if (get16(img + 510) != 0xAA55 || get16(img + 11) != SECTOR || img[13] == 0)
    {
        return 1;
    }

    reserved = get16(img + 14);
    fats = img[16];
    fs->root_entries = get16(img + 17);
    fat_sectors = get16(img + 22);
    total = get16(img + 19) ? get16(img + 19) : get32(img + 32);
    root_sectors = (fs->root_entries * 32 + SECTOR - 1) / SECTOR;

    /* Before anything is multiplied with SECTOR, which could go beyond 32 bits and look small again. */
    if (reserved + fats * fat_sectors + root_sectors >= PART_SIZE / SECTOR)
    {
        return 1;
    }

    fs->cluster_size = img[13] * SECTOR;
    fs->fat = reserved * SECTOR;
    fs->fat_len = fat_sectors * SECTOR;
    fs->root = (reserved + fats * fat_sectors) * SECTOR;
    fs->data = fs->root + root_sectors * SECTOR;

    if (reserved == 0 || fats == 0 || fat_sectors == 0 || fs->root_entries == 0 ||
        total > PART_SIZE / SECTOR || total * SECTOR <= fs->data)
    {
        return 1;
    }

    fs->clusters = (total * SECTOR - fs->data) / fs->cluster_size + 2;
    /* fewer clusters would be FAT12, more would be FAT32 */
    if (fs->clusters < 4085 + 2 || fs->clusters > 65524 + 2 || fs->clusters * 2 > fs->fat_len)
    {
        return 1;
    }

    fs->budget = 2 * fs->clusters;
    fs->file = (sc_file *)calloc(MAX_FILES, sizeof(sc_file));
    return fs->file == NULL;
}

static void fs_close(sc_fs *fs)
{
    int i;

    for (i = 0; fs->file && i < fs->count; i++)
    {
        free(fs->file[i].path);
    }
    free(fs->file);
    fs->file = NULL;
}

/* The data of a cluster, or NULL if the number is outside the file system. */
static const u8 *fs_cluster(const sc_fs *fs, u32 cluster)
{
    if (cluster < 2 || cluster >= fs->clusters)
    {
        return NULL;
    }
    return fs->img + fs->data + (cluster - 2) * fs->cluster_size;
}

static u32 fs_next(const sc_fs *fs, u32 cluster)
{
    return get16(fs->img + fs->fat + cluster * 2);
}

/* Names end up in windows and on a web page, so characters with a meaning there are left out. */
static char safe_char(u32 c)
{
    return (c >= ' ' && c < 127 && !strchr("/\\\"<>&|%'", (int)c)) ? (char)c : '?';
}

static void short_name(const u8 *entry, char *name)
{
    int i, len = 0;

    for (i = 0; i < 11; i++)
    {
        u8 c = entry[i];

        if (i == 8 && entry[8] != ' ')
        {
            name[len++] = '.';
        }
        /* byte 12 says if the name or the extension is in lower case */
        if (c >= 'A' && c <= 'Z' && (entry[12] & (i < 8 ? 0x08 : 0x10)))
        {
            c = (u8)(c + 32);
        }
        if (c != ' ')
        {
            name[len++] = safe_char(c);
        }
    }
    name[len] = 0;
}

static u8 short_sum(const u8 *entry)
{
    int i;
    u8 sum = 0;

    for (i = 0; i < 11; i++)
    {
        sum = (u8)(((sum & 1) << 7) + (sum >> 1) + entry[i]);
    }
    return sum;
}

static int fs_scan(sc_fs *fs, const char *base, u32 cluster, int depth);

/*
 * Go through one piece of a directory. lname collects the parts of a long name,
 * which come before the entry they belong to. Returns 1 at the end mark, -1 on error.
 */
static int fs_scan_piece(sc_fs *fs, const char *base, const u8 *entry, u32 num, int depth, char *lname, int *lsum)
{
    static const u8 pos[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    char name[264];
    sc_file *file;
    u32 i, n, k, c;

    for (i = 0; i < num; i++, entry += 32)
    {
        if (entry[0] == 0)
        {
            return 1;
        }
        if (entry[0] == 0xE5)
        {
            *lsum = -1;
            continue;
        }
        if ((entry[11] & 0x3F) == 0x0F)
        {
            n = entry[0] & 0x1F;
            if (entry[0] & 0x40)
            {
                memset(lname, 0, 264);
                *lsum = entry[13];
            }
            if (n < 1 || n > 20 || *lsum != entry[13])
            {
                *lsum = -1;
                continue;
            }
            for (k = 0; k < 13; k++)
            {
                c = get16(entry + pos[k]);
                if (c == 0 || c == 0xFFFF)
                {
                    break;
                }
                lname[(n - 1) * 13 + k] = safe_char(c);
            }
            continue;
        }
        if (entry[11] & 0x08)
        {
            *lsum = -1;     /* volume label */
            continue;
        }

        if (*lsum == short_sum(entry) && lname[0])
        {
            strcpy(name, lname);
        }
        else
        {
            short_name(entry, name);
        }
        *lsum = -1;

        if (entry[0] == '.' && (entry[11] & 0x10))
        {
            continue;       /* . and .. */
        }
        if (fs->count >= MAX_FILES || strlen(base) + strlen(name) + 2 > MAX_PATH_LEN)
        {
            return -1;
        }

        file = fs->file + fs->count;
        file->path = (char *)malloc(strlen(base) + strlen(name) + 2);
        if (!file->path)
        {
            return -1;
        }
        sprintf(file->path, "%s%s%s", base, base[0] ? "/" : "", name);
        memcpy(file->shortname, entry, 11);
        file->dir = (entry[11] & 0x10) ? 1 : 0;
        file->cluster = get16(entry + 26);
        file->size = get32(entry + 28);
        fs->count++;

        if (file->dir && fs_scan(fs, file->path, file->cluster, depth + 1))
        {
            return -1;
        }
    }
    return 0;
}

static int fs_scan(sc_fs *fs, const char *base, u32 cluster, int depth)
{
    char lname[264] = { 0 };
    int lsum = -1;
    int rc = 0;
    const u8 *data;

    if (depth > MAX_DEPTH)
    {
        return -1;
    }
    if (depth == 0)
    {
        return fs_scan_piece(fs, base, fs->img + fs->root, fs->root_entries, depth, lname, &lsum) < 0 ? -1 : 0;
    }

    /* Also go through the clusters after the end mark, to see if the list is damaged. */
    while (rc >= 0 && cluster < CLUSTER_END)
    {
        data = fs_cluster(fs, cluster);
        if (!data || fs->budget-- == 0)
        {
            return -1;
        }
        if (rc == 0)
        {
            rc = fs_scan_piece(fs, base, data, fs->cluster_size / 32, depth, lname, &lsum);
        }
        cluster = fs_next(fs, cluster);
    }
    return rc < 0 ? -1 : 0;
}

static sc_file *fs_find(sc_fs *fs, const char *path)
{
    int i;

    for (i = 0; i < fs->count; i++)
    {
        if (same_name(fs->file[i].path, path))
        {
            return fs->file + i;
        }
    }
    return NULL;
}

/* 1 if both files have the same size and content. any_content is for the boot log, which changes with each start. */
static int same_file(const sc_fs *fa, const sc_file *a, const sc_fs *fb, const sc_file *b, int any_content)
{
    u32 ca = a->cluster, cb = b->cluster, oa = 0, ob = 0, left = a->size, n;
    const u8 *da, *db;

    if (a->dir != b->dir || (!a->dir && a->size != b->size))
    {
        return 0;
    }
    if (a->dir)
    {
        return 1;
    }

    while (left > 0)
    {
        da = fs_cluster(fa, ca);
        db = fs_cluster(fb, cb);
        if (!da || !db)
        {
            return 0;
        }
        n = left;
        n = n < fa->cluster_size - oa ? n : fa->cluster_size - oa;
        n = n < fb->cluster_size - ob ? n : fb->cluster_size - ob;
        if (!any_content && memcmp(da + oa, db + ob, n))
        {
            return 0;
        }
        left -= n;
        oa += n;
        ob += n;
        if (oa == fa->cluster_size)
        {
            oa = 0;
            ca = fs_next(fa, ca);
        }
        if (ob == fb->cluster_size)
        {
            ob = 0;
            cb = fs_next(fb, cb);
        }
    }

    /* The list of clusters has to end where the file ends. Not every program
       reads a file with a damaged list. b is the one on the stick. */
    if (ob > 0)
    {
        cb = fs_next(fb, cb);
    }
    return b->size == 0 || cb >= CLUSTER_END;
}

/* The version in grub/grub.cfg, or an empty string */
static void fs_version(sc_fs *fs, char *version, u32 max)
{
    static const char key[] = "set VENTOY_VERSION=\"";
    sc_file *file = fs_find(fs, "grub/grub.cfg");
    u32 cluster, i, k = 0, len = 0, left;
    const u8 *data;

    version[0] = 0;
    if (!file || file->dir)
    {
        return;
    }
    left = file->size;
    for (cluster = file->cluster; left > 0 && (data = fs_cluster(fs, cluster)) != NULL; cluster = fs_next(fs, cluster))
    {
        for (i = 0; i < fs->cluster_size && left > 0; i++, left--)
        {
            if (key[k])
            {
                k = (data[i] == (u8)key[k]) ? k + 1 : (data[i] == (u8)key[0] ? 1 : 0);
            }
            else if (((data[i] >= '0' && data[i] <= '9') || data[i] == '.' || data[i] == '-') && len + 1 < max)
            {
                version[len++] = (char)data[i];
                version[len] = 0;
            }
            else
            {
                return;
            }
        }
    }
}

/* Without Secure Boot support the installers delete these, see vtoycli/partresize.c and PhyDrive.c. */
static int is_secureboot_file(const char *path)
{
    static const char *name[] =
    {
        "EFI/BOOT/grubx64.efi", "EFI/BOOT/grubx64_real.efi", "EFI/BOOT/MokManager.efi", "EFI/BOOT/mmx64.efi",
        "EFI/BOOT/fbx64.efi", "EFI/BOOT/fbx64.lst", "EFI/BOOT/grub.efi", "ENROLL_THIS_KEY_IN_MOKMANAGER.cer",
        "EFI/BOOT/BOOTIA32.EFI", "EFI/BOOT/grubia32.efi", "EFI/BOOT/grubia32_real.efi", "EFI/BOOT/mmia32.efi",
    };
    u32 i;

    for (i = 0; i < sizeof(name) / sizeof(name[0]); i++)
    {
        if (same_name(path, name[i]))
        {
            return 1;
        }
    }
    return 0;
}

/* Windows and macOS put these on every drive. Nothing on the stick reads them. */
static int is_system_file(const char *path)
{
    return starts_with(path, "System Volume Information") || starts_with(path, "$RECYCLE.BIN") ||
           starts_with(path, ".fseventsd") || starts_with(path, ".Spotlight-V100") ||
           starts_with(path, ".Trashes") || starts_with(path, ".TemporaryItems");
}

static void compare_files(sc_report *r, sc_fs *good, sc_fs *disk)
{
    int i, j, stripped, ignored = 0;
    sc_file *want, *have, *real, *content;

    real = fs_find(good, "EFI/BOOT/grubx64_real.efi");
    /* Did the installer leave Secure Boot out? The edition Ultraparanoia never has it. */
    stripped = real && !fs_find(disk, "EFI/BOOT/grubx64_real.efi");

    for (i = 0; i < good->count; i++)
    {
        want = good->file + i;
        content = want;
        if (stripped && same_name(want->path, "EFI/BOOT/BOOTX64.EFI"))
        {
            content = real;     /* the installers put GRUB itself in its place */
        }

        have = NULL;
        for (j = 0; j < disk->count && !have; j++)
        {
            if (!disk->file[j].match && same_name(disk->file[j].path, want->path) &&
                memcmp(disk->file[j].shortname, want->shortname, 11) == 0)
            {
                have = disk->file + j;
            }
        }

        if (have)
        {
            have->match = 1;
            if (!same_file(good, content, disk, have, same_name(want->path, STICKCHECK_LOG_NAME) || same_name(want->path, STICKCHECK_SUMS_NAME)))
            {
                differs(r, SC_CHANGED, want->path);
            }
        }
        else if (!stripped || !is_secureboot_file(want->path))
        {
            differs(r, SC_MISSING, want->path);
        }
    }

    for (j = 0; j < disk->count; j++)
    {
        if (disk->file[j].match)
        {
            continue;
        }
        if (is_system_file(disk->file[j].path))
        {
            ignored++;
        }
        else
        {
            differs(r, SC_ADDED, disk->file[j].path);
        }
    }

    say_number(r, SC_PACKAGE_FILES, good->count);
    say_number(r, SC_STICK_FILES, disk->count);
    if (ignored)
    {
        say_number(r, SC_SYSTEM_FILES, ignored);
    }
    say(r, real && !stripped ? SC_SECURE_BOOT_YES : SC_SECURE_BOOT_NO, "");
}

/* Where partition 2 starts, or 0 if this is not the layout that the installers make. */
static u32 find_part2(const u8 *head, int gpt)
{
    u32 table, size, first, last;
    const u8 *entry;

    if (get16(head + 510) != 0xAA55)
    {
        return 0;
    }
    if (!gpt)
    {
        entry = head + 446 + 16;
        return get32(entry + 12) == PART_SIZE / SECTOR ? get32(entry + 8) : 0;
    }

    if (memcmp(head + SECTOR, "EFI PART", 8))
    {
        return 0;
    }
    table = get32(head + SECTOR + 72);
    size = get32(head + SECTOR + 84);
    if (table < 2 || table > 2000 || size < 128 || size > 4096)
    {
        return 0;
    }
    entry = head + table * SECTOR + size;
    first = get32(entry + 32);
    last = get32(entry + 40);
    /* The numbers have 64 bits. A disk above 2 TB cannot be checked. */
    if (get32(entry + 36) || get32(entry + 44) || last - first + 1 != PART_SIZE / SECTOR)
    {
        return 0;
    }
    return first;
}

/* Add the letters, digits and "-" that text starts with to name. */
static void add_word(char *name, const char *text)
{
    size_t len = strlen(name);

    while (len < STICKCHECK_NAME_LEN - 1 && ((*text >= '0' && *text <= '9') || (*text >= 'A' && *text <= 'Z') ||
        (*text >= 'a' && *text <= 'z') || *text == '-'))
    {
        name[len++] = *text++;
    }
    name[len] = 0;
}

void stickcheck_product(char *name, const char *grub_cfg)
{
    /* INSTALL/grub/grub.cfg: set VTOY_TEXT_MENU_VER="LibreVentoy $VENTOY_VERSION BIOS".
       build/pack.sh adds the edition to the name. Ventoy's own file has "Ventoy". */
    static const char key[] = "VTOY_TEXT_MENU_VER=\"";
    const char *pos = strstr(grub_cfg, key);

    name[0] = 0;
    if (pos)
    {
        add_word(name, pos + sizeof(key) - 1);
    }
    if (name[0] == 0)
    {
        add_word(name, "Ventoy");   /* versions before this setting */
    }
    else if (strcmp(name, "LibreVentoy") == 0)
    {
        /* The normal edition does not name itself. Since 1.1.19-1.18 the version
           begins with that of Ventoy, before that it was 1.17.1 and so on. */
        pos = strstr(grub_cfg, "VENTOY_VERSION=\"1.");
        if (pos && (strcspn(pos, "-") < strcspn(pos, "\r\n") || atoi(pos + 18) >= 16))
        {
            add_word(name, "-Standard");
        }
    }
}

void stickcheck_package(char *name, const char *edition)
{
    name[0] = 0;
    add_word(name, "LibreVentoy");
    if ((edition[0] >= 'A' && edition[0] <= 'Z') || (edition[0] >= 'a' && edition[0] <= 'z'))
    {
        add_word(name, "-");
        add_word(name, edition);
    }
}

stickcheck_text stickcheck_verdict(int result, int line)
{
    switch (result)
    {
        case STICKCHECK_OK:
            return line == 0 ? SC_OK : line == 1 ? SC_OK_NOTE : SC_MAX;
        case STICKCHECK_DIFFERENT:
            return line == 0 ? SC_DIFFERENT : line == 1 ? SC_DIFFERENT_NOTE : SC_MAX;
        default:
            return line == 0 ? SC_FAILED : SC_MAX;
    }
}

const char * stickcheck_key(stickcheck_text id)
{
    static const char * const key[] =
    {
#define STICKCHECK_X(Name, Text) "STR_CHECK_" #Name,
        STICKCHECK_TEXTS(STICKCHECK_X)
#undef STICKCHECK_X
    };
    return key[id];
}

void stickcheck_english(char *out, stickcheck_text id, const char *arg)
{
    static const char * const text[] =
    {
#define STICKCHECK_X(Name, Text) Text,
        STICKCHECK_TEXTS(STICKCHECK_X)
#undef STICKCHECK_X
    };
    const char *place = strstr(text[id], "%s");
    size_t before = place ? (size_t)(place - text[id]) : strlen(text[id]);

    /* The texts are short, and stickcheck() gives no arg longer than MAX_PATH_LEN. */
    memcpy(out, text[id], before);
    strcpy(out + before, place ? arg : "");
    if (place)
    {
        strcat(out, place + 2);
    }
}

static unsigned long log_number(const char *slot)
{
    unsigned long number = 0;
    const char *p = slot + sizeof(LOG_MARK) - 1;
    int i;

    if (memcmp(slot, LOG_MARK, sizeof(LOG_MARK) - 1) == 0)
    {
        for (i = 0; i < 9 && p[i] >= '0' && p[i] <= '9'; i++)
        {
            number = number * 10 + (unsigned long)(p[i] - '0');
        }
    }
    return number;
}

/* Partition 2 of a stick in memory, to free even after an error. 0 if disk can be used. */
static int read_part2(stickcheck_read_pf read_disk, void *ctx, u8 **data, sc_fs *disk)
{
    int rc = 1;
    u32 start;
    u8 *head;

    memset(disk, 0, sizeof(*disk));
    head = (u8 *)malloc(HEAD_SIZE);
    *data = (u8 *)malloc(PART_SIZE);
    if (head && *data && !read_disk(ctx, 0, head, HEAD_SIZE))
    {
        start = find_part2(head, head[450] == 0xEE);
        rc = start < 2048 || read_disk(ctx, (unsigned long long)start * SECTOR, *data, PART_SIZE) ||
             fs_open(disk, *data) || fs_scan(disk, "", 0, 0);
    }
    free(head);
    return rc;
}

/* Copy a file out of a partition, or to into it if part is not NULL. 0 if it is there with this size. */
static int copy_file(sc_fs *fs, const char *name, u8 *content, u32 size, u8 *part)
{
    int step;
    u32 cluster, n, pos;
    const u8 *at;
    sc_file *file = fs_find(fs, name);

    if (!file || file->dir || file->size != size)
    {
        return 1;
    }
    /* First only look if all of the file is there, then copy. */
    for (step = 0; step < 2; step++)
    {
        for (cluster = file->cluster, pos = 0; pos < size; cluster = fs_next(fs, cluster), pos += n)
        {
            at = fs_cluster(fs, cluster);
            if (!at)
            {
                return 1;
            }
            n = size - pos < fs->cluster_size ? size - pos : fs->cluster_size;
            if (step && part)
            {
                memcpy(part + (at - part), content + pos, n);
            }
            else if (step)
            {
                memcpy(content + pos, at, n);
            }
        }
    }
    return 0;
}

/* What an update keeps: one byte for each file that says if it is there, then the files. */
static const struct
{
    const char *name;
    u32 size;
} g_kept[] =
{
    { STICKCHECK_SUMS_NAME, SUMS_SIZE },
    { STICKCHECK_LOG_NAME, LOG_SLOTS * LOG_SLOT_LEN }
};
#define KEPT_FILES (int)(sizeof(g_kept) / sizeof(g_kept[0]))

unsigned char *stickcheck_load_kept(stickcheck_read_pf read_disk, void *ctx)
{
    int i, found = 0;
    u32 pos = KEPT_FILES;
    u8 *data = NULL, *kept;
    sc_fs disk;

    kept = (u8 *)calloc(1, KEPT_FILES + SUMS_SIZE + LOG_SLOTS * LOG_SLOT_LEN);
    if (kept && !read_part2(read_disk, ctx, &data, &disk))
    {
        for (i = 0; i < KEPT_FILES; pos += g_kept[i++].size)
        {
            kept[i] = !copy_file(&disk, g_kept[i].name, kept + pos, g_kept[i].size, NULL);
            found += kept[i];
        }
    }
    if (kept)
    {
        fs_close(&disk);
    }
    free(data);
    if (!found)
    {
        free(kept);
        kept = NULL;
    }
    return kept;
}

int stickcheck_put_kept(unsigned char *part, const unsigned char *kept)
{
    int i, done = 0;
    u32 pos = KEPT_FILES;
    sc_fs fs;

    memset(&fs, 0, sizeof(fs));
    if (!fs_open(&fs, part) && !fs_scan(&fs, "", 0, 0))
    {
        for (i = 0; i < KEPT_FILES; pos += g_kept[i++].size)
        {
            if (kept[i] && !copy_file(&fs, g_kept[i].name, (u8 *)kept + pos, g_kept[i].size, part))
            {
                done++;
            }
        }
    }
    fs_close(&fs);
    return done ? 0 : 1;
}

/*
 * The saved log is for showing to others, so it has no serial numbers and no
 * network addresses. What to look for comes from real logs: the kernel writes
 * "usb 1-2: SerialNumber: AB12CD34EF56", but also "SerialNumber=3", which is
 * only an index, and "eth0: RTL8125B, 02:00:...". Start options can have
 * "serialno=" and "BOOTIF=01-02-00-...".
 */
#define CENSOR_SERIAL "[serial number removed by LibreVentoy]"
#define CENSOR_MAC    "[MAC address removed by LibreVentoy]"
#define CENSOR_MAX    256

typedef struct sc_censor
{
    const char *serial[CENSOR_MAX];     /* found after a word such as "SerialNumber:" */
    int len[CENSOR_MAX];
    int count;
    int serials;                        /* how many places were changed */
    int macs;
} sc_censor;

static int is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static int is_hex(char c)
{
    return is_digit(c) || ((c | 32) >= 'a' && (c | 32) <= 'f');
}

static int is_alnum(char c)
{
    return is_digit(c) || ((c | 32) >= 'a' && (c | 32) <= 'z');
}

/* Does the text begin with word? Small and capital letters are the same, word is in small ones. */
static int has_word(const char *p, const char *end, const char *word)
{
    for (; *word; word++, p++)
    {
        if (p >= end || (*p >= 'A' && *p <= 'Z' ? *p + 32 : *p) != *word)
        {
            return 0;
        }
    }
    return 1;
}

/* Is the name of a serial number at p? Returns the length of the number, and where it is. end is the end of the line. */
static int serial_at(const char *p, const char *end, const char **value)
{
    static const char *const number[] = { "number", "num", "no", "nr" };
    int i, sure = 0, digits = 0, len;
    const char *q, *v;

    /* "Steam Deck 'NUMBER' connected", drivers/hid/hid-steam.c in Linux */
    i = has_word(p, end, "steam controller '") ? 18 : has_word(p, end, "steam deck '") ? 12 : 0;
    if (i)
    {
        v = p + i;
        for (q = v; q < end && *q != '\''; q++)
        {
        }
        *value = v;
        return q < end ? (int)(q - v) : 0;
    }
    if (has_word(p, end, "wwn") || has_word(p, end, "naa.") || has_word(p, end, "eui."))
    {
        for (q = p + 3; q < end && (*q == '.' || *q == '-' || *q == ':' || *q == '=' || *q == ' '); q++)
        {
        }
        q += has_word(q, end, "0x") ? 2 : 0;
        for (v = q; q < end && is_hex(*q); q++)
        {
        }
        *value = v;
        return q - v >= 12 ? (int)(q - v) : 0;
    }
    if (!has_word(p, end, "serial"))
    {
        return 0;
    }

    q = p + 6;
    q += q < end && (*q == ' ' || *q == '_' || *q == '-');
    for (i = 0; i < 4 && !sure; i++)
    {
        if (has_word(q, end, number[i]))
        {
            q += strlen(number[i]);
            sure = 1;
        }
    }
    q += has_word(q, end, "_short") ? 6 : has_word(q, end, "short") ? 5 : 0;      /* ID_SERIAL_SHORT of udev */
    for (; q < end && *q == ' '; q++)
    {
    }
    if (q >= end || (*q != ':' && *q != '='))
    {
        return 0;
    }
    sure = sure && *q == ':';       /* then it goes to the end of the line, and can have spaces */
    for (q++; q < end && (*q == ' ' || *q == '"' || *q == '\'' || *q == '<'); q++)
    {
    }
    for (v = q; q < end && (sure || is_alnum(*q) || *q == '_' || *q == '.' || *q == '-'); q++)
    {
    }
    for (; q > v && q[-1] == ' '; q--)
    {
    }
    len = (int)(q - v);
    for (i = 0; i < len; i++)
    {
        digits += is_digit(v[i]);
    }
    *value = v;
    /* "SerialNumber=3" is an index, and "serial: 8250/16550 driver" is a driver. */
    if ((digits == len && len <= 3) || (!sure && (digits == 0 || len < 6 || (q < end && *q == '/'))))
    {
        return 0;
    }
    return len;
}

/* The length of a network address at p. With 7 or 8 pairs it has a type in front, or is an EUI-64. */
static int mac_at(const char *p, const char *end)
{
    int pairs = 0, plain = 1;
    char sep = 0;
    const char *q = p;

    while (end - q >= 2 && is_hex(q[0]) && is_hex(q[1]))
    {
        plain = plain && q[0] == q[1] && (q[0] == '0' || (q[0] | 32) == 'f');       /* nobody's address */
        pairs++;
        q += 2;
        if (end - q < 3 || (q[0] != ':' && q[0] != '-') || (sep && q[0] != sep) || !is_hex(q[1]))
        {
            break;
        }
        sep = *q++;
    }
    return pairs >= 6 && pairs <= 8 && !plain && (q >= end || !is_alnum(*q)) ? (int)(q - p) : 0;
}

/* One of the numbers that are already known, in another place such as "usb-Name_NUMBER-0:0" */
static int known_serial_at(const sc_censor *c, const char *p, const char *end)
{
    int i;

    for (i = 0; i < c->count; i++)
    {
        if (end - p >= c->len[i] && memcmp(p, c->serial[i], c->len[i]) == 0 &&
            (end - p == c->len[i] || !is_alnum(p[c->len[i]])))
        {
            return c->len[i];
        }
    }
    return 0;
}

static void remember_serial(sc_censor *c, const char *value, int len)
{
    int i, digits = 0;

    for (i = 0; i < len; i++)
    {
        digits += is_digit(value[i]);
    }
    if (len >= 6 && digits && c->count < CENSOR_MAX && !known_serial_at(c, value, value + len))
    {
        c->serial[c->count] = value;
        c->len[c->count++] = len;
    }
}

/* Without out, only look for serial numbers and count. */
static void censor(sc_censor *c, const char *text, const char *end, FILE *out)
{
    int len;
    const char *p, *line = text, *value;

    c->serials = c->macs = 0;
    for (p = text; p < end;)
    {
        if (p >= line)
        {
            for (line = p; line < end && *line != '\n'; line++)
            {
            }
            line++;     /* the next line */
        }
        value = p;
        len = serial_at(p, line - 1, &value);
        if (len)
        {
            remember_serial(c, value, len);
        }
        else if (p == text || !is_alnum(p[-1]))
        {
            len = known_serial_at(c, p, line - 1);
        }
        if (len)
        {
            c->serials++;
            if (out)
            {
                fwrite(p, 1, value - p, out);
                fputs(CENSOR_SERIAL, out);
            }
            p = value + len;
            continue;
        }
        len = p == text || (!is_alnum(p[-1]) && p[-1] != ':' && p[-1] != '-') ? mac_at(p, line - 1) : 0;
        if (len)
        {
            c->macs++;
            if (out)
            {
                fputs(CENSOR_MAC, out);
            }
            p += len;
            continue;
        }
        if (out)
        {
            fputc(*p, out);
        }
        p++;
    }
}

int stickcheck_save_log(stickcheck_read_pf read_disk, void *ctx, const char *path)
{
    static const char kernel[] = "--- Messages of the kernel\n";
    int i, next, rc = 1;
    unsigned long number, last = 0;
    char *text, *copy, *to, *p, *end;
    u8 *data = NULL;
    sc_censor *c;
    sc_fs disk;
    FILE *out;

    text = (char *)malloc(LOG_SLOTS * LOG_SLOT_LEN);
    to = copy = (char *)malloc(LOG_SLOTS * LOG_SLOT_LEN);
    c = (sc_censor *)calloc(1, sizeof(sc_censor));
    if (read_part2(read_disk, ctx, &data, &disk) || !text || !copy || !c ||
        copy_file(&disk, STICKCHECK_LOG_NAME, (u8 *)text, LOG_SLOTS * LOG_SLOT_LEN, NULL))
    {
        goto end;
    }

    /* From the oldest start to the newest one, without the empty rest of each place. */
    for (;;)
    {
        next = -1;
        for (i = 0; i < LOG_SLOTS; i++)
        {
            number = log_number(text + i * LOG_SLOT_LEN);
            if (number > last && (next < 0 || number < log_number(text + next * LOG_SLOT_LEN)))
            {
                next = i;
            }
        }
        if (next < 0)
        {
            break;
        }
        last = log_number(text + next * LOG_SLOT_LEN);

        p = text + next * LOG_SLOT_LEN;
        for (end = p + LOG_SLOT_LEN; p < end; p++)
        {
            /* The first of these lines is cut, maybe in the word that says what a number is. */
            if (p - text >= (int)sizeof(kernel) - 1 && end - p > 1 && *p != '[' &&
                memcmp(p - (sizeof(kernel) - 1), kernel, sizeof(kernel) - 1) == 0)
            {
                for (; p < end - 1 && *p != '\n'; p++)
                {
                }
            }
            /* no control characters, and no more than one empty line */
            if (*p == '\n' ? (p + 2 >= end || p[1] != '\n' || p[2] != '\n') : (*p == '\t' || (u8)*p >= ' '))
            {
                *to++ = *p;
            }
        }
    }
    if (to == copy)
    {
        goto end;
    }

    /* The first time finds the numbers, the second one counts all places that have them. */
    censor(c, copy, to, NULL);
    censor(c, copy, to, NULL);
    out = fopen(path, "wb");
    if (out)
    {
        fprintf(out, "*** CENSORED BY LIBREVENTOY: serial numbers and MAC addresses are not in this copy of the boot log. ***\n"
                     "Removed: %d x serial number, %d x MAC address. Each place says \"removed by LibreVentoy\".\n"
                     "The log on the stick still has them. The names of your ISO files are still in this copy.\n\n",
                c->serials, c->macs);
        censor(c, copy, to, out);
        rc = ferror(out) ? 1 : 0;
        rc = fclose(out) ? 1 : rc;
    }

end:
    fs_close(&disk);
    free(data);
    free(text);
    free(copy);
    free(c);
    return rc;
}

int stickcheck
(
    stickcheck_read_pf read_disk,
    stickcheck_print_pf print,
    void *ctx,
    const unsigned char *boot,
    const unsigned char *core, unsigned int core_len,
    const unsigned char *part, unsigned int part_len
)
{
    int rc = STICKCHECK_FAILED;
    int gpt;
    u32 start, core_start, patch;
    char version[32], package[32];
    u8 *head = NULL, *data = NULL, *want = NULL;
    sc_report r;
    sc_fs good, disk;

    memset(&good, 0, sizeof(good));
    memset(&disk, 0, sizeof(disk));
    memset(&r, 0, sizeof(r));
    r.print = print;
    r.ctx = ctx;

    /* The installers keep sector 2040 to 2047, so core.img has to end before. */
    if (part_len != PART_SIZE || core_len < SECTOR || core_len > (2040 - 34) * SECTOR ||
        fs_open(&good, part) || fs_scan(&good, "", 0, 0))
    {
        print(ctx, SC_PACKAGE_DAMAGED, "");
        goto end;
    }

    head = (u8 *)malloc(HEAD_SIZE);
    data = (u8 *)malloc(PART_SIZE);
    want = (u8 *)malloc(SECTOR + core_len);
    if (!head || !data || !want)
    {
        print(ctx, SC_NO_MEMORY, "");
        goto end;
    }

    if (read_disk(ctx, 0, head, HEAD_SIZE))
    {
        print(ctx, SC_DISK_UNREADABLE, "");
        goto end;
    }
    gpt = head[450] == 0xEE;
    start = find_part2(head, gpt);
    if (start < 2048)
    {
        print(ctx, SC_NO_STICK, "");
        goto end;
    }
    if (read_disk(ctx, (unsigned long long)start * SECTOR, data, PART_SIZE))
    {
        print(ctx, SC_PART_UNREADABLE, "");
        goto end;
    }
    if (fs_open(&disk, data) || fs_scan(&disk, "", 0, 0))
    {
        print(ctx, SC_PART_DAMAGED, "");
        rc = STICKCHECK_DIFFERENT;
        goto end;
    }

    fs_version(&good, package, sizeof(package));
    fs_version(&disk, version, sizeof(version));
    say(&r, SC_STICK_VERSION, version[0] ? version : "?");
    say(&r, SC_PACKAGE_VERSION, package);
    if (version[0] && strcmp(version, package))
    {
        print(ctx, SC_OTHER_VERSION, "");
        goto end;
    }

    /* Boot sector: bytes 384 to 399 are the ID of the stick, 440 to 445 belong to the partition table. */
    memcpy(want, boot, SECTOR);
    core_start = 1;
    if (gpt)
    {
        want[92] = 0x22;        /* where core.img is, see VentoyWorker.sh */
        core_start = 34;
    }
    if (memcmp(want, head, 384) || memcmp(want + 400, head + 400, 40))
    {
        differs(&r, SC_BOOT_SECTOR, "");
    }

    memcpy(want, core, core_len);
    if (gpt)
    {
        patch = 17908 - 34 * SECTOR;    /* the rest of core.img, see VentoyWorker.sh */
        want[patch] = 0x23;
    }
    if (memcmp(want, head + core_start * SECTOR, core_len))
    {
        differs(&r, SC_BOOT_LOADER, "");
    }

    /* Byte 37 of a FAT16 boot sector says if it was unmounted cleanly. */
    if (memcmp(part, data, 37) || memcmp(part + 38, data + 38, SECTOR - 38))
    {
        differs(&r, SC_PART_SECTOR, "");
    }

    compare_files(&r, &good, &disk);
    if (r.different > MAX_REPORT)
    {
        print(ctx, SC_MORE, "");
    }
    rc = r.different ? STICKCHECK_DIFFERENT : STICKCHECK_OK;

end:
    fs_close(&good);
    fs_close(&disk);
    free(head);
    free(data);
    free(want);
    return rc;
}
