/******************************************************************************
 * vtoystickcheck.c ---- "vtoycli check": is the stick the same as the package?
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include "stickcheck.h"
#include "vtoycli.h"

#define BOOT_LEN  512
#define PART_LEN  (32 * 1024 * 1024)
#define INPUT_MAX (BOOT_LEN + 2048 * 512 + PART_LEN)

static int check_read(void *ctx, unsigned long long offset, void *buf, unsigned int length)
{
    int fd = *(int *)ctx;
    ssize_t n;

    if (lseek(fd, (off_t)offset, SEEK_SET) < 0)
    {
        return 1;
    }
    while (length > 0)
    {
        n = read(fd, buf, length);
        if (n <= 0)
        {
            return 1;
        }
        buf = (char *)buf + n;
        length -= (unsigned int)n;
    }
    return 0;
}

static void check_print(void *ctx, const char *line)
{
    (void)ctx;
    printf("%s\n", line);
}

/*
 * vtoycli check /dev/sdb < FILES
 * FILES is boot.img, core.img and ventoy.disk.img one after the other. The
 * first and the last one always have the same size.
 */
int stickcheck_main(int argc, char **argv)
{
    int fd;
    int rc;
    ssize_t n;
    size_t len = 0;
    unsigned char *in;

    if (argc != 2)
    {
        printf("Usage: vtoycli check /dev/sdb < FILES\n");
        return STICKCHECK_FAILED;
    }

    in = malloc(INPUT_MAX + 1);
    if (!in)
    {
        printf("Not enough memory.\n");
        return STICKCHECK_FAILED;
    }
    while (len <= INPUT_MAX && (n = read(STDIN_FILENO, in + len, INPUT_MAX + 1 - len)) > 0)
    {
        len += (size_t)n;
    }
    if (len <= BOOT_LEN + PART_LEN || len > INPUT_MAX)
    {
        printf("The files of this package are damaged. Unpack it again.\n");
        free(in);
        return STICKCHECK_FAILED;
    }

    fd = open(argv[1], O_RDONLY);
    if (fd < 0)
    {
        printf("Failed to open %s\n", argv[1]);
        free(in);
        return STICKCHECK_FAILED;
    }

    rc = stickcheck(check_read, check_print, &fd, in, in + BOOT_LEN, (unsigned int)(len - BOOT_LEN - PART_LEN),
                    in + len - PART_LEN, PART_LEN);
    printf("\n%s\n", stickcheck_verdict(rc));
    close(fd);
    free(in);
    return rc;
}
