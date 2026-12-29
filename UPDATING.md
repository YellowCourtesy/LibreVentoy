# Taking over new versions of Ventoy

Nothing here follows Ventoy automatically. A new version can bring new prebuilt files, so someone has to read the changes first. What can be automatic is finding them.

Check every two months, and at once when Ventoy or Rocky Linux's shim has a security fix.

## 1. Check

On GitHub: Actions, "LibreVentoy CI", "Run workflow", branch `Testing`, and tick "Only report what is new in Ventoy". The report is on the page of the finished run. On a computer, `build/check-updates.sh` prints the same.

The report lists:

- new and changed binary files. **NEW** means that this fork has never dealt with the file
- new addresses in scripts, which is how Ventoy adds files it does not store in its repository
- files that both sides changed, which need care when merging
- parts that have to be built again
- newer versions of Rocky Linux's shim, 7-Zip and other parts that do not come from Ventoy

It changes nothing.

## 2. Review

Read the changes of the source at the address in the report. For each binary file and each new download, do one of these:

- build it from source with a recipe in `build/recipes/` and compare it with Ventoy's file
- get it from the project or company that made it, if it is a signed file like Rocky Linux's shim or Microsoft's boot manager, and check it during the build
- leave it out

Write the result into [REMOVED.md](REMOVED.md) or [MICROSOFT.md](MICROSOFT.md).

## 3. Merge into `Testing`

Rename first, then merge. Otherwise every text with the name is a conflict.

1. Make a branch from the version of Ventoy that this fork has now, which is in `build/ventoy-base`. Run `build/rename.py` on it and commit.
2. Put the files of the new version on top, run `build/rename.py` again and commit. This second commit has only Ventoy's changes, with the new name.
3. Cherry-pick the second commit into `Testing`. Delete the binary files that the merge brings back.
4. Write the new release and commit into `build/ventoy-base`, and set both parts of the version in `INSTALL/grub/grub.cfg`: the version of Ventoy, `-`, and the next version of LibreVentoy. `build/pack.sh` stops if the first part is not the one in `build/ventoy-base`.

If `build/rename.py` stops with a message, Ventoy has moved or changed something that it renames. Correct the script.

## 4. Build and test

Run the workflow with both Windows tests, and without "Make a signed package". Only the parts that changed are built again. Every part and the package are built twice and compared.

## 5. Release

Run the workflow with "Make a signed package" and approve it. If it stops because `fbx64.efi` changed, everybody will have to accept that file again. Undo the change, or put the new hash into `build/fbx64.sha256` and say so in the release notes.

Try the result on a real USB stick, with Secure Boot on and off. Then merge `Testing` into the main branch.
