/******************************************************************************
 * ventoy_bootlog.c ---- keep a log of each start on the stick
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * GRUB cannot create files or make them longer. So build/pack.sh puts the file
 * boot_log.txt with a fixed size into partition 2, and this writes into the
 * sectors that the file has. The file system itself never changes.
 *
 * The file has a place for each of the last VTOY_LOG_SLOTS starts. The first
 * part of a place is written here. The second part is for the system that gets
 * started: IMG/cpio/ventoy/hook/ventoy-hook-lib.sh and vtoyjump/vtoyjump/vtoyjump.c.
 * StickCheck/stickcheck.c reads the file.
 */
#include <grub/types.h>
#include <grub/misc.h>
#include <grub/mm.h>
#include <grub/err.h>
#include <grub/dl.h>
#include <grub/disk.h>
#include <grub/device.h>
#include <grub/partition.h>
#include <grub/file.h>
#include <grub/env.h>
#include <grub/loader.h>
#include <grub/command.h>
#include <grub/extcmd.h>
#include <grub/datetime.h>
#ifdef GRUB_MACHINE_EFI
#include <grub/efi/efi.h>
#include <grub/efi/disk.h>
#endif
#include <grub/ventoy.h>
#include "ventoy_def.h"

GRUB_MOD_LICENSE ("GPLv3+");

#define VTOY_LOG_SECTOR    512
#define VTOY_LOG_SLOTS     16
#define VTOY_LOG_SLOT_LEN  32768
#define VTOY_LOG_MENU_LEN  12288    /* the first part of a place */
#define VTOY_LOG_KEEP      3072     /* if there is too much text, this much of its beginning stays */
#define VTOY_LOG_WRITES    100      /* for one start, not counting the last one */
#define VTOY_LOG_MARK      "=== LibreVentoy start "

int g_ventoy_log_detail = 0;

static char *g_log_buf = NULL;
static int g_log_pos = 0;                   /* end of the text */
static int g_log_saved = 0;                 /* everything before this is on the stick */
static int g_log_writes = 0;
static int g_log_active = 0;
static int g_log_busy = 0;
static int g_log_pause = 0;
static int g_log_slot = 0;
static grub_uint32_t g_log_sector = 0;      /* first sector of the place, counted from the start of partition 2 */
static char g_log_dev[64];
static void (*g_log_xputs)(const char *str) = NULL;
static grub_command_t g_log_boot_cmd = NULL;

typedef struct log_sectors
{
    int count;
    int broken;
    grub_disk_addr_t first;
}log_sectors;

static void ventoy_log_read_hook(grub_disk_addr_t sector, unsigned offset, unsigned length, void *data)
{
    log_sectors *s = (log_sectors *)data;

    if (s->count == 0)
    {
        s->first = sector;
    }

    if (offset || (length % VTOY_LOG_SECTOR) || sector != s->first + s->count)
    {
        s->broken = 1;
    }
    s->count += length / VTOY_LOG_SECTOR;
}

/*
 * Is the disk write-protected, as far as the firmware says? Ask this before each
 * write: after a refused one, UEFI firmware from EDK2 does not read the disk any more.
 */
int ventoy_disk_readonly(grub_disk_t disk)
{
#ifdef GRUB_MACHINE_EFI
    grub_efi_guid_t guid = GRUB_EFI_BLOCK_IO_GUID;
    grub_efi_handle_t handle = disk->dev->id == GRUB_DISK_DEVICE_EFIDISK_ID ? grub_efidisk_get_device_handle(disk) : NULL;
    grub_efi_block_io_t *bio = handle ? grub_efi_open_protocol(handle, &guid, GRUB_EFI_OPEN_PROTOCOL_GET_PROTOCOL) : NULL;

    return bio && bio->media && bio->media->read_only;
#else
    (void)disk;
    return 0;
#endif
}

/* Write the sectors from..to of the first part, or of the whole place. */
static void ventoy_log_write(int from, int to)
{
    grub_device_t dev;

    if (g_log_busy)
    {
        return;
    }

    g_log_busy = 1;
    grub_error_push();

    dev = grub_device_open(g_log_dev);
    if (dev && dev->disk && ventoy_disk_readonly(dev->disk))
    {
        grub_errno = GRUB_ERR_WRITE_ERROR;
    }
    else if (dev && dev->disk)
    {
        grub_disk_write(dev->disk, g_log_sector + from, 0, (grub_size_t)(to - from) * VTOY_LOG_SECTOR,
                        g_log_buf + from * VTOY_LOG_SECTOR);
    }

    if (dev == NULL || dev->disk == NULL || grub_errno)
    {
        /* For example a write-protected stick. The start goes on without a log. */
        g_log_active = 0;
        grub_errno = GRUB_ERR_NONE;
    }

    if (dev)
    {
        grub_device_close(dev);
    }

    grub_error_pop();
    g_log_busy = 0;
}

static void ventoy_log_save(void)
{
    if (g_log_active && g_log_pos > g_log_saved)
    {
        g_log_writes++;
        ventoy_log_write(g_log_saved / VTOY_LOG_SECTOR, (g_log_pos + VTOY_LOG_SECTOR - 1) / VTOY_LOG_SECTOR);
        g_log_saved = g_log_pos;
    }
}

static void ventoy_log_add(const char *str)
{
    int drop;

    for (; *str; str++)
    {
        if ((grub_uint8_t)*str < ' ' && *str != '\n' && *str != '\t')
        {
            continue;
        }

        if (g_log_pos >= VTOY_LOG_MENU_LEN)
        {
            /* Full: drop the older half of what comes after the beginning. */
            drop = (VTOY_LOG_MENU_LEN - VTOY_LOG_KEEP) / 2;
            grub_memmove(g_log_buf + VTOY_LOG_KEEP, g_log_buf + VTOY_LOG_KEEP + drop,
                         VTOY_LOG_MENU_LEN - VTOY_LOG_KEEP - drop);
            grub_memset(g_log_buf + VTOY_LOG_MENU_LEN - drop, '\n', drop);
            grub_memcpy(g_log_buf + VTOY_LOG_KEEP, "\n[...]\n", 7);
            g_log_pos = VTOY_LOG_MENU_LEN - drop;

            /* All of it moved, so all of it has to be written again. */
            ventoy_log_write(VTOY_LOG_KEEP / VTOY_LOG_SECTOR, VTOY_LOG_MENU_LEN / VTOY_LOG_SECTOR);
            g_log_saved = g_log_pos;
        }

        g_log_buf[g_log_pos++] = *str;
    }
}

/* For text that is no use in the log, such as a percentage that changes all the time. */
void ventoy_boot_log_pause(int pause)
{
    g_log_pause = pause;
}

/* Everything that goes to the screen as text also goes through here. */
static void ventoy_log_xputs(const char *str)
{
    int len;

    g_log_xputs(str);

    if (g_log_active && g_log_busy == 0 && g_log_pause == 0)
    {
        ventoy_log_add(str);

        /* At the end of a line, or when it waits for a key ("press Enter to continue ...") */
        len = (int)grub_strlen(str);
        if (g_log_writes < VTOY_LOG_WRITES &&
            ((len > 0 && str[len - 1] == '\n') || (len > 2 && grub_strcmp(str + len - 3, "...") == 0)))
        {
            ventoy_log_save();
        }
    }
}

/* The messages of debug(). They get written together with the next text on the screen. */
void ventoy_log_debug(const char *fmt, va_list args)
{
    char buf[512];

    if (g_log_active && g_log_busy == 0)
    {
        grub_vsnprintf(buf, sizeof(buf), fmt, args);
        ventoy_log_add(buf);
    }
}

/* What the started system needs to write into the second part, see ventoy_os_param in ventoy.h */
void ventoy_log_fill_os_param(ventoy_os_param *param)
{
    grub_uint32_t sector;

    if (g_log_active)
    {
        sector = grub_cpu_to_le32(g_log_sector + VTOY_LOG_MENU_LEN / VTOY_LOG_SECTOR);
        param->vtoy_reserved[12] = 1;
        param->vtoy_reserved[13] = (grub_uint8_t)g_ventoy_log_detail;
        param->vtoy_reserved[14] = (grub_uint8_t)g_log_slot;
        grub_memcpy(param->vtoy_reserved + 16, &sector, 4);
    }
}

static int ventoy_log_open_slot(void)
{
    int i;
    int rc = 1;
    unsigned long num;
    unsigned long last = 0;
    char head[64];
    const char *part;
    grub_file_t file;
    log_sectors sectors;
    struct grub_datetime now;

    /* "(hd0,2)", without the brackets */
    part = ventoy_get_env("vtoy_efi_part");
    if (part == NULL || part[0] != '(' || grub_strlen(part) >= sizeof(g_log_dev))
    {
        return 1;
    }
    grub_snprintf(g_log_dev, sizeof(g_log_dev), "%s", part + 1);
    if (g_log_dev[0])
    {
        g_log_dev[grub_strlen(g_log_dev) - 1] = 0;
    }

    file = ventoy_grub_file_open(VENTOY_FILE_TYPE, "%s/boot_log.txt", part);
    if (!file)
    {
        return 1;
    }

    if (file->size != VTOY_LOG_SLOTS * VTOY_LOG_SLOT_LEN || file->device->disk == NULL)
    {
        goto end;
    }

    for (i = 0; i < VTOY_LOG_SLOTS; i++)
    {
        grub_memset(head, 0, sizeof(head));
        grub_file_seek(file, (grub_off_t)i * VTOY_LOG_SLOT_LEN);
        if (grub_file_read(file, head, sizeof(head) - 1) != (grub_ssize_t)(sizeof(head) - 1))
        {
            goto end;
        }

        if (grub_strncmp(head, VTOY_LOG_MARK, sizeof(VTOY_LOG_MARK) - 1) == 0)
        {
            num = grub_strtoul(head + sizeof(VTOY_LOG_MARK) - 1, NULL, 10);
            if (num > last && num < 1000000000)
            {
                last = num;
            }
        }
    }

    last++;
    g_log_slot = (int)(last % VTOY_LOG_SLOTS);

    /* Where is this place on the disk? It has to be in one piece, as build/pack.sh makes it. */
    grub_memset(&sectors, 0, sizeof(sectors));
    grub_file_seek(file, (grub_off_t)g_log_slot * VTOY_LOG_SLOT_LEN);
    file->read_hook = ventoy_log_read_hook;
    file->read_hook_data = &sectors;
    i = (int)grub_file_read(file, g_log_buf, VTOY_LOG_SLOT_LEN);
    file->read_hook = 0;
    if (i != VTOY_LOG_SLOT_LEN || sectors.broken || sectors.count != VTOY_LOG_SLOT_LEN / VTOY_LOG_SECTOR)
    {
        goto end;
    }
    g_log_sector = (grub_uint32_t)(sectors.first - grub_partition_get_start(file->device->disk->partition));

    grub_memset(g_log_buf, '\n', VTOY_LOG_SLOT_LEN);
    grub_memset(&now, 0, sizeof(now));
    grub_get_datetime(&now);
    /* The clock of the computer. Windows sets it to local time, most other systems to UTC. */
    g_log_pos = grub_snprintf(g_log_buf, 128, VTOY_LOG_MARK "%lu === %04d-%02d-%02d %02d:%02d:%02d\n", last,
                              now.year, now.month, now.day, now.hour, now.minute, now.second);
    g_log_buf[g_log_pos] = '\n';    /* instead of the 0 */
    rc = 0;

end:
    grub_file_close(file);
    return rc;
}

static int ventoy_log_start(void)
{
    const char *val = ventoy_get_env("VTOY_BOOT_LOG");

    g_log_active = 0;
    g_ventoy_log_detail = 0;

    if (val && val[0] == '0')
    {
        return 1;
    }

    if (g_log_buf == NULL)
    {
        g_log_buf = grub_malloc(VTOY_LOG_SLOT_LEN);
    }

    if (g_log_buf == NULL || ventoy_log_open_slot())
    {
        grub_errno = GRUB_ERR_NONE;
        return 1;
    }

    if (grub_xputs != ventoy_log_xputs)
    {
        g_log_xputs = grub_xputs;
        grub_xputs = ventoy_log_xputs;
    }

    /* The whole place, because an earlier start used it. */
    g_log_active = 1;
    g_log_writes = 0;
    g_log_saved = g_log_pos;
    ventoy_log_write(0, VTOY_LOG_SLOT_LEN / VTOY_LOG_SECTOR);
    grub_errno = GRUB_ERR_NONE;

    g_ventoy_log_detail = (g_log_active && val && val[0] == '2') ? 1 : 0;
    return g_log_active ? 0 : 1;
}

/*
 * vt_boot_log start       a new start. False if there is no log.
 * vt_boot_log add TEXT    one line
 * vt_boot_log stop        back in the menu
 */
grub_err_t ventoy_cmd_boot_log(grub_extcmd_context_t ctxt, int argc, char **args)
{
    (void)ctxt;

    if (argc > 0 && grub_strcmp(args[0], "start") == 0)
    {
        return ventoy_log_start();
    }

    if (argc > 1 && g_log_active && grub_strcmp(args[0], "add") == 0)
    {
        ventoy_log_add(args[1]);
        ventoy_log_add("\n");
    }
    else if (argc > 0 && g_log_active && grub_strcmp(args[0], "stop") == 0)
    {
        ventoy_log_add("--- Back in the menu\n");
        ventoy_log_save();
        g_log_active = 0;
        g_ventoy_log_detail = 0;
    }

    return GRUB_ERR_NONE;
}

/* Comes before GRUB's own "boot", which also runs at the end of a menu entry. */
static grub_err_t ventoy_log_cmd_boot(grub_command_t cmd, int argc, char **args)
{
    grub_err_t err;

    (void)cmd;
    (void)argc;
    (void)args;

    if (g_log_active && grub_loader_is_loaded())
    {
        ventoy_log_add("--- The menu is done and starts the system now\n");
        ventoy_log_save();
    }

    err = grub_loader_boot();

    if (g_log_active)
    {
        ventoy_log_add("--- It did not start and came back\n");
        ventoy_log_save();
    }
    return err;
}

void ventoy_log_init(void)
{
    g_log_boot_cmd = grub_register_command_p1("boot", ventoy_log_cmd_boot, 0, "Boot an operating system.");
}

void ventoy_log_fini(void)
{
    if (g_log_xputs && grub_xputs == ventoy_log_xputs)
    {
        grub_xputs = g_log_xputs;
    }
    grub_unregister_command(g_log_boot_cmd);
}
