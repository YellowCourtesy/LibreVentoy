# Microsoft files

Files made by Microsoft are allowed, even though their source is not public. None of them is stored in this repository.

[`microsoft/fetch.sh`](microsoft/fetch.sh) downloads each file from [Microsoft's public symbol server](https://learn.microsoft.com/windows-hardware/drivers/debugger/microsoft-public-symbols), then checks its SHA-256 and its Microsoft signature against [`microsoft/files.tsv`](microsoft/files.tsv). If a check fails, the build stops. The build workflow runs it before packaging.

## `INSTALL/ventoy/common_bootmgr.xz`

- **What it is:** Windows Boot Manager (`bootmgr.exe`), version 10.0.18362.329, compressed with xz.
- **What it does:** starts some WinPE ISOs on old BIOS machines through wimboot. UEFI machines do not load it.
- **SHA-256:** `5e16bbbc8d4375b051d94c85a1b97dbd922ecdbffe8490228da7b2e0660bbcac`
- **Signed by:** Microsoft Windows, issued by Microsoft Windows Production PCA 2011, under Microsoft Root Certificate Authority 2010. Timestamp 28 August 2019.
- **Result:** the signature is valid and the file has not been changed since Microsoft signed it. The copy upstream Ventoy shipped is byte for byte the same as Microsoft's download. Checked on 25 December 2026.

- **In the package:** yes, unchanged, except in the editions NoClosedBlobs and Ultraparanoia, which leave it out. It was not possible to confirm that Microsoft allows this file to be redistributed. The project owner chose to include it on 25 December 2026. Upstream Ventoy redistributes it too.

To run the download and checks yourself:

```bash
bash microsoft/fetch.sh
```

## Not covered by this rule

- **`common_bcd.xz`** uses a Microsoft format but was not made by Microsoft. It is in [REMOVED.md](REMOVED.md).
- **`BOOTX64.EFI`** is signed by Microsoft but made by Rocky Linux. It is in [REMOVED.md](REMOVED.md).
- **Microsoft's compiler** will build the Windows programs. Its C runtime ends up inside them.
