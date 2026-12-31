/******************************************************************************
 * stickcheck.h ---- compare the boot files of a stick with the install package
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef __STICKCHECK_H__
#define __STICKCHECK_H__

#define STICKCHECK_OK         0   /* everything is the same as in the package */
#define STICKCHECK_DIFFERENT  1   /* something is changed, missing or added */
#define STICKCHECK_FAILED     2   /* could not check: no stick, other version, read error */

/* Read Length bytes at Offset of the whole disk. Both are multiples of 512. Returns 0 if OK. */
typedef int (*stickcheck_read_pf)(void *ctx, unsigned long long offset, void *buf, unsigned int length);

/*
 * Everything the check can say, in English. %s is a name or a number, always in
 * ASCII. LANGUAGES/languages.json has the same texts in this order, with
 * STR_CHECK_ in front of the names, as the last ones of each language. The ones
 * with ISO_ are for "Check ISOs", see isocheck.h.
 */
#define STICKCHECK_TEXTS(X) \
    X(TITLE,            "Check Boot Files") \
    X(OK,               "The boot files are the same as in this package.") \
    X(OK_NOTE,          "Not checked: your ISO files, and your settings in the ventoy folder next to them.") \
    X(DIFFERENT,        "The boot files are NOT the same as in this package.") \
    X(DIFFERENT_NOTE,   "If you did not change them yourself, don't start a computer from this stick. An update writes all of them again and keeps your ISO files.") \
    X(FAILED,           "The boot files could not be checked.") \
    X(PACKAGE_DAMAGED,  "The files of this package are damaged. Unpack it again.") \
    X(NO_MEMORY,        "Not enough memory.") \
    X(DISK_UNREADABLE,  "The disk cannot be read.") \
    X(NO_STICK,         "There is no LibreVentoy on this disk, or its partition table was changed.") \
    X(PART_UNREADABLE,  "Partition 2 (VTOYEFI) cannot be read.") \
    X(PART_DAMAGED,     "The file system in partition 2 (VTOYEFI) is damaged. Update the stick to repair it.") \
    X(STICK_VERSION,    "Version on the stick: %s") \
    X(PACKAGE_VERSION,  "Version of this package: %s") \
    X(OTHER_VERSION,    "Nothing was compared. Use the package of the version that is on the stick, or update the stick.") \
    X(CHANGED,          "CHANGED: %s") \
    X(MISSING,          "MISSING: %s") \
    X(ADDED,            "ADDED: %s") \
    X(BOOT_SECTOR,      "CHANGED: boot sector (sector 0)") \
    X(BOOT_LOADER,      "CHANGED: BIOS boot loader (after the partition table)") \
    X(PART_SECTOR,      "CHANGED: first sector of partition 2 (VTOYEFI)") \
    X(MORE,             "... and more") \
    X(PACKAGE_FILES,    "Files and folders in the package: %s") \
    X(STICK_FILES,      "Files and folders on the stick: %s") \
    X(SYSTEM_FILES,     "Made by an operating system and without effect: %s") \
    X(SECURE_BOOT_YES,  "Secure Boot support: yes") \
    X(SECURE_BOOT_NO,   "Secure Boot support: no") \
    X(LOG_SAVED,        "Boot log of the stick saved as %s - LibreVentoy censored the serial numbers and MAC addresses in it") \
    X(ISO_TITLE_QUICK,  "Check ISOs (quick)") \
    X(ISO_TITLE_FULL,   "Check ISOs (full)") \
    X(ISO_OK,           "No damage was found in your ISO files.") \
    X(ISO_OK_NOTE,      "No damage found does not mean that a file is the original. If its origin is unknown, compare the SHA-256 of the full check with the one that the maker of the ISO publishes.") \
    X(ISO_BAD,          "Some of your ISO files are damaged or changed.") \
    X(ISO_BAD_NOTE,     "Download or copy them again, and eject the stick before you unplug it. If that does not help, the stick may be failing.") \
    X(ISO_FAILED,       "The ISO files could not be checked, or not all of them.") \
    X(ISO_NO_PART,      "Partition 1 cannot be opened. Open it in your file manager, then try again.") \
    X(ISO_NONE,         "There are no ISO files on this stick.") \
    X(ISO_STOPPED,      "The check was stopped. The rest was not checked.") \
    X(ISO_FINE,         "No damage found: %s") \
    X(ISO_DAMAGED,      "DAMAGED: %s") \
    X(ISO_CHANGED,      "CHANGED since the last full check, but with the same size and date: %s") \
    X(ISO_UNKNOWN,      "Not a kind of ISO that can be checked: %s") \
    X(ISO_SHORT,        "- It is shorter than it should be.") \
    X(ISO_READ,         "UNABLE TO READ: %s") \
    X(ISO_INSIDE,       "- The system image inside it is damaged: %s") \
    X(ISO_SUM,          "- A checksum inside the ISO does not fit: %s") \
    X(ISO_SUMS_FIT,     "- The checksums inside the ISO fit.") \
    X(ISO_LENGTH,       "- Only its length could be checked.") \
    X(ISO_SAME,         "- It is the same as at the last full check.") \
    X(ISO_SHA,          "- SHA-256: %s") \
    X(ISO_SAVED,        "Checksums saved on the stick as %s") \
    X(ISO_NOT_SAVED,    "The checksums could not be saved on the stick.") \
    X(ISO_ORIGINAL,     "- It is the original file. The signed list of checksums from %s has it.") \
    X(ISO_PUBLISHED,    "- Its checksum is the one that %s publishes. No signature confirms that checksum.") \
    X(ISO_NOT_LISTED,   "- It is not in the list of known ISO files, so this cannot say if it is the original.") \
    X(ISO_OTHER,        "NOT THE ORIGINAL: %s") \
    X(ISO_OTHER_NOTE,   "- The file that %s publishes under this name has another checksum. Download it again from the official site.") \
    X(ISO_LIST_DATE,    "Last ISO verification hash update: %s (dd/mm/yyyy)") \
    X(ISO_NEAR_SIGNED,  "- It is the original file. The checksum file next to it has it, signed by %s.") \
    X(ISO_NEAR_FITS,    "- It fits the checksum file next to it, %s. No signature confirms that file.") \
    X(ISO_NEAR_OTHER,   "DOES NOT FIT THE CHECKSUM FILE NEXT TO IT: %s") \
    X(ISO_NEAR_OTHER_NOTE, "- %s has another checksum for it. Download the ISO again from the official site.") \
    X(ISO_FORGED,       "DO NOT TRUST: %s") \
    X(ISO_FORGED_NOTE,  "- The signature of the checksum file next to it, %s, is wrong. Somebody changed that file, or it is damaged. Download both again from the official site.") \
    X(ISO_OTHER_SIGNED, "- That other checksum is signed, and the signature was verified.") \
    X(ISO_OTHER_UNSIGNED, "- No signature confirms that other checksum. It is only what the official site had when the list was made.") \
    X(ISO_DEVELOPER,    "- Its checksum is the one that %s publishes. A developer signed that checksum with a personal key, not with the key of the distribution. The signature was verified.") \
    X(ISO_OTHER_DEVELOPER, "- A developer signed that other checksum with a personal key, not with the key of the distribution. The signature was verified.") \
    X(ISO_FILE_SIGNED, "- It is the original file. %s signed the whole ISO file, and the signature file next to it fits.") \
    X(ISO_FILE_FORGED, "CHANGED OR DAMAGED, THE SIGNATURE DOES NOT FIT: %s") \
    X(ISO_FILE_FORGED_NOTE, "- The signature file next to it, %s, is from a known key of a distribution, but not for this ISO file. The ISO file was changed or is damaged, or the signature belongs to another one. Download both again from the official site.") \
    X(ISO_FILE_WRONG, "- The signature file next to it, %s, is for another file.") \
    X(ISO_FILE_UNKNOWN, "- The signature file next to it, %s, was not checked, because it is not from a key that this program knows.") \
    X(ISO_NEWER, "- There are newer files of this kind: %s") \
    X(ISO_NEWEST, "- No newer file of this kind was in the list on %s (dd/mm/yyyy).") \
    X(ISO_SUPPORT, "- Updates for this version end on %s (dd/mm/yyyy), according to endoflife.date.") \
    X(ISO_IS_ORIGINAL, "ORIGINAL: %s") \
    X(ISO_IS_DEVELOPER, "SIGNED BY A DEVELOPER: %s") \
    X(ISO_IS_PUBLISHED, "MATCHES PUBLISHED HASH, NOT SIGNED: %s") \
    X(ISO_IS_UNKNOWN, "ORIGIN UNKNOWN: %s") \
    X(ISO_COUNT_BAD, "Damaged, changed, not the original or unreadable: %s") \
    X(ISO_COUNT_UNKNOWN, "Origin unknown: %s") \
    X(ISO_COUNT_PUBLISHED, "Matches published hash, not signed: %s") \
    X(ISO_COUNT_DEVELOPER, "Signed by a developer: %s") \
    X(ISO_COUNT_ORIGINAL, "Original: %s") \
    X(ISO_EOL, "- END OF LIFE: no more updates for this version since %s (dd/mm/yyyy), according to endoflife.date.") \
    X(ISO_IS_COPY, "MATCHES A THIRD-PARTY COPY OF MICROSOFT'S CATALOG: %s") \
    X(ISO_COUNT_COPY, "Matches a third-party copy of Microsoft's catalog: %s") \
    X(ISO_COPY, "- Its checksum is in the %s, which a third party copied from Microsoft's catalog of files. Neither Microsoft nor a signature confirms that copy.") \
    X(ISO_SHA1, "- It matches by SHA-1 (%s), because that copy has no SHA-256 for this file. SHA-1 is weaker than SHA-256.")

typedef enum
{
#define STICKCHECK_X(Name, Text) SC_##Name,
    STICKCHECK_TEXTS(STICKCHECK_X)
#undef STICKCHECK_X
    SC_MAX
}stickcheck_text;

/* The longest line of a report in ASCII, with the 0 at the end */
#define STICKCHECK_LINE_LEN 1024

/* Gets one line of the report. arg is what to put in place of %s, or "". */
typedef void (*stickcheck_print_pf)(void *ctx, stickcheck_text id, const char *arg);

/*
 * boot: the 512 bytes of boot/boot.img
 * core: the unpacked boot/core.img.xz
 * part: the unpacked ventoy/ventoy.disk.img.xz (32 MB)
 */
int stickcheck
(
    stickcheck_read_pf read_disk,
    stickcheck_print_pf print,
    void *ctx,
    const unsigned char *boot,
    const unsigned char *core, unsigned int core_len,
    const unsigned char *part, unsigned int part_len
);

/*
 * Save the log of the last starts (boot_log.txt in partition 2, see
 * ventoy_bootlog.c) as a file, the newest start last. Returns 0 if there was
 * something to save. It does not need the package, so any version is fine.
 * Serial numbers and MAC addresses are replaced, and the file says so.
 */
#define STICKCHECK_LOG_NAME "boot_log.txt"
int stickcheck_save_log(stickcheck_read_pf read_disk, void *ctx, const char *path);

/* Also in partition 2: the checksums that the menu saves, see ventoy_isocheck.c */
#define STICKCHECK_SUMS_NAME "iso_sums.txt"

/*
 * An update writes all of partition 2 again. To keep both files, load them
 * from the stick before the first write (NULL if there is none, else free it), and
 * put them into the new partition 2 (32 MB) in memory. put returns 0 if it kept any.
 */
unsigned char *stickcheck_load_kept(stickcheck_read_pf read_disk, void *ctx);
int stickcheck_put_kept(unsigned char *part, const unsigned char *kept);

/*
 * Whose files these are: "Ventoy", or "LibreVentoy-" and the name of the edition.
 * Only the installers call the normal edition "Standard". "LibreVentoy" alone is
 * from before 1.16.0, when the editions were others. grub_cfg is the text of grub/grub.cfg from partition 2.
 */
#define STICKCHECK_NAME_LEN 48
void stickcheck_product(char *name, const char *grub_cfg);

/* The same for this package. edition is the text of ventoy/edition, or "" if it cannot be read. */
void stickcheck_package(char *name, const char *edition);

/* What the result means. Line 0 is always there, line 1 maybe. SC_MAX if not. */
stickcheck_text stickcheck_verdict(int result, int line);

/* "STR_CHECK_OK" and so on */
const char * stickcheck_key(stickcheck_text id);

/* Write the English text with arg into out, which has STICKCHECK_LINE_LEN bytes. */
void stickcheck_english(char *out, stickcheck_text id, const char *arg);

#endif
