/* SPDX-License-Identifier: BSD-2-Clause
 * The Metal set the kernel publishes and names (scripts/build-metal-scion.sh V=...): bump both together, or the old
 * plug-in stays loaded. Only #defines.
 */
#ifndef _PEXPERT_ARM64_B2L_METAL_SET_H
#define _PEXPERT_ARM64_B2L_METAL_SET_H
#define B2L_METAL_SET     "b2l-metal-v189"   /* its SYSTEM directory, and /usr/local/lib/<set> on iOS */
#define B2L_METAL_PLUGIN  "B2LMetalv189"     /* MetalPluginName, /System/Library/Extensions/<plugin>.bundle */
/* the iOS 27 drivers (b2l_gpu=native|panvk): Scion's frontend bundle; it runs mali-metal or PanVK per process */
#define B2L_METAL27_PLUGIN "StarbiteMetal"
#define B2L_METAL27_CLASS  "HotMTL2Device"
#define B2L_METAL27_SET    "b2l-metal27-v1"  /* its SYSTEM directory (gpu/scion27/b2l/mk-panvk-b2l.sh's stage) */
#endif
