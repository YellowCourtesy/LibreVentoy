/******************************************************************************
 * isomount.c ---- "Check ISOs" on Linux: find or mount partition 1 first
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include "isomount.h"

/* /proc/mounts writes a space, a tab, a line end and a backslash as \040 and so on. */
static void unescape(char *text)
{
    char *out = text;

    while (*text)
    {
        if (text[0] == '\\' && text[1] >= '0' && text[1] <= '3' && text[2] >= '0' && text[2] <= '7' && text[3] >= '0' && text[3] <= '7')
        {
            *out++ = (char)((text[1] - '0') * 64 + (text[2] - '0') * 8 + text[3] - '0');
            text += 4;
        }
        else
        {
            *out++ = *text++;
        }
    }
    *out = 0;
}

/* Returns 0 and the folder if the partition is mounted. */
static int find_mount(const char *part, char *folder, size_t len)
{
    char line[2 * PATH_MAX];
    char want[PATH_MAX], have[PATH_MAX];
    char *place, *end;
    int rc = 1;
    FILE *f;

    if (!realpath(part, want))
    {
        return 1;
    }
    f = fopen("/proc/mounts", "r");
    if (!f)
    {
        return 1;
    }
    while (rc && fgets(line, sizeof(line), f))
    {
        place = strchr(line, ' ');
        end = place ? strchr(place + 1, ' ') : NULL;
        if (line[0] != '/' || !end)
        {
            continue;
        }
        *place++ = 0;
        *end = 0;
        unescape(line);
        unescape(place);
        if (realpath(line, have) && strcmp(have, want) == 0 && strlen(place) < len)
        {
            strcpy(folder, place);
            rc = 0;
        }
    }
    fclose(f);
    return rc;
}

/* Mount the partition. For the quick check read-only. The kernel loads the module of a file system by itself. */
static int mount_part(const char *part, const char *folder, int full)
{
    /* what the installers and Ventoy's documentation allow for partition 1 */
    static const char * const type[] = { "exfat", "ntfs3", "vfat", "ext4", "xfs", "btrfs", "udf" };
    unsigned long flags = MS_NOSUID | MS_NODEV | MS_NOEXEC;
    unsigned int i;
    int readonly;

    for (readonly = full ? 0 : 1; readonly < 2; readonly++)
    {
        for (i = 0; i < sizeof(type) / sizeof(type[0]); i++)
        {
            if (mount(part, folder, type[i], flags | (readonly ? MS_RDONLY : 0), NULL) == 0)
            {
                return 0;
            }
        }
    }
    return 1;
}

int isocheck_partition(const char *part, int full, stickcheck_print_pf print, isocheck_progress_pf progress, void *ctx)
{
    char folder[PATH_MAX];
    char temp[] = "/tmp/libreventoy-XXXXXX";
    struct stat st;
    int rc;

    if (stat(part, &st) == 0 && S_ISDIR(st.st_mode))
    {
        return isocheck(part, full, print, progress, ctx);
    }
    if (find_mount(part, folder, sizeof(folder)) == 0)
    {
        return isocheck(folder, full, print, progress, ctx);
    }

    if (!mkdtemp(temp))
    {
        print(ctx, SC_ISO_NO_PART, "");
        return STICKCHECK_FAILED;
    }
    if (mount_part(part, temp, full))
    {
        rmdir(temp);
        print(ctx, SC_ISO_NO_PART, "");
        return STICKCHECK_FAILED;
    }
    rc = isocheck(temp, full, print, progress, ctx);
    if (umount(temp))
    {
        sync();
        umount2(temp, MNT_DETACH);
    }
    rmdir(temp);
    return rc;
}
