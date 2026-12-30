# Plan

What is wanted, but not started. Two rules apply to all new features:

- The installers and the stick do not use the internet. Only the build and other jobs in GitHub Actions do.
- New code goes into its own files where possible, so that new versions of Ventoy stay easy to take over.

## To test: Windows 11 without an online account

Since 1.17.1. Setup of Windows 11 24H2 and later is new, and the place and time of the answer file come from documentation and not from a test. This needs a real Windows 11 ISO. `X:\Windows\system32\ventoy.log` must say "Write answer file".

## Longer list of known ISO files

- Manjaro 21.0 (2021) and later: SourceForge has a SHA-256 for old versions. Now only the current version is in the list.
- Ubuntu 4.10 to 7.10 (2004 to 2007) without 6.06, which only have MD5, and 8.10 and 9.04 (2008 and 2009), which only have MD5 and SHA-1.
- Debian 3.0 (2002 to 2005), which only has MD5.
- Memtest86+: it only publishes the checksums of the zip files in which its ISO files are.
- Omarchy before 4.0.0: its checksums are only in the release notes on GitHub.
- Signatures of the ISO file itself (Arch Linux, CachyOS and others) in the list: to check them, the workflow has to download each ISO once. Since 1.1.19-1.30, "Check ISOs" checks them if the signature file is next to the ISO.
