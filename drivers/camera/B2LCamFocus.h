/*
 * B1L-0527: the wide camera's lens motor, an AKM AK7374, so that the S5K2L4's frames can be focused. On by default with
 * the stream (B2LCamStream.h); b2l_camfocus=0 leaves the chip unaddressed and the frames say HAKIOS_CAMERA_NO_FOCUS.
 * The autofocus itself is the capture library's (userland/camera27/camera_device.c af_frame(): by contrast, continuous,
 * a tap sweeps): it runs as soon as the frames carry a position, and moves the lens with HAKIOS_CAMERA_FOCUS (a = 0 to
 * 1023), which lands here. The kernel searches nothing by itself.
 *
 * Licence: APSL-2.0 as the rest of drivers/ (NOTICE.md, rule 2). The way of it (the chip's 9 bits as 0-1022 in the
 * frames, the lens walked to its rest in small steps before the supplies go, never thrown) follows
 * Scion-Project/hackios-xnu-kernel drivers/camera/exynos/hakios.ak737x.c (MIT-0, the S9's AK7372), written again.
 * The S10's facts, read as data from LineageOS android_kernel_samsung_exynos9820 @ 5d7843be (GPL-2.0, nothing copied):
 *   [dt]   exynos9820-beyond1lte_camera.dtsi &hsi2c_3 (gpios gpc0 6 and gpc0 7, 400 kHz) with fimc-is-actuator@0C: id 0
 *          (the rear wide sensor), vendor_product_id <0xF3 0x0E> ("AK7374: addr 0xF3, data 0x0E"), vendor_first_pos
 *          120, vendor_first_delay 2000 (us), vendor_use_sleep_mode; no vendor_soft_landing_list, no standby mode.
 *          hsi2c3_bus_in: gpc0-6/7 function 0, pud 0 ("PERIC1 CAM3"), the bank of the sensor's own bus (gpc0-0/1)
 *   [drv]  fimc-is-actuator-ak737x.c/.h: position 9 bits, 0 infinity .. 511 macro (ACTUATOR_RANGE_INF_TO_MAC), register
 *          0x00 = bits [8:1], 0x01 = bit 0 in bit 7 (write_position); CONT1 0x02: 0x00 active, 0x20 sleep. init: the
 *          product read, then (sleep mode) CONT1 = sleep; set_active(1): the first position written (the wide camera
 *          always starts at vendor_first_pos), first_delay, CONT1 = active; set_active(0): CONT1 = sleep
 *   [mod]  fimc-is-device-module-2l4.c NORMAL ON/OFF: the chip's supply VDDAF_COMMON_CAM (277 on, 328 off first), which
 *          B2LCamSensor.h switches with the sensor (S2MPB02 LDO14, 3.3 V), with VDDIO_1.8V_CAM for the bus
 * The bus is bit-banged like the sensor's (B2LCamSensor.h b2l_cs_xfer), on the pins [dt] gives; the hsi2c block is not
 * used. Every bus access is made under the stream's lock: the two buses share gpc0's CON register.
 */
#ifndef B2L_CAMFOCUS_H
#define B2L_CAMFOCUS_H

#define CFO_ADDR        0x0C
#define CFO_PRODUCT     0xF3            /* [dt] */
#define CFO_AK7374      0x0E
#define CFO_CONT1       0x02
#define CFO_ACTIVE      0x00
#define CFO_SLEEP       0x20
#define CFO_FIRST       120u            /* [dt], in the chip's 0-511 */
#define CFO_STEP        24u             /* the walk to rest: 48 of the frames' 1024 a write, 3 ms apart (Scion) */

static struct b2l_batt_bus cfo_bus;
static bool cfo_up_ok;                  /* the chip answered and is active: the frames carry its position */
static uint32_t cfo_pos;                /* 0-511, as last written */

static bool cfo_put(uint8_t reg, uint8_t v)
{
    uint8_t w[2] = { reg, v };
    return b2l_cs_xfer(&cfo_bus, CFO_ADDR, w, 2, nullptr, 0) == BATT_OK;
}
static bool cfo_write_pos(uint32_t p)
{
    if (p > 511) p = 511;
    if (!cfo_put(0x00, (uint8_t)(p >> 1)) || !cfo_put(0x01, (uint8_t)((p & 1) << 7))) return false;
    cfo_pos = p;
    return true;
}

/* with the sensor's supplies on (VDDAF_COMMON_CAM, VDDIO): the product, the first position, active */
static void cfo_up(void)
{
    uint32_t on = 1;
    PE_parse_boot_argn("b2l_camfocus", &on, sizeof(on));
    cfo_up_ok = false;
    if (!on) return;
    cfo_bus = {};
    cfo_bus.pins = b2l_cs_p1; cfo_bus.off[0] = cfo_bus.off[1] = b2l_cs_sensors[0].bus_off;   /* gpc0, as the sensor's */
    cfo_bus.pin[0] = 6; cfo_bus.pin[1] = 7;                                                   /* [dt] gpc0 6, gpc0 7 */
    uint8_t reg = CFO_PRODUCT, id = 0, mode = 0xee;
    int e = b2l_cs_xfer(&cfo_bus, CFO_ADDR, &reg, 1, &id, 1);
    if (e == BATT_OK) { reg = CFO_CONT1; b2l_cs_xfer(&cfo_bus, CFO_ADDR, &reg, 1, &mode, 1); }
    if (e != BATT_OK || id != CFO_AK7374) {
        b2l_diag_record("B2L CAM FOCUS: AK7374 not found at 0x%x on gpc0-6/7: %s, product %02x (want %02x): no focus\n",
            CFO_ADDR, e == BATT_OK ? "answered" : b2l_cs_err(e), id, CFO_AK7374);
        return;
    }
    bool ok = cfo_put(CFO_CONT1, CFO_SLEEP) && cfo_write_pos(CFO_FIRST);   /* [drv] init (sleep mode), then set_active(1) */
    IODelay(2000);                                                          /* [dt] vendor_first_delay */
    ok = ok && cfo_put(CFO_CONT1, CFO_ACTIVE);
    b2l_diag_record("B2L CAM FOCUS: AK7374 (product %02x, mode %02x as found)%s, lens at %u of 511\n", id, mode,
        ok ? " active" : " NOT SET UP (a write had no ack)", cfo_pos);
    cfo_up_ok = ok;
}

/* HAKIOS_CAMERA_FOCUS: a 0 (the furthest) to 1023; anything else (HAKIOS_CAMERA_NO_FOCUS: the kernel's search) ignored */
static void cfo_go(uint32_t a)
{
    if (!cfo_up_ok || a > 1023) return;
    static unsigned misses;
    if (!cfo_write_pos(a >> 1) && misses++ < 5) b2l_diag_record("B2L CAM FOCUS: position %u not written\n", a >> 1);
}

/* the frames' focus: the chip's position in 0-1022, or HAKIOS_CAMERA_NO_FOCUS */
static uint32_t cfo_focus(void) { return cfo_up_ok ? cfo_pos * 2 : 0xffffffffu; }

/* before the supplies go: walked to 0 (infinity, the stop) in small steps, then asleep ([drv] set_active(0)) */
static void cfo_down(void)
{
    if (!cfo_up_ok) return;
    uint32_t from = cfo_pos;
    bool ok = true;
    while (ok && cfo_pos > 0) { ok = cfo_write_pos(cfo_pos > CFO_STEP ? cfo_pos - CFO_STEP : 0); IOSleep(3); }
    ok = cfo_put(CFO_CONT1, CFO_SLEEP) && ok;
    b2l_diag_record("B2L CAM FOCUS: lens from %u to %u, asleep%s\n", from, cfo_pos, ok ? "" : " (a write had no ack)");
    cfo_up_ok = false;
}
#endif /* B2L_CAMFOCUS_H */
