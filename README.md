# xnu-beyond2lte — XNU (iOS 27) bare-metal on the Galaxy S10+ Exynos

Boot Apple's open-source XNU kernel and the unmodified **iOS 27.2 (24B119)** userland
bare-metal on the **Samsung Galaxy S10+ (SM-G975F, `beyond2lte`, Exynos 9820)** — no emulator,
no hypervisor, no Android underneath.

This branch (`beyond2lte-ci`) is the **S10+ / 128 GB bring-up** of the Exynos 9820 XNU tree
derived from [malthiscode/ios-b1lte](https://github.com/malthiscode/ios-b1lte) (`ios-27`),
[orhunnx/beyond2lte-ios](https://github.com/orhunnx/beyond2lte-ios) and
[orhunnx/beyond2lte-uefi](https://github.com/orhunnx/beyond2lte-uefi).

> **Status: boots iOS 27 to the Home Screen (2026-12-23).** The kernel builds and boots XNU
> through UEFI, XnuLoader, UFS/GPT validation, `IOKitBSDInit`, HFSX root mount, launchd,
> backboardd and SpringBoard on the physical S10+. Touch, SpringBoard icons/widgets, Settings
> and Liquid Glass settings work; **Wi-Fi and Bluetooth work**. The UI is currently drawn by
> the CoreAnimation CPU renderer: the Metal/GPU userland sets are not yet on SYSTEM, so Liquid
> Glass blur/refraction is absent. Open issues: negative iPhone Storage accounting
> (`-792 GB of Zero KB used`), native app-migration bootstrap skipped (payload not built), no
> audio plug-in or camera work yet. The first USERDATA-slice rejection (`requested HFS root
> unavailable: 6`) was fixed in `48e7f7e`/`aa4b4e8`; the booted kernel is build `51394503069`.
> This is an experimental research project, not a product.

## Screenshots — first boot, Galaxy S10+ (SM-G975F)

iOS 27.2 (24B119) on the physical Exynos 9820 S10+, 2026-12-23. The UI is on the
CoreAnimation CPU renderer (GPU/Metal sets not yet deployed), so the Liquid Glass effects
are not drawn yet; Wi-Fi and Bluetooth work.

| Home Screen | Settings |
| --- | --- |
| ![iOS 27 Home Screen on Galaxy S10+](docs/images/s10plus-home.jpg) | ![iOS 27 Settings on Galaxy S10+](docs/images/s10plus-settings.jpg) |

| General | Search and keyboard |
| --- | --- |
| ![iOS 27 Settings → General](docs/images/s10plus-general.jpg) | ![iOS 27 Search and on-screen keyboard](docs/images/s10plus-search.jpg) |

| Bluetooth | Liquid Glass settings |
| --- | --- |
| ![iOS 27 Bluetooth settings with Sony WF-C510 connected](docs/images/s10plus-bluetooth.jpg) | ![iOS 27 Liquid Glass settings](docs/images/s10plus-liquid-glass.jpg) |

## Target hardware

| | |
| --- | --- |
| Phone | SM-G975F (`beyond2lte`), Exynos 9820, **128 GB** model (USERDATA 110.9 GiB), **8 GB RAM** |
| CPUs | 2× Samsung M4 + 2× Cortex-A75 + 4× Cortex-A55; PSCI, GICv2 |
| GPU | ARM Mali-G76 MP12 |
| Display | 1440 × 3040 AMOLED (`s6e3ha9`, DDI `0x38 0x4e`) |
| Touch | Samsung `sec_ts` Y771 (HSI2C) |
| Wi-Fi / BT | Broadcom BCM4375 (Semco; `bcm4375B1_semco.hcd`, `nvcmdhd_sta.bin_b1`) |
| Storage | UFS: BOOT `sda14`, SYSTEM `sda25`, USERDATA `sda31` |
| Requirements | unlocked bootloader, TWRP with root adb, an IPSW of iPhone17,2 iOS 27.2 (24B119); a Mac or GitHub Actions macOS runner for the XNU kernel; Linux for images |

## Boot chain

```
Samsung S-Boot
  → BootShim (relocated 4 MiB FD at 0xC9000000)
  → beyond2lte Mu-Silicium UEFI (B2LTouchDxe enabled)
  → embedded XnuLoader.efi (boot menu)
  → B2LXNU02 trailer Mach-O — XNU (DEVELOPMENT ARM64 B2L)
```

The loader menu ([docs/boot-menu.md](docs/boot-menu.md)) lists **Boot iOS**, Boot macOS 27
(unavailable here: no second kernel in BOOT), Stay here, Reboot to recovery, Reboot. The GPU
submenu picks the Metal driver (`b2l_gpu=native|panvk|old`), relevant once GPU sets are added to
SYSTEM.

## Storage layout on this 128 GB S10+

| Partition | Device | Size | Contents |
| --- | --- | --- | --- |
| BOOT | `sda14` | 57,671,680 B | `boot.img` (BootShim + 4 MiB `SILICIUM_UEFI.fd` + `beyond2lte.dtb` + `B2LXNU02` trailer with XNU Mach-O) |
| SYSTEM | `sda25` | 5,976,883,200 B | journaled HFS 5,960,105,984 B + 16 MiB persistent log; `/b2l-cache-2.bin` (1 GiB native cache, bound to the root header) and `/b2l-wifi/{fw.bin,nvram.txt,clm.blob,bt.hcd}` |
| USERDATA | `sda31` | 119,126,622,208 B | **32 GiB case-sensitive HFSX iOS 27 root at offset 0** (`b2l_root_off_gib=0 b2l_root_gib=32`) |

The upstream 128..160 GiB layout assumes a 465 GiB USERDATA. On this 128 GB phone the root
slice is at **0..32 GiB**; the old iOS 26 root and the macOS 27 dual-boot slice are not present
here.

## How it is built (no local Mac required)

1. **XNU kernel** — GitHub Actions workflow [`.github/workflows/build-boot.yml`](.github/workflows/build-boot.yml)
   on `macos-26-intel` (Xcode 26.6, iPhoneOS 26.5 SDK, KDK 26.5 build 25F71; no Homebrew):
   assembles the pinned XNU tree with `tools/srctree.py`, builds Apple deps
   (AvailabilityVersions, libdispatch/libfirehose, `scripts/build-kernel.sh`), generates the
   build epoch + camera setfile tables, compiles `DEVELOPMENT ARM64 B2L`, and uploads the 7z
   encrypted `mach.development.b2l` using the `B2L_ARTIFACT_PASSWORD` repository secret.
   A successful run produced a 19,724,088 B kernel (`sha256 725f1352…9928fe`).
2. **UEFI firmware + loader** — built locally on Linux with clang/lld-link and EDK2 BaseTools
   (`scripts/build-boot-firmware.sh`, `B2L_ENABLE_TOUCH=1`):
   `out/mu/Build/beyond2ltePkg/RELEASE_CLANGPDB/FV/SILICIUM_UEFI.fd` (4 MiB) and
   `out/mu/Build/B2LXnu/RELEASE_CLANGPDB/AARCH64/XnuLoader.efi`.
3. **`boot.img`** — `scripts/package-boot.py` packs BootShim, FD, `beyond2lte.dtb` and the
   kernel into a 24,297,592 B image (`sha256 098cfe30…7581eb`, verified with `--verify`).
4. **iOS 27 root image** — the IPSW (`iPhone17,2_27.2_24B119_Restore.ipsw`) is decrypted on
   Linux (`ipsw fw aea` after `tools/host/aea-key.py`), then a 32 GiB case-sensitive journaled
   HFSX root is built with `apfs-fuse`, `tools/host/copy-tree.py`, `scripts/prepare-ios-root.py`
   and `nc-static apply` (82/82 dyld cache files converted, 10,333 stub islands rewritten).
5. **SYSTEM image** — journaled HFS with a 1 GiB second native cache store, the phone's
   vendor Wi-Fi/BT firmware, and a 16 MiB persistent log region.
6. **Flashing** — from TWRP root adb, guarded 512 MiB chunked flashing with per-chunk SHA-256
   write + readback verification; BOOT/SYSTEM/USERDATA were flashed and verified on 2026-12-23.

## Changes from upstream in this fork

- `boot/xnuloader/XnuLoader/XnuLoader.c`: iOS 27 root slice changed to `b2l_root_off_gib=0` for
  the 110.9 GiB USERDATA (commit `190cd05`).
- `drivers/ufs/b2l_ufs_aux.c`, `drivers/ufs/b2l_ufs_disk.c`: accept `off_gib=0` with a non-zero
  `root_gib` and apply the slice in that case (`48e7f7e`).
- `scripts/build-firehose.sh`: add `$(SDKROOT)/usr/include` to `HEADER_SEARCH_PATHS` so
  `TargetConditionals.h` is found while building `libfirehose_kernel` (`190cd05`).
- `kernel/overlay/bsd/kern/b2l_userspace_seed.h`: generated `b2l_userspace_payload.h` made
  optional; when absent, the native app-migration bootstrap is skipped cleanly (`8ea5ec3`).
- Linux portability: `tools/host/copy-tree.py` no `lchmod`; `scripts/grow-native-cache.py`
  Darwin-only `F_PREALLOCATE`.
- CI workflow rewritten as kernel-only, using preinstalled Xcode/llvm; build epoch and camera
  setfile tables generated before the kernel build (`8ea5ec3`, `190cd05`, `48e7f7e`).

## Known limitations / still to do

- **GPU/Metal userland sets are not deployed yet** (`b2l-metal27-v1`: `StarbiteMetal`,
  `libmali_metal.dylib`, `libvulkan_panfrost.dylib`; old fallback sets `b2l-metal-v189`,
  `b2l-gl-v9`/`v14`). The seed's `b2l_metal_publish()` also stops at missing old sets before
  reaching the iOS 27 publication block, so it must be patched to publish independently when
  the sets are added. Until then SpringBoard uses CPU rendering and Liquid Glass blur/effects
  do not draw. Kills git switch `b2l_gpu=native|panvk|old` in the boot menu.
- **iPhone Storage shows `-792 GB of Zero KB used`** and app storage detail fails to load
  (disk0/Media capacity accounting across the 32 GiB root slice inside 110.9 GiB USERDATA).
- **Native app-migration bootstrap** (`b2l-system-app-bootstrap-v4`) is not built: it needs an
  Apple-derived `b2l_userspace_payload.h` generated from the iOS 27 `launchd.plist` with Xcode.
  Until then the seed logs `bootstrap payload not built; native migration launcher not published`
  and the staged system apps stay under `/private/var/staged_system_apps` (the Home Screen still
  shows the system app icons).
- **Audio plug-in** (`b2l-audio-v3`) is not placed on SYSTEM yet; camera/torch, sensors and
  other subsystems are untested.
- macOS 27 dual boot is not configured for the 128 GB layout.
- Upstream limitations remain: no App Store downloads, Apple ID/iCloud, Secure Enclave, and no
  cellular modem/calls/SMS. See [docs/ios27.md](docs/ios27.md) (French) and
  [docs/OPEN_QUESTIONS.md](docs/OPEN_QUESTIONS.md) for the upstream notes.

## Legal

No Apple firmware, binaries or signing material is in this repository. iOS 27 is downloaded
from Apple's servers and used according to the user's own decision; Apple's software licence
restricts iOS to Apple-branded hardware. "iOS", "iPhone", "Apple", "XNU" are trademarks of
Apple Inc. This project is independent and not affiliated with or endorsed by Apple or Samsung.
