LibreVentoy makes a USB stick that starts the ISO files you copy to it. It is a fork of [Ventoy](https://github.com/ventoy/Ventoy) without unverified files. The [README](https://github.com/YellowCourtesy/LibreVentoy/blob/v@VERSION@/README.md#features) lists what is new compared with Ventoy and how everything is verified.

## What is new in @VERSION@

@CHANGES@

[CHANGELOG.md](https://github.com/YellowCourtesy/LibreVentoy/blob/v@VERSION@/CHANGELOG.md) has all versions.

## Which file do I need?

You need one file. All of them make the same kind of stick, and none needs the internet to install.

| Your computer | File |
|---|---|
| Windows | `LibreVentoy-@VERSION@-windows.zip` |
| Linux (x86, ARM64 or MIPS64) | `LibreVentoy-@VERSION@-linux.tar.gz` |

Most people need the files without an extra name. `MicrosoftBootmgr` and `Ultraparanoia` are for special cases, see the end of this page. `sha256.txt` has the checksums. GitHub adds "Source code" to every release.

**Secure Boot:** the first start shows "Verification failed". You accept one file, once for each computer. [SecureBoot.md](https://github.com/YellowCourtesy/LibreVentoy/blob/v@VERSION@/SecureBoot.md) shows how.

**Check your download:** GitHub signed a record of which commit and workflow made these files. With [GitHub's command line tool](https://cli.github.com) you can check it. Put the name of your file in place of `FILE`:

```
gh attestation verify FILE -R YellowCourtesy/LibreVentoy
```

## The three editions

1. **LibreVentoy:** the normal one. The installers may show it as **LibreVentoy-Standard**, that is the same edition. It has no file whose source is closed. The Windows programs are still made with Microsoft's compiler, which puts some of Microsoft's own code into them.
2. **LibreVentoy-MicrosoftBootmgr:** also has Microsoft's `bootmgr`, whose source is closed. Only some WinPE ISOs on old BIOS computers need it. Normal Windows ISOs do not.
3. **LibreVentoy-Ultraparanoia:** the normal one without the files that others signed or compiled.
   - No boot files from Rocky Linux, so Secure Boot must be off.
   - No programs made with Microsoft's compiler. So there is only a Linux installer, and normal Windows ISOs cannot install from the stick.
   - No DragonFly BSD ISOs, because their start disk needs libraries that DragonFly compiled.
   - What remains from others is the code that Debian's compilers and libraries put into the Linux programs.
