# Plan

What is wanted, but not started. Two rules apply to all new features:

- The installers and the stick never need the internet. Anything that does is optional and runs only when the user asks.
- New code goes into its own files where possible, so that new versions of Ventoy stay easy to take over.

## Next build: check what 1.17.0 changed

1.17.0 was written without a compiler. To check after the build:

- All installers show Ventoy or LibreVentoy and the edition, for a stick of each kind. Look at the window on Windows most of all, because only the ones on Linux could be drawn before the build.
- Windows 11 without an online account. Setup of 24H2 and later is new, and the place and time of the answer file come from documentation and not from a test. Needs a real Windows 11 ISO. `X:\Windows\system32\ventoy.log` must say "Write answer file".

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
