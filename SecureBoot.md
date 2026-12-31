# Secure Boot

This works on 64-bit x86 computers. On 32-bit UEFI and on ARM64, and with the edition Ultraparanoia, turn Secure Boot off.

## The first start

With Secure Boot on, the computer shows "Verification failed: Security Violation" the first time. This is expected. You have to tell it once that you accept this version:

1. Press Enter on "OK". Then press any key within 10 seconds.
2. Choose "Enroll hash from disk", then "VTOYEFI", "EFI/", "BOOT/" and "fbx64.efi".
3. Choose "Continue", then "Yes", then "Reboot".

You do this once for each computer. Later versions have the same `fbx64.efi`. The first time you update from 1.12.0 or older, you have to do it again. To avoid it, turn Secure Boot off, or install with `LibreVentoy2Disk.sh -S`, which leaves these files out. The other installers have the option "Secure Boot Support".

Upstream Ventoy asks you to enroll its key instead ("Enroll key from disk"). Your computer then accepts everything the owner of that key signs, now and later. A hash accepts one file.

## What starts what

| File in `EFI/BOOT` | What it is | Who vouches for it |
|---|---|---|
| `BOOTX64.EFI` | shim 16.1 from Rocky Linux 9 | Signed by Microsoft, which the firmware trusts. |
| `mmx64.efi` | MokManager, the blue menu above, from the same package | Signed by Rocky Linux, which shim trusts. |
| `fbx64.efi` | VtoyShim, Ventoy's own loader | You, by enrolling its hash. |
| `grubx64_real.efi` | Ventoy's GRUB | Its SHA-256 is in `fbx64.lst`. |
| `fbx64.lst` | The list of LibreVentoy's 64-bit EFI files | LibreVentoy's build on GitHub, see below. `fbx64.efi` checks that. |

`fbx64.efi` does not start a GRUB that is not in the list. [build/shim-hashes.py](build/shim-hashes.py) makes the list when the installers are packed.

The first two files cannot be built here with their signatures. The build compiles Rocky Linux's source package, checks that the result is the same as the signed files apart from the signatures, and then uses the signed files from Rocky Linux's own server. See [build/recipes/shim.sh](build/recipes/shim.sh).

## Who may sign the list

A list in every version would be useless if anybody could write one. So `fbx64.efi` only accepts a list that comes with a proof. There is no key that a person keeps:

1. The workflow [ci.yml](.github/workflows/ci.yml) makes the list. Then it waits until the owner of the repository approves it on GitHub.
2. GitHub confirms to [Sigstore](https://www.sigstore.dev) which repository, workflow and approval step this is.
3. Sigstore writes that into a certificate for a key that was made a moment ago. The key is deleted when the job ends. See [build/sign-list.py](build/sign-list.py).

`fbx64.efi` checks the signature and that the certificate names this repository (by its number, which a new repository with the same name does not get), `ci.yml`, a computer of GitHub and the approval step "signing". The values are in `VtoyCert.h`. A certificate for another project has other values and is refused. The computer itself does not know Sigstore or this list, so the list means nothing to any other program.

What you still have to trust:

- **GitHub and Sigstore**, to put the right repository into a certificate.
- **The owner of this repository.** Whoever controls it can put another program in and sign that. But every certificate names the exact commit, and Sigstore keeps a public log of them. You can build that commit and compare.
- **That the key is really deleted.** `fbx64.efi` does not check the date of the certificate, because the clock of a computer can be wrong.

An older list stays valid, so somebody can put an older version of LibreVentoy on a stick, with its bugs.

You have to accept `fbx64.efi` again if it changes, for example because it has a bug or because Sigstore replaces its main certificate, which is valid until October 2031. The build stops if the file changes without intention: its hash is in [build/fbx64.sha256](build/fbx64.sha256).

A package that is not signed has no `fbx64.lst`. The hashes are in `fbx64.efi` itself, and you accept it again after every change of the boot files. Test builds and your own builds are like that. To make a signed package again and compare it, give `fbx64.lst` from the stick to `build/all.sh`.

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
