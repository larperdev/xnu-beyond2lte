/* SPDX-License-Identifier: BSD-2-Clause
 * B2L microphone, step by step (B1L-0496). The S10's microphones go through the Cirrus CS47L93 codec, wired as on the
 * S9 of Scion-Project/hackios-xnu-kernel (drivers/audio/codec/hakios.cs47l93.c): DMIC1 on IN3L, MICBIAS1A, AIF1 to
 * ABOX's UAIF0. Facts, each from Samsung's exynos9820 kernel (LineageOS android_kernel_samsung_exynos9820) or the
 * board's device tree (ref-dts/exynos9820-beyond1lte_eur_open_26.dts):
 *   - codec on spi@10470000 (SPI2). Pins (exynos9820.dts spi2-bus, board spi2-cs-func): gpp0-4..6 function 2, CS gpp0-7.
 *     Which of 4..6 is clock, out and in: INFERRED from the USI order (RXD_SPICLK, TXD_SPIDO, RTSn_SPIDI, CTSn_SPICS).
 *   - gpp0 and gpg1 are banks 0x000 and 0x0A0 of PERIC0's pin controller (pinctrl-exynos-arm64.c, banks5).
 *   - reset gpg1-0, released high (reset-gpios flags 0; madera-core.c sets it to 1 to release).
 *   - DCVDD and CPVDD2: LDO18M of the S2MPS19, "vdd_codec_1p2", 1.2 V, not always on. L18CTRL 0x57 in the PMIC block,
 *     enable [7:6] = 3, voltage [5:0] in range 3 (700 mV + 12.5 mV a step: 1.2 V is 40) (s2mps19-regulator.h/.c).
 *   - SPI register format (cs47l92-tables.c cs47l92_16bit_spi_regmap): 32-bit address, big endian, read flag in its top
 *     bit (regmap's default for SPI), 16 bits of padding, 16-bit value. Register 0 is the ID, 0x6371 for the
 *     CS47L92/93 (madera-core.c).
 *
 * Boot-arg b2l_mic=N (default 5):
 *   0  nothing.
 *   1  reads only: the pins, the reset and LDO18M as S-Boot leaves them.
 *   2  LDO18M on if it is off, the pins to GPIO, the reset released, register 0 read over SPI. Then every write is
 *      undone in reverse order: reset held, pins and LDO18M as they were found.
 *   3  2, kept: the codec's clocks. MCLK1 is the SoC's CLKOUT0 (PMU + 0xA00, SEL [13:8] 1 the 26 MHz TCXO, bit 0 clear
 *      to enable: Samsung's cal-if clkout_exynos9820.c, the same as the S9), FLL1 to 49.152 MHz, SYSCLK 98.304 MHz, 48 kHz.
 *   4  3, and the main microphone: MICVDD 3.0 V, MICBIAS1 1.8 V and its switch 1A, IN3L (digital, DMIC1) on.
 *   5  4, and AIF1 a slave I2S of 2 x 16 bits at 48 kHz sending IN3L on both slots (ABOX's UAIF0 must clock it).
 * Steps 3-5 are Scion-Project/hackios-xnu-kernel's drivers/audio/codec/hakios.cs47l93.c (steps 4-6 there) on our SPI.
 * Still to come: UAIF0 and WDMA1 in ABOX, /dev/hakios-mic.
 */
#ifndef B2L_MIC_H
#define B2L_MIC_H

extern "C" int b2l_pmic_rw(uint32_t type, uint32_t reg, uint32_t func, uint8_t *v);

#define B2L_MIC_GPP0        0x000u
#define B2L_MIC_GPG1        0x0a0u
#define B2L_MIC_CLK         4u
#define B2L_MIC_MOSI        5u
#define B2L_MIC_MISO        6u
#define B2L_MIC_CS          7u
#define B2L_MIC_PMIC_TYPE   1u
#define B2L_MIC_L18CTRL     0x57u
#define B2L_MIC_L18_ON      0xc0u
#define B2L_MIC_L18_1V2     40u
#define B2L_MIC_ID          0x6371u

struct b2l_mic_spi { volatile uint8_t *p0; uint32_t dat; };

static void b2l_mic_pin(struct b2l_mic_spi *s, unsigned pin, bool high)
{
    s->dat = high ? s->dat | (1u << pin) : s->dat & ~(1u << pin);
    b2l_aud_wr(s->p0, B2L_MIC_GPP0 + 4, s->dat);
    IODelay(1);
}

/* SPI mode 0, most significant bit first: out on the falling edge, in on the rising one */
static uint8_t b2l_mic_byte(struct b2l_mic_spi *s, uint8_t out)
{
    uint8_t in = 0;
    for (int b = 7; b >= 0; b--) {
        b2l_mic_pin(s, B2L_MIC_MOSI, (out >> b) & 1);
        b2l_mic_pin(s, B2L_MIC_CLK, true);
        in = (uint8_t)(in << 1 | ((b2l_aud_rd(s->p0, B2L_MIC_GPP0 + 4) >> B2L_MIC_MISO) & 1));
        b2l_mic_pin(s, B2L_MIC_CLK, false);
    }
    return in;
}

static uint16_t b2l_mic_read(struct b2l_mic_spi *s, uint32_t reg)
{
    uint32_t a = reg | 0x80000000u;
    b2l_mic_pin(s, B2L_MIC_CS, false);
    for (int i = 3; i >= 0; i--) b2l_mic_byte(s, (uint8_t)(a >> (8 * i)));
    b2l_mic_byte(s, 0); b2l_mic_byte(s, 0);
    uint16_t v = (uint16_t)(b2l_mic_byte(s, 0) << 8);
    v |= b2l_mic_byte(s, 0);
    b2l_mic_pin(s, B2L_MIC_CS, true);
    return v;
}

static void b2l_mic_write(struct b2l_mic_spi *s, uint32_t reg, uint16_t v)
{
    b2l_mic_pin(s, B2L_MIC_CS, false);
    for (int i = 3; i >= 0; i--) b2l_mic_byte(s, (uint8_t)(reg >> (8 * i)));
    b2l_mic_byte(s, 0); b2l_mic_byte(s, 0);
    b2l_mic_byte(s, (uint8_t)(v >> 8)); b2l_mic_byte(s, (uint8_t)v);
    b2l_mic_pin(s, B2L_MIC_CS, true);
}

/* read, change the bits of mask, write, read back: false if the bits did not take */
static bool b2l_mic_set(struct b2l_mic_spi *s, unsigned step, const char *what, uint32_t reg, uint16_t mask, uint16_t value)
{
    uint16_t was = b2l_mic_read(s, reg);
    b2l_mic_write(s, reg, (uint16_t)((was & ~mask) | (value & mask)));
    uint16_t back = b2l_mic_read(s, reg);
    bool ok = (back & mask) == (value & mask);
    b2l_diag_record("B2L MIC: %u: %s (%04x): %04x -> %04x%s\n", step, what, reg, was, back, ok ? "" : " (NOT taken)");
    return ok;
}

#define B2L_MIC_PMU_CLKOUT0 0x0a00u
#define B2L_MIC_SYSCLK_1    0x0101u
#define B2L_MIC_RATE_1      0x0102u
#define B2L_MIC_FLL1        0x0170u
#define B2L_MIC_IRQ1_RAW_2  0x1881u

static uint32_t b2l_mic_gcd(uint32_t a, uint32_t b) { while (b) { uint32_t t = a % b; a = b; b = t; } return a; }

/* FLL1 (a Cirrus FLLHJ) from fin to SYSCLK / 2, as madera.c's madera_fllhj_apply/_enable and Scion's fll1_start */
static bool b2l_mic_fll1(struct b2l_mic_spi *s, uint32_t fin, uint32_t sysclk)
{
    uint32_t refdiv, fout = sysclk / 2, lockdet, gains, fbdiv, fast = 0;
    for (refdiv = 0; refdiv < 3 && fin / (1u << refdiv) > 13000000u; refdiv++) {}
    uint32_t fref = fin / (1u << refdiv);
    bool frac = fout % fref != 0;
    if (fref < 192000u) { lockdet = 2; gains = 0x23f0; fbdiv = frac ? 256 : 4; }
    else if (fref < 1152000u) { lockdet = 8; gains = 0x22f2; fbdiv = 1; }
    else { lockdet = 8; gains = 0x21f0; fbdiv = 1; if (frac) { fast = 3; fout *= 6; } }
    uint32_t hp = frac ? 3 : 0, min_n = frac ? 4 : 1, max_n = frac ? 255 : 1023, ratio = fout / fref;
    while (ratio / fbdiv < min_n && fbdiv > 1) fbdiv /= 2;
    while (frac && ratio / fbdiv > max_n && fbdiv < 512) fbdiv *= 2;
    uint32_t g = b2l_mic_gcd(fout, fbdiv * fref), num = fout / g, lambda = fbdiv * fref / g, n = num / lambda, theta = num % lambda;
    b2l_diag_record("B2L MIC: 3: FLL1 %u Hz -> %u Hz: REFDIV %u, FBDIV %u, N %u THETA %u LAMBDA %u, gains %04x, HP %u, fast %u\n",
        fin, sysclk / 2, refdiv, fbdiv, n, theta, lambda, gains, hp, fast);
    if (n < min_n || n > max_n || lambda > 0xffff || theta > 0xffff) return false;
    const uint32_t f = B2L_MIC_FLL1;
    if (!b2l_mic_set(s, 3, "FLL1 HOLD", f + 1, 0x0004, 0x0004) ||
        !b2l_mic_set(s, 3, "FLL1 N", f + 2, 0xffff, (uint16_t)n) ||
        !b2l_mic_set(s, 3, "FLL1 THETA", f + 3, 0xffff, (uint16_t)theta) ||
        !b2l_mic_set(s, 3, "FLL1 LAMBDA", f + 4, 0xffff, (uint16_t)lambda) ||
        !b2l_mic_set(s, 3, "FLL1 FB_DIV", f + 5, 0x03ff, (uint16_t)fbdiv) ||
        !b2l_mic_set(s, 3, "FLL1 REFCLK_DIV", f + 6, 0x00c0, (uint16_t)(refdiv << 6)) ||
        !b2l_mic_set(s, 3, "FLL1 gains", f + 8, 0xffff, (uint16_t)gains) ||
        !b2l_mic_set(s, 3, "FLL1 HP, PHASEDET", f + 0xa, 0xd000, (uint16_t)(hp << 14 | 0x1000)) ||
        !b2l_mic_set(s, 3, "FLL1 LOCKDET_THR", f + 0xb, 0x001e, (uint16_t)(lockdet << 1)) ||
        !b2l_mic_set(s, 3, "FLL1 fast source", f + 0xd, 0x0103, (uint16_t)fast) ||
        !b2l_mic_set(s, 3, "FLL1 REFCLK_SRC MCLK1", f + 1, 0xf000, 0) ||
        !b2l_mic_set(s, 3, "FLL1 ENA", f + 1, 0x0001, 0x0001) ||
        !b2l_mic_set(s, 3, "FLL1 LOCKDET", f + 0xb, 0x0001, 0x0001)) return false;
    b2l_mic_write(s, f + 2, (uint16_t)(b2l_mic_read(s, f + 2) | 0x8000));    /* CTRL_UPD (self-clearing) */
    b2l_mic_write(s, f + 1, (uint16_t)(b2l_mic_read(s, f + 1) & ~0x0004));   /* HOLD off */
    for (int i = 0; i < 40; i++) {
        uint16_t raw = b2l_mic_read(s, B2L_MIC_IRQ1_RAW_2);
        if (raw & 0x0100) { b2l_diag_record("B2L MIC: 3: FLL1 locked after about %d ms\n", i); return true; }
        IOSleep(1);
    }
    b2l_diag_record("B2L MIC: 3: FLL1 has NOT locked in 40 ms (IRQ1_RAW_STATUS_2 %04x)\n", b2l_mic_read(s, B2L_MIC_IRQ1_RAW_2));
    return false;
}

static bool b2l_mic_clocks(struct b2l_mic_spi *s)
{
    volatile uint8_t *pmu = (volatile uint8_t *)ml_io_map(B2L_AUD_PMU_PA, 0x1000);
    if (!pmu) { b2l_diag_record("B2L MIC: 3: PMU map failed\n"); return false; }
    uint32_t was = b2l_aud_rd(pmu, B2L_MIC_PMU_CLKOUT0);
    b2l_aud_wr(pmu, B2L_MIC_PMU_CLKOUT0, (was & ~(0x3fu << 8 | 1u)) | 1u << 8);
    b2l_diag_record("B2L MIC: 3: PMU CLKOUT0 (MCLK1, 26 MHz TCXO) %08x -> %08x\n", was, b2l_aud_rd(pmu, B2L_MIC_PMU_CLKOUT0));
    IOSleep(1);
    return b2l_mic_fll1(s, 26000000u, 98304000u) &&
        b2l_mic_set(s, 3, "SAMPLE_RATE_1 48 kHz", B2L_MIC_RATE_1, 0x001f, 0x03) &&
        b2l_mic_set(s, 3, "SYSTEM_CLOCK_1 FLL1 98.304 MHz", B2L_MIC_SYSCLK_1, 0x870f, 4u << 8 | 4u) &&
        b2l_mic_set(s, 3, "SYSTEM_CLOCK_1 SYSCLK_ENA", B2L_MIC_SYSCLK_1, 0x0040, 0x0040);
}

/* the main microphone, digital on IN3L, MICBIAS1A (device tree routing; Android's dev-main-mic path) */
static bool b2l_mic_input(struct b2l_mic_spi *s)
{
    const uint16_t vol = 0x90;   /* +8 dB (0x80 is 0 dB, 0.5 dB a step) */
    if (!b2l_mic_set(s, 4, "LDO2 MICVDD 3.0 V", 0x0213, 0x07e0, 0x24 << 5) ||
        !b2l_mic_set(s, 4, "CPMIC_ENA", 0x0200, 0x0003, 0x0001)) return false;
    IOSleep(3);
    if (!b2l_mic_set(s, 4, "MICBIAS1 1.8 V, ext cap, on", 0x0218, 0x81eb, 0x8000 | 3u << 5 | 0x0001) ||
        !b2l_mic_set(s, 4, "MICBIAS1A on", 0x021c, 0x0003, 0x0003)) return false;
    IOSleep(5);
    if (!b2l_mic_set(s, 4, "IN3L HPF, DMIC from MICBIAS1", 0x0320, 0x9800, 0x8000 | 1u << 11) ||
        !b2l_mic_set(s, 4, "DMIC3L OSR 3.072 MHz", 0x0322, 0x0700, 5u << 8)) return false;
    b2l_mic_write(s, 0x0321, (uint16_t)((b2l_mic_read(s, 0x0321) & ~0x03ff) | 0x0200 | vol));   /* IN_VU (reads 0) */
    if (!b2l_mic_set(s, 4, "IN3L volume, unmuted", 0x0321, 0x01ff, vol) ||
        !b2l_mic_set(s, 4, "INPUT_ENABLES IN3L", 0x0300, 0x0020, 0x0020)) return false;
    IOSleep(20);
    uint16_t st = b2l_mic_read(s, 0x0301);
    b2l_diag_record("B2L MIC: 4: INPUT_ENABLES_STATUS %04x (IN3L %s)\n", st, (st & 0x20) ? "on" : "NOT on");
    return (st & 0x20) != 0;
}

/* AIF1 (to ABOX's UAIF0): pins GPIO5-8 to AIF1, slave I2S 2 x 16 bits, both TX slots from IN3L */
static bool b2l_mic_aif1(struct b2l_mic_spi *s)
{
    for (uint32_t pin = 4; pin <= 7; pin++)
        if (!b2l_mic_set(s, 5, "GPIO to AIF1, bus hold", 0x1700 + 2 * pin, 0x63ff, 0x6000)) return false;
    bool ok = b2l_mic_set(s, 5, "AIF1 slave", 0x0500, 0x0020, 0) &&
        b2l_mic_set(s, 5, "AIF1 rate SAMPLE_RATE_1", 0x0503, 0xf800, 0) &&
        b2l_mic_set(s, 5, "AIF1 I2S", 0x0504, 0x0007, 2) &&
        b2l_mic_set(s, 5, "AIF1 32 BCLK a frame", 0x0506, 0x1fff, 32) &&
        b2l_mic_set(s, 5, "AIF1 TX 16 in 16", 0x0507, 0x3fff, 16u << 8 | 16) &&
        b2l_mic_set(s, 5, "AIF1 RX 16 in 16", 0x0508, 0x3fff, 16u << 8 | 16) &&
        b2l_mic_set(s, 5, "AIF1TX1 from IN3L", 0x0700, 0x00ff, 0x14) &&
        b2l_mic_set(s, 5, "AIF1TX1 0 dB", 0x0701, 0x00fe, 0x80) &&
        b2l_mic_set(s, 5, "AIF1TX2 from IN3L", 0x0708, 0x00ff, 0x14) &&
        b2l_mic_set(s, 5, "AIF1TX2 0 dB", 0x0709, 0x00fe, 0x80) &&
        b2l_mic_set(s, 5, "AIF1 TX1, TX2 on", 0x0519, 0x0003, 0x0003);
    if (ok) b2l_diag_record("B2L MIC: 5: AIF1 sends IN3L on both slots once UAIF0 clocks it\n");
    return ok;
}

static void b2l_mic_probe(void)
{
    uint32_t level = 5;
    PE_parse_boot_argn("b2l_mic", &level, sizeof(level));
    if (!level) { b2l_diag_record("B2L MIC: off (b2l_mic=0)\n"); return; }
    volatile uint8_t *p0 = (volatile uint8_t *)ml_io_map(B2L_AUD_PERIC0_PIN_PA, 0x1000);
    if (!p0) { b2l_diag_record("B2L MIC: map failed\n"); return; }

    uint32_t con = b2l_aud_rd(p0, B2L_MIC_GPP0), dat = b2l_aud_rd(p0, B2L_MIC_GPP0 + 4);
    uint32_t pud = b2l_aud_rd(p0, B2L_MIC_GPP0 + 8);
    uint32_t rcon = b2l_aud_rd(p0, B2L_MIC_GPG1), rdat = b2l_aud_rd(p0, B2L_MIC_GPG1 + 4);
    uint8_t l18 = 0;
    int pe = b2l_pmic_rw(B2L_MIC_PMIC_TYPE, B2L_MIC_L18CTRL, 0, &l18);
    b2l_diag_record("B2L MIC: 1: gpp0 con=%08x dat=%02x pud=%08x (spi fn %u%u%u%u) gpg1 con=%08x dat=%02x (reset fn %u, %s) "
        "L18CTRL=%02x err=%d (%s, vsel %u)\n", con, dat & 0xff, pud,
        b2l_aud_pin_fn(con, 4), b2l_aud_pin_fn(con, 5), b2l_aud_pin_fn(con, 6), b2l_aud_pin_fn(con, 7),
        rcon, rdat & 0xff, b2l_aud_pin_fn(rcon, 0), (rdat & 1) ? "released" : "held",
        l18, pe, (l18 & B2L_MIC_L18_ON) == B2L_MIC_L18_ON ? "on" : "off", l18 & 0x3f);
    if (level < 2 || pe) return;

    /* 2: the supply, the pins, the reset, the ID */
    bool l18_set = false;
    if ((l18 & B2L_MIC_L18_ON) != B2L_MIC_L18_ON) {
        uint8_t v = B2L_MIC_L18_ON | B2L_MIC_L18_1V2, back = 0;
        if (b2l_pmic_rw(B2L_MIC_PMIC_TYPE, B2L_MIC_L18CTRL, 1, &v) || b2l_pmic_rw(B2L_MIC_PMIC_TYPE, B2L_MIC_L18CTRL, 0, &back) ||
            back != v) {
            b2l_diag_record("B2L MIC: 2: LDO18M on failed (read back %02x)\n", back);
            v = l18; (void)b2l_pmic_rw(B2L_MIC_PMIC_TYPE, B2L_MIC_L18CTRL, 1, &v);
            return;
        }
        l18_set = true;
        IOSleep(5);   /* regulator-enable-ramp-delay 5000 us */
    }
    struct b2l_mic_spi s = { p0, dat | (1u << B2L_MIC_CS) };
    b2l_aud_wr(p0, B2L_MIC_GPP0 + 4, s.dat & ~(1u << B2L_MIC_CLK));
    s.dat &= ~(1u << B2L_MIC_CLK);
    uint32_t c = con & ~(0xfu << 16 | 0xfu << 20 | 0xfu << 24 | 0xfu << 28);
    b2l_aud_wr(p0, B2L_MIC_GPP0, c | 1u << 16 | 1u << 20 | 1u << 28);   /* clock, out, CS: outputs; in: input */
    b2l_aud_wr(p0, B2L_MIC_GPG1, (rcon & ~0xfu) | 1u);
    b2l_aud_wr(p0, B2L_MIC_GPG1 + 4, rdat & ~1u);
    IOSleep(2);
    b2l_aud_wr(p0, B2L_MIC_GPG1 + 4, rdat | 1u);
    IOSleep(10);   /* madera-core.c: boot done within a few ms of the reset's release */
    uint16_t id = b2l_mic_read(&s, 0), rev = b2l_mic_read(&s, 1);
    b2l_diag_record("B2L MIC: 2: codec register 0 = %04x (%s), 1 = %04x%s\n", id,
        id == B2L_MIC_ID ? "CS47L92/93, answers" : "NOT the expected 6371", rev, l18_set ? ", LDO18M turned on" : "");

    if (level >= 3 && id == B2L_MIC_ID) {
        /* kept on: the codec, its pins and LDO18M stay as set (step 3 onwards needs them) */
        bool ok = b2l_mic_clocks(&s) && (level < 4 || b2l_mic_input(&s)) && (level < 5 || b2l_mic_aif1(&s));
        b2l_diag_record("B2L MIC: steps 3-%u %s\n", level, ok ? "done" : "STOPPED (the line above says where)");
        return;
    }
    /* undo, in reverse */
    b2l_aud_wr(p0, B2L_MIC_GPG1 + 4, rdat);
    b2l_aud_wr(p0, B2L_MIC_GPG1, rcon);
    b2l_aud_wr(p0, B2L_MIC_GPP0, con);
    b2l_aud_wr(p0, B2L_MIC_GPP0 + 4, dat);
    if (l18_set) { uint8_t v = l18; (void)b2l_pmic_rw(B2L_MIC_PMIC_TYPE, B2L_MIC_L18CTRL, 1, &v); }
    b2l_diag_record("B2L MIC: 2: undone (pins, reset%s as found)\n", l18_set ? ", LDO18M" : "");
}
#endif
