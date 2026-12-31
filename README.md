# LibreVentoy

LibreVentoy makes a USB stick that starts the ISO files you copy to it. It is a fork of [Ventoy](https://github.com/ventoy/Ventoy) by longpanda, without any unverified files, with extra layers of verification, and some (potential) license issues resolved. Every program in it is built from source in this repository's workflow. The exceptions are two boot files from Rocky Linux, which are checked against their signatures, and the start disk for DragonFly BSD, which has libraries from DragonFly. It is not made or supported by the author of Ventoy.

![The boot menu of LibreVentoy](DOC/img/menu.png)

It can be installed from Windows and from Linux on x86, ARM64 and MIPS64, and boots Linux, Windows and BSD ISOs. It works without an internet connection. Secure Boot works on 64-bit x86.

- [IsoCheck.md](IsoCheck.md): how ISO files are checked, and what the colors mean
- [SecureBoot.md](SecureBoot.md): what to do at the first start with Secure Boot on
- [Troubleshooting.md](Troubleshooting.md): what to do if something does not start, and the boot log
- [CHANGELOG.md](CHANGELOG.md): what changed in each version
- [REMOVED.md](REMOVED.md): every file taken out or replaced, and what that breaks
- [build/README.md](build/README.md): how it is built and checked, and which systems were tested
- [UPDATING.md](UPDATING.md): how new versions of Ventoy are taken over
- [PLAN.md](PLAN.md): features that may come later
- [BLOB_List.md](BLOB_List.md): Ventoy's own list of the binary files in its repository
- [CLAUDE.md](CLAUDE.md): the rules for Claude, which writes code for this project

# New in LibreVentoy

* Programs built from source, see [How everything is verified](#how-everything-is-verified)
* Secure Boot without a permanent key: you accept one file, once for each computer
* ["Check Boot Files"](#check-boot-files) finds changes to the boot files on a stick
* ["Check ISOs"](#check-isos) finds damaged or changed ISO files, in the installers and before each start
* The installers show whether a stick has Ventoy or LibreVentoy, and which edition
* A boot log on the stick helps to find out why something does not start
* The menu shows the type of the processor, such as x86-64-v3, because some systems need a newer one
* Windows 11 can be set up without a Microsoft account. LibreVentoy sets `BypassNRO` and hides the sign-in screen, in the registry and with an answer file, unless you use your own. You can still add an account later in Settings. To turn this off, set `VTOY_WIN11_BYPASS_NRO` to `0` in the global control plugin.
* Dark menu theme in the colours of [Catppuccin Mocha](https://github.com/catppuccin/catppuccin), without a background image
* MidnightBSD 3 and 4 supported
* The "virt" edition of Alpine Linux starts
* Fixed: some systems failed to start from an ISO file stored in several pieces on the stick
* Fixed: LibreELEC and Lakka did not get the module they need

# Features from Ventoy

* Open source
* Simple to use
* Fast (limited only by the speed of copying iso file)
* Can be installed in USB/Local Disk/SSD/NVMe/SD Card
* Directly boot from ISO/WIM/IMG/VHD(x)/EFI files, no extraction needed
* Support to browse and boot ISO/WIM/IMG/VHD(x)/EFI files in local disk
* No need to be continuous in disk for ISO/WIM/IMG/VHD(x)/EFI files
* MBR and GPT partition style supported (1.0.15+)
* x86 Legacy BIOS, IA32 UEFI, x86_64 UEFI, ARM64 UEFI, MIPS64EL UEFI supported
* x86_64 UEFI Secure Boot supported, see [SecureBoot.md](SecureBoot.md)
* Linux Persistence supported (1.0.11+)
* Windows auto installation supported (1.0.09+)
* Linux auto installation supported (1.0.09+)
* Variables Expansion supported for Windows/Linux auto installation script
* FAT32/exFAT/NTFS/UDF/XFS/Btrfs/Ext2(3)(4) supported for main partition
* ISO files larger than 4GB supported
* Menu alias, Menu tip message supported
* Password protect supported
* Native boot menu style for Legacy & UEFI
* Most types of OS supported
* Linux vDisk boot supported
* Not only boot but also complete installation process
* Menu dynamically switchable between List/TreeView mode
* "Ventoy Compatible" concept
* Plugin Framework and GUI plugin configurator
* Injection files to runtime environment
* Boot configuration file dynamically replacement
* Highly customizable theme and menu
* USB drive write-protected support
* USB normal use unaffected
* Data nondestructive during version upgrade
* No need to update LibreVentoy when a new distro is released

Settings files and folders on the stick keep Ventoy's names, such as `ventoy/ventoy.json`. So Ventoy's documentation applies here too.

# Editions

- **LibreVentoy:** the normal one. The installers may show it as **LibreVentoy-Standard**, that is the same edition. It has no file whose source is closed.
- **LibreVentoy-Ultraparanoia:** the normal one without the files that others signed or compiled. No Secure Boot, no Windows installer, and no DragonFly BSD ISOs. Windows **cannot be installed** with this edition.

# Installation

Download a package from [Releases](https://github.com/YellowCourtesy/LibreVentoy/releases). The steps are the same as with Ventoy, see [its instructions](https://www.ventoy.net/en/doc_start.html). On a computer with Secure Boot, the first start needs one more step, see [SecureBoot.md](SecureBoot.md).

# Check Boot Files

Plugged your stick into a computer you don't trust? The installers can compare everything that starts from it with the package, and change nothing. Use a computer that you trust, and the package of the version that is on the stick. It does not check your ISO files or your settings.

- **Window:** "Option", "Check Boot Files"
- **Linux:** `sudo sh LibreVentoy2Disk.sh -c /dev/sdX`, where `/dev/sdX` is your stick
- **Windows:** `LibreVentoy2Disk.exe VTOYCLI /C /PhyDrive:N`, where `N` is the number of the disk. The answer is in `cli_log.txt`

# Check ISOs

"Option", "Check ISOs" in the installers looks for damaged, changed and outdated ISO files on the stick. The boot menu does the same check before each start, and tells you if something is wrong. Press Esc to skip it. Both work with a list of more than 13,000 known ISO files in the package:

| Color | Meaning |
|---|---|
| Green | Original, signed by the distribution |
| Yellow | Signed by one developer of the distribution |
| Orange | Matches a published checksum that is not signed |
| Red-orange | Matches a third party's copy of Microsoft's catalog |
| Grey | Unknown origin |
| Red | Damaged, changed or not the original |

[IsoCheck.md](IsoCheck.md) has the details, the command line, and how to check ISO files that are not in the list.

# How everything is verified

- **Sources:** every downloaded source has a fixed SHA-256, and the build stops if a file differs.
- **Built twice:** every program is compiled twice and every package is put together twice. If the results are not identical, nothing is kept. GitHub signs a record of where each result was built.
- **Files signed by others:** two boot files come from Rocky Linux, because a signature cannot be built from source. The build compiles Rocky's source and checks that the result is the same apart from the signatures.
- **Secure Boot without a permanent key:** you accept one file, not a key. It only starts boot files that this repository's workflow signed, after the owner approved it. Nobody keeps the key for that. [SecureBoot.md](SecureBoot.md) says how this works and what you still have to trust.
- **What is trusted as it is:** the compilers from Debian, Rocky Linux and Microsoft.
- **Check it yourself:** `gh attestation verify FILE -R YellowCourtesy/LibreVentoy` checks where a package was built, with the name of your file in place of `FILE`. [build/all.sh](build/all.sh) builds the same commit on your computer, except for the Windows programs. [build/README.md](build/README.md) has the details.

# If something does not start

Run "Check ISOs" first, because a damaged copy is a common reason. The stick also records its last 16 starts. "Check Boot Files" saves that log as `boot_log.txt`, without serial numbers and MAC addresses, so that you can show it to others. [Troubleshooting.md](Troubleshooting.md) has the details.

# License issues in Ventoy

While checking Ventoy's files, we found these license problems in Ventoy 1.1.19. This is our reading of the licenses, not legal advice.

| What | Problem | In LibreVentoy |
|---|---|---|
| Porteus Kiosk files | Ventoy's graphical LiveCD contains changed files of Porteus Kiosk, and Ventoy's [license note](https://github.com/ventoy/Ventoy/blob/master/License/license-PorteusKiosk.txt) says GPL. [Porteus Kiosk's own license](https://porteus-kiosk.org/public/files/LICENSE.Porteus-Kiosk) (the text of 2024) prohibits modification, and allows redistribution "only with Porteus Kiosk products". | Removed |
| Microsoft's `bootmgr` | Microsoft's license terms for Windows do not allow you to publish the software, for example [those of Windows IoT Enterprise](https://learn.microsoft.com/en-us/windows/iot/iot-enterprise/eula/license_en-us_english_united_states.pdf), section 2c. We found no permission for this file. | Removed |
| Kerio Control module | A module for the Linux kernel, which is under the GPL. The GPL requires the source to be available, but Ventoy does not say where the module or its source comes from. | Removed |
| Ventoy's logo | Its [license](https://github.com/ventoy/Ventoy/blob/master/License/license-logo.txt) (CC BY-NC-SA 3.0) forbids commercial use. The GPLv3 allows it and forbids further restrictions, so the two conflict where the logo is built into a program. | Removed |
| License texts | Several parts, such as those under the MIT license, require their license text in every copy. Ventoy's packages do not contain these texts. | Added in folder `License` |

[REMOVED.md](REMOVED.md) lists every removed file, most of them for other reasons.

# LibreVentoy Browser
With LibreVentoy, you can also browse ISO/WIM/IMG/VHD(x)/EFI files in local disk and boot them. [Notes](https://www.ventoy.net/en/doc_browser.html)
  
# LibreVentoyPlugson
A GUI LibreVentoy plugin configurator. [LibreVentoyPlugson](https://www.ventoy.net/en/plugin_plugson.html)

# Compile Instructions
Please refer to [BuildVentoyFromSource.txt](DOC/BuildVentoyFromSource.txt)

# Document
Title | Link
-|-
**Install & Update** | [https://www.ventoy.net/en/doc_start.html](https://www.ventoy.net/en/doc_start.html)
**Browse/Boot Files In Local Disk** | [https://www.ventoy.net/en/doc_browser.html](https://www.ventoy.net/en/doc_browser.html)
**Secure Boot** | [SecureBoot.md](SecureBoot.md)
**Customize Theme** | [https://www.ventoy.net/en/plugin_theme.html](https://www.ventoy.net/en/plugin_theme.html)  
**Global Control** | [https://www.ventoy.net/en/plugin_control.html](https://www.ventoy.net/en/plugin_control.html)  
**Image List** | [https://www.ventoy.net/en/plugin_imagelist.html](https://www.ventoy.net/en/plugin_imagelist.html)  
**Auto Installation** | [https://www.ventoy.net/en/plugin_autoinstall.html](https://www.ventoy.net/en/plugin_autoinstall.html)  
**Injection Plugin** | [https://www.ventoy.net/en/plugin_injection.html](https://www.ventoy.net/en/plugin_injection.html)  
**Persistence Support** | [https://www.ventoy.net/en/plugin_persistence.html](https://www.ventoy.net/en/plugin_persistence.html)  
**Boot WIM file** | [https://www.ventoy.net/en/plugin_wimboot.html](https://www.ventoy.net/en/plugin_wimboot.html)  
**Windows VHD Boot** | [https://www.ventoy.net/en/plugin_vhdboot.html](https://www.ventoy.net/en/plugin_vhdboot.html)  
**Linux vDisk Boot** | [https://www.ventoy.net/en/plugin_vtoyboot.html](https://www.ventoy.net/en/plugin_vtoyboot.html)  
**DUD Plugin** | [https://www.ventoy.net/en/plugin_dud.html](https://www.ventoy.net/en/plugin_dud.html)  
**Password Plugin** | [https://www.ventoy.net/en/plugin_password.html](https://www.ventoy.net/en/plugin_password.html)  
**Conf Replace Plugin** | [https://www.ventoy.net/en/plugin_bootconf_replace.html](https://www.ventoy.net/en/plugin_bootconf_replace.html)  
**Menu Class** | [https://www.ventoy.net/en/plugin_menuclass.html](https://www.ventoy.net/en/plugin_menuclass.html)  
**Menu Alias** | [https://www.ventoy.net/en/plugin_menualias.html](https://www.ventoy.net/en/plugin_menualias.html)  
**Menu Extension** | [https://www.ventoy.net/en/plugin_grubmenu.html](https://www.ventoy.net/en/plugin_grubmenu.html)  
**Memdisk Mode** | [https://www.ventoy.net/en/doc_memdisk.html](https://www.ventoy.net/en/doc_memdisk.html)  
**TreeView Mode** | [https://www.ventoy.net/en/doc_treeview.html](https://www.ventoy.net/en/doc_treeview.html)  
**Disk Layout MBR** | [https://www.ventoy.net/en/doc_disk_layout.html](https://www.ventoy.net/en/doc_disk_layout.html)  
**Disk Layout GPT** | [https://www.ventoy.net/en/doc_disk_layout_gpt.html](https://www.ventoy.net/en/doc_disk_layout_gpt.html)  
**Search Configuration** | [https://www.ventoy.net/en/doc_search_path.html](https://www.ventoy.net/en/doc_search_path.html)


# FAQ
See [https://www.ventoy.net/en/faq.html](https://www.ventoy.net/en/faq.html) for detail


# Forum
[https://forums.ventoy.net](https://forums.ventoy.net)

# Donation

## LibreVentoy

<!-- Details of LibreVentoy go here -->

## Ventoy

It would be much appreciated if you want to make a small donation to support the work of longpanda, the author of Ventoy!  
Alipay, WeChat Pay, PayPal and Bitcoin are available for donation. You can choose any of them.  

Alipay | WeChat Pay
-|-
<img src="https://www.ventoy.net/static/img/AliPay.png" width="250" height="250">|<img src="https://www.ventoy.net/static/img/WeChatPay.png" width="250" height="250">

**PayPal**  
You can transfer to the PayPal account `admin@ventoy.net` or just click [https://www.paypal.me/ventoy](https://www.paypal.me/ventoy)  

**Bitcoin**  
Bitcoin Address `19mZDWzZgzkHCi9YX9H3fYCUuCHq3W6wfT`
