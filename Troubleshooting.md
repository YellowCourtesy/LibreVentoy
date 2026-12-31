# If something does not start

## Common reasons

- **Only one ISO does not start:** run "Check ISOs" first, see [IsoCheck.md](IsoCheck.md). A damaged copy is a common reason. Then try another mode: the menu offers normal mode and GRUB2 mode for many ISO files.
- **The processor is too old or of another kind:** the line at the bottom of the menu shows the firmware and the processor, see below.
- **"Verification failed" at the start:** see [SecureBoot.md](SecureBoot.md).

## The line at the bottom of the menu

It shows the version, how the computer started the stick, and what its processor can run, such as `1.1.19-1.44 UEFI x86-64-v3`. The log has the same line.

| Text | Meaning |
|---|---|
| BIOS, UEFI, UEFI32 | How the computer started the stick. UEFI32 is 32-bit firmware, often in a computer with a 64-bit processor |
| x86-32 | Only 32-bit systems, often called i386 or i686 |
| x86-64-v1 | A 64-bit processor from Intel or AMD without the additions of the next levels. ISO files for it are called x86_64, amd64 or x64 |
| x86-64-v2 | Needed by openSUSE Leap 16.0, for example |
| x86-64-v3 | Needed by Red Hat Enterprise Linux 10, for example |
| x86-64-v4 | Has AVX-512 |
| ARM64-v8.0 | A 64-bit ARM processor of the first version, such as Cortex-A53, A57, A72 or Snapdragon 835. ISO files for it are called arm64 or aarch64. Windows 11 24H2 and later do not run on it |
| ARM64-v8.1+ | ARMv8.1 or newer, ARMv9 included. There is no finer level, because we know of no system that needs one |
| MIPS64 | ISO files for it are called mips64el |

Each level contains the ones before it. A system that needs a higher level than the menu shows does not run on that computer.

## The boot log

The stick records its last 16 starts in `boot_log.txt`, in its small second partition. Start the ISO again, then plug the stick into a computer that works:

* **Windows:** in LibreVentoy2Disk, choose "Option", "Check Boot Files". It saves `boot_log.txt` next to the program.
* **Linux:** the same in the window, or `sudo sh LibreVentoy2Disk.sh -c /dev/sdX`, where `/dev/sdX` is your stick.

LibreVentoy censors this saved file, so that you can show it to others: "[serial number removed by LibreVentoy]" and "[MAC address removed by LibreVentoy]" replace the serial numbers of your devices and the addresses of your network cards. The first lines of the file say how many there were. It finds them by the words and the form that Linux writes them in, so have a look before you publish a log. The names of your ISO files stay. The log on the stick is not censored: if you copy the file from the partition `VTOYEFI` yourself, it has everything.

**More details:** press F5 in the menu, choose "Temporary Control Settings" and turn on "Detailed boot log on the stick" before you start the ISO. It is off again after a restart.

**What is in it:** the computer model, the firmware, the processor, the name of the ISO, the messages of the menu, and the log of LibreVentoy's part inside Linux or Windows. If that last part is missing, the system stopped before it found the stick. BSD and other systems only have the part of the menu. LibreVentoy sends the log nowhere. To turn it off, set `VTOY_BOOT_LOG` to `0` in the global control plugin. An update of the stick keeps it, a new installation does not.
