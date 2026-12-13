/*
 * B1L-0523: the wide camera's real frames in /dev/hakios-camera. The S5K2L4 (B2LCamSensor.h's power, bus and tables)
 * streams 2016 x 1512 RAW10 at 30 frames a second over four MIPI lanes into CSIS0 of the Exynos 9820; CSIS0's write
 * DMA (VC0) puts each frame into a ring of four buffers; read() hands the newest one to user space in Scion's RWFRAME1
 * format (userland/camera27/hakios.camera.h: format 1, MIPI RAW10, four pixels in five bytes), which camera_isp.c
 * debayers. On by default (0526: the picture in the viewfinder); b2l_camstream=0 keeps the test pattern (b2l_audio_seed.h).
 *
 * Licence: APSL-2.0 as the rest of drivers/ (NOTICE.md, rule 2). The design (power, domain, PHY, link, ring with its
 * frame-pointer check, stop order, 16-bit pixels from the legacy DMA) follows Scion-Project/hackios-xnu-kernel
 * drivers/camera/exynos/hakios.exynos_camera.c (APSL-2.0, no MIT-0 tag) and hakios.exynos_camera_rear.c (MIT-0, the
 * S9's S5K2L3 on CSIS0); written again here for the 9820, no line copied. Every 9820 address and value below is
 * Samsung's, read as data from LineageOS android_kernel_samsung_exynos9820 @ 5d7843be (GPL-2.0, nothing copied):
 *   [dt]    arch/arm64/boot/dts/exynos/exynos9820-camera.dtsi: fimc_is_sensor0 (Rear-Wide/CSIS0) reg 0x17030000 (csi),
 *           0x19160000 (phy TOP_M4S4); sensor0-ch-mode0: DMA0 VC0 0x170A0000, DMA0 Common 0x170A0400;
 *           fimc_is reg[0] CSISX4_PDP_DMA_TOP 0x170E0000; mipi_phy_csis0_m4s4_top: isolation PMU +0x70C, reset bit 0 of
 *           sysreg_isppre_reset 0x17020500, regs 0x19160B00, "DCPHY"
 *   [pd]    exynos9820-pm-domains.dtsi pd-isppre@15862500, need_smc 0x17010204, parent pd_dpu;
 *           cal-if/exynos9820/flexpmu_cal_local_exynos9820.h isppre_on/off/status: PMU 0x15860000 +0x2500 bit 0,
 *           wait +0x2504 bit 0; dpu_status +0x1e04 bit 0
 *   [smc]   0x82000410 (1 restore after power-on, 0 save before power-off), as gpu/kernel/b2l_mali_core.c does it for
 *           the G3D's need_smc on this phone
 *   [cmu]   cal-if/exynos9820/cmucal-sfr.c, cmucal-node.c, cmucal-vclk*.c: CMU_ISPPRE 0x17000000,
 *           PLL_CON0_MUX_CLKCMU_ISPPRE_BUS_USER +0x100 (bit 4 sel: 1 CLKCMU_ISPPRE_BUS, bit 7 busy); QCH_CON_IS_ISPPRE_QCH_
 *           CSIS0 +0x304c, _CSISX4_PDP_DMA +0x305c, _PDP_TOP_DMA +0x3064 (bit 0 enable, bit 1 clock request);
 *           CMU_TOP MUX_CLKCMU_ISPPRE_BUS 0x1094 [1:0] (0 PLL_SHARED4), DIV 0x1884 [3:0], GATE 0x20a0 (20 manual, 21 on);
 *           vddi's table: mux 0 / div 0 at NM, div 3 at UD
 *   [clk]   fimc-is2/ischain/fimc-is-v7_0_0/setup-fimc-is-sensor.c iclk_cfg: GATE_IS_ISPPRE_CSIS0..4, _PDP_TOP_DMA,
 *           _CSISX4_PDP_DMA enabled (the Q-channels' clock request)
 *   [mux]   fimc-is-v7_0_0/fimc-is-hw-chain.c fimc_is_hw_camif_cfg: without the PAF block, DMA0's input mux
 *           ISPPRE_SC_CON2 (SYSREG_ISPPRE 0x17020000 +0x40C) = 0, the CSIS itself
 *   [csi]   sensor/csi2/fimc-is-hw-csi-v5_2.c/.h (CONFIG_CSIS_V5_2, beyond1lte_defconfig) and fimc-is-device-csi_v4.c
 *           csi_stream_on/off: the registers, fields, masks and the order below
 *   [phy]   drivers/phy/samsung/phy-exynos-mipi.c __set_phy_cfg_0502_0002_dphy (CSI_ID_A: version 0x0502_0002, type
 *           0xDC, as csi_hw_s_phy_set asks; SOC_EXYNOS9820_EVT0 is off), __set_phy_alone/_share (isolation, reset)
 *   [set]   include/fimc-is-hw-settle-8nm-lpp.h (fimc-is-v7_0_0's), fimc_is_hw_find_settle: 1352 Mb/s -> 1360 -> 67
 *   [mode]  fimc-is-device-module-2l4.c mode 5: 2016 x 1512 @ 30, CSI_DATA_LANES_4, 1352 Mb/s, CSI_MODE_VC_ONLY,
 *           PD_MOD3, VC0 RAW10 (0x2B) 2016 x 1512, VC1 RAW10 2016 x 378 (the phase-detection lines, not kept)
 *   [cis]   fimc-is-cis-2l4.c: stream on 0x0104 = 1, 0x0100 = 0x0103 (16 bits), 0x0104 = 0; off 0x0100 = 0 (8 bits);
 *           coarse integration 0x0202, analog gain 0x0204 (0x20 = 1x, 0x20-0x200), frame length 0x0340; margin 0x30
 *           in mode 5; bayer_order GR_BG; fimc-is-cis-2l4-setA.h pllinfo mode 5: pclk 1080444000, frame_length_lines
 *           0x62C0, line_length_pck 0x0590 (a line 1424 / 1.080444 GHz = 1318 ns)
 * The black level (64 in 10 bits) is camera_isp.c's own assumption: no Samsung source gives the 2L4's pedestal.
 *
 * What a stream does, in order (b2l_cst_start), and its way down in reverse (b2l_cst_stop):
 *   the sensor powered up (B2LCamSensor.h) and its tables written (Reset TnP, Global, mode 5); the ISPPRE domain on
 *   (refused if found on: the SysMMU's state would be unknown; off at reset, it passes the DMA's addresses through) and
 *   the DTZPC restored; CMU_TOP's ISPPRE bus gate held on, CMU_ISPPRE's bus mux to CLKCMU_ISPPRE_BUS, the three
 *   Q-channels' clock requested; the PHY's isolation bypassed and its reset released, then configured for 4 lanes at
 *   1352 Mb/s; CSIS0 reset and set up; DMA0's input to CSIS0; VC0's DMA given the ring; the DMA top's common setting;
 *   the link on; the sensor streaming. A frame's end is polled by read() (no interrupt yet). The last close, or a read
 *   that finds the stream broken, takes everything down; whatever was found on is left as found.
 */
#ifndef B2L_CAMSTREAM_H
#define B2L_CAMSTREAM_H
#include <sys/uio.h>
#include <sys/errno.h>
#include "B2LCamFocus.h"    /* B1L-0527: the lens motor, with the sensor */

#define CST_W           2016u
#define CST_H           1512u
#define CST_LINE        (CST_W * 2u)            /* the legacy DMA writes a pixel in 16 bits, [9:0] (Scion, the 9810) */
#define CST_SLOT        (CST_LINE * CST_H)
#define CST_SLOTS       4u
#define CST_STRIDE      (CST_W * 5u / 4u)       /* RWFRAME1's RAW10 */
#define CST_FRAME_LINES 0x62C0u
#define CST_MARGIN      0x30u
#define CST_LINE_NS     1318u

/* the blocks, mapped once */
static volatile uint8_t *cst_pmu, *cst_cmu, *cst_sysreg, *cst_csis, *cst_phy, *cst_wdma, *cst_dtop;
static IOBufferMemoryDescriptor *cst_ring;
static uint8_t *cst_va;
static uint64_t cst_pa;
static IOLock *cst_lock;
static bool cst_running, cst_broken, cst_domain_mine, cst_phy_iso_mine;
static unsigned cst_sensor_steps;
static uint32_t cst_found[6] = { ~0u };        /* as found: CMU_TOP gate, ISPPRE bus mux, 3 Q-channels, SC_CON2 */
static uint32_t cst_dtop_found[4];
static uint32_t cst_slot_fix, cst_written, cst_checks;
static uint64_t cst_seq;
static uint32_t cst_lines = 1000, cst_gain = 0x20, cst_flines = CST_FRAME_LINES;  /* as last written */
static struct b2l_batt_bus cst_bus;

static inline uint32_t cst_rd(volatile uint8_t *b, uint32_t o) { return *(volatile uint32_t *)(b + o); }
static inline void cst_wr(volatile uint8_t *b, uint32_t o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; }
static inline void cst_bits(volatile uint8_t *b, uint32_t o, unsigned at, unsigned n, uint32_t v)
{
    uint32_t m = (n >= 32 ? 0xffffffffu : ((1u << n) - 1)) << at;
    cst_wr(b, o, (cst_rd(b, o) & ~m) | ((v << at) & m));
}
static bool cst_wait(volatile uint8_t *b, uint32_t o, uint32_t mask, uint32_t want, unsigned us)
{
    for (unsigned t = 0; t <= us; t += 10) { if ((cst_rd(b, o) & mask) == want) return true; IODelay(10); }
    return false;
}
static uint64_t cst_smc(uint64_t f, uint64_t a, uint64_t b, uint64_t c)
{
    register uint64_t x0 __asm__("x0") = f, x1 __asm__("x1") = a, x2 __asm__("x2") = b, x3 __asm__("x3") = c;
    __asm__ volatile ("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : :
        "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    return x0;
}

/* the sensor's registers: 16-bit address, 1 or 2 bytes */
static bool cst_put(uint16_t reg, uint16_t v, unsigned n)
{
    uint8_t w[4] = { (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(n == 2 ? v >> 8 : v), (uint8_t)v };
    return b2l_cs_xfer(&cst_bus, (uint8_t)b2l_cs_sensors[0].addr, w, 2 + n, nullptr, 0) == BATT_OK;
}
static uint8_t cst_frame_count(void)
{
    uint8_t fc = 0xee;
    b2l_cs_read(&cst_bus, b2l_cs_sensors[0].addr, 0x0005, &fc, 1);
    return fc;
}

/* [csi] VC0 DMA (0x170A0000) and its common (+0x400) */
#define WD_CTRL 0x00
#define WD_FMT 0x04
#define WD_ADDR(n) (0x10 + 4 * (n))
#define WD_ACT_CTRL 0x90
#define WD_RESOL 0xA4
#define WD_FCNTSEQ 0xB0
#define WC_DATA_CTRL 0x400
#define WC_INT_MASK 0x404
#define WC_INT_SRC 0x408
#define WC_CMN_CTRL 0x414
#define WC_ERR_CODE 0x418
#define WC_OTF_FORMAT 0x41C
#define WC_FRM_START0 (1u << 4)
#define WC_FRM_END0 (1u << 8)
#define WC_ERROR (1u << 12)
#define WC_ABORT_DONE (1u << 16)
/* [csi] CSIS0 */
#define CS_CMN_CTRL 0x04
#define CS_INT_MSK0 0x10
#define CS_INT_SRC0 0x14
#define CS_INT_MSK1 0x18
#define CS_INT_SRC1 0x1C
#define CS_CONFIG(ch) (0x40 + 0x10 * (ch))
#define CS_RESOL(ch) (0x44 + 0x10 * (ch))
#define CS_FRM_CNT0 0x100
#define CS_DEBUG_OPTION 0x500
#define CS_PHY_STATUS 0x700
#define CS_PHY_CMN_CTRL 0x704

static void cst_log(const char *when)
{
    b2l_diag_record("B2L CAM STREAM: %s: CSIS0 CMN %x SRC0 %x SRC1 %x FRM_CNT %x PHY %x; DMA CTRL %x ACT %x INT_SRC %x ERR %x\n",
        when, cst_rd(cst_csis, CS_CMN_CTRL), cst_rd(cst_csis, CS_INT_SRC0), cst_rd(cst_csis, CS_INT_SRC1),
        cst_rd(cst_csis, CS_FRM_CNT0), cst_rd(cst_csis, CS_PHY_STATUS), cst_rd(cst_wdma, WD_CTRL),
        cst_rd(cst_wdma, WD_ACT_CTRL), cst_rd(cst_wdma, WC_INT_SRC), cst_rd(cst_wdma, WC_ERR_CODE));
}

/* 0525 on the phone: CSIS0 FRAMESTART VC0+VC1 then ERR_OVER, the DMA FRM_START0 and nothing more. How far the DMA wrote
 * (4 KB pages of each slot no longer the 0xA5 fill), the DMA top's common registers, CMU_ISPPRE's gates */
static void cst_why(void)
{
    for (uint32_t i = 0; i < CST_SLOTS && cst_va; i++) {
        uint32_t pages = 0, last = 0;
        for (uint32_t off = 0; off + 4096 <= CST_SLOT; off += 4096) {
            uint8_t *p = cst_va + (uint64_t)i * CST_SLOT + off;
            FlushPoC_DcacheRegion((vm_offset_t)p, 64);
            if (*(volatile uint64_t *)p != 0xA5A5A5A5A5A5A5A5ULL) { pages++; last = off; }
        }
        b2l_diag_record("B2L CAM STREAM: why: slot %u: %u of %u pages written, last at %x\n", i, pages, CST_SLOT / 4096, last);
    }
    b2l_diag_record("B2L CAM STREAM: why: DMA top %x %x %x %x %x %x %x %x; VC0 FMT %x RESOL %x FCNTSEQ %x ADDR1 %x; CMN DATA %x MASK %x OTF %x\n",
        cst_rd(cst_dtop, 0x0), cst_rd(cst_dtop, 0x4), cst_rd(cst_dtop, 0x8), cst_rd(cst_dtop, 0xC), cst_rd(cst_dtop, 0x10),
        cst_rd(cst_dtop, 0x14), cst_rd(cst_dtop, 0x18), cst_rd(cst_dtop, 0x1C), cst_rd(cst_wdma, WD_FMT), cst_rd(cst_wdma, WD_RESOL),
        cst_rd(cst_wdma, WD_FCNTSEQ), cst_rd(cst_wdma, WD_ADDR(0)), cst_rd(cst_wdma, WC_DATA_CTRL), cst_rd(cst_wdma, WC_INT_MASK),
        cst_rd(cst_wdma, WC_OTF_FORMAT));
    b2l_diag_record("B2L CAM STREAM: why: CMU_ISPPRE 100 %x 304c %x 305c %x 3064 %x; CSIS0 CONFIG0 %x RESOL0 %x CONFIG1 %x RESOL1 %x DBG %x\n",
        cst_rd(cst_cmu, 0x100), cst_rd(cst_cmu, 0x304c), cst_rd(cst_cmu, 0x305c), cst_rd(cst_cmu, 0x3064),
        cst_rd(cst_csis, CS_CONFIG(0)), cst_rd(cst_csis, CS_RESOL(0)), cst_rd(cst_csis, CS_CONFIG(1)), cst_rd(cst_csis, CS_RESOL(1)),
        cst_rd(cst_csis, CS_DEBUG_OPTION));
}

static bool cst_map(void)
{
    if (cst_pmu) return true;
    cst_pmu = (volatile uint8_t *)ml_io_map(B2L_SOC_PMU_PA, 0x3000);
    cst_cmu = (volatile uint8_t *)ml_io_map(0x17000000ULL, 0x4000);
    cst_sysreg = (volatile uint8_t *)ml_io_map(0x17020000ULL, 0x1000);
    cst_csis = (volatile uint8_t *)ml_io_map(0x17030000ULL, 0x1000);
    cst_phy = (volatile uint8_t *)ml_io_map(0x19160000ULL, 0x1000);
    cst_wdma = (volatile uint8_t *)ml_io_map(0x170A0000ULL, 0x1000);
    cst_dtop = (volatile uint8_t *)ml_io_map(0x170E0000ULL, 0x1000);
    return cst_pmu && cst_cmu && cst_sysreg && cst_csis && cst_phy && cst_wdma && cst_dtop;
}

/* the ring: four slots, each physically contiguous below 4 GB (the DMA's addresses are 32 bits) */
static bool cst_ring_get(void)
{
    if (!cst_ring) {
        cst_ring = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
            kIODirectionInOut | kIOMemoryPhysicallyContiguous, CST_SLOT * CST_SLOTS, 0x00000000FFFFF000ULL);
        if (!cst_ring) { b2l_diag_record("B2L CAM STREAM: no %u bytes of contiguous memory below 4 GB\n", CST_SLOT * CST_SLOTS); return false; }
        IOByteCount seg = 0;
        cst_pa = cst_ring->getPhysicalSegment(0, &seg, kIOMemoryMapperNone);
        cst_va = (uint8_t *)cst_ring->getBytesNoCopy();
        if (!cst_va || !cst_pa || seg < CST_SLOT * CST_SLOTS || cst_pa + CST_SLOT * CST_SLOTS > 0x100000000ULL) {
            b2l_diag_record("B2L CAM STREAM: bad ring pa=%llx seg=%llu\n", cst_pa, (uint64_t)seg);
            cst_ring->release(); cst_ring = nullptr;
            return false;
        }
    }
    memset(cst_va, 0xA5, CST_SLOT * CST_SLOTS);     /* so that a slot the DMA wrote shows (cst_slot_written) */
    FlushPoC_DcacheRegion((vm_offset_t)cst_va, CST_SLOT * CST_SLOTS);   /* nothing of ours left to be written back over it */
    return true;
}
static uint32_t cst_slot_written(void)
{
    uint32_t mask = 0;
    for (uint32_t i = 0; i < CST_SLOTS; i++) {
        uint8_t *p = cst_va + (uint64_t)i * CST_SLOT + CST_SLOT - 64;
        FlushPoC_DcacheRegion((vm_offset_t)p, 64);
        if (*(volatile uint64_t *)(p + 56) != 0xA5A5A5A5A5A5A5A5ULL) mask |= 1u << i;
    }
    return mask;
}

/* [phy] __set_phy_cfg_0502_0002_dphy, CSI_ID_A (type 0xDC), lanes 4 (cfg[LANES] 3), 1352 Mb/s, settle 67 [set] */
static void cst_phy_cfg(void)
{
    volatile uint8_t *r = cst_phy + 0xB00;
    const uint32_t speed = 1352, settle = 67;
    const uint32_t settle_clk_sel = speed >= 1500 ? 0 : 1, skew_cal_en = speed >= 1500 ? 1 : 0, skew_delay_sel = 0;
    int div = 5 - (int)(((((3 - 1) * speed) >> 2) + 26 - 1) / 26);       /* clk_div1234_mc, t_clk_miss 3, 26 MHz */
    cst_wr(r, 0x00, 0x1); cst_wr(r, 0x04, 0x1450); cst_wr(r, 0x08, 0x4); cst_wr(r, 0x0c, 0x9000);
    cst_wr(r, 0x10, 0x5); cst_bits(r, 0x10, 8, 2, div > 0 ? (uint32_t)div : 0);
    cst_wr(r, 0x14, 0x600); cst_wr(r, 0x30, 0x301);
    for (uint32_t i = 0; i <= 3; i++) {
        uint32_t o = i * 0x100;
        cst_wr(r, 0x100 + o, 0x1); cst_wr(r, 0x104 + o, 0x1450); cst_wr(r, 0x108 + o, 0x4); cst_wr(r, 0x10c + o, 0x9000);
        cst_wr(r, 0x110 + o, 0x5); cst_bits(r, 0x110 + o, 8, 2, skew_delay_sel);
        cst_wr(r, 0x114 + o, 0x600);
        if (i < 3) cst_wr(r, 0x124 + o, 0x40);                        /* the DC combo lanes 0-2 */
        cst_bits(r, 0x130 + o, 0, 8, settle); cst_bits(r, 0x130 + o, 8, 1, settle_clk_sel);
        cst_wr(r, 0x134 + o, 0x3);
        cst_bits(r, 0x140 + o, 0, 1, skew_cal_en);
        cst_wr(r, 0x150 + o, 0x81a);
    }
}

static void cst_exposure(uint32_t lines, uint32_t gain, uint32_t flines)
{
    if (gain < 0x20) gain = 0x20;
    if (gain > 0x200) gain = 0x200;
    if (!flines || flines < lines + CST_MARGIN) flines = lines + CST_MARGIN;
    if (flines < CST_FRAME_LINES) flines = CST_FRAME_LINES;
    if (flines > 0xffff) flines = 0xffff;
    if (lines > flines - CST_MARGIN) lines = flines - CST_MARGIN;
    if (lines < 1) lines = 1;
    bool ok = cst_put(0x0104, 1, 1) && cst_put(0x0340, (uint16_t)flines, 2) && cst_put(0x0202, (uint16_t)lines, 2) &&
        cst_put(0x0204, (uint16_t)gain, 2);
    ok = cst_put(0x0104, 0, 1) && ok;
    if (ok) { cst_lines = lines; cst_gain = gain; cst_flines = flines; }
    else b2l_diag_record("B2L CAM STREAM: exposure %u lines gain %x frame %u NOT written\n", lines, gain, flines);
}

/* everything this stream switched on, off again in the reverse order; what was found on stays on */
static void cst_stop(const char *why)
{
    b2l_diag_record("B2L CAM STREAM: stop (%s)\n", why);
    bool domain_up = cst_pmu && (cst_rd(cst_pmu, 0x2504) & 1);
    if (cst_running) {
        cst_put(0x0100, 0, 1);                                        /* [cis] stream off */
        for (unsigned t = 0; t < 150 && cst_frame_count() != 0xff; t++) IOSleep(2);
    }
    if (domain_up && cst_running) {
        cst_log("before the stop");
        cst_wr(cst_wdma, WC_INT_SRC, WC_ABORT_DONE);                  /* the frame in flight dropped (DMA_ABORT_REQ) */
        cst_bits(cst_wdma, WC_CMN_CTRL, 0, 1, 1);
        cst_wait(cst_wdma, WC_INT_SRC, WC_ABORT_DONE, WC_ABORT_DONE, 10000);
        cst_bits(cst_wdma, WC_CMN_CTRL, 0, 1, 0);
        cst_bits(cst_wdma, WD_CTRL, 0, 2, 0);                         /* csi_hw_s_output_dma off */
        cst_bits(cst_csis, CS_PHY_CMN_CTRL, 0, 5, 0);                 /* csi_hw_disable: clock and data lanes off */
        cst_bits(cst_csis, CS_CMN_CTRL, 0, 1, 0);                     /* CSI_EN */
        cst_bits(cst_csis, CS_CMN_CTRL, 20, 1, 1);                    /* QCHANNEL_EN (ENABLE_HWACG_CONTROL) */
        cst_bits(cst_csis, CS_CMN_CTRL, 1, 1, 1);                     /* csi_hw_reset */
        cst_wait(cst_csis, CS_CMN_CTRL, 2, 0, 100);
        cst_wr(cst_csis, CS_INT_MSK0, 0); cst_wr(cst_csis, CS_INT_MSK1, 0);
        cst_wr(cst_wdma, WC_INT_MASK, 0);
        if (cst_rd(cst_wdma, WD_ACT_CTRL) & 1) { b2l_diag_record("B2L CAM STREAM: the DMA still active: the ring is kept\n"); cst_ring = nullptr; }
        cst_wr(cst_dtop, 0x0, cst_dtop_found[0]); cst_wr(cst_dtop, 0x8, cst_dtop_found[1]);
        cst_wr(cst_dtop, 0xC, cst_dtop_found[2]); cst_wr(cst_dtop, 0x10, cst_dtop_found[3]);
        cst_wr(cst_sysreg, 0x40C, cst_found[5]);
    }
    if (cst_phy_iso_mine) {
        if (domain_up) cst_bits(cst_sysreg, 0x500, 0, 1, 0);         /* the PHY's reset held */
        cst_bits(cst_pmu, 0x70C, 0, 1, 0);                            /* its isolation back */
        cst_phy_iso_mine = false;
    }
    if (cst_domain_mine) {
        cst_wr(cst_cmu, 0x3064, cst_found[4]); cst_wr(cst_cmu, 0x305c, cst_found[3]); cst_wr(cst_cmu, 0x304c, cst_found[2]);
        cst_wr(cst_cmu, 0x100, cst_found[1]);
        uint64_t a = cst_smc(0x82000410u, 0, 0x17010204u, 0);         /* [smc] the DTZPC saved */
        cst_bits(cst_pmu, 0x2500, 0, 1, 0);                           /* [pd] isppre_off */
        bool off = cst_wait(cst_pmu, 0x2504, 1, 0, 10000);
        b2l_diag_record("B2L CAM STREAM: ISPPRE off: smc %llx, status %x%s\n", a, cst_rd(cst_pmu, 0x2504), off ? "" : " (STILL ON)");
        cst_domain_mine = false;
    }
    if (cst_found[0] != ~0u) { cst_wr(b2l_cs_top, 0x20a0, cst_found[0]); cst_found[0] = ~0u; }
    cfo_down();                                                       /* the lens at rest while VDDAF is on */
    if (cst_sensor_steps) { b2l_cs_down(&b2l_cs_sensors[0], cst_sensor_steps); cst_sensor_steps = 0; }
    cst_running = false;
}

#ifdef B2L_CAMSENSOR_SETFILES
static bool cst_start(void)
{
    const struct b2l_cs_sensor *s = &b2l_cs_sensors[0];
    if (!b2l_cs_setup() || !cst_map() || !cst_ring_get()) return false;
    b2l_cs_bus(s, &cst_bus);
    /* 1 the sensor: up, its ID, its tables */
    cst_sensor_steps = b2l_cs_up(s);
    if (cst_sensor_steps != s->non) { b2l_diag_record("B2L CAM STREAM: the S5K2L4 did not power up\n"); return false; }
    uint8_t id[2] = { 0 };
    if (b2l_cs_read(&cst_bus, s->addr, 0x0000, id, 2) != BATT_OK) {
        IOSleep(20);
        if (b2l_cs_read(&cst_bus, s->addr, 0x0000, id, 2) != BATT_OK) { b2l_diag_record("B2L CAM STREAM: the S5K2L4 does not answer\n"); return false; }
    }
    for (unsigned k = 0; k < 3; k++) {
        unsigned at = 0;
        if (k == 2 && !(cst_put(0x602A, 0x1090, 2) && cst_put(0x6F12, 0, 2) && cst_put(0x6F12, 0, 2))) {
            b2l_diag_record("B2L CAM STREAM: retention cancel not written\n");   /* [cis] mode_change, 971-975 */
            return false;
        }
        int e = b2l_cs_table(&cst_bus, s->addr, s->tab[k], s->tabn[k], &at);
        if (e != BATT_OK) { b2l_diag_record("B2L CAM STREAM: table %u stopped at entry %u (%s)\n", k, at, b2l_cs_err(e)); return false; }
    }
    cst_exposure(1000, 0x20, 0);
    cfo_up();
    b2l_diag_record("B2L CAM STREAM: S5K2L4 id %02x%02x, tables written, exposure %u lines gain %x frame %u\n", id[0], id[1],
        cst_lines, cst_gain, cst_flines);
    /* 2 the ISPPRE domain [pd] [smc] */
    if (!(cst_rd(cst_pmu, 0x1e04) & 1)) { b2l_diag_record("B2L CAM STREAM: pd-dpu (ISPPRE's parent) is off\n"); return false; }
    bool found_on = (cst_rd(cst_pmu, 0x2504) & 1) != 0;
    if (found_on) {
        /* 0523 on the phone: on at boot (the bootloader's). Used as found and left on; its SysMMU is read below */
        b2l_diag_record("B2L CAM STREAM: ISPPRE found on (status %x): used as found, its SysMMU checked\n", cst_rd(cst_pmu, 0x2504));
    } else {
        cst_domain_mine = true;
        cst_bits(cst_pmu, 0x2500, 0, 1, 1);
        if (!cst_wait(cst_pmu, 0x2504, 1, 1, 10000)) { b2l_diag_record("B2L CAM STREAM: ISPPRE does not come on (%x)\n", cst_rd(cst_pmu, 0x2504)); return false; }
        uint64_t a = cst_smc(0x82000410u, 1, 0x17010204u, 0);
        b2l_diag_record("B2L CAM STREAM: ISPPRE on, DTZPC restore smc %llx; CMU_TOP ISPPRE_BUS mux %x div %x gate %x\n", a,
            b2l_batt_rd(b2l_cs_top, 0x1094), b2l_batt_rd(b2l_cs_top, 0x1884), b2l_batt_rd(b2l_cs_top, 0x20a0));
    }
    /* 3 its clocks [cmu] [clk] */
    cst_found[0] = b2l_batt_rd(b2l_cs_top, 0x20a0);
    b2l_batt_wr(b2l_cs_top, 0x20a0, cst_found[0] | (1u << 20) | (1u << 21));
    uint32_t div = 0u;     /* 0526 on the phone: found at mux 3 div 15, CSIS0 overflowed; at mux 0 div 0, frames */
    PE_parse_boot_argn("b2l_camstream_ispdiv", &div, sizeof(div));
    uint32_t mux0 = b2l_batt_rd(b2l_cs_top, 0x1094), div0 = b2l_batt_rd(b2l_cs_top, 0x1884);
    if (div <= 15) {                                                   /* the vddi table's: 0 at NM, 3 at UD */
        b2l_batt_wr(b2l_cs_top, 0x1094, b2l_batt_rd(b2l_cs_top, 0x1094) & ~3u);
        b2l_batt_wr(b2l_cs_top, 0x1884, (b2l_batt_rd(b2l_cs_top, 0x1884) & ~0xfu) | div);
    }
    /* Scion on the S9: CSIS0 overflowed every frame at an ISPPRE bus of 233 MHz, none at 466 (hakios.exynos_camera_rear.c) */
    b2l_diag_record("B2L CAM STREAM: CMU_TOP ISPPRE_BUS mux %x div %x -> mux %x div %x (b2l_camstream_ispdiv %d)\n", mux0, div0,
        b2l_batt_rd(b2l_cs_top, 0x1094), b2l_batt_rd(b2l_cs_top, 0x1884), (int)div);
    cst_found[1] = cst_rd(cst_cmu, 0x100);
    cst_wr(cst_cmu, 0x100, cst_found[1] | (1u << 4));
    cst_wait(cst_cmu, 0x100, 1u << 7, 0, 1000);
    cst_found[2] = cst_rd(cst_cmu, 0x304c); cst_found[3] = cst_rd(cst_cmu, 0x305c); cst_found[4] = cst_rd(cst_cmu, 0x3064);
    cst_wr(cst_cmu, 0x304c, cst_found[2] | 2); cst_wr(cst_cmu, 0x305c, cst_found[3] | 2); cst_wr(cst_cmu, 0x3064, cst_found[4] | 2);
    if (found_on) {
        /* [mmu] exynos9820-sysmmu.dtsi sysmmu_isppre@17210000; drivers/iommu/exynos-iommu.h REG_MMU_CTRL 0x000
         * (CTRL_ENABLE 0x5: bit 0 on), REG_MMU_VERSION 0x034. Bit 0 clear: translation off, addresses pass through */
        volatile uint8_t *mmu = (volatile uint8_t *)ml_io_map(0x17210000ULL, 0x1000);
        uint32_t ctrl = mmu ? cst_rd(mmu, 0x000) : ~0u, ver = mmu ? cst_rd(mmu, 0x034) : 0;
        b2l_diag_record("B2L CAM STREAM: ISPPRE SysMMU CTRL %x CFG %x STATUS %x VERSION %x\n", ctrl,
            mmu ? cst_rd(mmu, 0x004) : 0, mmu ? cst_rd(mmu, 0x008) : 0, ver);
        if (ctrl & 1) { b2l_diag_record("B2L CAM STREAM: ISPPRE SysMMU translating: not used\n"); return false; }
    }
    /* 4 the PHY: isolation bypass, reset cleared then released [phy], then its configuration */
    if (!(cst_rd(cst_pmu, 0x70C) & 1)) { cst_phy_iso_mine = true; cst_bits(cst_pmu, 0x70C, 0, 1, 1); }
    cst_bits(cst_sysreg, 0x500, 0, 1, 0);
    cst_bits(cst_sysreg, 0x500, 0, 1, 1);
    b2l_diag_record("B2L CAM STREAM: CSIS0 version %x; PHY iso %x reset %x\n", cst_rd(cst_csis, 0), cst_rd(cst_pmu, 0x70C),
        cst_rd(cst_sysreg, 0x500));
    /* 5 CSIS0 [csi]: reset, masks, the PHY, lanes, VC_ONLY, pixel align, the four channels */
    cst_bits(cst_csis, CS_CMN_CTRL, 1, 1, 1);
    if (!cst_wait(cst_csis, CS_CMN_CTRL, 2, 0, 100)) { b2l_diag_record("B2L CAM STREAM: CSIS0 reset does not finish\n"); return false; }
    cst_running = true;                                                /* from here the stop resets the link again */
    cst_wr(cst_csis, CS_INT_MSK0, 0x011FFF1F); cst_wr(cst_csis, CS_INT_MSK1, 0x0000FFF0);
    cst_wr(cst_csis, CS_INT_SRC0, cst_rd(cst_csis, CS_INT_SRC0)); cst_wr(cst_csis, CS_INT_SRC1, cst_rd(cst_csis, CS_INT_SRC1));
    cst_phy_cfg();
    cst_bits(cst_csis, CS_CMN_CTRL, 8, 2, 3);                          /* LANE_NUMBER: CSI_DATA_LANES_4 */
    cst_bits(cst_csis, CS_PHY_CMN_CTRL, 1, 4, 0xF);                    /* ENABLE_DAT */
    cst_bits(cst_csis, CS_CMN_CTRL, 10, 2, 2);                         /* INTERLEAVE_MODE: CSI_MODE_VC_ONLY */
    cst_wr(cst_csis, CS_DEBUG_OPTION, 1);                              /* CSIS_CTRL_PIXEL_ALIGN_MODE */
    static const uint32_t fmt[4] = { 0x2B, 0x2B, 0x3F, 0x3F }, px[4] = { 1, 2, 1, 1 }, wh[4] = { (CST_H << 16) | CST_W, (378u << 16) | CST_W, 0, 0 };
    for (uint32_t ch = 0; ch < 4; ch++) {                              /* VC n -> CH n; PD_MOD3: VC1 quad pixels */
        uint32_t v = cst_rd(cst_csis, CS_CONFIG(ch)) & ~0x3fffu;
        cst_wr(cst_csis, CS_CONFIG(ch), v | (px[ch] << 12) | (fmt[ch] << 2) | ch);
        cst_wr(cst_csis, CS_RESOL(ch), wh[ch]);
    }
    /* 6 VC0's DMA: 2D, legacy, RAW10, no PACK12 (16-bit pixels); the ring in ADDR1-4; its common: OTF, RAW10 */
    cst_bits(cst_wdma, WD_FMT, 0, 7, 0);
    cst_bits(cst_wdma, WD_RESOL, 0, 14, CST_W);
    cst_wr(cst_wdma, WD_FCNTSEQ, 0);
    for (uint32_t i = 0; i < CST_SLOTS; i++) {
        cst_bits(cst_wdma, WD_CTRL, 2 + i, 1, 0);                      /* csi_hw_s_dma_addr: the frame pointer's bit */
        cst_wr(cst_wdma, WD_ADDR(i), (uint32_t)(cst_pa + (uint64_t)i * CST_SLOT));
        cst_wr(cst_wdma, WD_FCNTSEQ, cst_rd(cst_wdma, WD_FCNTSEQ) | (1u << i));
    }
    cst_bits(cst_wdma, WC_OTF_FORMAT, 0, 2, 0);
    cst_bits(cst_wdma, WC_DATA_CTRL, 0, 1, 0);
    cst_wr(cst_wdma, WC_INT_MASK, 0x00F11F00);
    cst_wr(cst_wdma, WC_INT_SRC, cst_rd(cst_wdma, WC_INT_SRC));
    /* 7 DMA0's input: CSIS0 itself [mux]; the DMA top's common setting (csi_hw_s_dma_common_dynamic) */
    cst_found[5] = cst_rd(cst_sysreg, 0x40C);
    cst_wr(cst_sysreg, 0x40C, 0);
    cst_dtop_found[0] = cst_rd(cst_dtop, 0x0); cst_dtop_found[1] = cst_rd(cst_dtop, 0x8);
    cst_dtop_found[2] = cst_rd(cst_dtop, 0xC); cst_dtop_found[3] = cst_rd(cst_dtop, 0x10);
    cst_wr(cst_dtop, 0x0, (cst_dtop_found[0] & ~0xfu) | (1u << 2) | 2u);
    cst_wr(cst_dtop, 0x8, cst_dtop_found[1] | (1u << 1));              /* IP_PROCESSING */
    cst_wr(cst_dtop, 0xC, (cst_dtop_found[2] & ~0x0fff0fffu) | (0x480u << 16) | 0x480u);
    cst_wr(cst_dtop, 0x10, cst_dtop_found[3] & ~0x1fu);
    /* 8 the output on, the link on (csi_hw_enable), the sensor streaming */
    cst_slot_fix = cst_written = cst_checks = 0;
    cst_bits(cst_wdma, WD_CTRL, 0, 2, 3);                              /* ENABLE, UPDT_PTR_EN */
    cst_bits(cst_csis, CS_CMN_CTRL, 16, 4, 0xF);                       /* UPDATE_SHADOW */
    cst_bits(cst_csis, CS_CMN_CTRL, 21, 1, 0);                         /* PHY_SEL: D-PHY */
    cst_bits(cst_csis, CS_PHY_CMN_CTRL, 0, 1, 1);                      /* ENABLE_CLK */
    cst_bits(cst_csis, CS_CMN_CTRL, 20, 1, 0);                         /* QCHANNEL_EN off */
    cst_bits(cst_csis, CS_CMN_CTRL, 0, 1, 1);                          /* CSI_EN */
    if (!cst_put(0x0104, 1, 1) || !cst_put(0x0100, 0x0103, 2) || !cst_put(0x0104, 0, 1)) {
        b2l_diag_record("B2L CAM STREAM: stream on not written\n");
        return false;
    }
    uint8_t fc = 0xff;
    for (unsigned t = 0; t < 150 && (fc = cst_frame_count()) == 0xff; t++) IOSleep(2);
    b2l_diag_record("B2L CAM STREAM: STREAM ON (0x0100 = 0x0103): frame count %x (0xff: not streaming)\n", fc);
    cst_log("started");
    return true;
}
#endif

/* the slot of the next frame end, waited for up to `ms', or -1 (Scion's frame_wait: the pointer, checked against the
 * fill for the ring's first frames) */
static int cst_frame_wait(unsigned ms)
{
    for (unsigned t = 0; t < ms * 2; t++) {
        uint32_t src = cst_rd(cst_wdma, WC_INT_SRC);
        if (src & WC_ERROR) cst_wr(cst_wdma, WC_INT_SRC, WC_ERROR);
        if ((src & (WC_FRM_START0 | WC_FRM_END0)) == WC_FRM_START0) { cst_wr(cst_wdma, WC_INT_SRC, WC_FRM_START0); src = cst_rd(cst_wdma, WC_INT_SRC); }
        if (src & WC_FRM_END0) {
            uint32_t ptr = (cst_rd(cst_wdma, WD_ACT_CTRL) >> 2) & 0x1f, src2 = cst_rd(cst_wdma, WC_INT_SRC);
            if (src2 & WC_FRM_START0) ptr = (ptr + 31) & 0x1f;             /* the pointer has moved on: the one before */
            cst_wr(cst_wdma, WC_INT_SRC, WC_FRM_END0 | (src2 & WC_FRM_START0));
            uint32_t slot = (ptr + cst_slot_fix) % CST_SLOTS;
            if (cst_checks < CST_SLOTS) {
                uint32_t fresh = cst_slot_written() & ~cst_written;
                cst_written |= fresh; cst_checks++;
                if (fresh && !(fresh & (fresh - 1))) {
                    uint32_t truth = (uint32_t)__builtin_ctz(fresh);
                    if (truth != slot) cst_slot_fix = (cst_slot_fix + truth + CST_SLOTS - slot) % CST_SLOTS;
                    slot = truth;
                }
                b2l_diag_record("B2L CAM STREAM: frame end %u: pointer %u, slot %u (fill shows %x new, offset %u)\n", cst_checks,
                    ptr, slot, fresh, cst_slot_fix);
            }
            return (int)slot;
        }
        IODelay(500);
    }
    return -1;
}

/* read(): ENODEV keeps the test pattern (boot-arg off, or the phone not ready yet); otherwise a frame or an error */
/* 0524 on the phone: 24 MB contiguous below 4 GB were not found when Camera opened. Taken at boot (node creation) instead,
 * only with b2l_camstream=1, and kept */
extern "C" void b2l_camstream_reserve(void)
{
    uint32_t v = 1; PE_parse_boot_argn("b2l_camstream", &v, sizeof(v));
    if (!v) return;
    if (cst_ring_get()) b2l_diag_record("B2L CAM STREAM: ring of %u bytes reserved at boot, pa %llx\n", CST_SLOT * CST_SLOTS, cst_pa);
}

extern "C" int b2l_camstream_read(struct uio *uio)
{
    static int on = -1;
    if (on < 0) { uint32_t v = 1; PE_parse_boot_argn("b2l_camstream", &v, sizeof(v)); on = v != 0; }
    if (!on || !b2l_cs_cmgp) return ENODEV;
#ifndef B2L_CAMSENSOR_SETFILES
    static bool said;
    if (!said) { said = true; b2l_diag_record("B2L CAM STREAM: no register tables in this kernel: test pattern\n"); }
    return ENODEV;
#else
    if (!cst_lock) cst_lock = IOLockAlloc();
    if (cst_broken) return EIO;
    IOLockLock(cst_lock);
    if (!cst_running && !cst_start()) { cst_stop("start failed"); cst_broken = true; IOLockUnlock(cst_lock); return EIO; }
    IOLockUnlock(cst_lock);
    int slot = cst_frame_wait(1000);
    if (slot < 0) {
        cst_log("no frame end in a second");
        cst_why();
        IOLockLock(cst_lock); cst_stop("no frames"); cst_broken = true; IOLockUnlock(cst_lock);
        return EIO;
    }
    uint64_t now = mach_absolute_time();
    struct b2l_cam_frame_h {
        char magic[8];
        uint32_t header_bytes, width, height, stride, format, bayer, black;
        uint64_t sequence, time;
        uint32_t exposure_lines, line_ns, gain, gain_unity, gain_max, frame_lines, frame_lines_min, frame_lines_max, margin;
        uint32_t sensor, focus, reserved[5];
    } h;
    bzero(&h, sizeof(h));
    memcpy(h.magic, "RWFRAME1", 8);
    h.header_bytes = sizeof(h); h.width = CST_W; h.height = CST_H; h.stride = CST_STRIDE;
    h.format = 1; h.bayer = 1; h.black = 64; h.sequence = ++cst_seq; h.time = now;   /* [cis] GR_BG */
    h.exposure_lines = cst_lines; h.line_ns = CST_LINE_NS; h.gain = cst_gain; h.gain_unity = 0x20; h.gain_max = 0x200;
    h.frame_lines = cst_flines; h.frame_lines_min = CST_FRAME_LINES; h.frame_lines_max = 0xffff; h.margin = CST_MARGIN;
    h.sensor = b2l_cs_sensors[0].hakios; h.focus = cfo_focus();
    if (uio_resid(uio) < (user_ssize_t)sizeof(h)) return EINVAL;
    int e = uiomove((const char *)&h, sizeof(h), uio);
    if (e || uio_resid(uio) <= 0) return e;                           /* a header-sized buffer learns the size only */
    const uint8_t *src = cst_va + (uint64_t)slot * CST_SLOT;
    FlushPoC_DcacheRegion((vm_offset_t)src, CST_SLOT);                 /* the DMA's bytes, not stale lines */
    if (cst_seq == 1)
        b2l_diag_record("B2L CAM STREAM: first frame, slot %d: %02x %02x %02x %02x %02x %02x %02x %02x (16-bit pixels, [9:0])\n", slot,
            src[0], src[1], src[2], src[3], src[CST_SLOT / 2], src[CST_SLOT / 2 + 1], src[CST_SLOT / 2 + 2], src[CST_SLOT / 2 + 3]);
    // shortcut: no check that the DMA came round to this slot while it was copied (three frames, 100 ms), add one if tearing shows.
    static uint8_t line[CST_STRIDE];
    for (uint32_t y = 0; y < CST_H && uio_resid(uio) > 0 && !e; y++) {
        const uint16_t *p = (const uint16_t *)(src + (uint64_t)y * CST_LINE);
        for (uint32_t x = 0; x < CST_W; x += 4, p += 4) {             /* MIPI RAW10: 4 high bytes, then the 4 low pairs */
            uint8_t *o = line + x / 4 * 5;
            uint16_t a = p[0] & 0x3ff, b = p[1] & 0x3ff, c = p[2] & 0x3ff, d = p[3] & 0x3ff;
            o[0] = (uint8_t)(a >> 2); o[1] = (uint8_t)(b >> 2); o[2] = (uint8_t)(c >> 2); o[3] = (uint8_t)(d >> 2);
            o[4] = (uint8_t)((a & 3) | (b & 3) << 2 | (c & 3) << 4 | (d & 3) << 6);
        }
        user_ssize_t n = uio_resid(uio) < (user_ssize_t)CST_STRIDE ? uio_resid(uio) : (user_ssize_t)CST_STRIDE;
        e = uiomove((const char *)line, (int)n, uio);
    }
    if (cst_seq % 300 == 0) cst_log("every 300th frame");
    return e;
#endif
}

/* write()'s commands: 1 EXPOSURE (a lines, b gain, c frame lines), 4 FOCUS (a 0-1023). ENODEV: not this driver's (test pattern) */
extern "C" int b2l_camstream_command(uint32_t command, uint32_t a, uint32_t b, uint32_t c)
{
    if (!cst_running || !cst_lock) return ENODEV;
    if (command == 1) { IOLockLock(cst_lock); if (cst_running) cst_exposure(a, b, c); IOLockUnlock(cst_lock); }
    if (command == 4) { IOLockLock(cst_lock); if (cst_running) cfo_go(a); IOLockUnlock(cst_lock); }   /* HAKIOS_CAMERA_FOCUS */
    return 0;
}

/* the last close: everything down; the next open may try again */
extern "C" void b2l_camstream_close(void)
{
    if (!cst_lock) return;
    IOLockLock(cst_lock);
    if (cst_running || cst_sensor_steps || cst_domain_mine) cst_stop("last close");
    cst_broken = false;
    IOLockUnlock(cst_lock);
}
#endif /* B2L_CAMSTREAM_H */
