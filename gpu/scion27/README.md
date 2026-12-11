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

Not imported: metal2vulkan and its patches (GPL-2.0+ or LGPL-3.0+, the PanVK engine; later), the frontend
(`HotMetal2.mm`, `NativeBridgeMetalFrontend.mm`; at step N4). Mesa itself is not in the tree: `mesa-host.sh` fetches
it (archive.mesa3d.org, sha256-checked) under `mali-metal/out/` (ignored).

Our changes are in separate commits after the import (the G76, Bifrost v7). The plan: `docs/plan-pilote-gpu-ios27.md`.

## Host tests on this Mac (x86_64, macOS)

    cd gpu/scion27
    export CC=/usr/bin/clang CXX=/usr/bin/clang++ OBJC=/usr/bin/clang
    export CFLAGS=-I$PWD/tools/ios27/mesa-ios/starbite-drm CXXFLAGS=$CFLAGS      # xf86drm.h, absent on macOS
    export PATH=<a python >= 3.10 with mako, pyyaml, packaging>:<meson, ninja>:$PATH
    sh mali-metal/tools/mesa-host.sh
    make -C mali-metal CC=/usr/bin/clang LLVM_AS=<llvm-as> test
