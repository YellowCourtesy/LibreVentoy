# Plan

What is wanted, but not started. Two rules apply to all new features:

- The installers and the stick do not use the internet. Only the build and other jobs in GitHub Actions do.
- New code goes into its own files where possible, so that new versions of Ventoy stay easy to take over.

## To test: Windows 11 without an online account

Since 1.17.1. Setup of Windows 11 24H2 and later is new, and the place and time of the answer file come from documentation and not from a test. This needs a real Windows 11 ISO. `X:\Windows\system32\ventoy.log` must say "Write answer file".

## In "Check ISOs": is there a newer version?

The list of known ISO files (since 1.1.19-1.23, see [README.md](README.md#known-iso-files)) also knows newer files of the same distribution. The full check can say so, offline.

- The names of the files give the version and the edition. Where a name has no version, the answer is "unknown".
- The message says from which day the list is.
- It only says so. It never downloads an ISO, because that would make this project another link in the supply chain, and responsible for what it delivers.

## Longer list of known ISO files

- Old versions that only have SHA-512 or MD5, of Manjaro, Ubuntu, Debian and others.
- Windows: Microsoft's download page refuses automatic requests.
- Omarchy before 4.0.0: its checksums are only in the release notes on GitHub.
- Signatures of the ISO file itself (Arch Linux, CachyOS and others) in the list: to check them, the workflow has to download each ISO once. Since 1.1.19-1.30, "Check ISOs" checks them if the signature file is next to the ISO.

## Later, and to be avoided

Anything that uses the internet outside GitHub Actions, such as a button that fetches newer checksums.
