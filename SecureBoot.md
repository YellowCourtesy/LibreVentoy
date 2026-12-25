# Secure Boot

This works on 64-bit x86 computers. On 32-bit UEFI and on ARM64, turn Secure Boot off.

## The first start

With Secure Boot on, the computer shows "Verification failed: Security Violation" the first time. This is expected. You have to tell it once that you accept this version:

1. Press Enter on "OK". Then press any key within 10 seconds.
2. Choose "Enroll hash from disk", then "VTOYEFI", "EFI/", "BOOT/" and "fbx64.efi".
3. Choose "Continue", then "Yes", then "Reboot".

A new version of the stick has a new `fbx64.efi`, so after an update you do this again. To avoid it, turn Secure Boot off, or install with `LibreVentoy2Disk.sh -S`, which leaves these files out. The other installers have the option "Secure Boot Support".

Upstream Ventoy asks you to enroll its key instead ("Enroll key from disk"). Your computer then accepts everything the owner of that key signs, now and later. A hash accepts one file. This project has no key.

## What starts what

| File in `EFI/BOOT` | What it is | Who vouches for it |
|---|---|---|
| `BOOTX64.EFI` | shim 16.1 from Rocky Linux 9 | Signed by Microsoft, which the firmware trusts. |
| `mmx64.efi` | MokManager, the blue menu above, from the same package | Signed by Rocky Linux, which shim trusts. |
| `fbx64.efi` | VtoyShim, Ventoy's own loader | You, by enrolling its hash. |
| `grubx64_real.efi` | Ventoy's GRUB | `fbx64.efi` has its SHA-256. |

`fbx64.efi` also has the SHA-256 of the other 64-bit EFI files of Ventoy. [build/shim-hashes.py](build/shim-hashes.py) writes them in when the installers are packed.

The first two files cannot be built here with their signatures. The build compiles Rocky Linux's source package, checks that the result is the same as the signed files apart from the signatures, and then uses the signed files from Rocky Linux's own server. See [build/recipes/shim.sh](build/recipes/shim.sh).

## Policy

Once you have accepted `fbx64.efi`, there are two ways it can treat what you start from the menu.

1. **Bypass** (default, as in upstream Ventoy). Every EFI file starts without a check. All features work, but Secure Boot no longer protects what you start from this stick. Anyone who has the stick can also start anything on a computer where its hash is enrolled.
2. **Follow the firmware.** Only files start that the firmware or shim accepts, such as Windows and the loaders of large Linux distributions. GRUB does not load modules or Linux kernels itself then, so some features of Ventoy do not work.

For the second one, put this in `ventoy/ventoy.json` on the first partition:

```
{
    "control":[
        { "VTOY_SECURE_BOOT_POLICY": "1" }
    ]
}
```
