# Checking ISO files

A download or a copy can go wrong, and then the system often stops while it starts, without a clear message. LibreVentoy checks ISO files in two places, without internet. It never changes an ISO file, and only looks at files that end in `.iso`.

- [Check ISOs](#check-isos) in the installers
- [Check before the start](#check-before-the-start) in the boot menu
- [Known ISO files](#known-iso-files): what the colors mean, and what is in the list
- [Newer versions](#newer-versions)
- [Checksum files next to an ISO](#checksum-files-next-to-an-iso) and the [signature of an ISO file](#signature-of-an-iso-file)
- [How the list is made](#how-the-list-is-made)

## Check ISOs

* **Quick** takes seconds. It checks if an ISO is shorter than it should be, and if the system image inside it (squashfs or EROFS) is complete.
* **Full** reads every ISO completely, which can take many minutes. It also checks the checksums that some ISO files contain, such as those of Debian and Fedora. It saves the SHA-256 of each one on the stick in `ventoy/iso_checksums.sha256`. The next full check says if one has changed since then.

The full check also compares each ISO with the list of [known ISO files](#known-iso-files), and looks for [newer versions](#newer-versions).

| | Quick | Full |
|---|---|---|
| Window | "Option", "Check ISOs" | "Option", "Check ISOs" |
| Linux | `sudo sh LibreVentoy2Disk.sh -k /dev/sdX` | `sudo sh LibreVentoy2Disk.sh -K /dev/sdX` |
| Windows | `LibreVentoy2Disk.exe VTOYCLI /ISO /PhyDrive:N` | `LibreVentoy2Disk.exe VTOYCLI /ISOFULL /PhyDrive:N` |

`/dev/sdX` is your stick, and `N` is the number of the disk.

## Check before the start

The menu runs the full check on an ISO each time you start it, which can take minutes.

- **Nothing is wrong:** it shows for 10 seconds how well the ISO was verified, with the same colors as "Check ISOs", and then starts it. Enter starts it at once, and Esc goes back to the list.
- **It finds a problem, or the ISO is not the original:** it waits until you choose to start it anyway or go back.
- **Skip it:** press Esc during the check.
- **Turn it off:** set `VTOY_ISO_CHECK` to `0` in the global control plugin.

The menu remembers the checksum of the last 512 ISO files that it checked, in `iso_sums.txt` in the small second partition. So from the second start on, it also notices a change in an ISO that has no checksum of its own and is not in the list. If you replaced such an ISO by another one with the same name and size, the menu says once that it changed. Start it anyway, and it remembers the new one. An update of the stick keeps them, a new installation does not.

## Known ISO files

The list has the checksums of 13,065 ISO files that Microsoft and more than 40 distributions publish (30 December 2026), old versions included, and of about 55,000 Windows files from a third party: [INSTALL/ventoy/iso_known.txt](INSTALL/ventoy/iso_known.txt).

- **9,342 are signed:** the build workflow verified the signature of the distribution on the checksum.
- **330 are signed by a developer:** checksums of Rocky Linux, signed by one of its developers with a personal key.
- **3,393 are not signed,** mostly because the distribution does not sign its checksums. More than half of them are from Alpine Linux. Such a checksum is only what the official server had when the list was made. It shows a damaged or exchanged file, but not if the server itself was hacked.

The answers of the full check:

| Color | Answer | Meaning |
|---|---|---|
| Green | Original | The checksum is in the list, and the signature of the distribution was verified when the list was made |
| Yellow | Signed by a developer | The checksum is in the list. The distribution did not sign it, but one of its developers did, with a personal key, and that signature was verified. This says less than the key of the distribution, because it depends on one person |
| Orange | Matches published hash, not signed | The checksum is in the list, but the distribution did not sign it, or its signature could not be checked, for example because it is on the ISO file and not on the checksum |
| Red-orange | Matches a third-party copy of Microsoft's catalog | Only for Windows. The checksum is in the MVS dump, see below. Neither Microsoft nor a signature confirms that copy |
| Red | Not the original | The file has the name of a file in the list, but another checksum. The next line says if the checksum in the list is signed |
| Grey | Origin unknown | It is not in the list, so nothing is known about its origin. It can be newer than the list, or from a distribution that is not in it |

Red is also for files that are damaged, changed since the last full check, or cannot be read. The report shows red files first, then grey, red-orange, orange, yellow and green, with the number of each at the top. The quick check does not look at the origin, so its answers are only grey or red.

* Some distributions use the same name for each new version, such as `archlinux-x86_64.iso`. With such a name, another checksum is "not in the list" and not "not the original".
* Someone who changed an ISO can also change its name. Then it is "not in the list".
* ISO files whose maker does not publish a checksum are not in the list.
* **Windows:** the list has the checksums from Microsoft's download pages for Windows 10, Windows 11 and Windows 11 for Arm, in every language. Microsoft does not sign them, so the answer is orange. The pages only show the current version, and no LTSC, Enterprise or Server. Those and older versions, from Windows XP on, come from the [MVS dump](https://awuctl.github.io/mvs/), a third party's copy of the catalog that Microsoft shows to Visual Studio subscribers. For about 10,500 of them, such as all of Windows 8.1 and older, the dump only has a SHA-1. That is weaker than SHA-256, so the report says when a match is by SHA-1. That calculation makes the check of a Windows ISO a little slower. All 76 checksums on Microsoft's page for Windows 10 were also in the dump on 30 December 2026. But it is still only a copy, so these files have an answer and a color of their own, and a file is never "not the original" because of it. The boot menu only has the SHA-256 checksums of the dump, in a short form. For a file that only has a SHA-1, it says "Origin unknown".
* **Universal Blue:** Bazzite signs each ISO file with its cosign key, Bluefin signs its checksum with its workflow on GitHub, and Aurora has a proof of its workflow at GitHub (an attestation). The workflow that makes the list verifies all three. Bluefin Classic and Razorfin sign nothing for their ISO files.
* EndeavourOS and Slackware publish only SHA-512 or MD5. Those are only compared if the file still has its original name.

The main window of the installers and the boot menu show the date of the last update that added something to the list.

## Newer versions

The full check of "Check ISOs" looks for newer ones only for an ISO whose checksum is in the list, and only in the list. So it does not know files that are newer than the list. It names the newest file of the same branch, such as Debian 12, and the newest of all. It decides by the name of the file, so an ISO without a version in its name has no answer. It never downloads an ISO.

Until when a version has updates is from [endoflife.date](https://endoflife.date), for 16 distributions. The workflow on GitHub gets it together with the list, so the answer is as old as the list.

## Checksum files next to an ISO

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

## Signature of an ISO file

Some distributions sign the whole ISO file and not its checksum. Put that signature file next to the ISO on the stick, with the name of the ISO and `.sig`, `.asc`, `.gpg` or `.sign` at the end, such as `archlinux-2026.12.01-x86_64.iso.sig`. Then run the full check of "Check ISOs". The boot menu does not use it.

The installers have the keys of Alpine Linux, Arch Linux, Artix Linux, CachyOS, EndeavourOS, Manjaro, Proxmox and Tails for this, and also those of the distributions above, such as Gentoo. RSA and Ed25519 signatures with SHA-256 or SHA-512 count. Arch Linux ISO files from before 2023 were signed with an older key, which is now in the list of revoked keys of Arch's `archlinux-keyring` package. So it is not included.

| Answer | Meaning |
|---|---|
| Original, the whole ISO file is signed (green) | The signature fits each byte of the file. This counts more than all other answers, and works for an ISO that is newer than the list |
| Changed or damaged, the signature does not fit (red) | The ISO file or the signature is not the right one. Download both again |
| Not checked | None of the keys made the signature |

## How the list is made

Only the workflow on GitHub makes the list, from the addresses in `build/iso-sources.tsv`, with the script `build/iso-hashes.py`: Actions, "LibreVentoy CI", "Run workflow", branch `Testing`, and tick "Only update the list of known ISO files". It checks the signatures of the distributions with the keys in `build/iso-keys/`, and those of workflows on GitHub with [cosign](https://github.com/sigstore/cosign). For Rocky Linux, it also reads [the checksums](https://git.resf.org/rocky-linux/checksums) that a developer signs, see `build/iso-confirm.tsv`. They only confirm checksums that the list already has from the official server. GitHub and Sigstore confirm which run and which commit made the file (an attestation), and no build starts with a list that has no such proof. The dates from endoflife.date have the same proof. `build/iso-proof.sh` checks it on your computer, it needs the program `gh`. The first run reads everything. Later ones skip folders of old releases that they have already read and that have not changed for a year, see `build/iso-done.txt`.
