/* SPDX-License-Identifier: BSD-2-Clause
 * B1L-0354, battery step 1: the MAX77705's fuel gauge and charger are read and logged.
 * B1L-0356: also reads, once and without writing, the S2MPB02 torch and the MAX77705 motor registers.
 * B1L-0355, step 2: given to iOS as an IOPMPowerSource (powerd), after Jesvi-iOS RedwoodBattery.cpp (APSL 2.0).
 * No temperature is published until it is measured (step 3).
 *
 * I2C by GPIO on hsi2c_45's own pins, pinctrl@15C30000: SCL gpm12-0 (+0x180), SDA gpm13-0 (+0x1A0), one register
 * bank each. This needs none of USI_CMGP3's clocks, mode or timings, whose state after S-Boot is unknown (same choice
 * as B2LAudio.h for the amplifiers, and as Jesvi-iOS for this chip on the S20).
 *
 * The only message this file can send is: START, address+W, one register from b2l_batt_regs, repeated START,
 * address+R, read, STOP. No data byte is ever sent. A released line is checked high before it is used, so a held
 * SDA cannot turn the repeated START into a register write. The interrupt registers (clear on read) are not listed.
 *
 * Facts from the phone's DTB and from LineageOS's Exynos 9820 kernel a412cfaf (GPL: facts only, no code copied):
 * max77705.c, max77705-private.h, max77705_fuelgauge.c, pinctrl-exynos-arm64.c.
 * Kill switch: b2l_batt=0.
 */
#ifndef B2L_BATTERY_H
#define B2L_BATTERY_H
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/pwr_mgt/IOPM.h>
#include <IOKit/pwr_mgt/IOPMPowerSource.h>
#include <kern/thread_call.h>
#include <sys/errno.h>

static uint32_t b2l_batt_rd(volatile uint8_t *p, uint32_t off) { return *(volatile uint32_t *)(p + off); }
static void b2l_batt_wr(volatile uint8_t *p, uint32_t off, uint32_t v)
{
    *(volatile uint32_t *)(p + off) = v;
    __asm__ volatile ("dsb sy" ::: "memory");
}
static void b2l_batt_delay(unsigned us) { IODelay(us); }

/* B2L BATT CORE BEGIN: compiled as is by tests/test-battery-i2c.py */
#define B2L_BATT_SCL 0x180u
#define B2L_BATT_SDA 0x1A0u
#define B2L_BATT_FG 0x36u
#define B2L_BATT_CHG 0x69u
#define B2L_BATT_TOP 0x66u

enum { BATT_ID, BATT_REV, BATT_STATUS, BATT_REPCAP, BATT_SOC, BATT_FULLREP, BATT_FULLNOM, BATT_VCELL, BATT_CURRENT,
       BATT_AVG, BATT_INT_OK, BATT_DTLS0, BATT_DTLS1, BATT_MAIN1, BATT_MCONFIG, BATT_MCONFIG2, BATT_COUNT };
struct b2l_i2c_reg { uint8_t addr, reg, len; };
static const struct b2l_i2c_reg b2l_batt_regs[BATT_COUNT] = {
    { B2L_BATT_TOP, 0x00, 1 }, { B2L_BATT_TOP, 0x01, 1 },
    { B2L_BATT_FG, 0x00, 2 }, { B2L_BATT_FG, 0x05, 2 }, { B2L_BATT_FG, 0x06, 2 }, { B2L_BATT_FG, 0x35, 2 },
    { B2L_BATT_FG, 0x23, 2 }, { B2L_BATT_FG, 0x09, 2 }, { B2L_BATT_FG, 0x0a, 2 }, { B2L_BATT_FG, 0x0b, 2 },
    { B2L_BATT_CHG, 0xb2, 1 }, { B2L_BATT_CHG, 0xb3, 1 }, { B2L_BATT_CHG, 0xb4, 1 },
    /* B1L-0356, vibrator step 1: the motor driver's MAINCTRL1 (BIASEN), MCONFIG (MOTOR_EN, LRA, divider), MCONFIG2 */
    { B2L_BATT_TOP, 0x02, 1 }, { B2L_BATT_TOP, 0x10, 1 }, { B2L_BATT_TOP, 0x11, 1 },
};
/* B1L-0356, torch step 1: S2MPB02 (0x59) ID, ST1, CTRL, then FLED_CTRL1..BST_CTRL2 (0x12..0x1D). INT1 (0x01) clears on read. */
enum { TORCH_ID, TORCH_ST1, TORCH_CTRL, TORCH_FLED0, TORCH_COUNT = TORCH_FLED0 + 12 };
static const struct b2l_i2c_reg b2l_torch_regs[TORCH_COUNT] = {
    { 0x59, 0x00, 1 }, { 0x59, 0x03, 1 }, { 0x59, 0x04, 1 },
    { 0x59, 0x12, 1 }, { 0x59, 0x13, 1 }, { 0x59, 0x14, 1 }, { 0x59, 0x15, 1 }, { 0x59, 0x16, 1 }, { 0x59, 0x17, 1 },
    { 0x59, 0x18, 1 }, { 0x59, 0x19, 1 }, { 0x59, 0x1a, 1 }, { 0x59, 0x1b, 1 }, { 0x59, 0x1c, 1 }, { 0x59, 0x1d, 1 },
};
/* B1L-0520, camera step 1: S2MPB03 (0x56), the rear camera's PMIC (exynos9820-beyond1lte_common.dtsi hsi2c_42; registers
 * from drivers/regulator/s2mpb03.c and s2mpb03.h): PMIC_ID, STATUS, CTRL, LDO1..7_CTRL (bit 7 on, [5:0] voltage), SLEW1/2 */
enum { CAMPMIC_ID, CAMPMIC_LDO1 = 3, CAMPMIC_COUNT = 12 };
static const struct b2l_i2c_reg b2l_campmic_regs[CAMPMIC_COUNT] = {
    { 0x56, 0x00, 1 }, { 0x56, 0x01, 1 }, { 0x56, 0x02, 1 }, { 0x56, 0x03, 1 }, { 0x56, 0x04, 1 }, { 0x56, 0x05, 1 },
    { 0x56, 0x06, 1 }, { 0x56, 0x07, 1 }, { 0x56, 0x08, 1 }, { 0x56, 0x09, 1 }, { 0x56, 0x0a, 1 }, { 0x56, 0x0b, 1 },
};
enum { BATT_OK, BATT_NACK, BATT_STUCK };
/* Line 0 is SCL, line 1 SDA. Each is a pin of a GPIO bank (CON +0, 4 bits a pin; DAT +4, 1 bit a pin): they may share one. */
struct b2l_batt_bus {
    volatile uint8_t *pins; uint32_t off[2]; unsigned pin[2]; const struct b2l_i2c_reg *regs; unsigned count;
    uint32_t con[2], dat[2]; bool stuck;
};
static void b2l_batt_set(struct b2l_batt_bus *b, unsigned l, unsigned low)
{
    unsigned sh = 4 * b->pin[l];
    uint32_t con = b2l_batt_rd(b->pins, b->off[l]);
    b2l_batt_wr(b->pins, b->off[l], (con & ~(0xfu << sh)) | (low << sh));   /* 1: output, whose data is 0; 0: released */
}
static void b2l_batt_mode(struct b2l_batt_bus *b, unsigned l, unsigned low) { b2l_batt_set(b, l, low); b2l_batt_delay(5); }
static bool b2l_batt_high(struct b2l_batt_bus *b, unsigned l) { return (b2l_batt_rd(b->pins, b->off[l] + 4) >> b->pin[l]) & 1u; }
static void b2l_batt_scl_rel(struct b2l_batt_bus *b)
{
    b2l_batt_mode(b, 0, 0);
    for (unsigned i = 0; i < 1000 && !b2l_batt_high(b, 0); ++i) b2l_batt_delay(1);
    if (!b2l_batt_high(b, 0)) b->stuck = true;
}
static bool b2l_batt_start(struct b2l_batt_bus *b)
{
    b2l_batt_mode(b, 1, 0);
    b2l_batt_scl_rel(b);
    if (!b2l_batt_high(b, 1)) b->stuck = true;
    if (b->stuck) return false;
    b2l_batt_set(b, 1, 1);
    /* SCL pulled low over that edge: no START was seen, and address+R would be written as data */
    bool seen = b2l_batt_high(b, 0);
    b2l_batt_delay(5);
    if (!seen || !b2l_batt_high(b, 0)) { b->stuck = true; return false; }
    b2l_batt_mode(b, 0, 1);
    return true;
}
static bool b2l_batt_put(struct b2l_batt_bus *b, uint8_t v)
{
    for (int i = 7; i >= 0; --i) {
        bool one = (v >> i) & 1;
        b2l_batt_mode(b, 1, one ? 0 : 1);
        b2l_batt_scl_rel(b);
        if (one && !b2l_batt_high(b, 1)) b->stuck = true;
        if (b->stuck) return false;
        b2l_batt_mode(b, 0, 1);
    }
    b2l_batt_mode(b, 1, 0);
    b2l_batt_scl_rel(b);
    if (b->stuck) return false;
    bool ack = !b2l_batt_high(b, 1);
    b2l_batt_mode(b, 0, 1);
    return ack;
}
static uint8_t b2l_batt_get(struct b2l_batt_bus *b, bool more)
{
    uint8_t v = 0;
    b2l_batt_mode(b, 1, 0);
    for (unsigned i = 0; i < 8; ++i) {
        b2l_batt_scl_rel(b);
        if (b->stuck) return 0;
        v = (uint8_t)((v << 1) | b2l_batt_high(b, 1));
        b2l_batt_mode(b, 0, 1);
    }
    b2l_batt_mode(b, 1, more ? 1 : 0);
    b2l_batt_scl_rel(b);
    if (b->stuck) return 0;
    b2l_batt_mode(b, 0, 1);
    return v;
}
static int b2l_batt_read(struct b2l_batt_bus *b, unsigned which, uint16_t *out)
{
    if (which >= b->count) return BATT_NACK;
    const uint8_t addr = b->regs[which].addr, len = b->regs[which].len;
    bool ok = b2l_batt_start(b) && b2l_batt_put(b, (uint8_t)(addr << 1)) && b2l_batt_put(b, b->regs[which].reg) &&
        b2l_batt_start(b) && b2l_batt_put(b, (uint8_t)((addr << 1) | 1));
    uint16_t v = 0;
    for (unsigned i = 0; ok && i < len; ++i) {
        v |= (uint16_t)(b2l_batt_get(b, i + 1 < len) << (8 * i));
        ok = !b->stuck;
    }
    if (!b->stuck) {
        b2l_batt_mode(b, 1, 1);
        b2l_batt_scl_rel(b);
        b2l_batt_mode(b, 1, 0);
        if (!b2l_batt_high(b, 1)) b->stuck = true;
    }
    if (b->stuck) {                                      /* no more clocks: both lines let go */
        b2l_batt_mode(b, 1, 0);
        b2l_batt_mode(b, 0, 0);
        return BATT_STUCK;
    }
    if (!ok) return BATT_NACK;
    *out = v;
    return BATT_OK;
}
/* Only our pin's bits change, in a read-modify-write of the bank: its other pins keep what they have. */
static void b2l_batt_put_bits(struct b2l_batt_bus *b, uint32_t off, uint32_t mask, uint32_t bits)
{
    b2l_batt_wr(b->pins, off, (b2l_batt_rd(b->pins, off) & ~mask) | (bits & mask));
}
/* DAT reads back the pins' levels: SDA's read-modify-write would latch SCL's 1 if they share a bank, so one write */
static void b2l_batt_put_dat(struct b2l_batt_bus *b, uint32_t mask0, uint32_t mask1, uint32_t bits0, uint32_t bits1)
{
    if (b->off[0] == b->off[1]) { b2l_batt_put_bits(b, b->off[0] + 4, mask0 | mask1, (bits0 & mask0) | (bits1 & mask1)); return; }
    b2l_batt_put_bits(b, b->off[0] + 4, mask0, bits0);
    b2l_batt_put_bits(b, b->off[1] + 4, mask1, bits1);
}
/* Pins saved, both lines released and checked high, latches 0 (open drain from here on). */
static bool b2l_batt_begin(struct b2l_batt_bus *b)
{
    b->stuck = false;
    for (unsigned l = 0; l < 2; ++l) { b->con[l] = b2l_batt_rd(b->pins, b->off[l]); b->dat[l] = b2l_batt_rd(b->pins, b->off[l] + 4); }
    b2l_batt_mode(b, 1, 0);
    b2l_batt_mode(b, 0, 0);
    if (!b2l_batt_high(b, 0) || !b2l_batt_high(b, 1)) return false;
    b2l_batt_put_dat(b, 1u << b->pin[0], 1u << b->pin[1], 0, 0);
    return true;
}
/* The pins as found. Not after a stuck bus: then both stay released. */
static void b2l_batt_end(struct b2l_batt_bus *b)
{
    uint32_t was_out[2];
    for (unsigned l = 0; l < 2; ++l) was_out[l] = ((b->con[l] >> (4 * b->pin[l])) & 0xfu) == 1 ? 1u << b->pin[l] : 0;
    if (was_out[0] | was_out[1]) b2l_batt_put_dat(b, was_out[0], was_out[1], b->dat[0], b->dat[1]);
    for (unsigned l = 0; l < 2; ++l)                     /* SCL first: no false START */
        b2l_batt_put_bits(b, b->off[l], 0xfu << (4 * b->pin[l]), b->con[l]);
}
/* B1L-0356, torch step 2 (owner: "un test au boot qui allume puis eteint la lampe"). The one register write in this
 * file, closed list: S2MPB02 (0x59) FLED_CTRL1 0x12 and FLED_CUR1 0x14 (leds-s2mpb02.c: TORCH_LED_1 = CUR1 [3:0],
 * CTRL1 [7:6] = 11 torch on, 00 off). Anything else is refused before the bus is touched. */
/* B1L-0357: the same, with the MAX77705 motor driver's MCONFIG (0x66 0x10, MOTOR_EN) for the vibrator. */
static int b2l_i2c_write(struct b2l_batt_bus *b, uint8_t addr, uint8_t reg, uint8_t val)
{
    if (!((addr == 0x59 && (reg == 0x12 || reg == 0x14)) || (addr == 0x66 && reg == 0x10))) return BATT_NACK;
    if (!b2l_batt_begin(b)) return BATT_STUCK;
    bool ok = b2l_batt_start(b) && b2l_batt_put(b, (uint8_t)(addr << 1)) && b2l_batt_put(b, reg) && b2l_batt_put(b, val);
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
static int b2l_torch_write(struct b2l_batt_bus *b, uint8_t reg, uint8_t val) { return b2l_i2c_write(b, 0x59, reg, val); }
/* All registers, or none. The pins are given back as found unless the bus is stuck. */
static int b2l_batt_round(struct b2l_batt_bus *b, uint16_t *out, unsigned *at)
{
    *at = b->count;
    if (b->count > 32) return BATT_NACK;
    if (!b2l_batt_begin(b)) return BATT_STUCK;
    uint16_t v[32];
    int err = BATT_OK;
    for (unsigned i = 0; i < b->count && err == BATT_OK; ++i) {
        err = b2l_batt_read(b, i, &v[i]);
        if (err != BATT_OK) *at = i;
    }
    if (err == BATT_STUCK) return err;
    b2l_batt_end(b);
    if (err == BATT_OK) for (unsigned i = 0; i < b->count; ++i) out[i] = v[i];
    return err;
}
/* fg_resistor = 2 in the phone's DTB: 312.5 uA and 1 mAh a step */
static int b2l_batt_ma(uint16_t raw) { return (int16_t)raw * 3125 / 10000; }
static unsigned b2l_batt_mv(uint16_t raw) { return (unsigned)raw * 5u / 64u; }     /* 78.125 uV a step */
static unsigned b2l_batt_centi(uint16_t raw) { return (unsigned)raw * 100u / 256u; }
static bool b2l_batt_sane(const uint16_t *v)
{
    unsigned mv = b2l_batt_mv(v[BATT_VCELL]);
    return !(v[BATT_STATUS] & 8u) && mv >= 2500 && mv <= 4600 && b2l_batt_centi(v[BATT_SOC]) <= 11000;
}
/* What iOS is told. Charger states from Samsung's max77705_get_charger_state: 0-2 charging, 3-4 full,
 * 5-7 not charging, 8/A/B discharging (B: its watchdog ran out, which nobody here may reset). */
struct b2l_batt_view { unsigned percent, mv, raw, full; int ma; bool external, charging, charged; };
static struct b2l_batt_view b2l_batt_view_of(const uint16_t *v)
{
    struct b2l_batt_view w;
    unsigned c = b2l_batt_centi(v[BATT_SOC]) / 100, state = v[BATT_DTLS1] & 0xfu;
    w.external = (v[BATT_INT_OK] & 0x60u) != 0;          /* CHGIN_OK or WCIN_OK */
    w.charging = w.external && state <= 2;
    w.charged = w.external && (state == 3 || state == 4);
    w.percent = w.charged ? 100 : c > 100 ? 100 : c;    /* whole percent down, as Android shows it */
    w.mv = b2l_batt_mv(v[BATT_VCELL]);
    w.ma = b2l_batt_ma(v[BATT_AVG]);
    w.raw = v[BATT_REPCAP];
    w.full = v[BATT_FULLREP];
    return w;
}
/* B2L BATT CORE END */

class B2LBatterySource : public IOPMPowerSource {
    OSDeclareDefaultStructors(B2LBatterySource);
public:
    void put(const char *key, OSObject *value)
    {
        const OSSymbol *k = OSSymbol::withCString(key);
        if (k && value) setPSProperty(k, value);
        OSSafeReleaseNULL(k);
    }
    void num(const char *key, long long value)
    {
        OSNumber *n = OSNumber::withNumber((unsigned long long)value, 32);
        put(key, n);
        OSSafeReleaseNULL(n);
    }
    void report(const struct b2l_batt_view &w)
    {
        setBatteryInstalled(true);
        setExternalConnected(w.external);
        setExternalChargeCapable(w.external);
        /* the charger's own state goes in and out of "charging" on the Mac's USB port (the phone draws more than it
         * gives: -150 to -850 mA), and each start plays iOS's cable chime: on a cable counts as charging, unless full */
        setIsCharging(w.external && !w.charged);
        put("FullyCharged", w.charged ? kOSBooleanTrue : kOSBooleanFalse);
        put("AppleRawExternalConnected", w.external ? kOSBooleanTrue : kOSBooleanFalse);
        setCurrentCapacity(w.percent);
        setMaxCapacity(100);
        setVoltage(w.mv);
        setAmperage(w.ma);
        num("InstantAmperage", w.ma);
        num("AppleRawCurrentCapacity", w.raw);
        num("AppleRawMaxCapacity", w.full);
        num("NominalChargeCapacity", w.full);
        num("DesignCapacity", 3400);                       /* battery,battery_full_capacity in the phone's DTB */
        OSDictionary *adapter = OSDictionary::withCapacity(2);
        OSNumber *family = OSNumber::withNumber(w.external ? 0xe0004007ull : 0ull, 32);  /* USBUnknown, Disconnected */
        if (adapter && family) {
            adapter->setObject(kIOPMPSAdapterDetailsFamilyKey, family);
            put(kIOPMPSAdapterDetailsKey, adapter);
        }
        OSSafeReleaseNULL(family);
        OSSafeReleaseNULL(adapter);
        updateStatus();                                  /* tells powerd when something changed */
    }
};
OSDefineMetaClassAndStructors(B2LBatterySource, IOPMPowerSource);

/* Only valid readings get here: a failed read never becomes 0 %. */
static void b2l_batt_publish(const uint16_t *v)
{
    static B2LBatterySource *source;
    struct b2l_batt_view w = b2l_batt_view_of(v);
    if (source) { source->report(w); return; }
    IOService *platform = IOService::getPlatform();
    B2LBatterySource *made = OSTypeAlloc(B2LBatterySource);
    if (!platform || !made || !made->init()) {
        OSSafeReleaseNULL(made);
        b2l_diag_record("B2L BATT: power source not made\n");
        return;
    }
    made->report(w);                                     /* complete before powerd can see it */
    if (!made->attach(platform)) { made->release(); return; }
    made->setName("B2LBattery");
    if (!made->start(platform)) { made->detach(platform); made->release(); return; }
    made->registerService();
    source = made;
    b2l_diag_record("B2L BATT: given to iOS, %u%% %s\n", w.percent,
        w.charging ? "charging" : w.charged ? "charged" : w.external ? "on a cable, not charging" : "on battery");
}
#include <pexpert/arm64/b2l_soc.h>
/* B1L-0356: torch and vibrator, step 1, read only, once. Pins from pinctrl-exynos-arm64.c (9820) and the phone's DTB:
 * PERIC0 0x10430000: gpp3-1 vib-pwm (+0x60), gpg1-7 motor-boost-en (+0xA0), gpg2-4 torch (+0xC0).
 * PERIC1 0x10830000: gpp6-0/1 S2MPB02 bus (+0x40, hsi2c@10920000), gpg3-6 flash (+0xC0). */
static void b2l_pin_log(volatile uint8_t *p, uint32_t off, unsigned pin, const char *name)
{
    b2l_diag_record("B2L %s: con=%x dat=%x pud=%x (pin %u: fn %x level %u)\n", name, b2l_batt_rd(p, off), b2l_batt_rd(p, off + 4),
        b2l_batt_rd(p, off + 8), pin, (b2l_batt_rd(p, off) >> (4 * pin)) & 0xfu, (b2l_batt_rd(p, off + 4) >> pin) & 1u);
}
/* Write, then read back; on any doubt the caller turns the torch off. */
static bool b2l_torch_set(struct b2l_batt_bus *bus, unsigned idx, uint8_t val)
{
    struct b2l_i2c_reg r = { 0x59, b2l_torch_regs[idx].reg, 1 };
    int err = b2l_torch_write(bus, r.reg, val);
    uint16_t back = 0xffff;
    unsigned at;
    const struct b2l_i2c_reg *regs = bus->regs;
    unsigned count = bus->count;
    if (err == BATT_OK) {
        bus->regs = &r; bus->count = 1;
        err = b2l_batt_round(bus, &back, &at);
        bus->regs = regs; bus->count = count;
    }
    bool ok = err == BATT_OK && back == val;
    if (!ok) b2l_diag_record("B2L TORCH: reg %02x <- %02x: %s, read back %x\n", r.reg, val,
        err == BATT_STUCK ? "bus held" : err == BATT_NACK ? "no ack" : "differs", back);
    return ok;
}
/* Lowest current, 1 s, then the registers as found. Off is tried three times whatever happened. */
static void b2l_torch_test(struct b2l_batt_bus *bus, const uint16_t *v)
{
    uint32_t on = 0;                                     /* B1L-0357: seen by the owner in 0356, now off unless asked */
    PE_parse_boot_argn("b2l_torch_test", &on, sizeof(on));
    if (!on) return;
    const uint8_t ctrl = (uint8_t)v[TORCH_FLED0 + 0], cur = (uint8_t)v[TORCH_FLED0 + 2];   /* 0x12, 0x14 */
    if (ctrl & 0xc0) { b2l_diag_record("B2L TORCH: test skipped, LED 1 already on (ctrl1=%02x)\n", ctrl); return; }
    bool lit = b2l_torch_set(bus, TORCH_FLED0 + 2, (uint8_t)((cur & 0xf0) | 1)) &&
        b2l_torch_set(bus, TORCH_FLED0 + 0, (uint8_t)((ctrl & ~0xc0) | 0xc0));
    if (lit) IOSleep(1000);
    bool off = false;
    for (unsigned i = 0; i < 3 && !off; ++i) off = b2l_torch_set(bus, TORCH_FLED0 + 0, ctrl);
    bool cur_back = b2l_torch_set(bus, TORCH_FLED0 + 2, cur);
    b2l_diag_record("B2L TORCH: test %s, off %s, current %s (ctrl1 %02x cur1 %02x)\n", lit ? "lit 1 s at level 1" : "not lit",
        off ? "confirmed" : "NOT CONFIRMED", cur_back ? "restored" : "not restored", ctrl, cur);
}
/* B1L-0518: /dev/hakios-torch (b2l_audio_seed.h) for iOS's flashlight. The bus found by the probe below, one user at
 * a time. No time limit (owner, B1L-0520): at 100 mA at most, as Android's own flashlight */
static struct b2l_batt_bus *b2l_torch_bus;
static uint8_t b2l_torch_ctrl0, b2l_torch_cur0;         /* FLED_CTRL1 and FLED_CUR1 as found at boot */
static IOLock *b2l_torch_lock;
static bool b2l_torch_lit;
static void b2l_torch_dark_locked(const char *why)
{
    bool off = false;
    for (unsigned i = 0; i < 3 && !off; ++i) off = b2l_torch_set(b2l_torch_bus, TORCH_FLED0 + 0, b2l_torch_ctrl0);
    b2l_torch_set(b2l_torch_bus, TORCH_FLED0 + 2, b2l_torch_cur0);
    b2l_torch_lit = false;
    b2l_diag_record("B2L TORCH: dark (%s)%s\n", why, off ? "" : ", NOT CONFIRMED");
}
extern "C" int b2l_torch_level(uint32_t level)          /* thousandths; 0 dark */
{
    if (!b2l_torch_bus || !b2l_torch_lock) return ENODEV;
    IOLockLock(b2l_torch_lock);
    int e = 0;
    if (level == 0) {
        if (b2l_torch_lit) b2l_torch_dark_locked("asked");
    } else {
        /* B1L-0520: FLED_CUR1 [3:0] is the torch current, 20 mA a step from 1 (leds-s2mpb02.h s2mpb02_torch_current).
         * iOS's four levels map to 40-100 mA; every change is applied, also while lit (0519 kept the first) */
        uint32_t step = 1 + (level > 1000 ? 1000 : level) * 4 / 1000;            /* 1..5: 20..100 mA */
        if (step < 2) step = 2;
        bool lit = b2l_torch_set(b2l_torch_bus, TORCH_FLED0 + 2, (uint8_t)((b2l_torch_cur0 & 0xf0) | step)) &&
            (b2l_torch_lit || b2l_torch_set(b2l_torch_bus, TORCH_FLED0 + 0, (uint8_t)((b2l_torch_ctrl0 & ~0xc0) | 0xc0)));
        b2l_torch_lit = true;                            /* also when half done: the dark path puts both back */
        if (!lit) { b2l_torch_dark_locked("not lit"); e = EIO; }
        else {
            /* B1L-0520: 0519 logged "lit" each time while the owner saw the LED stay dark after the first minute: the
             * chip's own state right after, to tell a refused order from a protection (ST1, CTRL, FLED 0x12..0x1d) */
            uint16_t v[TORCH_COUNT] = { 0 };
            unsigned at;
            int err = b2l_batt_round(b2l_torch_bus, v, &at);
            b2l_diag_record("B2L TORCH: lit (level %u of 1000, %u mA); chip %s: st1=%02x ctrl=%02x fled %02x %02x %02x %02x\n",
                level, step * 20, err == BATT_OK ? "read" : "NOT read", v[TORCH_ST1], v[TORCH_CTRL],
                v[TORCH_FLED0], v[TORCH_FLED0 + 1], v[TORCH_FLED0 + 2], v[TORCH_FLED0 + 3]);
        }
    }
    IOLockUnlock(b2l_torch_lock);
    return e;
}
static void b2l_torch_vib_probe(void)
{
    volatile uint8_t *p0 = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_PERIC0_PA, 0x1000);
    if (p0) {
        b2l_pin_log(p0, 0x60, 1, "HAPTIC gpp3-1 pwm");
        b2l_pin_log(p0, 0xA0, 7, "HAPTIC gpg1-7 boost");
        b2l_pin_log(p0, 0xC0, 4, "TORCH gpg2-4 torch");
    }
    /* the PERIC1 pins are only touched with their clocks open, as B2LAudio.h does */
    volatile uint8_t *top = (volatile uint8_t *)ml_io_map(B2L_AUD_CMU_TOP_PA, 0x3000);
    if (!top || !b2l_aud_gate_open(b2l_batt_rd(top, B2L_AUD_TOP_PERIC1_BUS))) { b2l_diag_record("B2L TORCH: peric1 bus gated\n"); return; }
    volatile uint8_t *cmu = (volatile uint8_t *)ml_io_map(B2L_AUD_CMU_PERIC1_PA, 0x4000);
    if (!cmu || !b2l_aud_gate_open(b2l_batt_rd(cmu, B2L_AUD_P1_GPIO_PCLK)) || !b2l_aud_qch_open(b2l_batt_rd(cmu, B2L_AUD_P1_GPIO_QCH))) {
        b2l_diag_record("B2L TORCH: peric1 gpio gated\n");
        return;
    }
    static struct b2l_batt_bus bus;
    bus.pins = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_PERIC1_PA, 0x1000);
    if (!bus.pins) return;
    b2l_pin_log(bus.pins, 0xC0, 6, "TORCH gpg3-6 flash");
    b2l_pin_log(bus.pins, 0x40, 0, "TORCH gpp6 bus");
    bus.off[0] = bus.off[1] = 0x40; bus.pin[0] = 0; bus.pin[1] = 1;
    bus.regs = b2l_torch_regs; bus.count = TORCH_COUNT;
    uint16_t v[TORCH_COUNT];
    unsigned at;
    int err = b2l_batt_round(&bus, v, &at);
    if (err != BATT_OK) {
        b2l_diag_record("B2L TORCH: S2MPB02 read %u failed (%s), gpp6 con=%x dat=%x\n", at, err == BATT_STUCK ? "bus held" : "no ack",
            b2l_batt_rd(bus.pins, 0x40), b2l_batt_rd(bus.pins, 0x44));
        return;
    }
    b2l_torch_test(&bus, v);
    if (!(v[TORCH_FLED0 + 0] & 0xc0)) {                  /* the LED as found dark: iOS may drive it */
        b2l_torch_ctrl0 = (uint8_t)v[TORCH_FLED0 + 0]; b2l_torch_cur0 = (uint8_t)v[TORCH_FLED0 + 2];
        b2l_torch_lock = IOLockAlloc();
        b2l_torch_bus = &bus;
    }
    b2l_diag_record("B2L TORCH: S2MPB02 id=%02x st1=%02x ctrl=%02x | 0x12..0x1d: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
        v[TORCH_ID], v[TORCH_ST1], v[TORCH_CTRL], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14]);
}

/* B1L-0520, camera step 1, read only: the S2MPB03 over gpm6-0 (SCL) and gpm7-0 (SDA), ALIVE pins (hsi2c42_bus in
 * exynos9820-pinctrl.dtsi, function 3 = the CMGP I2C, which nothing drives here), bit-banged like the battery's gpm12/13.
 * Each LDO as "name on/off mV": LDO1,2,4 700 mV + 12.5 mV a step, LDO3 700 + 25, LDO5-7 1800 + 25 (s2mpb03.c). */
static void b2l_campmic_probe(volatile uint8_t *alive)
{
    uint32_t on = 1;
    PE_parse_boot_argn("b2l_cam", &on, sizeof(on));
    if (!on || !alive) return;
    static struct b2l_batt_bus bus;
    bus.pins = alive; bus.off[0] = 0xC0; bus.off[1] = 0xE0; bus.pin[0] = bus.pin[1] = 0;
    bus.regs = b2l_campmic_regs; bus.count = CAMPMIC_COUNT;
    b2l_pin_log(alive, 0xC0, 0, "CAM gpm6-0 pmic scl");
    b2l_pin_log(alive, 0xE0, 0, "CAM gpm7-0 pmic sda");
    uint16_t v[CAMPMIC_COUNT];
    unsigned at;
    int err = b2l_batt_round(&bus, v, &at);
    if (err != BATT_OK) {
        b2l_diag_record("B2L CAM: S2MPB03 read %u failed (%s)\n", at, err == BATT_STUCK ? "bus held" : "no ack");
        return;
    }
    static const char *const names[7] = { "1.0V_CAM", "1.1V_CAM", "IO_1.8V_CAM", "RET_1.0V_CAM", "2.4V_CAM", "2.8V_CAM", "VM_2.8V_OIS" };
    static const unsigned base[7] = { 700, 700, 700, 700, 1800, 1800, 1800 }, step10[7] = { 125, 125, 250, 125, 250, 250, 250 };
    b2l_diag_record("B2L CAM: S2MPB03 id=%02x status=%02x ctrl=%02x slew=%02x %02x\n", v[0], v[1], v[2], v[10], v[11]);
    for (unsigned i = 0; i < 7; ++i) {
        uint16_t r = v[CAMPMIC_LDO1 + i];
        b2l_diag_record("B2L CAM: LDO%u %s %s %u mV (raw %02x)\n", i + 1, names[i], (r & 0x80) ? "on" : "off",
            base[i] + (r & 0x3f) * step10[i] / 10, r);
    }
}

/* B1L-0357: the MAX77705 bus is shared by the battery thread and the vibrator's: one at a time. */
static struct b2l_batt_bus b2l_max_bus;
static IOLock *b2l_max_lock;
static volatile bool b2l_max_dead;                       /* the battery thread gave the bus up: nobody uses it */
static void b2l_haptic_start(void);                     /* B2LHaptic.h */
static void b2l_usb_probe(void);                        /* B2LUsb.h, B1L-0374 */
static void b2l_camsensor_probe(volatile uint8_t *);   /* B2LCamSensor.h, B1L-0521: off unless b2l_camsensor */

/* B1L-0439: macOS boots cut by the PMIC (SMPL after UVLOB, battery at 2 %): battery and GPU side by side, every
 * second for the first 5 minutes, each line pushed to the SYSTEM log at once. shortcut: diagnostic, remove when done. */
extern "C" int hakios_mali_second(uint64_t *, uint32_t *, uint64_t *, uint32_t *, uint32_t *, int32_t *);
extern "C" void b2l_log_kick(void);

static void b2l_batt_thread(void *, wait_result_t)
{
#if XNU_TARGET_OS_OSX
    IOSleep(5000);      /* B1L-0439: the macOS boots are cut ~10 s after user space starts: read the battery before */
#else
    IOSleep(20000);                                      /* never on the boot path */
#endif
    struct b2l_batt_bus &bus = b2l_max_bus;
    b2l_max_lock = IOLockAlloc();
    bus.pins = (volatile uint8_t *)ml_io_map(0x15C30000, 0x1000);
    bus.off[0] = B2L_BATT_SCL; bus.off[1] = B2L_BATT_SDA; bus.pin[0] = bus.pin[1] = 0;
    bus.regs = b2l_batt_regs; bus.count = BATT_COUNT;
    if (!bus.pins) {
        b2l_diag_record("B2L BATT: pin map failed, off\n");
        thread_terminate(current_thread());
        return;
    }
    b2l_diag_record("B2L BATT: start (read only) gpm12 con=%x dat=%x pud=%x | gpm13 con=%x dat=%x pud=%x\n",
        b2l_batt_rd(bus.pins, B2L_BATT_SCL), b2l_batt_rd(bus.pins, B2L_BATT_SCL + 4), b2l_batt_rd(bus.pins, B2L_BATT_SCL + 8),
        b2l_batt_rd(bus.pins, B2L_BATT_SDA), b2l_batt_rd(bus.pins, B2L_BATT_SDA + 4), b2l_batt_rd(bus.pins, B2L_BATT_SDA + 8));
    b2l_torch_vib_probe();
    b2l_campmic_probe(bus.pins);                         /* B1L-0520: the same ALIVE pins page */
    b2l_camsensor_probe(bus.pins);                       /* B1L-0521: the S2MPB03 on that page too */
    if (b2l_max_lock) b2l_haptic_start();
    b2l_usb_probe();
    unsigned failures = 0, good = 0, quiet = 0, last = ~0u;
    for (;;) {
        uint16_t v[BATT_COUNT];
        unsigned at;
        uint64_t t0 = mach_absolute_time(), ns = 0;
        if (b2l_max_lock) IOLockLock(b2l_max_lock);
        int err = b2l_batt_round(&bus, v, &at);
        if (b2l_max_lock) IOLockUnlock(b2l_max_lock);
        absolutetime_to_nanoseconds(mach_absolute_time() - t0, &ns);
        if (err != BATT_OK) {
            ++failures;
            b2l_diag_record("B2L BATT: read %u failed (%s), attempt %u, scl=%x/%x sda=%x/%x\n", at,
                err == BATT_STUCK ? "bus held" : "no ack", failures,
                b2l_batt_rd(bus.pins, B2L_BATT_SCL), b2l_batt_rd(bus.pins, B2L_BATT_SCL + 4),
                b2l_batt_rd(bus.pins, B2L_BATT_SDA), b2l_batt_rd(bus.pins, B2L_BATT_SDA + 4));
            if (err == BATT_STUCK || failures >= 3) { b2l_max_dead = true; break; }
        } else {
            failures = 0;
            if (b2l_batt_sane(v)) b2l_batt_publish(v);
            /* the percent, the cable and the charge state */
            unsigned key = (b2l_batt_centi(v[BATT_SOC]) / 100) << 16 | (v[BATT_INT_OK] & 0x60u) << 4 | (v[BATT_DTLS1] & 0xfu);
            if (good < 3 || key != last || ++quiet >= 40) {  /* else every 10 minutes */
                if (good < 3) ++good;
                quiet = 0;
                last = key;
                b2l_diag_record("B2L BATT: %s soc=%u.%02u%% %umV now=%dmA avg=%dmA cap=%u full=%u nom=%umAh usb=%u wireless=%u state=%x | "
                    "id=%02x rev=%02x status=%04x vcell=%04x int_ok=%02x dtls=%02x/%02x %lluus | motor main1=%02x mcfg=%02x/%02x\n",
                    b2l_batt_sane(v) ? "ok" : "INVALID", b2l_batt_centi(v[BATT_SOC]) / 100, b2l_batt_centi(v[BATT_SOC]) % 100,
                    b2l_batt_mv(v[BATT_VCELL]), b2l_batt_ma(v[BATT_CURRENT]), b2l_batt_ma(v[BATT_AVG]),
                    v[BATT_REPCAP], v[BATT_FULLREP], v[BATT_FULLNOM], (v[BATT_INT_OK] >> 6) & 1, (v[BATT_INT_OK] >> 5) & 1,
                    v[BATT_DTLS1] & 0xf, v[BATT_ID], v[BATT_REV], v[BATT_STATUS], v[BATT_VCELL], v[BATT_INT_OK],
                    v[BATT_DTLS0], v[BATT_DTLS1], (unsigned long long)(ns / 1000),
                    v[BATT_MAIN1], v[BATT_MCONFIG], v[BATT_MCONFIG2]);
            }
        }
        uint64_t up = 0;
        absolutetime_to_nanoseconds(mach_absolute_time(), &up);
        if (up < 300ull * NSEC_PER_SEC) {
            if (err == BATT_OK) {
                uint64_t busy = 0, queued = 0; uint32_t jobs = 0, mhz = 0, sw = 0; int32_t mc = 0;
                int g = hakios_mali_second(&busy, &jobs, &queued, &mhz, &sw, &mc);
                b2l_diag_record("B2L PWR %llus: %umV %dmA soc=%u%% | gpu=%d busy=%llums jobs=%u mhz=%u g3d=%d.%dC\n",
                    up / NSEC_PER_SEC, b2l_batt_mv(v[BATT_VCELL]), b2l_batt_ma(v[BATT_CURRENT]),
                    b2l_batt_centi(v[BATT_SOC]) / 100, g, busy / 1000000, jobs, mhz, mc / 1000, (mc % 1000) / 100);
                b2l_log_kick();
            }
            IOSleep(1000);
        } else {
            IOSleep(15000);
        }
    }
    b2l_diag_record("B2L BATT: off until the next start\n");
    thread_terminate(current_thread());
}

static void b2l_battery_probe(void)
{
    uint32_t on = 1;
    PE_parse_boot_argn("b2l_batt", &on, sizeof(on));
    if (!on) return;
    thread_t th = THREAD_NULL;
    if (kernel_thread_start(b2l_batt_thread, nullptr, &th) == KERN_SUCCESS) thread_deallocate(th);
    else b2l_diag_record("B2L BATT: thread start failed\n");
}
#endif
