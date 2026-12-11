# Scion's iOS 27 native Metal driver (mali-metal), imported

Imported unchanged from Scion-Project/hackios-xnu-kernel at `f4dc4f88` (11 December 2026), under the same paths so
their build scripts work as they are:

| here | what | licence |
|---|---|---|
| `mali-metal/` | the native Metal driver for the Mali (render passes and draws straight into job chains) | MIT, the Scion authors (`mali-metal/LICENSE`, `NOTICE`) |
| `tools/mesa/air/`, `tools/mesa/air-frontend.patch` | Scion's AIR (Apple's shader IR) to NIR front end for Mesa | MIT (SPDX headers) |
| `tools/ios27/metal/mk-panvk27.sh` | the Mesa 26.2.6 pin: tarball sha256 and patch list (`mesa-host.sh` reads it) | MIT |
| `tools/ios27/mesa-ios/` | Scion's patches to Mesa 26.2.6 and starbite-drm (their DRM layer over StarbiteMali) | MIT, as Mesa |
| `tools/ios27/metal2/bridge/NativeMetalObjects.h` | the `nmb_*` C ABI the frontend calls and mali-metal implements | MIT, NativeMetal contributors |
| `tools/ios27/metal2/` (rest) | the PanVK engine's frontend (`HotMetal2.mm`, `NativeBridgeMetalFrontend.mm`, headers, probes), the bridge's Rust sources (`bridge/*.rs`), `build-m2v-bridge.sh`, `build-starbite-metal.sh`, `m2vtest.c`, tests | MIT or MIT-0 (SPDX headers; `LICENSE.IOS-26-Hot` dipa-studio, `bridge/LICENSE` NativeMetal contributors, with BSD-2-Clause-Patent portions from UniXNU) |
| `tools/ios27/metal2/bridge/patches/`, `bridge/patches-46e7cc96/` | **patches to metal2vulkan: GPL-2.0-or-later OR LGPL-3.0-or-later**, as the code they change (`patches-46e7cc96/README.md`) | GPL-2.0+ / LGPL-3.0+ |
| `tools/ios27/metal/{bridge,rust,build-host,mk-bundle27,panvk-build-id}.sh`, `gen-native-dispatch.py`, `patches/` | the build scripts `mk-panvk27.sh` and the bundle call, and the frontend's patches | MIT (Scion's repository licence; SPDX where present) |

**Licence split.** The two metal2vulkan patch directories are the only GPL/LGPL files in the tree; they stay in their own
directories and are never copied into or mixed with our BSD code. metal2vulkan itself (GPL-2.0+ OR LGPL-3.0+) is not
vendored: `b2l/mk-panvk-b2l.sh bridge` builds it from a clone under `out/panvk/build/m2v/` (ignored). Linking it into
`libnative_metal_bridge.a` and the bundle makes those binaries subject to metal2vulkan's licence (LGPL-3.0+ is the
lighter choice). Mesa itself is not in the tree: `mesa-host.sh` and `mk-panvk27.sh` take it from archive.mesa3d.org
(sha256-checked) under ignored `out/` directories.

`b2l/` is ours (BSD, as the rest of this repository): `mk-panvk-b2l.sh` builds the PanVK engine with Scion's scripts, and
`panvk-drm/` is the DRM shim PanVK is built against for HakiosMali (our `gpu/mesa/hakios-drm` plus what PanVK needs beyond
it) in place of Scion's starbite-drm. Our edits of Scion's scripts are marked `B2L:` (`mk-panvk27.sh`: `SBDRM`,
`B2L_HOST_ENV`; `build-m2v-bridge.sh`: `M2V_BUILD`; `mk-mmtest.sh`: `SBDRM`, `MMARCH=7`; `mk-bundle27.sh`: `METAL`;
`gen-native-dispatch.py`: the boot-arg `b2l_gpu=panvk|native`).

Our changes are in separate commits after the import (the G76, Bifrost v7). The plan: `docs/plan-pilote-gpu-ios27.md`.

## Host tests on this Mac (x86_64, macOS)

    cd gpu/scion27
    export CC=/usr/bin/clang CXX=/usr/bin/clang++ OBJC=/usr/bin/clang
    export CFLAGS=-I$PWD/tools/ios27/mesa-ios/starbite-drm CXXFLAGS=$CFLAGS      # xf86drm.h, absent on macOS
    export PATH=<a python >= 3.10 with mako, pyyaml, packaging>:<meson, ninja>:$PATH
    sh mali-metal/tools/mesa-host.sh
    make -C mali-metal CC=/usr/bin/clang LLVM_AS=<llvm-as> test
