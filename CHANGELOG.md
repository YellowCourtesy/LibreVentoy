# Changelog

What changed in each version of LibreVentoy. A version has two parts: 1.1.19-1.18 is version 1.18 of LibreVentoy, based on Ventoy 1.1.19. Up to 1.17.2 only the second part was there. `build/release-notes.sh` puts the part of a version into the text of its release.

## 1.1.19-1.44

1.1.19-1.38 to 1.1.19-1.43 were never released, so their changes are here too.

- **Fixed: an update could turn Secure Boot support back on.** On the command line, `LibreVentoy2Disk.sh -u` and `LibreVentoy2Disk.exe VTOYCLI /U` enabled it on a stick that was installed without it. Ventoy has the same fault. Now an update keeps the setting of the stick, as the windows do. `-s` and `-S`, or `/SB` (new) and `/NoSB`, still change it. A stick from the edition Ultraparanoia counts as one without Secure Boot support.
- **No file from Microsoft any more:** WIMBOOT mode on BIOS computers now takes Microsoft's `bootmgr` from the WinPE ISO itself. So the edition LibreVentoy-MicrosoftBootmgr no longer exists. If your stick has it, update it with the normal LibreVentoy.
- **The processor in the menu:** the line at the bottom shows what the processor can run, next to BIOS or UEFI: x86-32, x86-64-v1 to v4, ARM64-v8.0, ARM64-v8.1+ or MIPS64. Some systems need x86-64-v2 or v3, and Windows 11 24H2 for ARM needs ARMv8.1. The boot log has it too. The name LibreVentoy is no longer in that line, because the hotkeys would not fit beside both. 32-bit UEFI is now called UEFI32.
- **Shorter README:** the details are in IsoCheck.md and Troubleshooting.md.
- **Licenses in the packages:** the folder `License` with the licenses of all parts. Before, only LibreVentoy's own was there.
- **No logo:** Ventoy's logo is gone, because its license forbids commercial use and does not fit the GPLv3. The programs have the standard icon of the system. The README lists this and other license issues in Ventoy.
- **Texts:** the `README` in the Linux package names all files that are not built from source, and all options of `LibreVentoy2Disk.sh`. The settings page describes the check before the start and the Windows 11 account setting as they are now.
- **Result before the start:** the boot menu shows the result of the check for 10 seconds, with the reason and the colors of "Check ISOs", and then starts the ISO. Enter starts it at once, Esc goes back. If something is wrong, it still waits for your choice.
- **Older Windows in the boot menu:** the menu also knows the Windows files from the MVS dump that have a SHA-256. See IsoCheck.md.
- **The boot log survives an update:** the installers put the log of the last 16 starts back after an update of the stick, as they do with the saved checksums. This works from 1.1.19-1.18 on.
- **Censored boot log:** "Check Boot Files" replaces serial numbers and MAC addresses in the `boot_log.txt` that it saves, and says in the file that LibreVentoy did it, and how often. The log on the stick itself stays complete. See Troubleshooting.md.
- **Old Manjaro versions:** with the next update of the list, it has about 1,100 more Manjaro ISO files, from 21.0 (2021) on. Manjaro does not sign the checksums, only the ISO files, so the answer is "Matches published hash, not signed". With the `.sig` file next to the ISO, the full check verifies the signature.

## 1.1.19-1.37

1.1.19-1.35 and 1.1.19-1.36 were never released, so their changes are here too.

- **Older Windows, LTSC and Server:** with the next update of the list, the full check of "Check ISOs" knows about 55,000 more Windows ISO files, from Windows XP to 11, from the MVS dump, a third party's copy of Microsoft's catalog. They have an answer and a color of their own: "Matches a third-party copy of Microsoft's catalog", in red-orange. For older files the dump only has a SHA-1, and then the report says so. See "Known ISO files" in the README.
- **Clearer answers in "Check ISOs":** "Origin unknown" and "Matches published hash, not signed" instead of "No damage found, origin unknown" and "Published, not signed".
- **More known ISO files**, with the next update of the list: Windows 10 and 11 from Microsoft's download pages, secureblue (signed), Rescuezilla, and old versions of GParted Live.
- **More of them are signed:** the workflow that makes the list now also verifies the signatures of Bazzite, Bluefin, Aurora, Clonezilla and GParted Live. This needs an update of the list too.
- **Checksum files next to an ISO:** the installers also have the keys of Clonezilla, GParted Live and secureblue.
- **Fixed:** the list had a BLAKE3 checksum as a second SHA-256 for Clonezilla and GParted Live. So a changed file was "not in the list" and not "not the original". The next update of the list removes them.

## 1.1.19-1.34

1.1.19-1.29 to 1.1.19-1.33 were never released, so their changes are here too.

- **Colors by level of verification:** in the full check of "Check ISOs", green is only for files that the distribution signed. Yellow is signed by a developer, orange is published but not signed, grey is unknown, red is damaged, changed or unreadable. The first word says it too. The worst files come first, with the number of each kind at the top. See "Known ISO files" in the README.
- **Newer versions:** for an ISO in the list of known ISO files, the full check of "Check ISOs" names newer files of the same kind. For 16 distributions it also says until when the version has updates, and marks a version without updates as END OF LIFE, with data from endoflife.date, once the workflow on GitHub has collected that. All of it is in the package, so this needs no internet. See "Newer versions" in the README.
- **The boot menu remembers checksums:** it notices from the second start on if an ISO changed, without a full check in the installers before. If you start a changed ISO anyway, it does not ask again. An update of the stick keeps these checksums.
- **Fixed:** on a write-protected stick, no ISO started on a computer with UEFI. This was so since 1.1.19-1.18, because of the boot log.
- **Signature of the ISO file itself:** put the signature file of an ISO next to it, such as `x.iso.sig`, and the full check of "Check ISOs" verifies the whole ISO file with it, without internet. For Alpine Linux, Arch Linux, Artix Linux, CachyOS, EndeavourOS, Gentoo, Manjaro, Proxmox and Tails. See "Signature of an ISO file" in the README.
- **Ed25519 signatures** count too, also for checksum files. Arch Linux and Tails use them.
- **Fixed:** the signature of an ISO file next to its checksum file no longer counts as a wrong signature of the checksum file.
- **Signed by a developer:** some checksums of Rocky Linux are not signed by the distribution, but by one of its developers with a personal key. The installers, the boot menu and the boot log say so. See "Known ISO files" in the README.

## 1.1.19-1.28

1.1.19-1.20 to 1.1.19-1.27 were never released, so their changes are here too.

- **Checksum file next to the ISO:** the full check of "Check ISOs" uses checksum files in the folder of the ISO, such as `SHA256SUMS`, and checks their signature with the keys of 12 distributions. This is for ISO files that are newer than the list or not in it. See "Checksum files next to an ISO" in the README.
- **Signed or not:** if an ISO does not have the known checksum, the installers and the boot menu now say if that checksum was signed. The boot log says it for each ISO that was checked, also when nothing is wrong.
- **EndeavourOS and Slackware** can be in the list of known ISO files. They publish no SHA-256, so their entries have SHA-512 or MD5.
- **Boot menu:** the version at the bottom no longer touches the keys next to it.
- **Date of the list of known ISO files:** the main window of the installers and the boot menu (right below the list) show when the checksums were last updated, as day/month/year. A theme of your own can show it with a label that has the text `@@VTLANG_ISO_LIST_DATE`.
- **Is this ISO the original?** The full check of "Check ISOs" and the check before the start compare each ISO with the checksums that 38 distributions publish, more than 11,000 ISO files in all. The list is in the package, so this needs no internet. Only the workflow on GitHub can make it, and every build checks the proof of that. The menu only says something if an ISO has the name of a known file but another checksum. See "Known ISO files" in the README.
- **Check before the start:** the menu now runs the full check of "Check ISOs" on an ISO file each time you start it, and only says something if it is damaged, cannot be read, or is not the same as at the last full check. Then you choose: start it anyway or go back. It reads the whole file, so a large one can take minutes. Esc skips the check. To turn it off, set `VTOY_ISO_CHECK` to `0` in the global control plugin, or until the next restart with F5, "Temporary Control Settings".
- **Check ISOs** has colors: red for damaged or changed, yellow for what cannot be read or checked, green for no damage found. There is an empty line between the ISO files, and a file that cannot be read is no longer called damaged.
- **Razorfin starts in normal mode.** Fixed from Ventoy: the menu did not find the start files of an ISO whose `grub.cfg` names them with `($root)` in front, so Linux could not find the ISO.
- **Start option left in the installed system:** GRUB2 mode adds `rdinit=/vtoy/vtoy` to the start options, and some installers copy them. The installer of openSUSE (Agama) no longer gets it. The existing workaround for Proxmox had no effect when the ISO's shell is `dash`, that is fixed. Not yet tested with an installation.

## 1.1.19-1.19

- **Check ISOs:** the installers look for damaged ISO files on the stick, on Windows, on Linux and on the command line. The quick check takes seconds. The full check reads everything, compares it with the checksums that some ISO files contain, and saves the SHA-256 of each one on the stick, so that the next full check notices changes. It needs no internet, and never changes an ISO file. See "Check ISOs" in the README.
- **Check Boot Files** no longer crashes on some sticks with a badly damaged second partition.

## 1.1.19-1.18

- **Version numbers** now begin with the version of Ventoy that LibreVentoy is based on: 1.1.19-1.18 comes after 1.17.2.
- **Boot log:** the stick records its last 16 starts: computer, firmware, Secure Boot, ISO, mode, the messages of the menu, and the log of the Linux or Windows that starts. "Check Boot Files" saves it as `boot_log.txt`. See "If something does not start" in the README. An update of the stick empties it. To turn it off, set `VTOY_BOOT_LOG` to `0` in the `control` part of `ventoy.json`.
- **Detailed boot log,** off by default: F5, "Temporary Control Settings". It adds the debug messages of the menu and the messages of the Linux kernel.
- **LibreVentoy-Standard** is the name of the normal edition in the installers. Everywhere else it stays LibreVentoy.
- **Log of the Linux installers** (1.17.2, which was never packed): it names what is on each stick, Ventoy or LibreVentoy and the edition.

## 1.17.2

- **Log of the Linux installers:** it names what is on each stick, Ventoy or LibreVentoy and the edition. Before, it said LibreVentoy for both.

## 1.17.1

1.17.0 was never packed, so its changes are here too.

- **Ventoy or LibreVentoy:** the installers show the name and edition of the package and of the stick, on Windows, on Linux and on the command line.
- **Stick in use:** the Linux installers say so when another program uses the stick. Before, they only said that the update failed. The log names the programs.
- **Windows 11 without an online account:** besides the old method, LibreVentoy now writes an answer file for the new Windows and hides the sign-in screen. The old method waits for a window that the Setup of Windows 11 24H2 and later may not show. Not yet tested with a Windows 11 ISO.
- **Check Boot Files** also finds a damaged end of a file, which it called unchanged before.

## 1.16.0

- The normal edition has no closed file any more. The one with Microsoft's `bootmgr` is now called LibreVentoy-MicrosoftBootmgr.
- The menu names that edition when a WinPE ISO needs `bootmgr`.

## 1.15.0

- Three editions, and a workflow that makes the releases.
- Fixed from Ventoy: the Serbian (Latin) menu did not load.

## 1.14.0

- Dark menu theme in the colours of Catppuccin Mocha, without a background image.

## 1.13.1

- "Check Boot Files" is translated into the most spoken languages.
- Fixed from Ventoy: wrong texts in Slovak and Georgian in the Windows installer, and missing Lithuanian texts in the Linux ones.

## 1.13.0

- Secure Boot: you accept `fbx64.efi` once for each computer, and not again after every update. Nobody keeps a signing key, see [SecureBoot.md](SecureBoot.md).

## 1.12.0

- "Check Boot Files" in all installers: compares the boot files on a stick with the package, and changes nothing.

## 1.11.0 and 1.11.1

- Everything that you see is called LibreVentoy. Your files and settings, such as `ventoy.json`, keep their names.

## 1.10.0

- Secure Boot on 64-bit x86, with the signed loader of Rocky Linux.
- Libraries, menu fonts and 7-Zip come from the official sources.
- Fixed from Ventoy: some systems did not start from an ISO file that is stored in several pieces on the stick.
- The "virt" edition of Alpine Linux starts.

## 1.9.0

- MIPS64, and Vine Linux ISOs.

## 1.8.0

- MidnightBSD 3 and 4, DragonFly BSD, and small distributions such as CRUX and Dragora.
- Fixed from Ventoy: LibreELEC and Lakka did not get the module they need.

## 1.2.0 to 1.7.0

- The parts of Ventoy come back one after the other, now built from source: the boot files, the installers for Linux and Windows, ARM64, Plugson, Vlnk, Windows ISOs and FreeBSD ISOs. [REMOVED.md](REMOVED.md) lists what is still missing.
