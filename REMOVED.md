# Removed files

This fork ships only binaries that it can build from source, or that Rocky Linux and Microsoft signed. 235 files from upstream commit `a54d7d29` (1.1.19) did not meet that and were removed. 16 more were removed because of the license of Ventoy's logo.

**This branch builds an installer for Windows and for Linux on x86, ARM64 and MIPS64 that makes a USB stick that boots Linux, Windows and BSD ISOs. Secure Boot works on 64-bit x86.** All 17 boot files and 83 of the 86 Linux tools can be built from source again, along with GRUB, the BSD files, the modules for small distributions and the MIPS64 programs. The scripts are in [build/](build/README.md). Rebuilt files are build output and are not committed.

Microsoft's boot manager (`INSTALL/ventoy/common_bootmgr.xz`) is not here either. Only WIMBOOT mode on BIOS computers needs it, for WinPE ISOs, and since 1.1.19-1.42 it is taken from the ISO. Ventoy's copy was a real file from Microsoft: the same as the one on Microsoft's symbol server, with a valid signature. But we found no permission to pass it on. From 1.16.0 to 1.1.19-1.37 it was only in the edition LibreVentoy-MicrosoftBootmgr, which no longer exists.

## Removed

The last three groups are mixed: most of their files are replaced, the ones named here are not.

| Group | Files | Not replaced | What stops working |
|---|---|---|---|
| LiveCD | 49 | all | No Ventoy LiveCD ISO. The USB stick does not use it. |
| Kerio Control module | 1 | all | Kerio Control ISOs are not expected to boot. |
| 32-bit Secure Boot files | 3 | all | No Secure Boot on 32-bit UEFI machines. The package installs Ventoy's own GRUB as BOOTIA32.EFI instead. |
| ImDisk driver | 6 | all | Mounting the ISO fails where Windows cannot mount it itself: Windows 7 and older, and some WinPE ISOs. |
| Ventoy Secure Boot certificate | 1 | all | Nothing. You accept one file by its hash instead of a key, see [SecureBoot.md](SecureBoot.md). |
| OpenWrt placeholder | 1 | all | None known. |
| Editor caches and Flash files | 4 | all | None known. No page in the repository loads the Flash files. |
| Ventoy's logo | 16 | all | Nothing. LibreVentoy has no logo, so its programs have the standard icon of the system. |
| Modules for small Linux distributions | 9 | 1 | Nothing. `dax.ko` for Lakka 5.10.35 is not needed. The other 8 are rebuilt, for one release each of LibreELEC (two), Lakka (two), CRUX, Dragora and Vine. |
| Windows programs | 9 | 1 | `Ventoy2Disk_ARM.exe` is only for Windows on 32-bit ARM (Windows RT), which Microsoft no longer supports. The other 8 are rebuilt. They are not signed, so Windows shows a warning when they start. |
| Linux tools | 86 | 3 | Nothing. `LZIP/lz4cat64` and the `vtoytool_64` in `vtoytool/01` and `vtoytool/02` were extra copies. The other 83, with everything Linux ISOs need, all installers, Plugson and vlnk, are rebuilt for x86 and ARM64. |

## Replaced

Every file in these groups is back, from source or from the official project.

| Group | Files | How | What changes |
|---|---|---|---|
| 64-bit Secure Boot loader | 2 | checked | Nothing. The build gets both files from Rocky Linux and compares them with a rebuild from source. |
| Archives of lzo and liblzma | 2 | replaced | Nothing. The official releases are used. |
| Menu fonts | 2 | rebuilt | Nothing. They come from a newer version of the same font, so some characters look slightly different. |
| Windows boot configuration | 1 | rebuilt | Nothing. It is generated from [common_bcd.txt](build/bcd/common_bcd.txt). |
| BSD files | 22 | rebuilt | The modules for FreeBSD 9 to 15, pfSense, ClonOS and MidnightBSD 1 and 2 are back. MidnightBSD 3 and 4 have one too, which upstream does not. DragonFly is back too. |
| MIPS files | 20 | rebuilt | Nothing known. They have not been tried on a MIPS64 machine. |
| Boot files | 17 | rebuilt | Nothing. |

### Replaced scripts

`INSTALL/docker_ci_build.sh`, `INSTALL/all_in_one.sh` and the scripts and Docker files around them downloaded prebuilt compilers and `7za.exe`. [build/all.sh](build/all.sh) replaces them. `7za.exe` is now built from the official 7-Zip source.

## Every removed file

SHA-256 is of the file as upstream committed it.

### Removed for good

#### LiveCD

Removed for good. For 30 drivers there is only a note that names the kernel source of Tiny Core Linux. They were not rebuilt here. The build also downloads a Porteus Kiosk ISO, whose licence restricts reuse and which contains vendor firmware. Both folders were deleted, scripts included.

| File | SHA-256 |
|---|---|
| `LiveCD/GRUB/boot_hybrid.img` | `54a02f02aa0c10547c2cce0d37574096027a946faf8a7375f6d36adf3415713f` |
| `LiveCD/GRUB/bootx64.efi` | `24ec8ccc506572f0907dc7f044d5df19b6c380b508516c6b516b16ada85c1f0f` |
| `LiveCD/GRUB/cdrom.img` | `9f3c410ddc275b7abcfd4ad312ab6f8f1aaa0b115bbc3b2b209316af723ed399` |
| `LiveCD/ISO/EFI/boot/corepure64.gz` | `a2e2c5f523c6f44c5e456cc12af1fea13db9e9d3061c8adce9aa3bd6a0f2eada` |
| `LiveCD/ISO/EFI/boot/modules64.gz` | `7927e2a31ebc552df5b970e771a3a9410f47ecc341f0e7c7f4c6cfa22fa93b42` |
| `LiveCD/ISO/EFI/boot/vmlinuz64` | `641077fc1f9914af244c248453005f56536ba9e7f54ba3e52402f26709ddb8a5` |
| `LiveCD/VTOY/ventoy/drivers/cdc-acm.ko` | `12325b5b461ac8905c8c8929ba32887b853f3d8fc9cc6caa502992ec3dde4a75` |
| `LiveCD/VTOY/ventoy/drivers/cdc-wdm.ko` | `a6bb379039fb389a3cce9db5d97dcc3635e4e0fd7a872e84e150c8217d943e5d` |
| `LiveCD/VTOY/ventoy/drivers/ezusb.ko` | `84338e4b09c9e29ae9f5680f991843383dd2c75d4e80c299f8436509f0ae56bd` |
| `LiveCD/VTOY/ventoy/drivers/megaraid_sas.ko` | `e1db5e738c7df8f088f86f35d6c62ddb04f62b5c3c0bedaeb5425d7b0b75b5a0` |
| `LiveCD/VTOY/ventoy/drivers/mptbase.ko` | `a0d59af0eb6eb5a00522a4bb95d5b809b018117a26165b45b918aff2c5bc22d1` |
| `LiveCD/VTOY/ventoy/drivers/mptctl.ko` | `e74f59d9b1b9abbac701106fdcf326c062a5e94f70ca4a88eb7a94291495d067` |
| `LiveCD/VTOY/ventoy/drivers/mptfc.ko` | `9027b32a1d313b996a53a5c89e06729c489b0800e1061f22adce73a93e7c6ba3` |
| `LiveCD/VTOY/ventoy/drivers/mptsas.ko` | `1b20f8df16d5521d54387b39f857fd0891950b5189306b9f79040923ff1c450e` |
| `LiveCD/VTOY/ventoy/drivers/mptscsih.ko` | `888ac73d145b570580c403f08637e212b5998818f3b74d979dec105e0ac9163c` |
| `LiveCD/VTOY/ventoy/drivers/mptspi.ko` | `7b7beb04254f7988d53bc60c16ec39915362143ed8910f8116d041483b5f57e0` |
| `LiveCD/VTOY/ventoy/drivers/parport.ko` | `f53df6fe84d7b7db4dd436086eff2cb51cff17f577f3ea6141b443b9bc90f430` |
| `LiveCD/VTOY/ventoy/drivers/pi3usb30532.ko` | `5f6724ab16a1016447859242c06bf630c0884f3a62abccc256504e92d25a0d77` |
| `LiveCD/VTOY/ventoy/drivers/scsi_transport_sas.ko` | `108e49b457bbaadab179546af934748d218adc2c81821fa3046e9e5e3e218dbd` |
| `LiveCD/VTOY/ventoy/drivers/scsi_transport_spi.ko` | `b864fbf29bc8fafeb5e17582c42e421e0286a6481325bbb3f000efa2dee57fcd` |
| `LiveCD/VTOY/ventoy/drivers/scsi_transport_srp.ko` | `bb0f88f0df680d0c77cfd4d126a3e1659e80befe693bb18b6947723931874284` |
| `LiveCD/VTOY/ventoy/drivers/sisusbvga.ko` | `ded06d5eea3026cc5a8f4f667d390ae0fba938a053b0b884164a3c7fb57eeae8` |
| `LiveCD/VTOY/ventoy/drivers/ums-realtek.ko` | `1a9a82c208773a4ef2a6add5c0b76878bdec274e7799d1814eb37ae3e6fc87e4` |
| `LiveCD/VTOY/ventoy/drivers/usb-otg-fsm.ko` | `4a8c49d1ea4570ca05122da4c5bd780d6737016e8382c4d4115e9ce041de7188` |
| `LiveCD/VTOY/ventoy/drivers/usb251xb.ko` | `bf2a93a898a6914e564e99fe5ea763deb69b8463e07b8005c8e684c5d55f1c2d` |
| `LiveCD/VTOY/ventoy/drivers/usb3503.ko` | `68cd8828b163148bd1c2764a25613a2a92d5d52e46064ff792d632ec00176b7f` |
| `LiveCD/VTOY/ventoy/drivers/usb4604.ko` | `1f9570ecf3b008bb221e5008a1291d1d575b365841270cb1f83c379516d70371` |
| `LiveCD/VTOY/ventoy/drivers/usbip-core.ko` | `847cdebbf6fb9006182bc1eae56500ea7b84a56b8f3d5389c1c60fb69739a368` |
| `LiveCD/VTOY/ventoy/drivers/usbip-host.ko` | `9fc325b38f5fe69d40a3da41c3f506470a731b1c1c01c6f6e1953e200c85e77f` |
| `LiveCD/VTOY/ventoy/drivers/usblp.ko` | `144a904b8b89759f7bc46293c310d1c2e65f8efec9d2aeb929653fb74e683f89` |
| `LiveCD/VTOY/ventoy/drivers/uss720.ko` | `5e82f79db340ea5d900fd3bb8c668878b5dd16aec9887cbbcbc5efb649c774a7` |
| `LiveCD/VTOY/ventoy/drivers/vhci-hcd.ko` | `34d98aeea236de6f2b61917c7515ba53020275d43804aa3ee02905257c1288a7` |
| `LiveCD/VTOY/ventoy/drivers/xhci-hcd.ko` | `c829a4819d719ed872d75dcb630bae89603256d35899dcb37a4b5bac1bd8728d` |
| `LiveCD/VTOY/ventoy/drivers/xhci-pci.ko` | `245930bf3087b13b79058f5888f4074cefa3800f6ef4f2a9a2965944164b99e0` |
| `LiveCD/VTOY/ventoy/drivers/xhci-plat-hcd.ko` | `237f1ebc2d8a12efd3bbbf64fa80a821898497fdc50c2728d0e7442d9d31a025` |
| `LiveCD/VTOY/ventoy/drivers/yurex.ko` | `5aac6301b512f0afeeb9090c191db2fb0dd45106690e7db1f0bc41786a68a952` |
| `LiveCD/VTOY/ventoy/tcz/dosfstools.tcz` | `ff34daebeb9515df8ccf74eaa303b8e4af3197a3e5c84d9530d2cfaa6f36f8b1` |
| `LiveCD/VTOY/ventoy/tcz/glib2.tcz` | `48ff5f56678d7f2962e4c221a10d7c1811d72ea51576e7899af83a4e46ab6106` |
| `LiveCD/VTOY/ventoy/tcz/libffi.tcz` | `904dab6a8f3a54cc872be2554091dd6aa054cee0b1afaec285a8bb722c9c7bab` |
| `LiveCD/VTOY/ventoy/tcz/liblvm2.tcz` | `4df728b069c986256f4c6e8c64ba1933822ffb9ddac0b2659472f4f34a829ed1` |
| `LiveCD/VTOY/ventoy/tcz/ncursesw.tcz` | `1f9ad89d42f2fc55be3b44ed1bd61ed38fa6ca332102a499183ce04f2cb1b156` |
| `LiveCD/VTOY/ventoy/tcz/parted.tcz` | `250dd55caac37b4794a24a5462611d573668f22cfbff41942b5ae56603e3e8f1` |
| `LiveCD/VTOY/ventoy/tcz/readline.tcz` | `a06e4587aa2c1ff3cf7982bde29653f6be41c28eb4774fdc25ea5cac47ac23c6` |
| `LiveCD/VTOY/ventoy/tcz/udev-lib.tcz` | `6b357512151a3dae7f71623d1efcd228f0460595bcbd88dbf914c18f112b7087` |
| `LiveCDGUI/EXT/busybox-x86_64` | `51fcb60efbdf3e579550e9ab893730df56b33d0cc928a2a6467bd846cdfef7d8` |
| `LiveCDGUI/EXT/ntfs-3g.tar.gz` | `63605999d6163f3456d857e4b0376070ca358341d08318c82b6f70dc58fe3a8d` |
| `LiveCDGUI/GRUB/boot_hybrid.img` | `54a02f02aa0c10547c2cce0d37574096027a946faf8a7375f6d36adf3415713f` |
| `LiveCDGUI/GRUB/bootx64.efi` | `24ec8ccc506572f0907dc7f044d5df19b6c380b508516c6b516b16ada85c1f0f` |
| `LiveCDGUI/GRUB/cdrom.img` | `9f3c410ddc275b7abcfd4ad312ab6f8f1aaa0b115bbc3b2b209316af723ed399` |

#### Kerio Control module

Removed for good. A Linux device-mapper module with no recorded origin. The kernel configuration needed to rebuild it was not found.

| File | SHA-256 |
|---|---|
| `IMG/vtloopex/kerio/vtloopex/dm-mod/3.16.0-k5-kerio-amd64/64/dm-mod.ko.xz` | `f8f138ae83a86a9d1e2ea7d6663fba3e0e8ab8e158198cce3fe730ea4ea49ff5` |

#### 32-bit Secure Boot files

Removed for good. Copied from the Super-UEFIinSecureBoot-Disk project. BOOTIA32.EFI has no signature; the other two are signed by "grub" and "Fedora Secure Boot Signer". No recorded way to reproduce them.

| File | SHA-256 |
|---|---|
| `INSTALL/EFI/BOOT/BOOTIA32.EFI` | `f6f6b9369bcdac99fbc24c457d9010479f47af62b00fb19f1dfd865bfb75d369` |
| `INSTALL/EFI/BOOT/grubia32.efi` | `0b8ad9d23e56a0171760a69bfbb0d9dd5706b302ff995be32385b49af64ce423` |
| `INSTALL/EFI/BOOT/mmia32.efi` | `94aaf994f7404629d2ae5d193e74a4ed1e57636a5e7fd3b37a72ccde3544dac7` |

#### ImDisk driver

Removed for good. Open source, but 64-bit Windows only loads the author's signed copy, so a rebuild cannot replace it.

| File | SHA-256 |
|---|---|
| `INSTALL/ventoy/imdisk/32/imdisk.cpl` | `b781d3e2d286ac8bf548f44e50cbbb3fe78203296e41e4d2e73b407668f88f2d` |
| `INSTALL/ventoy/imdisk/32/imdisk.exe` | `33b53858e2139704cf603b115a3e5e1dfd4daeaaed4d3e03c633f2df3b55dbaa` |
| `INSTALL/ventoy/imdisk/32/imdisk.sys` | `a94caec2f71a924d6a914c093ad4b905d7cfdea3f515ed48aaa8c3950b2dc191` |
| `INSTALL/ventoy/imdisk/64/imdisk.cpl` | `aea2ebbea2b073c947263744962af8a3eab025ff4c9d825c543e380e738a4c99` |
| `INSTALL/ventoy/imdisk/64/imdisk.exe` | `9759175380af836869443e5f21ce2e33022125d154bc6b3d1c04dc36b190de04` |
| `INSTALL/ventoy/imdisk/64/imdisk.sys` | `6702202220268787e361f5a82dae53362c8e6c6dcd240bb01b44dd77ae0788da` |

#### Ventoy Secure Boot certificate

Removed for good. Enrolling it makes a computer trust anything signed with the upstream developer's private key.

| File | SHA-256 |
|---|---|
| `INSTALL/tool/ENROLL_THIS_KEY_IN_MOKMANAGER.cer` | `8072e285ed57ffd63421beb52d5c27cb5ad70a8d7377b67b358f816f97012e27` |

#### OpenWrt placeholder

Removed for good. Decompresses to the text 121212121212. It is not a module.

| File | SHA-256 |
|---|---|
| `IMG/vtloopex/openwrt/vtloopex/dm-mod/4.14.180/64/dm-mod.ko.xz` | `23409a829499c0d528a68b3a71f09cc823941edad265e197ad294e1efad9e33c` |

#### Editor caches and Flash files

Removed for good. Visual Studio resource caches and two compiled Flash files for old table export buttons.

| File | SHA-256 |
|---|---|
| `Plugson/www/static/datatables/extensions/TableTools/swf/copy_csv_xls.swf` | `3234c55eb251ca5339cdbd8a9393f7e13f00c9eb8876bc340b19e1231fef1ceb` |
| `Plugson/www/static/datatables/extensions/TableTools/swf/copy_csv_xls_pdf.swf` | `51b135065fad2997492266c3d4735ccc8589d2d91472f274624667e8a9af82dd` |
| `Ventoy2Disk/Ventoy2Disk/Ventoy2Disk.aps` | `1c6d6d77c9ed574c8553fd61a0593d6120e41a23bd5ce4c56c290b936530a151` |
| `Vlnk/vs/VentoyVlnk/VentoyVlnk/VentoyVlnk.aps` | `f0dc7fbe11b795a9f6620e8b6bd2df45b3713e0792978257fb0876e6841623d3` |

#### Ventoy's logo

Removed for good. Its license, CC BY-NC-SA 3.0, forbids commercial use and does not fit the GPLv3. See "License issues in Ventoy" in the [README](README.md#license-issues-in-ventoy). The source files `LinuxGUI/Ventoy2Disk/GTK/window_icon_data.c` and `ventoy_qt_stub.c` also had a copy. In the two QR codes for donations to Ventoy, the place of the logo is now white. They still have the same content.

| File | SHA-256 |
|---|---|
| `ICON/filechecksum.gif` | `028dc060d713ba5945e78e97aca2966af6c688bcb5711d9a9fb4981eef4d7fd2` |
| `ICON/forums.png` | `91ce677a58c65391d14978ce6025dcbc96ab9aedeed0e84f5107a522502eb986` |
| `ICON/logo_128.png` | `48e37bc4212d610252cd9504de2e1587f12a9e9563ef9821f9c782970ed1c22c` |
| `ICON/logo_16.png` | `65334dbe32428dbc853a76afaaaffc872280cb3342e9b8fa76652adcc47aff27` |
| `ICON/logo_256.png` | `c7f486fbac36b817b06209d14e725127ca7c4cdb64e1baf3327bff3f163e83b9` |
| `ICON/logo_32.png` | `6bcbfa83298445bfcd83fa06ccf9d0b8c8781f7cdc9bbc5890108e8f597d21f8` |
| `ICON/logo_48.png` | `98c2b170288910e784eed8650b5d07d2f8e8864d4078062ff05984323c796dc0` |
| `ICON/logo_512.png` | `bc4864e7226f33c42a51c8df9660291ffacd66f03741485c946d07a06662dbcd` |
| `ICON/logo_64.png` | `e5073e8c531d205885228812700fd84906341fad2b565eb0af9eeceaf02c6fe6` |
| `ICON/logo_72.png` | `6a5a8e388c46f45b3e9154c659642869405ad69d9cd98f7df81499d55b1998f9` |
| `LinuxGUI/WebUI/favicon.ico` | `d061d137a58daefeee3ae745aab806b05987ce015b4ae6ce84d668186019f269` |
| `LinuxGUI/WebUI/static/img/VentoyLogo.png` | `48e37bc4212d610252cd9504de2e1587f12a9e9563ef9821f9c782970ed1c22c` |
| `Plugson/www/favicon.ico` | `d061d137a58daefeee3ae745aab806b05987ce015b4ae6ce84d668186019f269` |
| `Plugson/www/static/img/VentoyLogo.png` | `48e37bc4212d610252cd9504de2e1587f12a9e9563ef9821f9c782970ed1c22c` |
| `Plugson/www/static/img/logo_32.png` | `6bcbfa83298445bfcd83fa06ccf9d0b8c8781f7cdc9bbc5890108e8f597d21f8` |
| `Ventoy2Disk/Ventoy2Disk/Res/ventoy.ico` | `f30c5e855fb481a317758ace9cf60fcf1c74304f122b1f7645719a491a0d5266` |

### Partly replaced

#### Modules for small Linux distributions

Rebuilt from the official kernel sources with the configuration of each release. The old files had no recorded origin. The `dax.ko` for Lakka is not needed, because the rebuilt `dm-mod.ko` does not use it.

| File | SHA-256 |
|---|---|
| `IMG/vtloopex/LibreELEC/vtloopex/dm-mod/5.1.16/64/dm-mod.ko.xz` | `5bc814d4e49a02584abae14510486ce51ac5eff2c299e64df4ff42e925190358` |
| `IMG/vtloopex/LibreELEC/vtloopex/dm-mod/5.10.76/64/dm-mod.ko.xz` | `ec013ac09a0026300babefb1f597a1be15fc2c0434ee3a6964410de9fea21a83` |
| `IMG/vtloopex/crux/vtloopex/dm-mod/4.19.48/64/dax.ko.xz` | `1886216768da1ff07afbc40c1a19e9f3bc2e4e4e8dfb27ba032b924b4c04178f` |
| `IMG/vtloopex/crux/vtloopex/dm-mod/4.19.48/64/dm-mod.ko.xz` | `a29932947e6f8b4b6daffe5eaf6414cc904673cea033279dcfc8a1fea4aea366` |
| `IMG/vtloopex/dragora/vtloopex/dm-mod/4.19.79-gnu/64/dm-mod.ko.xz` | `eaf619b794a0732052ecd357b09e5634557ad85d8d01b9d900bc6626b5396870` |
| `IMG/vtloopex/lakka/vtloopex/dm-mod/4.11.12-rt14/64/dm-mod.ko.xz` | `71bd0c709c0b2381bc7e4974dc2bc47298d07daa4ee2dfe02a260af6701954a6` |
| `IMG/vtloopex/lakka/vtloopex/dm-mod/5.10.35/64/dax.ko.xz` | `564f3b1e7cf87589ea43e6769dafed596ea44a3900771a21159888ef5a428aa9` |
| `IMG/vtloopex/lakka/vtloopex/dm-mod/5.10.35/64/dm-mod.ko.xz` | `d7d4a7ad8dc911bf2d76ea204f1a98f291c6695f9b02e99659b7a346c4f64ae8` |
| `IMG/vtloopex/vine/vtloopex/dm-mod/4.4.52-2vl6/64/dm-mod.ko.xz` | `a6a8f833eebbfdfe87f3d04b6e8bcbdd733efd5dacadbaf60b782b1c05aa549b` |

#### Windows programs

Eight are rebuilt from the source here. `Ventoy2Disk_ARM.exe` will not come back.

| File | SHA-256 |
|---|---|
| `INSTALL/Ventoy2Disk.exe` | `aa194a077ff8b57db01ce51cf492201f708e66d89535e80df2748eb13f86b951` |
| `INSTALL/Ventoy2Disk_ARM.exe` | `ba01004c0adfc984fc4cd5741b6d8e0bb5ec035b7897726a0f450187094b30d2` |
| `INSTALL/Ventoy2Disk_ARM64.exe` | `ea3a20b97ae44a42b4d6b6a79f7999b0ddc8837cfe6e3aa5203c5cd0fa75c8ec` |
| `INSTALL/Ventoy2Disk_X64.exe` | `c459f07605e3e727cbaa7829d3118db6a03f035647ec0e6d7aa470ce46497288` |
| `INSTALL/ventoy/vtoyjump32.exe` | `8b4b42810f3b8ae5bd2c36e997a7359a7b769a8559ff87a9a8f7c02c7dea5b7d` |
| `INSTALL/ventoy/vtoyjump64.exe` | `2bdce5cb68cdeb67d29613e4e48f71ed0ff8e10494db01a10d19985d7f9db91e` |
| `Plugson/vs/VentoyPlugson/Release/VentoyPlugson.exe` | `a27bef270abb8e0649358d89a004573b45156c7a2bb520fb62cfe1f50300145b` |
| `Plugson/vs/VentoyPlugson/x64/Release/VentoyPlugson_X64.exe` | `cc50e92dfacbbab0d436c6f7c283c5ce7cab0e4578f137d8306237bdd4fd5f25` |
| `Vlnk/vs/VentoyVlnk/Release/VentoyVlnk.exe` | `fcfaa10af53eebef4a986b002006a7acf7af9c2465caed7e37edab9626bcfc4d` |

#### Linux tools

Rebuilt. Source is here or at the original project.

Three will not come back. `LZIP/lz4cat64` was a second copy of `IMG/cpio_x86/ventoy/tool/lz4cat64`. `vtoytool/01` and `vtoytool/02` held one more build of `vtoytool_64`, for systems where the first did not start. All tools are now linked statically with musl instead of a mix of dietlibc, uClibc and glibc, except veritysetup, which uses static glibc.

The desktop installers (`VentoyGUI` and `Ventoy2Disk.gtk2`, `.gtk3` and `.qt5`) use the GTK or Qt libraries of the system they run on. The 64-bit and ARM64 ones need glibc 2.17 or newer, the 32-bit ones 2.28.

`veritysetup` contains Debian's prebuilt `libgcrypt`, `libgpg-error`, `popt` and `uuid` libraries. All tools contain the C library from Debian's packages.

| File | SHA-256 |
|---|---|
| `DMSETUP/dmsetup32` | `baad1ebcb4d9a3f61eadce4ea511330d9223c4cf8dc372f51180a0a11148679e` |
| `DMSETUP/dmsetup64` | `426c8128346f2618837248f27a9f9b7b200d59b07cb41fcbbb7065be5f26512a` |
| `DMSETUP/dmsetupaa64` | `714a5fd39275d051d06ea61ab6588f4a5ec78f936e4ab33ec0e91c08b1e17a5b` |
| `FUSEISO/vtoy_fuse_iso_32` | `05737af1fa384179b7175f6b231c2f31e4b70c683ae39e6e22a89f346743e999` |
| `FUSEISO/vtoy_fuse_iso_64` | `7a8e2091e664e8bb5be475a780044a1bca9c5ddc2de3f067ff0163fe24b06dac` |
| `FUSEISO/vtoy_fuse_iso_aa64` | `8c423c2ed9468c6138fe7fc6026ef24984870453dde4db02d692f85fbc30a68a` |
| `IMG/cpio_arm64/ventoy/busybox/a64` | `d5b93c5a833a6955c503ac5fa6364120d89f6486161967b7ffde353898d97172` |
| `IMG/cpio_arm64/ventoy/busybox/busyboxaa64.xz` | `5d46d676d8d7e5adef9867bcb1151e0b98ead71d422519b0a284c59ccc5d91c8` |
| `IMG/cpio_arm64/ventoy/busybox/xzminidecaa64` | `39d1b9a56824a140e9ce3ccc6fde9b87bc82a6abb9ffbd49d1f364a56ac02ea7` |
| `IMG/cpio_arm64/ventoy/tool/lz4cataa64` | `9ec493406bb620f752b9e81cd44bf5abf7870cbcca42858ca37d44f699b3baa8` |
| `IMG/cpio_x86/ventoy/busybox/64h` | `306abe0a74bc2ae110334e29151ef306de4e71d5f8ab3ec5321c02d9bb3363ed` |
| `IMG/cpio_x86/ventoy/busybox/ash` | `44a6274bca580c2758ffc173fc76d18bb855b1fe8dcf70efd9ee75cbd57dee97` |
| `IMG/cpio_x86/ventoy/busybox/busybox32.xz` | `2c02bac3f8ef38555795c7ee3707941a4debc0fbb9afe61efa5f7ef12b35e30b` |
| `IMG/cpio_x86/ventoy/busybox/busybox64.xz` | `a84b775ec853dc6cf59eaaaa1b6cb8a6af4a431c9ba715e203e6c2d983791fce` |
| `IMG/cpio_x86/ventoy/busybox/xzcat32_musl.xz` | `616b9279c740f1995bfe36d6fc20501fddff1b95cbaf35ae275228cb6ebbdc2d` |
| `IMG/cpio_x86/ventoy/busybox/xzcat64_musl.xz` | `37f924ada65fa2c5fd7094c46cb75eeb224dd2afada3a43cc340ef4cf53de2a6` |
| `IMG/cpio_x86/ventoy/busybox/xzminidec32` | `d9d0626e074f9bb9d320f8bf2b01b560986c6428946a8f43a2fd09d7ad82ef92` |
| `IMG/cpio_x86/ventoy/busybox/xzminidec64` | `0989f16784d8ef5c30a2554e752b29e4f1e2567bf1cf923d1dee07e87086ccb7` |
| `IMG/cpio_x86/ventoy/busybox/xzminidec64_musl` | `8a5592f807c0821ca274f6dbc054c0d4cfd1a70f95f832abba1d3c0dcd9083bc` |
| `IMG/cpio_x86/ventoy/tool/ar` | `f29b7d81a983c0c85d22496f4a833c18f2528a1b666eb7d47c93084c1ed66ae0` |
| `IMG/cpio_x86/ventoy/tool/inotifyd` | `3532162a8695e91a1ed9ddea28b2cb22259a90e93d5d9c4a517b6c36842c686f` |
| `IMG/cpio_x86/ventoy/tool/lz4cat` | `13d293ddeedb469f51da41167f79b2cbdb904e681716f6e6191b233dbb162438` |
| `IMG/cpio_x86/ventoy/tool/lz4cat64` | `1b187aa991ba68fddd15b1a6596fc38db15adaa64e543c4216604f36d1069f94` |
| `INSTALL/VentoyGUI.aarch64` | `88c786b5cafa0ce09269618f2fe4d04214bd0c13ea12ea37bed3e273c4adab63` |
| `INSTALL/VentoyGUI.i386` | `f9fa9c37cd15d797f8111bfcc17011b91924648a047756ce78f7c724ec60c805` |
| `INSTALL/VentoyGUI.x86_64` | `ab677750652faed395596e5b0dc841de1c9cb26085860026bdcab13959408918` |
| `INSTALL/tool/aarch64/Plugson` | `9d277cd19c5fe20268cd0311902a3df2b3a4ae0c28c9b7d5b1fdee5a8541cbb7` |
| `INSTALL/tool/aarch64/V2DServer` | `8fc7d425c1f8ed62d77bdfd1ee8439ea622f1a7d9d76d3d53e99cacdc5db335e` |
| `INSTALL/tool/aarch64/Ventoy2Disk.gtk3` | `a91f645dd1daecf39c43539b7223c522ecbb484c7629cf177186d91d508136dd` |
| `INSTALL/tool/aarch64/Ventoy2Disk.qt5` | `6cbfc41dfa9d3fb05c7b80479639e6b8de537d93d6e77f9388c8b70cd95fe5cb` |
| `INSTALL/tool/aarch64/ash` | `d5b93c5a833a6955c503ac5fa6364120d89f6486161967b7ffde353898d97172` |
| `INSTALL/tool/aarch64/hexdump` | `12c1e804e5512fd057510af3d47de40daad808b7861c8c3c1e8db12d6958a1c8` |
| `INSTALL/tool/aarch64/mkexfatfs` | `839ca62f46fd73328f3f9d7426055c896af26835dde7f4a383b8a4a1cda1988a` |
| `INSTALL/tool/aarch64/mount.exfat-fuse` | `cb24bf8f5229df8afedb2b08d3dd331aebd361259b3e46fbc8e5232fb4d9e8aa` |
| `INSTALL/tool/aarch64/vlnk` | `05bca809713db8aa1e80994b9bd4622fd80466eef836bacaba5285edd1d87651` |
| `INSTALL/tool/aarch64/vtoycli` | `393640ef52fa6e557e97deae8f2f334235de10a19de66785a5cdfc9a48945bd9` |
| `INSTALL/tool/aarch64/xzcat` | `cffb7424b781cc7313a60f7d0f556adb758f2b96730f778e9bf559706b243ed0` |
| `INSTALL/tool/i386/Plugson` | `9670c8f9d2751f3e8d387f0057fd6bcc36e83ff338d2251cfc7d4bf2f3d8d1a8` |
| `INSTALL/tool/i386/V2DServer` | `c0a66558aa6ed58e23ef9967f51d268289811b60faf1edae90a5ca29d88af785` |
| `INSTALL/tool/i386/Ventoy2Disk.gtk2` | `2735fb0026805947445639c2066d56c29945b0732733d90de4c0e76630d21089` |
| `INSTALL/tool/i386/Ventoy2Disk.gtk3` | `32f03df2855133c0bf5c62c22c5dd9f910a70c3bdcc56eb8a945ce6e5edcd539` |
| `INSTALL/tool/i386/Ventoy2Disk.qt5` | `8495cd35d290f8838a3678c94544d98950819b3a2f510c2208ee5f152cfa710d` |
| `INSTALL/tool/i386/ash` | `2943f02f85fee0c9551aec47110a558a73f919c032b3c51e56d6f197b5ec4d7b` |
| `INSTALL/tool/i386/hexdump` | `cde08b6a2cf5ad914f05203e18e3f7c2ed6060a63604e3d75536f19b55e8e0af` |
| `INSTALL/tool/i386/mkexfatfs` | `1ec96153d158bfba6769d303fb78d91716d420f312ea4a82c1be22acb02ec5ff` |
| `INSTALL/tool/i386/mount.exfat-fuse` | `9165f7c08a24eb949025a1acb8eb0eb3fee2500fa29aa5c77719eec88b242895` |
| `INSTALL/tool/i386/vlnk` | `c9e8334188a5d5e533b93ae04fa92198065b71a7d0c17ef35f0d2306a96fcfa9` |
| `INSTALL/tool/i386/vtoycli` | `277c45faa4af4b4836c7d6cfad2d1808ba948bcb3b33d7a6a515b06e978d3d70` |
| `INSTALL/tool/i386/xzcat` | `7399db642c2beaf52a16ab5264ffc55cfd1ff5699a524f63e5d48edf84e20f44` |
| `INSTALL/tool/x86_64/Plugson` | `3e5422f87161823b207e93c3518938dfc44ea2d3e8c00e5fb50eecf4f5135fab` |
| `INSTALL/tool/x86_64/V2DServer` | `f08534c58944b6ea47873fc48c33fb1f5fb9331c0d28517c57596a27b483e003` |
| `INSTALL/tool/x86_64/Ventoy2Disk.gtk2` | `253ddaf99008d22adc09258896a8ed543efbf1a6375d61aee557911c77b859f8` |
| `INSTALL/tool/x86_64/Ventoy2Disk.gtk3` | `8001ea580b3ca32466912b8d92096c8d2b66e25b36764ceb860d78e219b96b5c` |
| `INSTALL/tool/x86_64/Ventoy2Disk.qt5` | `0dd87e4805720e273d729be18bb684c711435bc9f112784406f7fe33c99720e5` |
| `INSTALL/tool/x86_64/ash` | `306abe0a74bc2ae110334e29151ef306de4e71d5f8ab3ec5321c02d9bb3363ed` |
| `INSTALL/tool/x86_64/hexdump` | `21b7f47b094a83f4a154a6231bd8ed31cb185d3bc963ffb76f8d9d10f5e0779a` |
| `INSTALL/tool/x86_64/mkexfatfs` | `8de9ffceff10d0894831b112ef287c51939cf5cfb118e99b0ecb24acdb6bcf87` |
| `INSTALL/tool/x86_64/mount.exfat-fuse` | `fe962cee5ed3a199ecb1ddb56667b082e6d861af6f65222f11e04d58d139f214` |
| `INSTALL/tool/x86_64/vlnk` | `f06c9bdb9e321914a6071926275dbf0a8938182b533631c68e7f5d2dbfb8259e` |
| `INSTALL/tool/x86_64/vtoycli` | `fa94676db1ae32c3ec47310b9bf79d38b1f22d85cb09349f6e565246d6f74488` |
| `INSTALL/tool/x86_64/xzcat` | `5c97f67f729efbb99984f6bb0f38bb25616dc155e3eb08df2a09deeb64ac8f30` |
| `INSTALL/ventoy/ventoy_unix.cpio` | `62e3f9297225bc0cc0923b1d848568fbddb8bdce4e62f43ce04e479b211ea08b` |
| `LZIP/lunzip32` | `4012760d8e06d85db45f3d26c3cb902f3d846d8551c5c0c5f6c164a6d5639de3` |
| `LZIP/lunzip64` | `1514f5be22fbc1084e3c4da35fe58824b234c0e318fe363a344564506b75f9d7` |
| `LZIP/lunzipaa64` | `bf3ba0683722068f9e538a14ebfa43891117c2adc3d14f1465060c48e3d2ab8b` |
| `LZIP/lz4cat64` | `1b187aa991ba68fddd15b1a6596fc38db15adaa64e543c4216604f36d1069f94` |
| `LZIP/lz4cataa64` | `9ec493406bb620f752b9e81cd44bf5abf7870cbcca42858ca37d44f699b3baa8` |
| `SQUASHFS/unsquashfs_32` | `5b148df6491428ae1f9a150599ce4270a868638ca997cea6171e73b84d560d9d` |
| `SQUASHFS/unsquashfs_64` | `d736d99e56d9f55e73aa931efd1363d9b8221f96800103bd6adc8f62f33b80af` |
| `SQUASHFS/unsquashfs_aa64` | `a3902f5a8cdf3b88869ad3656c5050038d661ceeb0752aa17f6c0a1e2044ce75` |
| `VBLADE/vblade-master/vblade_32` | `8c5d1eaf1c9602c964b80509f56b07e2b361f2bfac4b0de17c6ce0f956df4f89` |
| `VBLADE/vblade-master/vblade_64` | `4af5ecc280b89ed63b0a2caae05fe4c4bffe3a6a5d1684874220084270737455` |
| `VBLADE/vblade-master/vblade_aa64` | `1c233ea67a51374f58513259b493733162ec2e1a780e916395e815b4286e727a` |
| `VtoyTool/vtoytool/00/vtoytool_32` | `fc752a49e9e6cfe3c0c1f8e6314662d60da2f7eff2d202499b3ec08fd1232be1` |
| `VtoyTool/vtoytool/00/vtoytool_64` | `eeb92d6128338cc0f93ca4a6582108c0f52bab2ddb3e13f8a62486a508f7ff65` |
| `VtoyTool/vtoytool/00/vtoytool_aa64` | `70251befe94922543aaaa40e5bb5a1ee10402e8a144534650a3bebc6296e80c9` |
| `VtoyTool/vtoytool/01/vtoytool_64` | `fc0eac0e2a15a6f8c7409e1668d418b9539a3a6dbf6dffe5fa324f9c64e33a83` |
| `VtoyTool/vtoytool/02/vtoytool_64` | `fc0eac0e2a15a6f8c7409e1668d418b9539a3a6dbf6dffe5fa324f9c64e33a83` |
| `ZSTD/zstdcat` | `b4eb86513649a3d9835fb83686fcd02001c6ac45fda176e99efb3732222fb495` |
| `ZSTD/zstdcat64` | `e8f62d289c737e6b40a328064b8961916387a61c9ca65ea6033a48134a174b75` |
| `ZSTD/zstdcataa64` | `0a410cb1b27244f844e4fe365fad678530e45155a782d3d94ae9884301a23f3e` |
| `cryptsetup/veritysetup32` | `090ca458d03c1f300647ce30841d2a578d6f5867ea88b24ee2235037251dcccb` |
| `cryptsetup/veritysetup64` | `33bc8eaa760703341b81116faad2fa6295d4d9ae49c436ee2e68f4b269f66ab0` |
| `vtoycli/fat_io_lib/lib/libfat_io_32.a` | `77da28479ded11de4666dba1843bf260957f720fa6233572acb7a869fbfa5cbc` |
| `vtoycli/fat_io_lib/lib/libfat_io_64.a` | `261acd8689aec5f566e274a5657bd1608951e6c0c6f217c8cf97fbcc3db7452c` |
| `vtoycli/fat_io_lib/lib/libfat_io_aa64.a` | `44ff91e8a6be83ede8401a83d0b0af993c8648845b40db4de8ddde44eb86cff6` |

### Fully replaced

#### 64-bit Secure Boot loader

Rocky Linux builds these. Microsoft signed BOOTX64.EFI but did not make it. A rebuild from Rocky's source package gives the same files, apart from the signatures. The build repeats that check and takes the signed files from Rocky's own package. They are the same as the ones listed here.

| File | SHA-256 |
|---|---|
| `INSTALL/EFI/BOOT/BOOTX64.EFI` | `1ff3f223c2fcf5b11615d042fcb5674c4651bbbc8505b5b2987d60da0cb65d1a` |
| `INSTALL/EFI/BOOT/mmx64.efi` | `1a3687f923d077080fe49feb470e3932c2b1d3fd4c6439123aa0226246a24522` |

#### Archives of lzo and liblzma

Replaced with lzo 2.10 and XZ Utils 5.0.4 from their projects. Upstream's lzo 2.08 had three small edits without a note, which 2.10 makes unnecessary. Both archives also contained compiled test files. The archives of lz4 and zstd in the same folder were identical to the official ones, and are now downloaded too.

| File | SHA-256 |
|---|---|
| `SQUASHFS/SRC/liblzma-master.zip` | `a7e6a896d64ee2afb75b86cb373089ed8ec32173d61465b3e429e0fe12726ede` |
| `SQUASHFS/SRC/lzo-2.08.tar.gz` | `73c8fc1640ddf65d4b7c446d0bb107d8a05f97fad289ff3015191a0edef28a27` |

#### Menu fonts

Generated from GNU Unifont 17.0.05 with GRUB's font program. Upstream's files were made from a much older version. They also held 6,400 empty boxes for private characters, which are left out.

| File | SHA-256 |
|---|---|
| `INSTALL/grub/fonts/ascii.pf2` | `eb7af6f81f7ee39de47de799769be8eb92785d87fe0ea8226f280cece7370d5b` |
| `INSTALL/grub/fonts/unicode.pf2` | `8e424812a7ac52e48af1ae249e0b754349e8b66837796418d754feb8f183e231` |

#### Windows boot configuration

Now generated from [build/bcd/common_bcd.txt](build/bcd/common_bcd.txt) with the same entries. It was not a Microsoft file: it had no signature and contains an entry named "VentoyWim". It asks Windows to skip signature checks while it starts (DISABLE_INTEGRITY_CHECKS). That setting is kept, because modified WinPE ISOs may depend on it.

| File | SHA-256 |
|---|---|
| `INSTALL/ventoy/common_bcd.xz` | `08eb11ca075348836674f6f8d8fc213a5e7a777990b6faba34a66764696716dd` |

#### BSD files

The FreeBSD and MidnightBSD modules are rebuilt. They turned out to compile on Linux. So does the DragonFly start disk with its two programs. Upstream took dmsetup from a DragonFly ISO, here it is compiled from source.

| File | SHA-256 |
|---|---|
| `INSTALL/ventoy/dragonfly.mfs.xz` | `d02197f53b502644518745fa83621564fe29a26ba202ae2a42b393979dedd131` |
| `Unix/ventoy_unix/ClonOS/geom_ventoy_ko/13.x/64/geom_ventoy.ko.xz` | `11d486e63f15ecc5df3e497eaec644303a39c6a76be1ce54dbb73f5a68ab8bcc` |
| `Unix/ventoy_unix/DragonFly/sbin/dmsetup` | `bedcf26650e87edfe961e33bae20d832bce73efd4b6239f9a6a5785661e4e698` |
| `Unix/ventoy_unix/DragonFly/sbin/init` | `26f323882cf70f5342c993d55f77c6d805855a3d03bd72e8e62215a2c21508bd` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/10.x/32/geom_ventoy.ko.xz` | `77f93acb85a207f230bcd0f84494823e95bbd13c93993db8fb45cd5b03d382f8` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/10.x/64/geom_ventoy.ko.xz` | `77943f4ca9c043d5d37cd8bdfd26b2f4bda02464f36cba6b3177577a35a848c5` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/11.x/32/geom_ventoy.ko.xz` | `de27222522e1c0d448004859f17e5a8b198fb068390e4336635985a429d90f13` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/11.x/64/geom_ventoy.ko.xz` | `1eaf1c4a67ebb15e4798a36a5879ca22e3c523c5d0773320749938e7cb7b163b` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/12.x/32/geom_ventoy.ko.xz` | `6232f53171752d7eb6e5b8b02751fb103d26ecbe157b51992f9c041fe85a2aa5` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/12.x/64/geom_ventoy.ko.xz` | `b5d9b142298cdb36735aea1cc2946eb9ac3ad20f3e6d7a3297e86908614b1674` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/13.x/32/geom_ventoy.ko.xz` | `ea5654ff49783f39631ae6b5dfffef9a4ed6851b1f580940f59276806f8a3e36` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/13.x/64/geom_ventoy.ko.xz` | `131e54bf90fea1832089a0ea4c53fa5f80a05747be5dcb973c82a6a7c8f3e9fd` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/14.x/32/geom_ventoy.ko.xz` | `fb5aa5f5a85bdb56493e3f6bae548a8741978590acaa81a812e44d5258910391` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/14.x/64/geom_ventoy.ko.xz` | `3dae3bd73e79c32c8dc1279e5b0295d27302d786040a687d1a5f63f3a89df5c7` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/15.x/64/geom_ventoy.ko.xz` | `392ac5d2a3dab6d410ecc5a95608a559e4fefd396a3b96dfedc27c32a3e0bce5` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/9.x/32/geom_ventoy.ko.xz` | `18af5bdb884cfeb438c427577b080f0c6bf70ccd6967cb842b4433b3abf397ff` |
| `Unix/ventoy_unix/FreeBSD/geom_ventoy_ko/9.x/64/geom_ventoy.ko.xz` | `7e305cd2f77bfff745a7682e67c0e2b9205b05c6b107bf73d042dd22328a4944` |
| `Unix/ventoy_unix/MidnightBSD/geom_ventoy_ko/11.x/32/geom_ventoy.ko.xz` | `eb1ae2ce1d8e23725c1b3f6c59a020f10faec019638e3ca05c6c667d6295337f` |
| `Unix/ventoy_unix/MidnightBSD/geom_ventoy_ko/11.x/64/geom_ventoy.ko.xz` | `6d3e0eac4830e9c56c8b96bd55c17dfcd9751b6e72efffc3d4a7f590fffc4781` |
| `Unix/ventoy_unix/MidnightBSD/geom_ventoy_ko/2.x/32/geom_ventoy.ko.xz` | `28ad21d2f023fb1510f6b4850ae4ccdb2cd39af5b56f8383f5d51becfb20383c` |
| `Unix/ventoy_unix/MidnightBSD/geom_ventoy_ko/2.x/64/geom_ventoy.ko.xz` | `9d2edd6e3123090f599a757ec50fc2ddb0ace1c1be726ad0b2ef4e361387981e` |
| `Unix/ventoy_unix/pfSense/geom_ventoy_ko/14.x/64/geom_ventoy.ko.xz` | `15bb90c737d4f00c68a319cdb2b5d26993b1357efeb7527ef053428c04c912d9` |

#### MIPS files

Rebuilt from source. Upstream used two prebuilt compilers, here it is Debian 10's own.

| File | SHA-256 |
|---|---|
| `DMSETUP/dmsetupm64e` | `24a181a118457d2af1c6016e258d796f2bfdac8fefdc75bc35e3da3c9ddd8ea6` |
| `IMG/cpio_mips64/ventoy/busybox/busyboxm64e.xz` | `4bbfe6a05c9871eb31376208a0e910edcb5783cc414111c50c4e0b71863e77e3` |
| `IMG/cpio_mips64/ventoy/busybox/m64` | `1f4cc2b5495e3bec91433eb6478f725046624b1bc22777ad66fb78bd7b9a952f` |
| `IMG/cpio_mips64/ventoy/busybox/xzminidecm64e` | `6c419886f03bb6937bbc41ee3fbcf664c44ad7effcb59f3edd39ab00c5afb0ee` |
| `IMG/cpio_mips64/ventoy/tool/lz4catm64e` | `df270eb72ae3c7bbe48bb70e965a8656e7e7d2cb36fb150d4e84a8b85c68dc41` |
| `INSTALL/VentoyGUI.mips64el` | `84f596c7cd8fbf40d8bf12e345f9d94d138e47684ab819fed8c2eaea2418374e` |
| `INSTALL/tool/mips64el/Plugson` | `512c47b9a39abc285659458342b8a40309ce58c9ac4824adc9b495f2280ae4e8` |
| `INSTALL/tool/mips64el/V2DServer` | `06c9c10351ac3b22e40c79b55ec5b0b9c2af601d9710bc36542cc29a3ba3804e` |
| `INSTALL/tool/mips64el/Ventoy2Disk.gtk3` | `449ac7ebb64394f364be684943e2f443070a2f23f6d838728024c4db2e3bb705` |
| `INSTALL/tool/mips64el/Ventoy2Disk.qt5` | `af750dcc14d7862ca3fc746d06a6a57b912d08b0a6b8208844920ac23d716b30` |
| `INSTALL/tool/mips64el/ash` | `1f4cc2b5495e3bec91433eb6478f725046624b1bc22777ad66fb78bd7b9a952f` |
| `INSTALL/tool/mips64el/hexdump` | `1414504e76c26de57e534b3247ca5b722d1feeecf640a64af1f7a25ebbff8f69` |
| `INSTALL/tool/mips64el/mkexfatfs` | `07b003a933cd752e387e59e5821679c5168088c3e7076c3663eede088b427cf8` |
| `INSTALL/tool/mips64el/mount.exfat-fuse` | `813dd9a7f9e270688ad387ac753a09ffaebe7686a2c8c512c37eb7366d41af3c` |
| `INSTALL/tool/mips64el/vlnk` | `3689f74224090c5d85341b8d6ee9e2536666476489191211628aa0dd054ae90a` |
| `INSTALL/tool/mips64el/vtoycli` | `0fe3a18f190eb07530a7adee4bdc47629d71b328121dbc2f2e87b87840535bca` |
| `INSTALL/tool/mips64el/xzcat` | `8f29d48d3392ced33168df3be226f7cac7b3c1d73d54d96d49ccc051ebca762a` |
| `LZIP/lz4catm64e` | `df270eb72ae3c7bbe48bb70e965a8656e7e7d2cb36fb150d4e84a8b85c68dc41` |
| `VtoyTool/vtoytool/00/vtoytool_m64e` | `c11782101be5539acb0dad73a23c069c6eac726a0ec6e00dd442dc816ebf941b` |
| `vtoycli/fat_io_lib/lib/libfat_io_m64e.a` | `98f1f05126df3571450999599035f8dec3a2c9f32a61b0a206ade9822b82d4cd` |

#### Boot files

Rebuilt from the source here or from the original project. wimboot in this repository lacks prefix.S, startup.S and callback.S, so the official 2.7.3 source is used.

| File | SHA-256 |
|---|---|
| `INSTALL/ventoy/ipxe.krn` | `11521fae429b7f07f2bfc3c0f7392c73067b2c294ad158f5b2f47702f25aa99e` |
| `INSTALL/ventoy/iso9660_aa64.efi` | `05ecca562794bc026d76685f8e2c486447542792e60d0f7b1d94318f3c841876` |
| `INSTALL/ventoy/iso9660_ia32.efi` | `f40fc38642c6093506af003ce4bd534dd4ebc6c96de3705ebf21cebc516604b6` |
| `INSTALL/ventoy/iso9660_x64.efi` | `e3412168c2750fc81ca3a546261cf7cbfbf8b7b0212ccd6e8a7b26a40c1f8e22` |
| `INSTALL/ventoy/memdisk` | `3f6cd656b8a14109cd3f906fee2dd2e75418f983a5e1bfdb64f44f7765588cbb` |
| `INSTALL/ventoy/udf_aa64.efi` | `eed0b89f583b17fe7761fee970cbe7d2f1d81bb38591c8b5c35aa406cbaa15ff` |
| `INSTALL/ventoy/udf_ia32.efi` | `085b513680f713b326cb4a03e6cafdb443458cf3fd8f13e4d1748e098a5a4e89` |
| `INSTALL/ventoy/udf_x64.efi` | `64b39735f98129451373ff36b281cd93f678f96dc173eb4dea78104a161622c4` |
| `INSTALL/ventoy/ventoy_aa64.efi` | `5da3b95898a99802ac96f1564a4b38ab8719f10d34c61c398fd1eb892eecf65c` |
| `INSTALL/ventoy/ventoy_efiboot.img.xz` | `0ec2814f803ce593cc43a9c393f9a092d2ebc10ebda36a462237c699c043082a` |
| `INSTALL/ventoy/ventoy_ia32.efi` | `bdfaf703f38d901fabd81d1201cab21f587be2ccdbce6089b17e09f0681c50b5` |
| `INSTALL/ventoy/ventoy_x64.efi` | `d3eccecdbee18db4bc0a2091057f2fb894982ed3217335dddb51e5cffbf8a985` |
| `INSTALL/ventoy/vtoyutil_aa64.efi` | `a3f870c350b8fc871797abd0cf64bccc1d9f83e148aa6cce7d3f46712caecb85` |
| `INSTALL/ventoy/vtoyutil_ia32.efi` | `13ab062dd66f40bb766299954a05eac6422c617b9a32ffb16c383de562326906` |
| `INSTALL/ventoy/vtoyutil_x64.efi` | `23b3aacc6a8583350727fc8a33418ec22c36cc9d09dc3bd4e6d9de4cf04c51e2` |
| `INSTALL/ventoy/wimboot.i386.efi.xz` | `b057ffa8525cfabd38db1479e754d8ab8961f0e20a9c134f52c61ec5e78ea842` |
| `INSTALL/ventoy/wimboot.x86_64.xz` | `f2a7ac2828a157536cdafd8c28578ba86b96f023a24cd6c8c15e58fd159a6200` |
