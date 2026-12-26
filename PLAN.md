# Plan

What is wanted, but not started. Two rules apply to all new features:

- The installers and the stick never need the internet. Anything that does is optional and runs only when the user asks.
- New code goes into its own files where possible, so that new versions of Ventoy stay easy to take over.

## Next build

### Rename the editions

The package without closed files becomes the normal one. Few people need the extra file: it is only for some WinPE ISOs on old BIOS computers.

| Now (1.15.0) | Next build |
|---|---|
| LibreVentoy-NoClosedBlobs | **LibreVentoy** |
| LibreVentoy | **LibreVentoy-PlusMicrosoftBlobs** (working name) |
| LibreVentoy-Ultraparanoia | LibreVentoy-Ultraparanoia |

- The menu shows no edition name for the normal package, and "PlusMicrosoftBlobs" for the other.
- The message for WinPE ISOs that need `bootmgr` names the package that has it.
- Change the names in the packing scripts, the tests, the release text, the README, `MICROSOFT.md` and `build/README.md`.
- The Windows tests use the new normal package.

### Repeat the Windows test with UEFI

In the 1.15.0 run, Windows Setup still showed "Setup is starting" with UEFI when the test ended. Six earlier runs reached the list of editions, and so did the 1.15.0 run with BIOS. Let the test wait longer, to see if it was slow or stuck.

## 1. ISO checker: is this ISO the original?

A program for the computer, not the stick. It looks at the ISO files on the stick and compares each one with the checksum that its distribution publishes.

- There is no complete database of ISO checksums, and none is needed. Most large distributions publish a checksum file, often signed. The checker needs a list of where each file is, and which key signs it.
- Start with about 20 common distributions. [quickget](https://github.com/quickemu-project/quickemu) has such addresses for many systems and is a useful reference.
- The list and the keys are part of the package and are reviewed like any other file here. A changed key is never accepted automatically.
- Three answers: **original** (checksum and signature fit), **not original** (checksum does not fit) and **unknown** (not in the list, or nothing to compare with). Unknown is never shown as good. If a distribution publishes a checksum without a signature, the answer says so.
- Without internet, the user can put the checksum file and its signature next to the ISO.

## 2. In the same checker: is there a newer version?

It only says so. It never downloads an ISO, because that would make this project another link in the supply chain, and responsible for what it delivers.

- [endoflife.date](https://endoflife.date) has free version data for many distributions.
- The name or volume label of the ISO gives the version that is on the stick. If that is unclear, the answer is "unknown".

## 3. Warning in the boot menu

Needs 1. The checker writes its results to the stick, and the menu marks ISOs that are unknown or not original, and asks before it starts them.

- Reading a whole ISO to see if it changed since then can take minutes. So the menu compares name, size and date by default, and the full comparison is an option.
- Someone who can change the ISO can also change the saved results. This protects against damage and mix-ups, not against an attacker who had the stick, unless the results are signed with a key of the user.
- This changes the menu itself, which makes new versions of Ventoy harder to take over. Keep it as small as possible.
