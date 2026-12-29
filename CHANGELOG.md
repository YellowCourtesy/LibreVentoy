# Changelog

What changed in each version of LibreVentoy. LibreVentoy starts from Ventoy 1.1.19 and has its own version numbers. `build/release-notes.sh` puts the part of a version into the text of its release.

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
