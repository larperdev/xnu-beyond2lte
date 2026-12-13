/*
 * The Exynos 9820's memory-to-memory scaler (MSCL) under AppleM2ScalerCSCDriver (B2LM2MScaler.cpp): a transfer the
 * hardware can do -- Y'CbCr 4:2:0 two planes, 8 bits, the same format in and out, no turn or flip, a whole-pixel source
 * rectangle, at most 4 times down and 8 times up -- goes through it; anything else, or any failure, stays on the CPU
 * (b2l_m2m_core.h). The surfaces are copied into and out of two contiguous buffers below 4 GB reserved at boot: the
 * MSCL's addresses are 32 bits and its SysMMU is left in bypass, as found.
 *
 * Sources (LineageOS android_kernel_samsung_exynos9820, lineage-22.2):
 *   [dt]    arch/arm64/boot/dts/exynos/exynos9820.dts scaler_0: scaler@18B10000, size 0x3000, INTREQ__MSCL 268,
 *           GATE_MSCL, dma-coherent, iommus sysmmu_g2d2; exynos9820-sysmmu.dtsi sysmmu_g2d2@18B90000
 *   [pd]    exynos9820-pm-domains.dtsi pd-g2d@15862300 (PMU 0x15860000 +0x2300, status +0x2304 bit 0), need_smc
 *           0x18a10204 (the DTZPC: 0x82000410, 1 restore after power-on, as B2LCamStream.h does for ISPPRE)
 *   [cmu]   drivers/soc/samsung/cal-if/exynos9820/cmucal-sfr.c: CMU_G2D 0x18a00000, QCH_CON_MSCL_QCH +0x3044
 *           (bit 0 enable, bit 1 clock request); clk-exynos9820.c GATE_MSCL = MSCL_QCH
 *   [regs]  drivers/media/platform/exynos/scaler/scaler-regs.h and scaler-regs.c: CFG 0x04 (SOFT_RST 1, START 0,
 *           BURST_RD 7, DRCG_EN 31, CORE_BYP_EN 29, SRAM_CG_EN 28), INT_EN 0x08 (v4 all: 0xb2ffffff), INT_STATUS 0x0c
 *           (FRAME_END bit 0, written back to clear), SRC_CFG 0x10 / DST_CFG 0x30 (YCBCR420_2P 0), SRC_Y_BASE 0x14,
 *           SRC_CB_BASE 0x18, SRC_SPAN 0x1c (Y span | C span << 16), SRC_Y_POS 0x20 and SRC_C_POS 0x28 (l << 18 |
 *           t << 2), SRC_WH 0x24 and DST_WH 0x40 (w << 16 | h), DST_Y_BASE 0x34, DST_CB_BASE 0x38, DST_SPAN 0x3c,
 *           DST_POS 0x44 (l << 16 | t), H_RATIO 0x50, V_RATIO 0x54 (20-bit ratio, source / destination << 20),
 *           ROT_CFG 0x58, YHCOEF 0x60, YVCOEF 0xf0, CHCOEF 0x140, CVCOEF 0x1d0 (sc_hwset_polyphase_*coef: the filter
 *           from sc_scaling_ratio), VER 0x260, CLK_REQ 0x2cc (versions 5.0.1 and up)
 *   [ver]   scaler-core.c sc_version_table: 0x04000001 / 0x04000000 = 5.1.0 (ratio_20bit, pixfmt_10bit: the
 *           coefficients written as they are, sc_down_min 4:1, sc_up_max 1:8)
 */
#ifndef B2L_MSCL_H
#define B2L_MSCL_H

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <pexpert/arm64/b2l_soc.h>
#include "b2l_mscl_coef.h"

extern "C" vm_offset_t ml_io_map(vm_offset_t, vm_size_t);

#define B2L_MSCL_PA             0x18B10000ULL
#define B2L_MSCL_SYSMMU_PA      0x18B90000ULL
#define B2L_MSCL_CMU_PA         0x18a00000ULL
#define B2L_MSCL_BOUNCE         (6u << 20)      /* each way: 1920 x 1440 NV12 is 4.1 MB */

static volatile uint8_t *b2l_mscl_regs, *b2l_mscl_pmu, *b2l_mscl_cmu, *b2l_mscl_mmu;
static IOBufferMemoryDescriptor *b2l_mscl_in, *b2l_mscl_out;
static uint64_t b2l_mscl_in_pa, b2l_mscl_out_pa;
static int b2l_mscl_state;                      /* 0 not tried, 1 ready, -1 off (said why) */
static uint32_t b2l_mscl_done, b2l_mscl_failed;
static IOLock *b2l_mscl_lock;

static inline uint32_t b2l_mscl_rd(volatile uint8_t *b, uint32_t o) { return *(volatile uint32_t *)(b + o); }
static inline void b2l_mscl_wr(volatile uint8_t *b, uint32_t o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; }

static uint64_t
b2l_mscl_smc(uint64_t f, uint64_t a, uint64_t b, uint64_t c)
{
	register uint64_t x0 __asm__("x0") = f, x1 __asm__("x1") = a, x2 __asm__("x2") = b, x3 __asm__("x3") = c;
	__asm__ volatile ("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : : "x4", "x5", "x6", "x7", "x8", "x9", "x10",
	    "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	return x0;
}

/* At the service's start: the two buffers, while contiguous memory below 4 GB is still there (0524: none later). */
static void
b2l_mscl_reserve(void)
{
	uint32_t v = 1;

	PE_parse_boot_argn("b2l_mscl", &v, sizeof(v));
	if (!v) {
		b2l_mscl_state = -1;
		IOLog("hakios: m2m: MSCL off (b2l_mscl=0): the CPU's scaler only\n");
		return;
	}
	b2l_mscl_lock = IOLockAlloc();
	b2l_mscl_in = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
	    kIODirectionInOut | kIOMemoryPhysicallyContiguous, B2L_MSCL_BOUNCE, 0x00000000FFFFF000ULL);
	b2l_mscl_out = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
	    kIODirectionInOut | kIOMemoryPhysicallyContiguous, B2L_MSCL_BOUNCE, 0x00000000FFFFF000ULL);
	if (!b2l_mscl_lock || !b2l_mscl_in || !b2l_mscl_out) {
		b2l_mscl_state = -1;
		IOLog("hakios: m2m: MSCL off: no %u bytes of contiguous memory below 4 GB\n", B2L_MSCL_BOUNCE);
		return;
	}
	b2l_mscl_in_pa = b2l_mscl_in->getPhysicalSegment(0, NULL, kIOMemoryMapperNone);
	b2l_mscl_out_pa = b2l_mscl_out->getPhysicalSegment(0, NULL, kIOMemoryMapperNone);
	IOLog("hakios: m2m: MSCL buffers reserved at pa %llx and %llx\n", b2l_mscl_in_pa, b2l_mscl_out_pa);
}

/* The first transfer: the domain, the clock, the block's version, its SysMMU. */
static bool
b2l_mscl_up(void)
{
	if (b2l_mscl_state) {
		return b2l_mscl_state > 0;
	}
	b2l_mscl_state = -1;
	b2l_mscl_regs = (volatile uint8_t *)ml_io_map(B2L_MSCL_PA, 0x3000);
	b2l_mscl_pmu = (volatile uint8_t *)ml_io_map(B2L_SOC_PMU_PA, 0x3000);
	b2l_mscl_cmu = (volatile uint8_t *)ml_io_map(B2L_MSCL_CMU_PA, 0x4000);
	b2l_mscl_mmu = (volatile uint8_t *)ml_io_map(B2L_MSCL_SYSMMU_PA, 0x1000);
	if (!b2l_mscl_regs || !b2l_mscl_pmu || !b2l_mscl_cmu || !b2l_mscl_mmu) {
		IOLog("hakios: m2m: MSCL off: its registers not mapped\n");
		return false;
	}
	uint32_t pd = b2l_mscl_rd(b2l_mscl_pmu, 0x2304);
	if (!(pd & 1)) {
		/* [pd]: on, then the DTZPC restored */
		b2l_mscl_wr(b2l_mscl_pmu, 0x2300, b2l_mscl_rd(b2l_mscl_pmu, 0x2300) | 1);
		for (int i = 0; i < 1000 && !(b2l_mscl_rd(b2l_mscl_pmu, 0x2304) & 1); i++) {
			IODelay(10);
		}
		if (!(b2l_mscl_rd(b2l_mscl_pmu, 0x2304) & 1)) {
			IOLog("hakios: m2m: MSCL off: pd-g2d does not come on (%x)\n", b2l_mscl_rd(b2l_mscl_pmu, 0x2304));
			return false;
		}
		uint64_t a = b2l_mscl_smc(0x82000410u, 1, 0x18a10204u, 0);
		IOLog("hakios: m2m: pd-g2d was off (%x): on, DTZPC restore smc %llx\n", pd, a);
	}
	/* [cmu]: the MSCL's Q-channel with its clock requested */
	uint32_t q = b2l_mscl_rd(b2l_mscl_cmu, 0x3044);
	b2l_mscl_wr(b2l_mscl_cmu, 0x3044, q | 3);
	uint32_t ver = b2l_mscl_rd(b2l_mscl_regs, 0x260), mmu = b2l_mscl_rd(b2l_mscl_mmu, 0x0);
	IOLog("hakios: m2m: MSCL version %x, pd-g2d %x, QCH %x -> %x, SysMMU G2D2 CTRL %x\n", ver, pd,
	    q, b2l_mscl_rd(b2l_mscl_cmu, 0x3044), mmu);
	if (ver != 0x04000001 && ver != 0x04000000) {
		IOLog("hakios: m2m: MSCL off: not the 5.1.0 scaler this driver knows\n");
		return false;
	}
	if (mmu & 1) {
		IOLog("hakios: m2m: MSCL off: its SysMMU translates (CTRL %x): physical addresses would not do\n", mmu);
		return false;
	}
	b2l_mscl_state = 1;
	return true;
}

/* sc_get_scale_filter: the coefficients' set for a 20-bit ratio */
static unsigned
b2l_mscl_filter(uint32_t ratio)
{
	static const uint32_t r[] = { 1048576, 1198372, 1398101, 1677721, 2097152, 2796202 };
	unsigned f = 0;

	while (f < 6 && ratio > r[f]) {
		f++;
	}
	return f;
}

/*
 * The transfer on the MSCL, when it can do it: true when done (the destination written), false to leave it to the CPU.
 * The caller has run m2m_check (whole rectangles filled in) and made the source's caches coherent.
 */
static bool
b2l_mscl_run(const struct m2m_job *j)
{
	const struct m2m_plane *sy = &j->src.plane[0], *sc = &j->src.plane[1];
	const struct m2m_plane *dy = &j->dst.plane[0], *dc = &j->dst.plane[1];
	uint32_t sx = (uint32_t)(j->sx >> 16), syp = (uint32_t)(j->sy >> 16), sw = (uint32_t)(j->sw >> 16),
	    sh = (uint32_t)(j->sh >> 16);

	if (b2l_mscl_state < 0 || j->src.format != j->dst.format ||
	    (j->src.format != M2M_FMT_420F && j->src.format != M2M_FMT_420V) || j->transform ||
	    (j->options & M2M_OPT_NEAREST) || j->dx || j->dy || j->dw != j->dst.width || j->dh != j->dst.height ||
	    ((j->sx | j->sy | j->sw | j->sh) & 0xffff) || (sx | syp | sw | sh | j->dx | j->dy | j->dw | j->dh) & 1 ||
	    sw < 16 || sh < 16 || j->dw < 4 || j->dh < 4 || sw > 4 * j->dw || sh > 4 * j->dh ||
	    j->dw > 8 * sw || j->dh > 8 * sh) {
		return false;
	}
	/* the source's planes, whole rows, one after the other in the buffer; the destination's the same */
	uint64_t s_y = (uint64_t)sy->bytes_per_row * sy->height, s_c = (uint64_t)sc->bytes_per_row * sc->height;
	uint64_t d_y = (uint64_t)dy->bytes_per_row * dy->height, d_c = (uint64_t)dc->bytes_per_row * dc->height;
	if (s_y + s_c > B2L_MSCL_BOUNCE || d_y + d_c > B2L_MSCL_BOUNCE || sy->bytes_per_row > 0xffff ||
	    sc->bytes_per_row > 0xffff || dy->bytes_per_row > 0xffff || dc->bytes_per_row > 0xffff ||
	    s_y > sy->size || s_c > sc->size || d_y > dy->size || d_c > dc->size) {
		return false;
	}
	if (!b2l_mscl_lock) {
		return false;
	}
	IOLockLock(b2l_mscl_lock);
	if (!b2l_mscl_up()) {
		IOLockUnlock(b2l_mscl_lock);
		return false;
	}
	uint8_t *in = (uint8_t *)b2l_mscl_in->getBytesNoCopy(), *out = (uint8_t *)b2l_mscl_out->getBytesNoCopy();
	memcpy(in, sy->base, (size_t)s_y);
	memcpy(in + s_y, sc->base, (size_t)s_c);
	(void)b2l_mscl_in->performOperation(kIOMemoryIncoherentIOStore, 0, s_y + s_c);
	(void)b2l_mscl_out->performOperation(kIOMemoryIncoherentIOFlush, 0, d_y + d_c);

	volatile uint8_t *r = b2l_mscl_regs;
	uint32_t hr = (uint32_t)(((uint64_t)sw << 20) / j->dw), vr = (uint32_t)(((uint64_t)sh << 20) / j->dh);
	unsigned hf = b2l_mscl_filter(hr), vf = b2l_mscl_filter(vr);

	b2l_mscl_wr(r, 0x04, 1 << 1);                                   /* soft reset */
	b2l_mscl_wr(r, 0x04, b2l_mscl_rd(r, 0x04) | (1u << 31));        /* DRCG_EN */
	b2l_mscl_wr(r, 0x04, (b2l_mscl_rd(r, 0x04) | (1u << 7)) & ~(1u << 8));  /* BURST_RD on, BURST_WR off */
	b2l_mscl_wr(r, 0x2cc, 1);                                       /* CLK_REQ */
	b2l_mscl_wr(r, 0x10, 0);                                        /* YCBCR420_2P in and out */
	b2l_mscl_wr(r, 0x30, 0);
	b2l_mscl_wr(r, 0x1c, sy->bytes_per_row | (sc->bytes_per_row << 16));
	b2l_mscl_wr(r, 0x3c, dy->bytes_per_row | (dc->bytes_per_row << 16));
	b2l_mscl_wr(r, 0x50, hr);
	b2l_mscl_wr(r, 0x54, vr);
	for (unsigned p = 0; p < 9; p++) {
		for (unsigned k = 0; k < 4; k++) {
			b2l_mscl_wr(r, 0x60 + p * 16 + k * 4, b2l_mscl_coef_8t[hf][p][3 - k]);
			b2l_mscl_wr(r, 0x140 + p * 16 + k * 4, b2l_mscl_coef_8t[hf][p][3 - k]);
		}
		for (unsigned k = 0; k < 2; k++) {
			b2l_mscl_wr(r, 0xf0 + p * 8 + k * 4, b2l_mscl_coef_4t[vf][p][1 - k]);
			b2l_mscl_wr(r, 0x1d0 + p * 8 + k * 4, b2l_mscl_coef_4t[vf][p][1 - k]);
		}
	}
	b2l_mscl_wr(r, 0x20, ((sx & 0x3fff) << 18) | ((syp & 0x3fff) << 2));
	b2l_mscl_wr(r, 0x28, (((sx / 2) & 0x3fff) << 18) | (((syp / 2) & 0x3fff) << 2));
	b2l_mscl_wr(r, 0x24, ((sw & 0x3fff) << 16) | (sh & 0x3fff));
	b2l_mscl_wr(r, 0x44, ((j->dx & 0x3fff) << 16) | (j->dy & 0x3fff));
	b2l_mscl_wr(r, 0x40, ((j->dw & 0x3fff) << 16) | (j->dh & 0x3fff));
	b2l_mscl_wr(r, 0x14, (uint32_t)b2l_mscl_in_pa);
	b2l_mscl_wr(r, 0x18, (uint32_t)(b2l_mscl_in_pa + s_y));
	b2l_mscl_wr(r, 0x34, (uint32_t)b2l_mscl_out_pa);
	b2l_mscl_wr(r, 0x38, (uint32_t)(b2l_mscl_out_pa + d_y));
	b2l_mscl_wr(r, 0x58, 0);                                        /* no turn, no flip */
	b2l_mscl_wr(r, 0x0c, b2l_mscl_rd(r, 0x0c));                     /* old status cleared */
	b2l_mscl_wr(r, 0x08, 0xb2ffffff);                               /* INT_EN, v4's all */
	b2l_mscl_wr(r, 0x04, b2l_mscl_rd(r, 0x04) | 1 | (1u << 29) | (1u << 28));      /* START, CORE_BYP, SRAM_CG */

	uint32_t st = 0;
	for (int i = 0; i < 20000; i++) {                              /* 200 ms at most */
		st = b2l_mscl_rd(r, 0x0c);
		if (st) {
			break;
		}
		IODelay(10);
	}
	b2l_mscl_wr(r, 0x0c, st);
	b2l_mscl_wr(r, 0x2cc, 0);
	bool ok = st == 1;                                              /* FRAME_END alone: no error bit */
	if (ok) {
		(void)b2l_mscl_out->performOperation(kIOMemoryIncoherentIOFlush, 0, d_y + d_c);
		/* the destination's rectangle is the whole of it (checked above): its planes, as they are */
		memcpy(dy->base, out, (size_t)d_y);
		memcpy(dc->base, out + d_y, (size_t)d_c);
		if (++b2l_mscl_done == 1 || b2l_mscl_done % 3000 == 0) {
			IOLog("hakios: m2m: MSCL transfer %u done: %ux%u -> %ux%u, ratios %x %x, filters %u %u\n", b2l_mscl_done, sw, sh,
			    j->dw, j->dh, hr, vr, hf, vf);
		}
	} else {
		b2l_mscl_failed++;
		b2l_mscl_wr(r, 0x04, 1 << 1);
		if (b2l_mscl_failed <= 3 || st == 0) {
			IOLog("hakios: m2m: MSCL transfer %ux%u -> %ux%u failed: status %x (%u failed, %u done)%s\n", sw, sh,
			    j->dw, j->dh, st, b2l_mscl_failed, b2l_mscl_done, st == 0 ? ": no end in 200 ms, MSCL off" : "");
		}
		if (st == 0 || b2l_mscl_failed >= 10) {
			b2l_mscl_state = -1;                            /* the CPU from now on */
		}
	}
	IOLockUnlock(b2l_mscl_lock);
	return ok;
}

#endif /* B2L_MSCL_H */
