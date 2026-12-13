/*
 * B1L-0521: the Galaxy S10's three rear camera sensors, step 1: each powered up in Samsung's order, its ID read over its
 * own bus, powered down. Off unless boot-arg b2l_camsensor=1 (2: also each sensor's register tables written, no streaming).
 * Included by B2LCPU.cpp after B2LBattery.h (its bit-banged I2C) and B2LAudio.h (CMU_TOP and PERIC1's addresses); run once
 * by the battery thread. Nothing here streams yet: /dev/hakios-camera (b2l_audio_seed.h) still gives its test pattern, and
 * `hakios' below is the number each sensor has there (hakios.camera.h: 1 the wide, 3 the ultra-wide, 4 the telephoto).
 *
 * Sources, all Samsung GPL-2.0 as LineageOS android_kernel_samsung_exynos9820 (lineage-22.2) has them:
 *   [dt]   arch/arm64/boot/dts/exynos/dtbo/exynos9820-beyond1lte_camera.dtsi: the sensors' nodes (gpio_reset, gpio_mclk,
 *          mclk_ch, sensor_i2c_ch, gpio_subcam_sel), their buses (&hsi2c_0 fimc-is-2l4@10, &hsi2c_1 fimc-is-3p9@2D,
 *          &hsi2c_19 fimc-is-3m3@2D: 7-bit addresses, "1 bit right shift" of the node names' 0x20/0x5A/0x2D... ), csi_ch
 *   [cmn]  exynos9820-beyond1lte_common.dtsi: s2mpb03_pmic@56 on &hsi2c_42 (LDO1 VDDD_1.0V_CAM 1.05 V, LDO2 VDDQ_1.1V_CAM,
 *          LDO3 VDDIO_1.8V_CAM, LDO4 VDDD_RET_1.0V_CAM 0.7-1.025 V, LDO5 VDDA_2.4V_CAM, LDO6 VDDA_2.8V_CAM, LDO7
 *          VDD_VM_2.8V_OIS), s2mpb02_pmic@59 on &hsi2c_24 (BUCK2 VDD_EXT_1P3_PB02 1.3 V, LDO3 VDDD_1.05V_SUB, LDO4
 *          VDDD_1.05V_WIDESUB, LDO7 VDDIO_1.8V_SUB, LDO8 VDDIO_1.8V_WIDESUB, LDO11 VDDA_2.8V_SUB, LDO12 VDDAF_2.8V_SUB, LDO14
 *          VDDAF_COMMON_CAM 3.3 V, LDO15 VDDA_2.8V_WIDESUB)
 *   [b03]  drivers/regulator/s2mpb03.c, include/linux/regulator/s2mpb03.h: LDOn_CTRL = 2 + n, bit 7 on, [5:0] the voltage:
 *          LDO1, 2, 4 700 mV + 12.5 mV n; LDO3 700 + 25; LDO5-7 1800 + 25
 *   [b02]  include/linux/mfd/samsung/s2mpb02-regulator.h, drivers/regulator/s2mpb02-regulator.c: LnCTRL = 0x1D + n, bit 7 on,
 *          [6:0] 600 mV + 12.5 mV n (LDO1-5) or 25 mV n (LDO6-18); B2CTRL1 0x0D enable mask 0xC0, B2CTRL2 0x0E 400 mV
 *          + 6.25 mV n; enable times 180 us an LDO, 100 us a buck
 *   [vc]   fimc-is2/vendor/mcd/fimc-is-vendor-config_bss_v01.h (beyond1lte: CONFIG_CAMERA_BSS_V01): USE_BUCK2_REGULATOR_CONTROL
 *   [m2l4] [m3m3] [m3p9]  fimc-is2/sensor/module_framework/modules/fimc-is-device-module-{2l4,3m3,3p9}.c: the power
 *          sequences (SET_PIN's last number is microseconds: setup-fimc-is-module.c usleep_range(delay, delay)) and modes
 *   [mclk] fimc-is2/ischain/fimc-is-v6_0_0/setup-fimc-is-sensor.c: CIS_CLKn at 26 MHz; drivers/soc/samsung/cal-if/
 *          exynos9820/cmucal-sfr.c, cmucal-node.c: CMU_TOP 0x1A240000, MUX_CLKCMU_CIS_CLKn 0x1010 + 4n [0] (0 OSCCLK, 26
 *          MHz), DIV 0x180C + 4n [4:0], GATE 0x2028 + 4n (20 manual, 21 on), DFTMUX_TOP_QCH_CIS_CLKn 0x3008 + 4n (0
 *          enable, 1 clock request); set as Scion's star2 driver does CIS_CLK0 on the 9810 (hakios.exynos_camera_star2.c)
 *   [pin]  drivers/pinctrl/samsung/pinctrl-exynos-arm64.c exynos9820_pin_banks5/6: PERIC0 0x10430000 gpg0 +0x80, gpg2 +0xC0,
 *          gpg4 +0xE0; PERIC1 0x10830000 gpp4 +0x00, gpc0 +0x60, gpc1 +0x80, gpg3 +0xC0. exynos9820-pinctrl.dtsi:
 *          sensor_mclkN_fn function 2, sensor_mclkN_out function 1; hsi2c{0,1,19}_bus pud 0 (the pull-ups are the board's)
 *
 * The buses are bit-banged on their pins (functions 0/1, as B2LBattery.h does the battery's), the first of each pair
 * SCL (as gpp6-0/1 of the torch's bus, which works). Not powered: the OIS (VDD_VM_2.8V_OIS, VDDD_1.8V_OIS, ois_rst),
 * which Samsung's NORMAL sequences add under CONFIG_OIS_USE; the lens motors are powered only as the sequences' VDDAF
 * rails, never addressed. A rail found on is left as found (another user); found on at another voltage, the sensor is
 * skipped. Every write is read back; only what this run switched on is switched off.
 */
#ifndef B2L_CAMSENSOR_H
#define B2L_CAMSENSOR_H
#if __has_include("b2l_camsensor_setfiles.h")
#include "b2l_camsensor_setfiles.h"     /* tools/host/mk-camsensor-setfiles.py: Samsung's tables, never committed */
#elif __has_include("generated/b2l_camsensor_setfiles.h")
#include "generated/b2l_camsensor_setfiles.h"  /* where tools/srctree.py assemble puts drivers/camera/generated/ */
#endif

enum { CS_B03, CS_B02, CS_BUCK2, CS_RESET, CS_SEL, CS_MCLK };
struct b2l_cs_step { uint8_t kind, reg, value; uint16_t us; };
#define B2L_CS_B03(n, v, us)  { CS_B03, (uint8_t)(2 + (n)), (v), (us) }       /* S2MPB03 LDOn, CTRL value */
#define B2L_CS_B02(n, v, us)  { CS_B02, (uint8_t)(0x1D + (n)), (v), (us) }    /* S2MPB02 LDOn */

/* S5K2L4, the wide camera ([m2l4] NORMAL ON 270-301, OFF 328-364; OIS lines left out) */
static const struct b2l_cs_step b2l_cs_2l4_on[] = {
    { CS_RESET, 0, 0, 0 },          /* sen_rst low */
    B2L_CS_B03(4, 0x9a, 1),         /* VDDD_RET_1.0V_CAM, SET_PIN_VOLTAGE 1025000: (1025 - 700) / 12.5 = 26 */
    B2L_CS_B03(6, 0xa8, 0),         /* VDDA_2.8V_CAM: (2800 - 1800) / 25 = 40 */
    B2L_CS_B03(5, 0x98, 1),         /* VDDA_2.4V_CAM: 24 */
    B2L_CS_B03(1, 0x9c, 1),         /* VDDD_1.0V_CAM, 1.05 V [cmn]: 28 */
    B2L_CS_B02(14, 0xec, 1),        /* VDDAF_COMMON_CAM 3.3 V: (3300 - 600) / 25 = 108 */
    B2L_CS_B03(3, 0xac, 1),         /* VDDIO_1.8V_CAM: (1800 - 700) / 25 = 44 */
    B2L_CS_B03(2, 0xa0, 1000),      /* VDDQ_1.1V_CAM: 32 */
    { CS_MCLK, 0, 1, 1500 },        /* on_i2c, pin 2 (sensor_mclk0_fn), MCLK */
    { CS_RESET, 0, 1, 3000 },       /* sen_rst high */
};
static const struct b2l_cs_step b2l_cs_2l4_off[] = {
    B2L_CS_B02(14, 0, 10), B2L_CS_B03(2, 0, 1), B2L_CS_B03(1, 0, 10), B2L_CS_B03(6, 0, 0), B2L_CS_B03(5, 0, 0),
    { CS_MCLK, 0, 0, 0 }, { CS_RESET, 0, 0, 10 }, B2L_CS_B03(4, 0, 100), B2L_CS_B03(3, 0, 10),
};
/* S5K3M3, the telephoto ([m3m3] 189-227, OFF 234-280; reset low first: its setpin, 146-152) */
static const struct b2l_cs_step b2l_cs_3m3_on[] = {
    { CS_RESET, 0, 0, 0 },
    { CS_BUCK2, 0, 0x90, 0 },       /* VDD_EXT_1P3_PB02 [vc]: (1300 - 400) / 6.25 = 144 */
    { CS_SEL, 0, 1, 2000 },         /* gpio_subcam_sel high (gpg4-3) */
    B2L_CS_B02(11, 0xd8, 0),        /* VDDA_2.8V_SUB: 88 */
    B2L_CS_B02(3, 0xa4, 0),         /* VDDD_1.05V_SUB: (1050 - 600) / 12.5 = 36 */
    B2L_CS_B02(12, 0xd8, 2000),     /* VDDAF_2.8V_SUB */
    B2L_CS_B03(3, 0xac, 100),       /* VDDIO_1.8V_CAM */
    B2L_CS_B02(7, 0xb0, 100),       /* VDDIO_1.8V_SUB: 48 (power_seq_id 0: no FRONTSUB) */
    { CS_MCLK, 0, 1, 10 },          /* on_i2c 10, pin 2, MCLK 0 */
    { CS_RESET, 0, 1, 8000 },
};
static const struct b2l_cs_step b2l_cs_3m3_off[] = {
    { CS_SEL, 0, 0, 9 }, { CS_RESET, 0, 0, 0 }, B2L_CS_B02(12, 0, 9), B2L_CS_B03(3, 0, 0), B2L_CS_B02(7, 0, 0),
    B2L_CS_B02(11, 0, 0), B2L_CS_B02(3, 0, 0), { CS_MCLK, 0, 0, 0 }, { CS_BUCK2, 0, 0, 0 },
};
/* S5K3P9, the ultra-wide ([m3p9] 215-234, OFF 236-258; no gpio_subcam_sel in its node, power_seq_id 0) */
static const struct b2l_cs_step b2l_cs_3p9_on[] = {
    { CS_BUCK2, 0, 0x90, 0 },
    { CS_RESET, 0, 0, 0 },
    B2L_CS_B02(15, 0xd8, 0),        /* VDDA_2.8V_WIDESUB */
    B2L_CS_B02(4, 0xa4, 0),         /* VDDD_1.05V_WIDESUB */
    B2L_CS_B02(8, 0xb0, 10),        /* VDDIO_1.8V_WIDESUB; on_i2c 10 */
    { CS_RESET, 0, 1, 0 },          /* sen_rst high before MCLK, as Samsung has it */
    { CS_MCLK, 0, 1, 1100 },
};
static const struct b2l_cs_step b2l_cs_3p9_off[] = {
    { CS_RESET, 0, 0, 0 }, B2L_CS_B02(8, 0, 0), B2L_CS_B02(4, 0, 0), B2L_CS_B02(15, 0, 0), { CS_MCLK, 0, 0, 0 },
    { CS_BUCK2, 0, 0, 0 },
};

struct b2l_cs_sensor {
    const char *name;
    unsigned hakios, fimc, id, addr;
    uint32_t bus_off; unsigned scl, sda;            /* PERIC1 bank, its pins */
    bool reset_p1; uint32_t reset_off; unsigned reset_pin;
    unsigned mclk;                                  /* CIS_CLKn, out on gpc1-(4 + n) */
    unsigned csis, lanes, mbps, width, height, fps; /* [dt] fimc_is_sensorN csi_ch; [m*] the mode below */
    const struct b2l_cs_step *on, *off; unsigned non, noff;
#ifdef B2L_CAMSENSOR_SETFILES
    const uint32_t *tab[3]; unsigned tabn[3];       /* written in this order: [TnP,] Global, the mode */
#endif
};
#define B2L_CS_N(a) (unsigned)(sizeof(a) / sizeof((a)[0]))
#ifdef B2L_CAMSENSOR_SETFILES
#define B2L_CS_TAB3(a, b, c) , { a, b, c }, { B2L_CS_N(a), B2L_CS_N(b), B2L_CS_N(c) }
#define B2L_CS_TAB2(b, c) , { b, c, nullptr }, { B2L_CS_N(b), B2L_CS_N(c), 0 }
#else
#define B2L_CS_TAB3(a, b, c)
#define B2L_CS_TAB2(b, c)
#endif
static const struct b2l_cs_sensor b2l_cs_sensors[] = {
    { "S5K2L4", 1, 0, 37, 0x10, 0x60, 0, 1, false, 0xC0, 6, 0, 0, 4, 1352, 2016, 1512, 30,
      b2l_cs_2l4_on, b2l_cs_2l4_off, B2L_CS_N(b2l_cs_2l4_on), B2L_CS_N(b2l_cs_2l4_off)
      B2L_CS_TAB3(b2l_cs_2l4_tnp, b2l_cs_2l4_global, b2l_cs_2l4_mode) },
    { "S5K3M3", 4, 2, 33, 0x2D, 0x00, 6, 7, true, 0xC0, 0, 0, 2, 4, 1196, 2016, 1512, 30,
      b2l_cs_3m3_on, b2l_cs_3m3_off, B2L_CS_N(b2l_cs_3m3_on), B2L_CS_N(b2l_cs_3m3_off)
      B2L_CS_TAB2(b2l_cs_3m3_global, b2l_cs_3m3_mode) },
    { "S5K3P9", 3, 4, 40, 0x2D, 0x60, 2, 3, false, 0x80, 3, 3, 1, 4, 2054, 2304, 1728, 60,
      b2l_cs_3p9_on, b2l_cs_3p9_off, B2L_CS_N(b2l_cs_3p9_on), B2L_CS_N(b2l_cs_3p9_off)
      B2L_CS_TAB2(b2l_cs_3p9_global, b2l_cs_3p9_mode) },
};

static volatile uint8_t *b2l_cs_p0, *b2l_cs_p1, *b2l_cs_top;
static struct b2l_batt_bus b2l_cs_pmic[2];          /* 0: S2MPB03 0x56, 1: S2MPB02 0x59 */
static uint8_t b2l_cs_found[2][0x30];
static uint64_t b2l_cs_mine[2];                     /* a bit a register: this run switched it on */
static uint8_t b2l_cs_b2found[2];                   /* B2CTRL1, B2CTRL2 as found */
static bool b2l_cs_b2mine;
static uint32_t b2l_cs_clk[4];                      /* the CIS_CLK's mux, divider, gate, Q-channel as found */

/* STOP, as b2l_i2c_write ends a message; the pins given back unless the bus is stuck */
static int b2l_cs_stop(struct b2l_batt_bus *b, bool ok)
{
    if (!b->stuck) {
        b2l_batt_mode(b, 1, 1);
        b2l_batt_scl_rel(b);
        b2l_batt_mode(b, 1, 0);
        if (!b2l_batt_high(b, 1)) b->stuck = true;
    }
    if (b->stuck) {
        b2l_batt_mode(b, 1, 0);
        b2l_batt_mode(b, 0, 0);
        return BATT_STUCK;
    }
    b2l_batt_end(b);
    return ok ? BATT_OK : BATT_NACK;
}
/* one message: nw bytes written, then (repeated START) nr read */
static int b2l_cs_xfer(struct b2l_batt_bus *b, uint8_t addr, const uint8_t *w, unsigned nw, uint8_t *r, unsigned nr)
{
    if (!b2l_batt_begin(b)) return BATT_STUCK;
    bool ok = b2l_batt_start(b) && b2l_batt_put(b, (uint8_t)(addr << 1));
    for (unsigned i = 0; ok && i < nw; ++i) ok = b2l_batt_put(b, w[i]);
    if (ok && nr) ok = b2l_batt_start(b) && b2l_batt_put(b, (uint8_t)((addr << 1) | 1));
    for (unsigned i = 0; ok && i < nr; ++i) { r[i] = b2l_batt_get(b, i + 1 < nr); ok = !b->stuck; }
    return b2l_cs_stop(b, ok);
}
static const char *b2l_cs_err(int e) { return e == BATT_STUCK ? "bus held" : "no ack"; }

static int b2l_cs_pmic_io(unsigned chip, uint8_t reg, const uint8_t *val, uint8_t *out)
{
    IOLock *l = chip ? b2l_torch_lock : nullptr;     /* the S2MPB02 is the torch's too */
    if (l) IOLockLock(l);
    uint8_t w[2] = { reg, val ? *val : (uint8_t)0 };
    int e = b2l_cs_xfer(&b2l_cs_pmic[chip], chip ? 0x59 : 0x56, w, val ? 2 : 1, out, val ? 0 : 1);
    if (l) IOLockUnlock(l);
    return e;
}
static bool b2l_cs_pmic_put(const char *who, unsigned chip, uint8_t reg, uint8_t v)
{
    uint8_t back = 0;
    int e = b2l_cs_pmic_io(chip, reg, &v, nullptr);
    if (e == BATT_OK) e = b2l_cs_pmic_io(chip, reg, nullptr, &back);
    if (e == BATT_OK && back == v) return true;
    b2l_diag_record("B2L CAM SENSOR: %s: %s reg %02x wrote %02x read %02x (%s)\n", who, chip ? "S2MPB02" : "S2MPB03", reg, v,
        back, e == BATT_OK ? "differs" : b2l_cs_err(e));
    return false;
}

static void b2l_cs_pin(volatile uint8_t *bank, uint32_t off, unsigned pin, unsigned fn, int level)
{
    if (level >= 0) b2l_batt_wr(bank, off + 4, (b2l_batt_rd(bank, off + 4) & ~(1u << pin)) | ((unsigned)level << pin));
    b2l_batt_wr(bank, off, (b2l_batt_rd(bank, off) & ~(0xfu << (4 * pin))) | (fn << (4 * pin)));
}
static void b2l_cs_wait(unsigned us) { if (us >= 1000) IOSleep((us + 999) / 1000); else if (us) IODelay(us); }

static void b2l_cs_clock(unsigned ch, bool on)
{
    uint32_t r[4] = { 0x1010 + 4 * ch, 0x180C + 4 * ch, 0x2028 + 4 * ch, 0x3008 + 4 * ch };   /* mux, div, gate, qch */
    if (on) {
        for (unsigned i = 0; i < 4; ++i) b2l_cs_clk[i] = b2l_batt_rd(b2l_cs_top, r[i]);
        b2l_batt_wr(b2l_cs_top, r[0], b2l_cs_clk[0] & ~1u);                     /* OSCCLK, 26 MHz */
        b2l_batt_wr(b2l_cs_top, r[1], b2l_cs_clk[1] & ~0x1fu);                  /* undivided */
        b2l_batt_wr(b2l_cs_top, r[3], b2l_cs_clk[3] | 3u);
        b2l_batt_wr(b2l_cs_top, r[2], b2l_cs_clk[2] | (1u << 20) | (1u << 21));
        b2l_diag_record("B2L CAM SENSOR: CIS_CLK%u mux %x div %x gate %x qch %x -> %x %x %x %x\n", ch, b2l_cs_clk[0],
            b2l_cs_clk[1], b2l_cs_clk[2], b2l_cs_clk[3], b2l_batt_rd(b2l_cs_top, r[0]), b2l_batt_rd(b2l_cs_top, r[1]),
            b2l_batt_rd(b2l_cs_top, r[2]), b2l_batt_rd(b2l_cs_top, r[3]));
    } else {
        static const unsigned order[4] = { 2, 3, 1, 0 };                        /* gate, Q-channel, divider, mux */
        for (unsigned k = 0; k < 4; ++k) b2l_batt_wr(b2l_cs_top, r[order[k]], b2l_cs_clk[order[k]]);
    }
}

/* one step; false stops the power-up (the caller then runs the power-down) */
static bool b2l_cs_do(const struct b2l_cs_sensor *s, const struct b2l_cs_step *t, bool up)
{
    switch (t->kind) {
    case CS_B03: case CS_B02: {
        unsigned chip = t->kind == CS_B02, bit = t->reg & 63;
        uint8_t vmask = chip ? 0x7f : 0x3f;
        if (!up) {
            if ((b2l_cs_mine[chip] >> bit) & 1) {
                if (!b2l_cs_pmic_put(s->name, chip, t->reg, b2l_cs_found[chip][t->reg])) return false;
                b2l_cs_mine[chip] &= ~(1ull << bit);
            }
            break;
        }
        uint8_t f = 0;
        int e = b2l_cs_pmic_io(chip, t->reg, nullptr, &f);
        if (e != BATT_OK) {
            b2l_diag_record("B2L CAM SENSOR: %s: %s reg %02x not read (%s)\n", s->name, chip ? "S2MPB02" : "S2MPB03", t->reg, b2l_cs_err(e));
            return false;
        }
        if (f & 0x80) {
            if ((f & vmask) != (t->value & vmask)) {
                b2l_diag_record("B2L CAM SENSOR: %s: %s reg %02x on at another voltage (%02x, Samsung's %02x): skipped\n",
                    s->name, chip ? "S2MPB02" : "S2MPB03", t->reg, f, t->value);
                return false;
            }
            break;                                      /* someone else's: left on */
        }
        b2l_cs_found[chip][t->reg] = f;
        b2l_cs_mine[chip] |= 1ull << bit;
        if (!b2l_cs_pmic_put(s->name, chip, t->reg, t->value)) return false;
        break;
    }
    case CS_BUCK2:
        if (!up) {
            if (b2l_cs_b2mine && b2l_cs_pmic_put(s->name, 1, 0x0D, b2l_cs_b2found[0])) {
                b2l_cs_b2mine = false;
                b2l_cs_pmic_put(s->name, 1, 0x0E, b2l_cs_b2found[1]);
            }
            break;
        }
        if (b2l_cs_pmic_io(1, 0x0D, nullptr, &b2l_cs_b2found[0]) || b2l_cs_pmic_io(1, 0x0E, nullptr, &b2l_cs_b2found[1])) {
            b2l_diag_record("B2L CAM SENSOR: %s: S2MPB02 BUCK2 not read\n", s->name);
            return false;
        }
        if ((b2l_cs_b2found[0] & 0xc0) == 0xc0) {
            if (b2l_cs_b2found[1] == t->value) break;
            b2l_diag_record("B2L CAM SENSOR: %s: BUCK2 on at %02x: skipped\n", s->name, b2l_cs_b2found[1]);
            return false;
        }
        b2l_cs_b2mine = true;
        if (!b2l_cs_pmic_put(s->name, 1, 0x0E, t->value) || !b2l_cs_pmic_put(s->name, 1, 0x0D, b2l_cs_b2found[0] | 0xc0)) return false;
        b2l_cs_wait(100);                               /* [b02] a buck's enable time */
        break;
    case CS_RESET:
        b2l_cs_pin(s->reset_p1 ? b2l_cs_p1 : b2l_cs_p0, s->reset_off, s->reset_pin, 1, t->value);
        break;
    case CS_SEL:
        b2l_cs_pin(b2l_cs_p0, 0xE0, 3, 1, t->value);    /* gpg4-3 */
        break;
    case CS_MCLK:
        if (t->value) { b2l_cs_pin(b2l_cs_p1, 0x80, 4 + s->mclk, 2, -1); b2l_cs_clock(s->mclk, true); }
        else { b2l_cs_clock(s->mclk, false); b2l_cs_pin(b2l_cs_p1, 0x80, 4 + s->mclk, 1, 0); }
        break;
    }
    if ((t->kind == CS_B03 || t->kind == CS_B02) && up) b2l_cs_wait(t->kind == CS_B02 ? 180 : 150);   /* [b02] [b03] */
    b2l_cs_wait(t->us);
    return true;
}

static int b2l_cs_read(struct b2l_batt_bus *b, unsigned addr, uint16_t reg, uint8_t *out, unsigned n)
{
    uint8_t w[2] = { (uint8_t)(reg >> 8), (uint8_t)reg };
    return b2l_cs_xfer(b, (uint8_t)addr, w, 2, out, n);
}

#ifdef B2L_CAMSENSOR_SETFILES
/* Samsung's table: {reg, value, 1 or 2 bytes}, bursts {0xF0000001, reg, _} {0xF0000002, word, _}..., {0xF0000003, us, _}
 * (fimc-is-cis.c sensor_cis_set_registers, 3 ms first) */
static int b2l_cs_table(struct b2l_batt_bus *b, unsigned addr, const uint32_t *t, unsigned n, unsigned *at)
{
    IOSleep(3);
    for (unsigned i = 0; i + 2 < n; i += 3) {
        int e = BATT_OK;
        *at = i / 3;
        if (t[i] == 0xF0000003u) { b2l_cs_wait(t[i + 1]); continue; }
        if (t[i] == 0xF0000002u) return BATT_NACK;      /* data with no address: not in these tables (the script checks) */
        if (t[i] == 0xF0000001u) {
            if (!b2l_batt_begin(b)) return BATT_STUCK;
            bool ok = b2l_batt_start(b) && b2l_batt_put(b, (uint8_t)(addr << 1)) && b2l_batt_put(b, (uint8_t)(t[i + 1] >> 8)) &&
                b2l_batt_put(b, (uint8_t)t[i + 1]);
            for (; i + 5 < n && t[i + 3] == 0xF0000002u; i += 3)
                ok = ok && b2l_batt_put(b, (uint8_t)(t[i + 4] >> 8)) && b2l_batt_put(b, (uint8_t)t[i + 4]);
            e = b2l_cs_stop(b, ok);
        } else {
            uint8_t w[4] = { (uint8_t)(t[i] >> 8), (uint8_t)t[i], (uint8_t)(t[i + 1] >> (t[i + 2] == 2 ? 8 : 0)), (uint8_t)t[i + 1] };
            e = b2l_cs_xfer(b, (uint8_t)addr, w, 2 + t[i + 2], nullptr, 0);
        }
        if (e != BATT_OK) return e;
    }
    return BATT_OK;
}
/* the last 16-bit value a table gives reg, ~0u if none */
static uint32_t b2l_cs_table_value(const uint32_t *t, unsigned n, uint32_t reg)
{
    uint32_t v = ~0u;
    for (unsigned i = 0; i + 2 < n; i += 3) if (t[i] == reg && t[i + 2] == 2) v = t[i + 1];
    return v;
}
#endif

static void b2l_cs_bus(const struct b2l_cs_sensor *s, struct b2l_batt_bus *bus)
{
    *bus = {};
    bus->pins = b2l_cs_p1; bus->off[0] = bus->off[1] = s->bus_off; bus->pin[0] = s->scl; bus->pin[1] = s->sda;
}
/* Samsung's power-up; the number of steps taken (all of them: up) */
static unsigned b2l_cs_up(const struct b2l_cs_sensor *s)
{
    b2l_cs_mine[0] = b2l_cs_mine[1] = 0; b2l_cs_b2mine = false;
    unsigned done = 0;
    while (done < s->non && b2l_cs_do(s, &s->on[done], true)) ++done;
    return done;
}
static void b2l_cs_down(const struct b2l_cs_sensor *s, unsigned done)
{
    bool clean = true;
    for (unsigned i = 0; i < s->noff; ++i) clean = b2l_cs_do(s, &s->off[i], false) && clean;
    b2l_diag_record("B2L CAM SENSOR: %s powered down (%u of %u steps up)%s\n", s->name, done, s->non,
        clean && !b2l_cs_mine[0] && !b2l_cs_mine[1] && !b2l_cs_b2mine ? "" : ", A RAIL MAY BE LEFT ON");
}

static void b2l_cs_one(const struct b2l_cs_sensor *s, unsigned level)
{
    struct b2l_batt_bus bus;
    b2l_cs_bus(s, &bus);
    unsigned done = b2l_cs_up(s);
    if (done == s->non) {
        uint8_t id[2] = { 0 }, rev[2] = { 0 }, fc = 0;
        int e = b2l_cs_read(&bus, s->addr, 0x0000, id, 2);
        if (e != BATT_OK) { IOSleep(20); e = b2l_cs_read(&bus, s->addr, 0x0000, id, 2); }
        if (e == BATT_OK) e = b2l_cs_read(&bus, s->addr, 0x0002, rev, 2);
        if (e == BATT_OK) e = b2l_cs_read(&bus, s->addr, 0x0005, &fc, 1);
        if (e != BATT_OK)
            b2l_diag_record("B2L CAM SENSOR: %s id NOT read at 0x%02x (%s); bus con=%x dat=%x\n", s->name, s->addr, b2l_cs_err(e),
                b2l_batt_rd(b2l_cs_p1, s->bus_off), b2l_batt_rd(b2l_cs_p1, s->bus_off + 4));
        else
            b2l_diag_record("B2L CAM SENSOR: %s id=%02x%02x rev=%02x%02x frame_count=%02x (hakios sensor %u, fimc %u, Samsung id %u)\n",
                s->name, id[0], id[1], rev[0], rev[1], fc, s->hakios, s->fimc, s->id);
#ifdef B2L_CAMSENSOR_SETFILES
        for (unsigned k = 0; e == BATT_OK && level >= 2 && k < 3 && s->tab[k]; ++k) {
            unsigned at = 0;
            e = b2l_cs_table(&bus, s->addr, s->tab[k], s->tabn[k], &at);
            b2l_diag_record("B2L CAM SENSOR: %s table %u (%u entries) %s at entry %u\n", s->name, k, s->tabn[k] / 3,
                e == BATT_OK ? "written" : b2l_cs_err(e), e == BATT_OK ? s->tabn[k] / 3 : at);
        }
        if (e == BATT_OK && level >= 2) {
            const uint32_t *m = s->tab[s->tab[2] ? 2 : 1]; unsigned mn = s->tabn[s->tab[2] ? 2 : 1];
            uint8_t fl[2] = { 0 }, ll[2] = { 0 };
            b2l_cs_read(&bus, s->addr, 0x0340, fl, 2);
            b2l_cs_read(&bus, s->addr, 0x0342, ll, 2);
            b2l_diag_record("B2L CAM SENSOR: %s mode %ux%u@%u: frame_length %02x%02x (table %x), line_length %02x%02x (table %x); "
                "CSIS%u, %u lanes, %u Mb/s; not streaming\n", s->name, s->width, s->height, s->fps, fl[0], fl[1],
                b2l_cs_table_value(m, mn, 0x0340), ll[0], ll[1], b2l_cs_table_value(m, mn, 0x0342), s->csis, s->lanes, s->mbps);
        }
#else
        if (level >= 2) b2l_diag_record("B2L CAM SENSOR: no register tables in this kernel (tools/host/mk-camsensor-setfiles.py)\n");
#endif
    }
    b2l_cs_down(s, done);
}

/* the pins' and the CIS clocks' pages mapped, the two PMICs' buses set up (once; false: not usable) */
static volatile uint8_t *b2l_cs_cmgp;               /* the ALIVE pins page the battery thread hands over */
static bool b2l_cs_setup(void)
{
    static int state;                               /* 0 not tried, 1 ready, -1 refused */
    if (state) return state > 0;
    if (!b2l_cs_cmgp) return false;                 /* the battery thread has not run yet: ask again later */
    state = -1;
    b2l_cs_p0 = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_PERIC0_PA, 0x1000);
    b2l_cs_p1 = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_PERIC1_PA, 0x1000);
    b2l_cs_top = (volatile uint8_t *)ml_io_map(B2L_AUD_CMU_TOP_PA, 0x4000);
    volatile uint8_t *cmu = (volatile uint8_t *)ml_io_map(B2L_AUD_CMU_PERIC1_PA, 0x4000);
    if (!b2l_cs_p0 || !b2l_cs_p1 || !b2l_cs_top || !cmu) { b2l_diag_record("B2L CAM SENSOR: map failed\n"); return false; }
    /* the PERIC1 pins only with their clocks open (b2l_torch_vib_probe) */
    if (!b2l_aud_gate_open(b2l_batt_rd(b2l_cs_top, B2L_AUD_TOP_PERIC1_BUS)) || !b2l_aud_gate_open(b2l_batt_rd(cmu, B2L_AUD_P1_GPIO_PCLK)) ||
        !b2l_aud_qch_open(b2l_batt_rd(cmu, B2L_AUD_P1_GPIO_QCH))) {
        b2l_diag_record("B2L CAM SENSOR: peric1 gpio gated, nothing done\n");
        return false;
    }
    /* S2MPB03 on gpm6-0/gpm7-0 (b2l_campmic_probe), S2MPB02 on gpp6-0/1 (b2l_torch_vib_probe) */
    b2l_cs_pmic[0].pins = b2l_cs_cmgp; b2l_cs_pmic[0].off[0] = 0xC0; b2l_cs_pmic[0].off[1] = 0xE0;
    b2l_cs_pmic[1].pins = b2l_cs_p1; b2l_cs_pmic[1].off[0] = b2l_cs_pmic[1].off[1] = 0x40; b2l_cs_pmic[1].pin[1] = 1;
    state = 1;
    return true;
}

/* boot-arg b2l_camsensor: 0 (default) nothing; 1 each sensor up, its ID, down; 2 also its tables written */
static void b2l_camsensor_probe(volatile uint8_t *cmgp)
{
    uint32_t level = 0;
    b2l_cs_cmgp = cmgp;                             /* B2LCamStream.h powers the wide one later, on demand */
    PE_parse_boot_argn("b2l_camsensor", &level, sizeof(level));
    if (!level || !b2l_cs_setup()) return;
    b2l_diag_record("B2L CAM SENSOR: level %u, %s\n", level,
#ifdef B2L_CAMSENSOR_SETFILES
        "with register tables"
#else
        "without register tables"
#endif
    );
    for (unsigned i = 0; i < B2L_CS_N(b2l_cs_sensors); ++i) b2l_cs_one(&b2l_cs_sensors[i], level);
}
#endif /* B2L_CAMSENSOR_H */
