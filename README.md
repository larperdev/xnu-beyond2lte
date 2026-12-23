# xnu-beyond2lte — XNU (iOS 27) bare-metal on the Galaxy S10+ Exynos

Boot Apple's open-source XNU kernel and the unmodified **iOS 27.2 (24B119)** userland
bare-metal on the **Samsung Galaxy S10+ (SM-G975F, `beyond2lte`, Exynos 9820)** — no emulator,
no hypervisor, no Android underneath.

This branch (`beyond2lte-ci`) is the **S10+ / 128 GB bring-up** of the Exynos 9820 XNU tree
derived from [malthiscode/ios-b1lte](https://github.com/malthiscode/ios-b1lte) (`ios-27`),
[orhunnx/beyond2lte-ios](https://github.com/orhunnx/beyond2lte-ios) and
[orhunnx/beyond2lte-uefi](https://github.com/orhunnx/beyond2lte-uefi).

> **Status: boots iOS 27 to the Home Screen on the physical S10+ (2026-12-23).**
> Working on the phone: touch, SpringBoard, Settings, search/keyboard, **Wi-Fi**, **Bluetooth**,
> **GPU rendering** on the Mali-G76 (Liquid Glass Control Center, icons, widgets — see
> screenshots), **audio**, and the Control Center **torch**. A fresh iOS 27 Metal stack
> (`b2l-metal27-v1`: StarbiteMetal + Mesa 26.2.6 PanVK + metal2vulkan + mali-metal) is built
> by CI and installed on SYSTEM; the old Mesa 25 driver (`b2l-metal-v189`) has been removed
> from the build and images.
> Open issues: the UI still lags on the new driver (under diagnosis — shader-cache cold start,
> native vs PanVK fallback, backboardd memory, CPU/log overhead); haptics are not wired to
> iOS 27's haptic path; camera sensor streaming and autofocus work in the kernel, and the
> torch works, but the Camera preview needs the new driver's two-plane YCbCr support (the old
> driver refused it); the battery icon overlaps the S10+ dual hole-punch cutout; iPhone Storage
> shows `-792 GB of Zero KB used`. The native app-migration bootstrap payload is skipped
> (system-app layout is already active and 50 apps were moved in place). This is an
> experimental research project, not a product.

## Screenshots — Galaxy S10+ (SM-G975F)

iOS 27.2 (24B119) on the physical Exynos 9820 S10+, 2026-12-23. Home Screen and Settings were
captured on the CPU renderer; the Liquid Glass screens were captured with the Mali-G76 GPU
driver active (`B2LMetalv189` before the iOS 27 stack replaced it).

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
| GPU | ARM Mali-G76 MP12 (Bifrost v7, GPU_ID `0x72110000`) |
| Display | 1440 × 3040 AMOLED (`s6e3ha9`, DDI `0x38 0x4e`) |
| Touch | Samsung `sec_ts` Y771 (HSI2C) |
| Wi-Fi / BT | Broadcom BCM4375 (Semco; `bcm4375B1_semco.hcd`, `bcmdhd_sta.bin_b1`) |
| Camera | Rear wide S5K2L4 + AK7374 AF motor (streaming), S2MPB02 torch LED |
| Audio | Exynos 9820 ABOX + CS35L40 speaker amps (`HakiosAudio.driver`) |
| Storage | UFS: BOOT `sda14`, SYSTEM `sda25`, USERDATA `sda31` |
| Requirements | unlocked bootloader, TWRP with root adb, an IPSW of iPhone17,2 iOS 27.2 (24B119); a Mac or GitHub Actions macOS runner for the kernel/GPU userland; Linux for images |

## Boot chain

```
Samsung S-Boot
  → BootShim (relocated 4 MiB FD at 0xC9000000)
  → beyond2lte Mu-Silicium UEFI (B2LTouchDxe enabled)
  → embedded XnuLoader.efi (boot menu)
  → B2LXNU02 trailer Mach-O — XNU (DEVELOPMENT ARM64 B2L)
```

The loader menu ([docs/boot-menu.md](docs/boot-menu.md)) lists **Boot iOS** (which opens the
GPU driver page: **Native** — default, PanVK, Old), Boot macOS 27 (unavailable here: no second
kernel in BOOT), Stay here, Reboot to recovery, Reboot. Native and PanVK both load the
`StarbiteMetal` bundle from `/b2l-metal27-v1`; Old used `B2LMetalv189` from `/b2l-metal-v189`
(no longer built or shipped in SYSTEM).

## Storage layout on this 128 GB S10+

| Partition | Device | Size | Contents |
| --- | --- | --- | --- |
| BOOT | `sda14` | 57,671,680 B | `boot.img` (BootShim + 4 MiB `SILICIUM_UEFI.fd` + `beyond2lte.dtb` + `B2LXNU02` trailer with XNU Mach-O) |
| SYSTEM | `sda25` | 5,976,883,200 B | journaled HFS 5,960,105,984 B + 16 MiB persistent log; `/b2l-cache-2.bin` (1 GiB native cache, bound to the root header), `/b2l-wifi/{fw.bin,nvram.txt,clm.blob,bt.hcd}`, `/b2l-cam.dylib`, `/b2l-audio-v3/{HakiosAudio,Info.plist}`, `/b2l-metal27-v1/{Info.plist,StarbiteMetal,libmali_metal.dylib,libvulkan_panfrost.dylib,CodeResources,m2vtest}` |
| USERDATA | `sda31` | 119,126,622,208 B | **32 GiB case-sensitive HFSX iOS 27 root at offset 0** (`b2l_root_off_gib=0 b2l_root_gib=32`) |

The upstream 128..160 GiB layout assumes a 465 GiB USERDATA. On this 128 GB phone the root
slice is at **0..32 GiB**; the old iOS 26 root and the macOS 27 dual-boot slice are not present
here.

The kernel seed publishes the SYSTEM files into the iOS root at boot:
- `/b2l-cam.dylib` → `/usr/local/lib/b2l-cam.dylib`, injected into `/usr/libexec/cameracaptured`
  (`DYLD_INSERT_LIBRARIES`), giving iOS the camera device and the flashlight (`/dev/hakios-torch`);
- `/b2l-audio-v3/` → `/System/Library/Audio/Plug-Ins/HAL/HakiosAudio.driver/` (`/dev/hakios-audio`,
  `/dev/hakios-mic`, mic capture, `/dev/hakios-haptic` Actuator);
- `/b2l-metal27-v1/` → `/System/Library/Extensions/StarbiteMetal.bundle/` + `/usr/local/bin/{m2vtest,mmtest}`,
  advertised through `IOAcceleratorES` as `MetalPluginName StarbiteMetal` (class `HotMTL2Device`).

## How it is built (no local Mac required)

1. **XNU kernel** — [`.github/workflows/build-boot.yml`](.github/workflows/build-boot.yml) on
   `macos-26-intel` (preinstalled Xcode 26.6, iPhoneOS 26.5 SDK, KDK 26.5 build 25F71; no
   Homebrew): assembles the pinned XNU tree with `tools/srctree.py`, builds Apple deps
   (AvailabilityVersions, libdispatch/libfirehose, `scripts/build-kernel.sh`), generates the
   build epoch + camera setfile tables + embedded SpringBoard dylib, compiles
   `DEVELOPMENT ARM64 B2L`, and uploads `mach.development.b2l` inside a 7z archive encrypted
   with the `B2L_ARTIFACT_PASSWORD` repository secret.
   Latest booted kernel: run `51430950565` → `b98aaf70…fead00` (19,724,128 B), packaged as
   `boot-12` (`90a2d98b…78365fc7`, 24,297,632 B).
2. **UEFI firmware + loader** — built locally on Linux with clang/lld-link and EDK2 BaseTools
   (`scripts/build-boot-firmware.sh`, `B2L_ENABLE_TOUCH=1`):
   `out/mu/Build/beyond2ltePkg/RELEASE_CLANGPDB/FV/SILICIUM_UEFI.fd` (4 MiB) and
   `out/mu/Build/B2LXnu/RELEASE_CLANGPDB/AARCH64/XnuLoader.efi`.
3. **Camera bridge + audio HAL** — [`.github/workflows/build-userland.yml`](.github/workflows/build-userland.yml)
   builds `userland/camera27` → `b2l-cam.dylib` (arm64) and `userland/hakios-audio` →
   `HakiosAudio.driver` (`b2l-audio-v3`, arm64e) on `macos-26-intel`.
4. **iOS 27 Metal GPU stack** — [`.github/workflows/build-gpu27.yml`](.github/workflows/build-gpu27.yml)
   builds Scion's iOS 27 stack through `gpu/scion27/b2l/mk-panvk-b2l.sh`:
   Mesa 26.2.6 + patches and PanVK (`libvulkan_panfrost.dylib`), the Rust `metal2vulkan` bridge
   (`libnative_metal_bridge.a`), `mali-metal` for Bifrost v7 (`libmali_metal.dylib`), and
   `StarbiteMetal.bundle` + `m2vtest`/`mmtest`, staged as `b2l-metal27-v1/`. The workflow
   provisions LLVM 23/clangdev/spirv-tools/libclc via micromamba, builds SPIRV-LLVM-Translator
   v23.1.3, Rust 1.98.0 + `aarch64-apple-ios`, and uses Xcode's Metal compiler.
5. **`boot.img`** — `scripts/package-boot.py` packs BootShim, FD, `beyond2lte.dtb` and the
   kernel into a 24.3 MB image (verified with `--verify`).
6. **iOS 27 root image** — the IPSW (`iPhone17,2_27.2_24B119_Restore.ipsw`) is decrypted on
   Linux (`ipsw fw aea` after `tools/host/aea-key.py`), then a 32 GiB case-sensitive journaled
   HFSX root is built with `apfs-fuse`, `tools/host/copy-tree.py`, `scripts/prepare-ios-root.py`
   and `nc-static apply` (82/82 dyld cache files converted, 10,333 stub islands rewritten).
7. **SYSTEM image** — journaled HFS with a 1 GiB second native cache store, the phone's
   vendor Wi-Fi/BT firmware, the userland sets above, and a 16 MiB persistent log region.
   Latest image: `633fe224…852f6a28`.
8. **Flashing** — from TWRP root adb, guarded 512 MiB chunked flashing with per-chunk SHA-256
   write + readback verification; BOOT/SYSTEM/USERDATA were flashed and verified on 2026-12-23.

## Changes from upstream in this fork

- `boot/xnuloader/XnuLoader/XnuLoader.c`: iOS 27 root slice changed to `b2l_root_off_gib=0` for
  the 110.9 GiB USERDATA.
- `drivers/ufs/b2l_ufs_aux.c`, `drivers/ufs/b2l_ufs_disk.c`: accept `off_gib=0` with a non-zero
  `root_gib` and apply the slice in that case.
- `scripts/build-firehose.sh`: add `$(SDKROOT)/usr/include` to `HEADER_SEARCH_PATHS` so
  `TargetConditionals.h` is found while building `libfirehose_kernel`.
- `kernel/overlay/bsd/kern/b2l_userspace_seed.h`:
  - generated `b2l_userspace_payload.h` made optional (native bootstrap skipped cleanly when absent);
  - `b2l_gl_publish()` / `b2l_metal_publish()` publish each set independently, so missing old
    sets (`b2l-gl-v9`, `b2l-metal-v5`) no longer abort before `b2l-metal-v189` / `b2l-metal27-v1`
    (i.e. `StarbiteMetal`) publication;
  - `b2l_cam_publish()` publishes `b2l-cam.dylib` from SYSTEM to `/usr/local/lib/b2l-cam.dylib`.
- `kernel/overlay/bsd/kern/b2l_audio_seed.h`: moving an older/partial `HakiosAudio.driver` aside
  now tries `.before-b2l-audio-v3`, `-2`, … and never lets a taken backup name block the audio
  plug-in (previously `EEXIST` at boot 2+ left audio silent).
- CI workflows added: `build-userland.yml` (camera + audio) and `build-gpu27.yml` (iOS 27 Metal
  stack); the old Mesa 25 `build-gpu-old.yml` was removed and `b2l-metal-v189` dropped from
  SYSTEM staging.
- Linux portability helpers (`tools/host/copy-tree.py` no `lchmod`; `scripts/grow-native-cache.py`
  Darwin-only `F_PREALLOCATE`) and S10+ README/screenshots.

## 2026-12-23 bring-up milestones

- Backed up 20 partitions from TWRP (`backups/s10plus-20261223-153856/`, SHA-256SUMS) and
  flashed only BOOT, SYSTEM and the 0..32 GiB USERDATA root slice.
- First boot to Home Screen on CPU renderer; full persistent SYSTEM log pulled and decoded
  (2.38 MB, 1,489 records).
- GPU via old Mesa 25 stack (`b2l-metal-v189`) published and loaded on Mali-G76: Home Screen
  icons/widgets and Liquid Glass Control Center rendered on the GPU; Wi-Fi and Bluetooth
  (Sony WF-C510) confirmed working.
- Camera kernel stack (`S5K2L4` RAW10 stream, CSIS0, MSCL scaler, AK7374 autofocus) streams real
  frames; `b2l-cam.dylib` injection + `HakiosAudio.driver` added; torch works from Control
  Center; audio works after the audio-seed rename fix.
- Diagnostic findings from the logs: old driver refused two-plane YCbCr drawables (black camera
  preview) and leaked ~1.7 GB in `backboardd` (~5 % GPU busy); `HakiosAudio` Actuator is seen by
  iOS 27 but never started (haptics still open).
- Built `b2l-metal27-v1` from Scion's iOS 27 sources in CI (Mesa 26.2.6 PanVK + metal2vulkan
  bridge + G76 mali-metal + StarbiteMetal), installed on SYSTEM, old Mesa 25 removed, and booted
  the new stack (audio working; lag under diagnosis).

## Known limitations / still to do

- **Lag on the new iOS 27 GPU stack** — the first boot with `b2l-metal27-v1` audio worked but
  everything is slow; next step is pulling the SYSTEM log to check whether `libmali_metal.dylib`
  loaded (`native-metal`), whether it fell back to the PanVK bridge, shader-cache warm-up,
  `backboardd` memory, GPU/CPU frequencies and log volume.
- **Haptics** — `/dev/hakios-haptic` and the kernel LINEAR_1040 motor driver work (boot pulse),
  and `HakiosAudio.driver` exposes an Actuator output, but iOS 27 never starts it; the real
  iOS 27 haptic path still has to be identified and bridged.
- **Camera preview** — sensor streaming and autofocus are in the kernel, and the camera device
  reaches `cameracaptured`; the preview needs the new StarbiteMetal/mali-metal driver's
  two-plane YCbCr surface support (the old driver refused `MTLPixelFormatYCBCR8_420_2P`).
- **Battery icon overlaps the S10+ dual hole-punch cameras** in the status bar; a SpringBoard
  tweak (injected `b2l-springboard-v9.dylib`) can shift the right-side status items left.
- **iPhone Storage shows `-792 GB of Zero KB used`** and app storage detail fails to load
  (disk0/Media capacity accounting across the 32 GiB root slice inside 110.9 GiB USERDATA).
- **Native app-migration bootstrap** (`b2l-system-app-bootstrap-v4`) is not built (needs an
  Apple-derived payload from the iOS 27 `launchd.plist`); the system-app layout is already
  active (`apps moved=50 in_place=50/50`).
- **Secure Enclave / Apple ID / App Store / cellular modem** — not available; upstream
  limitations remain (see [docs/ios27.md](docs/ios27.md) and
  [docs/OPEN_QUESTIONS.md](docs/OPEN_QUESTIONS.md)).
- macOS 27 dual boot is not configured for the 128 GB layout.

## Legal

No Apple firmware, binaries or signing material is in this repository. iOS 27 is downloaded
from Apple's servers and used according to the user's own decision; Apple's software licence
restricts iOS to Apple-branded hardware. "iOS", "iPhone", "Apple", "XNU" are trademarks of
Apple Inc. This project is independent and not affiliated with or endorsed by Apple or Samsung.
