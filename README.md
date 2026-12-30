# LibreVentoy

LibreVentoy makes a USB stick that starts the ISO files you copy to it. It is a fork of [Ventoy](https://github.com/ventoy/Ventoy) by longpanda, without unverified files: every program in it is built from source in this repository's workflow, or comes from Microsoft or Rocky Linux and is checked against their signatures. It is not made or supported by the author of Ventoy.

It can be installed from Windows and from Linux on x86, ARM64 and MIPS64, and boots Linux, Windows and BSD ISOs. It works without an internet connection. Secure Boot works on 64-bit x86.

- [REMOVED.md](REMOVED.md): every file taken out or replaced, and what that breaks
- [MICROSOFT.md](MICROSOFT.md): the one file that the build downloads from Microsoft
- [SecureBoot.md](SecureBoot.md): what to do at the first start with Secure Boot on
- [build/README.md](build/README.md): how it is built and checked
- [UPDATING.md](UPDATING.md): how new versions of Ventoy are taken over
- [PLAN.md](PLAN.md): features that may come later

**Check boot files**: plugged your stick into a computer you don't trust? The installers can compare everything that starts from it with the package, and change nothing. Use a computer that you trust, and the package of the version that is on the stick. In the window it is "Option", "Check Boot Files". On the command line it is `sudo sh LibreVentoy2Disk.sh -c /dev/sdX` on Linux, and `LibreVentoy2Disk.exe VTOYCLI /C /PhyDrive:N` on Windows, which writes the answer to `cli_log.txt`. It does not check your ISO files or your settings.

**Check ISOs**: a download or a copy can go wrong, and then the system often stops while it starts, without a clear message. The installers can look for that, without internet:

* **Quick** takes seconds. It checks if an ISO is shorter than it should be, and if the system image inside it (squashfs or EROFS) is complete.
* **Full** reads every ISO completely, which can take many minutes. It also checks the checksums that some ISO files contain, such as those of Debian and Fedora. It saves the SHA-256 of each one on the stick in `ventoy/iso_checksums.sha256`. The next full check says if one has changed since then.
* **Is it the original?** The full check also compares each ISO with the checksums that Microsoft and more than 40 distributions publish. The list is part of the package, so this works offline. See [Known ISO files](#known-iso-files).
* **Is there a newer one?** For an ISO in that list, the full check names newer files of the same kind, such as the same edition for the same processor, and says until when its version has updates. If that date has passed, it says END OF LIFE. See [Newer versions](#newer-versions).

> **Two depths of verification:** the list has 13,065 ISO files from distributions and Microsoft (30 December 2026). For 9,342 of them, the build workflow verified the signature of the distribution on the checksum. For 3,393 it could not, mostly because the distribution does not sign its checksums. More than half of those are Alpine Linux. Such a checksum is only what the official server had when the list was made. It shows a damaged or exchanged file, but not if the server itself was hacked. There is a third kind between the two: 330 checksums of Rocky Linux without a signature of the distribution are signed by one of its developers, with a personal key. The full check, the boot menu and the boot log always say which one it is.

In the window it is "Option", "Check ISOs". On the command line it is `sudo sh LibreVentoy2Disk.sh -k /dev/sdX` (quick) or `-K` (full) on Linux, where `/dev/sdX` is your stick, and `LibreVentoy2Disk.exe VTOYCLI /ISO /PhyDrive:N` or `/ISOFULL` on Windows, where `N` is the number of the disk. It never changes an ISO file. It only looks at files that end in `.iso`.

**Check before the start**: the menu also runs the full check on an ISO each time you start it. If nothing is wrong, it shows for 10 seconds how well the ISO was verified, with the same colors as "Check ISOs", and then starts it. Enter starts it at once, and Esc goes back to the list. If it finds a problem, or if the ISO is not the original, it waits until you choose to start it anyway or go back. It reads the whole file, which can take minutes. Press Esc during the check to skip it and its result. The menu remembers the checksum of the last 512 ISO files that it checked, in `iso_sums.txt` in the small second partition. So from the second start on, it notices a change in an ISO that has no checksum of its own and is not in the list of known ISO files. If you replaced such an ISO by another one with the same name and size, the menu says once that it changed. Start it anyway, and it remembers the new one. An update of the stick keeps them, a new installation does not. To turn the check off, set `VTOY_ISO_CHECK` to `0` in the global control plugin.

Settings files and folders on the stick keep Ventoy's names, such as `ventoy/ventoy.json`. So Ventoy's documentation applies here too.

### Known ISO files

The list has the checksums of more than 13,000 ISO files, and of about 55,000 Windows files from a third party, old versions included: [INSTALL/ventoy/iso_known.txt](INSTALL/ventoy/iso_known.txt). The answers of the full check:

| Color | Answer | Meaning |
|---|---|---|
| Green | Original | The checksum is in the list, and the signature of the distribution was verified when the list was made |
| Yellow | Signed by a developer | The checksum is in the list. The distribution did not sign it, but one of its developers did, with a personal key, and that signature was verified. This says less than the key of the distribution, because it depends on one person |
| Orange | Matches published hash, not signed | The checksum is in the list, but the distribution did not sign it, or its signature could not be checked, for example because it is on the ISO file and not on the checksum |
| Red-orange | Matches a third-party copy of Microsoft's catalog | Only for Windows. The checksum is in the MVS dump, see below. Neither Microsoft nor a signature confirms that copy |
| Red | Not the original | The file has the name of a file in the list, but another checksum. The next line says if the checksum in the list is signed |
| Grey | Origin unknown | It is not in the list, so nothing is known about its origin. It can be newer than the list, or from a distribution that is not in it |

Red is also for files that are damaged, changed since the last full check, or cannot be read. Green, yellow, orange and red-orange say who confirms the file, not how old it is. The report shows red files first, then grey, red-orange, orange, yellow and green, with the number of each at the top. The quick check does not look at the origin, so its answers are only grey or red.

* Some distributions use the same name for each new version, such as `archlinux-x86_64.iso`. With such a name, another checksum is "not in the list" and not "not the original".
* Someone who changed an ISO can also change its name. Then it is "not in the list".
* ISO files whose maker does not publish a checksum are not in the list.
* **Windows:** the list has the checksums from Microsoft's download pages for Windows 10, Windows 11 and Windows 11 for Arm, in every language. Microsoft does not sign them, so the answer is orange. The pages only show the current version, and no LTSC, Enterprise or Server. Those and older versions come from the [MVS dump](https://awuctl.github.io/mvs/), a third party's copy of the catalog that Microsoft shows to Visual Studio subscribers: about 55,000 Windows ISO files, from Windows XP to 11. For about 10,500 of them, such as all of Windows 8.1 and older, the dump only has a SHA-1. That is weaker than SHA-256, so the report says when a match is by SHA-1. That calculation makes the check of a Windows ISO a little slower. All 76 checksums on Microsoft's page for Windows 10 were also in the dump on 30 December 2026. But it is still only a copy, so these files have an answer and a color of their own, and a file is never "not the original" because of it. The boot menu only has the SHA-256 checksums of the dump, in a short form. For a file that only has a SHA-1, it says "Origin unknown".
* **Universal Blue:** Bazzite signs each ISO file with its cosign key, Bluefin signs its checksum with its workflow on GitHub, and Aurora has a proof of its workflow at GitHub (an attestation). The workflow that makes the list verifies all three. Bluefin Classic and Razorfin sign nothing for their ISO files.
* EndeavourOS and Slackware publish only SHA-512 or MD5. Those are only compared if the file still has its original name.

The main window of the installers and the boot menu show the date of the last update that added something to the list.

Neither the stick nor the installers use the internet for this.

### Newer versions

The full check of "Check ISOs" looks for newer ones only for an ISO whose checksum is in the list, and only in the list. So it does not know files that are newer than the list. It names the newest file of the same branch, such as Debian 12, and the newest of all. It decides by the name of the file, so an ISO without a version in its name has no answer. It never downloads an ISO.

Until when a version has updates is from [endoflife.date](https://endoflife.date), for 16 distributions. The workflow on GitHub gets it together with the list, so the answer is as old as the list.

### Checksum files next to an ISO

For an ISO that is newer than the list or not in it: download the checksum file of the distribution and its signature, and put them in the same folder of the stick as the ISO. Then run the full check of "Check ISOs". The boot menu does not use these files.

* **Checksum file:** names like `SHA256SUMS`, `sha256sum.txt`, `...-CHECKSUM`, `....iso.sha512`, `....iso.md5` or `....iso.DIGESTS`, up to 1 MB. SHA-256, SHA-512 and MD5 count, SHA-1 does not.
* **Signature:** a file with the same name and `.gpg`, `.sign`, `.asc` or `.sig` at the end, or inside the checksum file. The installers have the keys of AlmaLinux, CentOS, Clonezilla, Debian, Fedora, Gentoo, GParted Live, Kali Linux, Linux Mint, openSUSE, Oracle Linux, Qubes OS, Rocky Linux, secureblue and Ubuntu. Only RSA and Ed25519 signatures with SHA-256 or SHA-512 count.

| Answer | Meaning |
|---|---|
| Original (green) | The checksum fits, and one of these distributions signed it |
| Fits the checksum file (grey) | The checksum fits, but no known key signed it. That proves that the download is complete, not that it is the original |
| Does not fit the checksum file, or not the original (red) | The file has another checksum |
| Do not trust (red) | The signature is wrong. The checksum file was changed or is damaged |

If the ISO is in the list of known ISO files, the list counts more than a checksum file next to it. If the list has another checksum for its name, only a signed file can change the answer.

### Signature of an ISO file

Some distributions sign the whole ISO file and not its checksum. Put that signature file next to the ISO on the stick, with the name of the ISO and `.sig`, `.asc`, `.gpg` or `.sign` at the end, such as `archlinux-2026.12.01-x86_64.iso.sig`. Then run the full check of "Check ISOs". The boot menu does not use it.

The installers have the keys of Alpine Linux, Arch Linux, Artix Linux, CachyOS, EndeavourOS, Manjaro, Proxmox and Tails for this, and also those of the distributions above, such as Gentoo. RSA and Ed25519 signatures with SHA-256 or SHA-512 count. Arch Linux ISO files from before 2023 were signed with an older key, which is now in the list of revoked keys of Arch's `archlinux-keyring` package. So it is not included.

| Answer | Meaning |
|---|---|
| Original, the whole ISO file is signed (green) | The signature fits each byte of the file. This counts more than all other answers, and works for an ISO that is newer than the list |
| Changed or damaged, the signature does not fit (red) | The ISO file or the signature is not the right one. Download both again |
| Not checked | None of the keys made the signature |

### How the list is made

Only the workflow on GitHub makes the list, from the addresses in `build/iso-sources.tsv`, with the script `build/iso-hashes.py`: Actions, "LibreVentoy CI", "Run workflow", branch `Testing`, and tick "Only update the list of known ISO files". It checks the signatures of the distributions with the keys in `build/iso-keys/`, and those of workflows on GitHub with [cosign](https://github.com/sigstore/cosign). For Rocky Linux, it also reads [the checksums](https://git.resf.org/rocky-linux/checksums) that a developer signs, see `build/iso-confirm.tsv`. They only confirm checksums that the list already has from the official server. GitHub and Sigstore confirm which run and which commit made the file (an attestation), and no build starts with a list that has no such proof. The dates from endoflife.date have the same proof. `build/iso-proof.sh` checks it on your computer, it needs the program `gh`. The first run reads everything. Later ones skip folders of old releases that they have already read and that have not changed for a year, see `build/iso-done.txt`.

The systems tested with this fork are in [build/README.md](build/README.md).

## How everything is verified

### The Secure Boot signature

Ventoy asks you to enroll its key. Your computer then accepts everything that the owner of that key signs, now and later. LibreVentoy has no such key, so there is nothing that its owner could use for another project:

1. **You accept one file, not a key.** With Secure Boot on, you enroll the hash of `fbx64.efi` once on each computer. It is LibreVentoy's own loader, and the hash fits nothing else.
2. **That file only starts the boot files of this repository.** They must be in a signed list, `fbx64.lst`. If GRUB or the list was changed or is missing, it does not start.
3. **Each signature has its own key, which is thrown away.** The build makes a new key, signs the list with it and deletes it when the job ends. Nobody gets to keep it, the owner included.
4. **The signature says where it was made.** GitHub confirms to [Sigstore](https://www.sigstore.dev), an independent signing service, which repository and workflow is running. Sigstore writes that into a certificate for the key. `fbx64.efi` compares it with values that are fixed inside it:
   - the number of this repository, which a new repository with the same name does not get
   - the workflow [ci.yml](.github/workflows/ci.yml), on a computer of GitHub
   - the approval step "signing", which the owner has to confirm by hand for each version

**Why the owner cannot use it elsewhere:** a signature made for another project names another repository, so `fbx64.efi` refuses it. Changing these values in `fbx64.efi` changes its hash, and your computer refuses the file until you accept it yourself. The certificate means nothing to the computer's firmware or to other programs.

**What it does not prevent:** the owner can still put bad code into this repository and sign that, or change the build so that it keeps a key. Even then the key would only work with this `fbx64.efi`. It cannot be hidden either, because every certificate names the exact commit and is listed in a public log. You also have to trust GitHub and Sigstore. And once LibreVentoy has started, it starts any ISO without a Secure Boot check by default, as Ventoy does. [SecureBoot.md](SecureBoot.md) has the details and the setting that changes this.

### The programs

- **Sources:** every downloaded source has a fixed SHA-256 in [build/sources.tsv](build/sources.tsv). If a file differs, the build stops. [build/README.md](build/README.md) says for each project what else was checked, such as the signature of its developers or a comparison with the official code.
- **Built twice:** every component is compiled twice, and the packages are put together twice. If the two results are not identical, nothing is kept. Linux, BSD and boot programs are built in fixed containers without network access. Windows programs are built with Microsoft's compiler on GitHub's computers, where neither is possible.
- **Stored results:** a finished component is used again until its source, recipe or build environment changes. GitHub signs a record of where it was built, and the build checks that record each time.
- **Files signed by others:** a signature cannot be built from source, so two boot files come from Rocky Linux. The build compiles Rocky's source and checks that the result is the same apart from the signatures. One file, only in the edition LibreVentoy-MicrosoftBootmgr, comes from Microsoft, whose source is not public. Its hash and signature are checked, see [MICROSOFT.md](MICROSOFT.md).
- **Removed files:** see [REMOVED.md](REMOVED.md).

The compilers come from Debian, Rocky Linux and Microsoft, and are trusted as they are.

### Your USB stick

"Check Boot Files", described above, compares the stick with the package. GitHub signs a record of where the packages of a release were built, which `gh attestation verify` checks. To check a package yourself, build the same commit with [build/all.sh](build/all.sh) and compare the result. That script takes the Windows programs from the stored results, because Microsoft's compiler does not run on Linux.

## Editions

- **LibreVentoy:** the normal one. The installers may show it as **LibreVentoy-Standard**, that is the same edition. It has no file whose source is closed.
- **LibreVentoy-MicrosoftBootmgr:** also has Microsoft's `bootmgr`, whose source is closed. Only some WinPE ISOs on old BIOS computers need it.
- **LibreVentoy-Ultraparanoia:** the normal one without the files that others signed or compiled. No Secure Boot, no Windows installer, and no Windows or DragonFly BSD ISOs.

## License issues in Ventoy

While checking Ventoy's files, we found these license problems in Ventoy 1.1.19. This is our reading of the licenses, not legal advice.

| What | Problem | In LibreVentoy |
|---|---|---|
| Porteus Kiosk files | The build of Ventoy's graphical LiveCD downloads a Porteus Kiosk ISO from a copy that Ventoy hosts, and uses its files, with a changed start script. Ventoy's [license note](https://github.com/ventoy/Ventoy/blob/master/License/license-PorteusKiosk.txt) says GPL. [Porteus Kiosk's own license](https://porteus-kiosk.org/public/files/LICENSE.Porteus-Kiosk) covers the parts for booting, configuration and installation, allows redistribution "only with Porteus Kiosk products", and prohibits any other use or modification. That text is from 2024. We did not find the one from the time of the ISO, version 5.2. | Removed |
| Microsoft's `bootmgr` | Microsoft's license terms for Windows do not allow you to publish the software, for example [those of Windows IoT Enterprise](https://learn.microsoft.com/en-us/windows/iot/iot-enterprise/eula/license_en-us_english_united_states.pdf), section 2c. We found no permission for this file. | Only in the edition LibreVentoy-MicrosoftBootmgr, where the same problem remains |
| Kerio Control module | A module for the Linux kernel, which is under the GPL. The GPL requires the source to be available, but Ventoy does not say where the module or its source comes from. | Removed |
| Ventoy's logo | Its [license](https://github.com/ventoy/Ventoy/blob/master/License/license-logo.txt) (CC BY-NC-SA 3.0) forbids commercial use. The GPLv3 allows it and forbids further restrictions, so the two conflict where the logo is built into a program. | Removed from 1.1.19-1.41 on, without a replacement |
| License texts | Several parts, such as those under the MIT license, require their license text in every copy. Ventoy's packages do not contain these texts. | In the packages, folder `License`, from 1.1.19-1.41 on |

[REMOVED.md](REMOVED.md) lists every removed file, most of them for other reasons.

# LibreVentoy Browser
With LibreVentoy, you can also browse ISO/WIM/IMG/VHD(x)/EFI files in local disk and boot them. [Notes](https://www.ventoy.net/en/doc_browser.html)
  
# LibreVentoyPlugson
A GUI LibreVentoy plugin configurator. [LibreVentoyPlugson](https://www.ventoy.net/en/plugin_plugson.html)

# Features

**New in LibreVentoy**

* Every program built from source, or checked against the signature of Microsoft or Rocky Linux
* Secure Boot without a permanent key: you accept one file, once for each computer
* "Check Boot Files" finds changes to the boot files on a stick, in all installers
* "Check ISOs" finds damaged ISO files on a stick, in all installers, and the menu checks an ISO before it starts
* The installers show whether a stick has Ventoy or LibreVentoy, and which edition
* A boot log on the stick shows why something does not start, see [below](#if-something-does-not-start)
* Windows 11 can be set up without a Microsoft account. LibreVentoy sets `BypassNRO` and hides the sign-in screen, in the registry and with an answer file, unless you use your own. You can still add an account later in Settings. To turn this off, set `VTOY_WIN11_BYPASS_NRO` to `0` in the global control plugin.
* Dark menu theme in the colours of [Catppuccin Mocha](https://github.com/catppuccin/catppuccin), without a background image
* MidnightBSD 3 and 4 supported
* The "virt" edition of Alpine Linux starts
* Fixed: some systems failed to start from an ISO file stored in several pieces on the stick
* Fixed: LibreELEC and Lakka did not get the module they need

**From Ventoy**

* Open source. Only the edition LibreVentoy-MicrosoftBootmgr has one closed file, see [MICROSOFT.md](MICROSOFT.md)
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

![The boot menu of LibreVentoy](DOC/img/menu.png)


# Installation Instructions
See [https://www.ventoy.net/en/doc_start.html](https://www.ventoy.net/en/doc_start.html) for detailed instructions. 

# If something does not start

If only one ISO does not start, run "Check ISOs" first, described at the top of this page. A damaged copy is a common reason.

The stick records its last 16 starts in `boot_log.txt`, in its small second partition. Start the ISO again, then plug the stick into a computer that works:

* **Windows:** in LibreVentoy2Disk, choose "Option", "Check Boot Files". It saves `boot_log.txt` next to the program.
* **Linux:** the same in the window, or `sudo sh LibreVentoy2Disk.sh -c /dev/sdX`, where `/dev/sdX` is your stick.

LibreVentoy censors this saved file, so that you can show it to others: "[serial number removed by LibreVentoy]" and "[MAC address removed by LibreVentoy]" replace the serial numbers of your devices and the addresses of your network cards. The first lines of the file say how many there were. It finds them by the words and the form that Linux writes them in, so have a look before you publish a log. The names of your ISO files stay. The log on the stick is not censored: if you copy the file from the partition `VTOYEFI` yourself, it has everything.

For more details, press F5 in the menu, choose "Temporary Control Settings" and turn on "Detailed boot log on the stick" before you start the ISO. It is off again after a restart.

A record has the computer model, the firmware, the name of the ISO, the messages of the menu, and the log of LibreVentoy's part inside Linux or Windows. If that last part is missing, the system stopped before it found the stick. BSD and other systems only have the part of the menu. LibreVentoy sends the log nowhere. To turn it off, set `VTOY_BOOT_LOG` to `0` in the global control plugin. An update of the stick keeps it, a new installation does not.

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
