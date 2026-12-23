/* SPDX-License-Identifier: BSD-2-Clause */
/* Audio lots 3-4 (docs/audio-revue-et-plan.md section 11). Included by b2l_userspace_seed.h after
 * b2l_gl_publish_one(); called from b2l_userspace_before_init().
 * 1. /dev/hakios-audio, mode 0666 (sys/hakios.audio.h of HakiOS): write() takes whole frames, s16 stereo
 *    48 kHz, never blocks, and hands them to b2l_audio_sink() (B2LAudio.h, A6), which keeps what fits;
 *    ioctl 'r' 1 = the volume iOS sets, ioctl 'r' 2 = a log line of the plug-in (audiomxd has no console).
 * 2. HakiOS's AudioServerPlugIn (MIT, Port iOS 26 to S10/audio/plugin), from SYSTEM:/B2L_HAUD_V/ to
 *    /System/Library/Audio/Plug-Ins/HAL/HakiosAudio.driver/, once per version: the bundle carries an empty folder
 *    .B2L_HAUD_V; without it the bundle there is an older one, moved aside to Plug-Ins/HakiosAudio.driver.before-V first
 *    (B1L-0272: v2 = v1 + an I/O trace to this log and a clock domain).
 * Kill switch: b2l_audio_ios=0 (no device, no plug-in). */
#ifndef B2L_AUDIO_SEED_H
#define B2L_AUDIO_SEED_H
#include <sys/conf.h>
#include <sys/ioccom.h>
#include <miscfs/devfs/devfs.h>

extern uint32_t b2l_audio_sink(const int16_t *frames, uint32_t count);   /* B2LAudio.h */
extern void b2l_audio_volume_set(uint32_t below, uint32_t muted);

struct b2l_haud_volume { uint32_t below, muted; };
#define B2L_HAUD_SET_VOLUME _IOW('r', 1, struct b2l_haud_volume)
#define B2L_HAUD_LOG        _IOW('r', 2, char[200])

#define B2L_HAUD_V   "b2l-audio-v3"   /* B1L-0495: HakiOS common f9ef8c6 + B2L changes (userland/hakios-audio) */
#define B2L_HAUD_DRV "/System/Library/Audio/Plug-Ins/HAL/HakiosAudio.driver"
static unsigned b2l_haud_log_lines;

static int
b2l_haud_open(__unused dev_t dev, __unused int flags, __unused int devtype, __unused struct proc *p)
{
	return 0;
}
static int
b2l_haud_close(__unused dev_t dev, __unused int flags, __unused int devtype, __unused struct proc *p)
{
	return 0;
}
static int
b2l_haud_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	int16_t buf[512];   /* 256 frames */
	while (uio_resid(uio) > 0) {
		user_ssize_t n = uio_resid(uio);
		if (n > (user_ssize_t)sizeof(buf)) n = sizeof(buf);
		int e = uiomove((caddr_t)buf, (int)n, uio);
		if (e) return e;
		if (n >= 4) (void)b2l_audio_sink(buf, (uint32_t)(n / 4));   /* what is not taken is lost, as on HakiOS */
	}
	return 0;
}
static int
b2l_haud_ioctl(__unused dev_t dev, u_long cmd, caddr_t data, __unused int flag, __unused struct proc *p)
{
	if (cmd == B2L_HAUD_SET_VOLUME) {
		const struct b2l_haud_volume *v = (const struct b2l_haud_volume *)data;
		b2l_audio_volume_set(v->below, v->muted);
		printf("B2L AUDIO: ios-volume-set below=%u muted=%u\n", v->below, v->muted);
		return 0;
	}
	if (cmd == B2L_HAUD_LOG) {
		// shortcut: the first 1500 plug-in lines of a boot only, so a chatty plug-in cannot fill the log.
		data[199] = 0;
		/* B1L-0517: the HAL's questions about properties the plug-in lacks filled the budget before any real error
		 * (0516: Voice Memos' input never seen); they are dropped */
		if (strnstr(data, "what it does not have", 200) == NULL && b2l_haud_log_lines++ < 1500) {
			printf("B2L AUDIO HAL: %s", data);
		}
		return 0;
	}
	return ENOTTY;
}
static const struct cdevsw b2l_haud_cdevsw = {
	.d_open = b2l_haud_open, .d_close = b2l_haud_close, .d_read = eno_rdwrt,
	.d_write = b2l_haud_write, .d_ioctl = b2l_haud_ioctl, .d_stop = eno_stop,
	.d_reset = eno_reset, .d_ttys = NULL, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_reserved_1 = eno_getc,
	.d_reserved_2 = eno_putc, .d_type = 0,
};

/* B1L-0516: /dev/hakios-mic, 0666: read() gives s16 mono 48 kHz from the main microphone (B2LMic.h), never waits;
 * the capture runs while the device is open */
extern int b2l_mic_open(void);
extern void b2l_mic_close(void);
extern uint32_t b2l_mic_take(int16_t *out, uint32_t max);
static int
b2l_hmic_open(__unused dev_t dev, __unused int flags, __unused int devtype, __unused struct proc *p)
{
	return b2l_mic_open();
}
static int
b2l_hmic_close(__unused dev_t dev, __unused int flags, __unused int devtype, __unused struct proc *p)
{
	b2l_mic_close();
	return 0;
}
static int
b2l_hmic_read(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	int16_t buf[512];
	while (uio_resid(uio) >= 2) {
		user_ssize_t want = uio_resid(uio) / 2;
		uint32_t n = b2l_mic_take(buf, want > 512 ? 512 : (uint32_t)want);
		if (n == 0) break;
		int e = uiomove((caddr_t)buf, (int)(n * 2), uio);
		if (e) return e;
	}
	return 0;
}
static const struct cdevsw b2l_hmic_cdevsw = {
	.d_open = b2l_hmic_open, .d_close = b2l_hmic_close, .d_read = b2l_hmic_read,
	.d_write = eno_rdwrt, .d_ioctl = eno_ioctl, .d_stop = eno_stop,
	.d_reset = eno_reset, .d_ttys = NULL, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_reserved_1 = eno_getc,
	.d_reserved_2 = eno_putc, .d_type = 0,
};

/* B1L-0357: /dev/hakios-haptic, 0666: s16 mono 48 kHz from the plug-in's Actuator; its peak goes to B2LHaptic.h */
extern void b2l_haptic_feed(uint32_t peak, uint32_t frames);
static int
b2l_hhap_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	int16_t buf[256];
	while (uio_resid(uio) > 0) {
		user_ssize_t n = uio_resid(uio);
		if (n > (user_ssize_t)sizeof(buf)) n = sizeof(buf);
		int e = uiomove((caddr_t)buf, (int)n, uio);
		if (e) return e;
		uint32_t peak = 0;
		for (int i = 0; i < n / 2; i++) { uint32_t m = buf[i] < 0 ? (uint32_t)-(int32_t)buf[i] : (uint32_t)buf[i]; if (m > peak) peak = m; }
		b2l_haptic_feed(peak, (uint32_t)(n / 2));
	}
	return 0;
}
static const struct cdevsw b2l_hhap_cdevsw = {
	.d_open = b2l_haud_open, .d_close = b2l_haud_close, .d_read = eno_rdwrt,
	.d_write = b2l_hhap_write, .d_ioctl = eno_ioctl, .d_stop = eno_stop,
	.d_reset = eno_reset, .d_ttys = NULL, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_reserved_1 = eno_getc,
	.d_reserved_2 = eno_putc, .d_type = 0,
};

/* B1L-0518: /dev/hakios-torch, 0666: write a 32-bit little-endian level in thousandths, 0 dark (B2LBattery.h; Scion's
 * protocol, camera_device.c's TorchLevel) */
extern int b2l_torch_level(uint32_t level);
static int
b2l_htorch_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	uint32_t level;
	if (uio_resid(uio) != sizeof(level)) return EINVAL;
	int e = uiomove((caddr_t)&level, sizeof(level), uio);
	return e ? e : b2l_torch_level(level);
}
static const struct cdevsw b2l_htorch_cdevsw = {
	.d_open = b2l_haud_open, .d_close = b2l_haud_close, .d_read = eno_rdwrt,
	.d_write = b2l_htorch_write, .d_ioctl = eno_ioctl, .d_stop = eno_stop,
	.d_reset = eno_reset, .d_ttys = NULL, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_reserved_1 = eno_getc,
	.d_reserved_2 = eno_putc, .d_type = 0,
};

/* B1L-0519: /dev/hakios-camera, 0666, Scion's protocol (userland/camera27/hakios.camera.h). Until the S10's sensor driver
 * exists it gives a test pattern: a grey ramp with a moving white band, RAW10, 30 frames a second, so iOS's capture path
 * (cam.dylib in cameracaptured, the Camera app, the flashlight) can be checked end to end.
 * shortcut: synthetic frames, replaced by the sensor driver's (feuille-de-route: appareil photo principal). */
#define B2L_CAM_W 1280u
#define B2L_CAM_H 960u
#define B2L_CAM_STRIDE (B2L_CAM_W * 5u / 4u)
struct b2l_cam_frame {
	char magic[8];
	uint32_t header_bytes, width, height, stride, format, bayer, black;
	uint64_t sequence, time;
	uint32_t exposure_lines, line_ns, gain, gain_unity, gain_max, frame_lines, frame_lines_min, frame_lines_max, margin;
	uint32_t sensor, focus, reserved[5];
};
extern void IOSleep(unsigned milliseconds);
#include <kern/clock.h>
static uint64_t b2l_cam_seq, b2l_cam_last;
static uint32_t b2l_cam_sensor = 1;
/* B1L-0523: the S5K2L4's own frames (drivers/camera/B2LCamStream.h, boot-arg b2l_camstream=1); ENODEV: the pattern */
extern int b2l_camstream_read(struct uio *uio);
extern void b2l_camstream_reserve(void);
extern int b2l_camstream_command(uint32_t command, uint32_t a, uint32_t b, uint32_t c);
extern void b2l_camstream_close(void);
static int
b2l_hcam_close(dev_t dev, int flags, int devtype, struct proc *p)
{
	b2l_camstream_close();
	return b2l_haud_close(dev, flags, devtype, p);
}
static int
b2l_hcam_read(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct b2l_cam_frame h;
	if (uio_resid(uio) < (user_ssize_t)sizeof(h)) return EINVAL;
	if (b2l_cam_sensor == 1) {
		int se = b2l_camstream_read(uio);
		if (se != ENODEV) return se;
	}
	uint64_t now = mach_absolute_time(), ns = 0;
	absolutetime_to_nanoseconds(now - b2l_cam_last, &ns);
	if (b2l_cam_last && ns < 33333333) IOSleep((unsigned)((33333333 - ns) / 1000000) + 1);
	b2l_cam_last = mach_absolute_time();
	bzero(&h, sizeof(h));
	memcpy(h.magic, "RWFRAME1", 8);
	h.header_bytes = sizeof(h); h.width = B2L_CAM_W; h.height = B2L_CAM_H; h.stride = B2L_CAM_STRIDE;
	h.format = 1; h.bayer = 0; h.black = 64; h.sequence = ++b2l_cam_seq; h.time = b2l_cam_last;
	h.exposure_lines = 1000; h.line_ns = 10000; h.gain = 256; h.gain_unity = 256; h.gain_max = 4096;
	h.frame_lines = 3333; h.frame_lines_min = 3333; h.frame_lines_max = 65535; h.margin = 8;
	h.sensor = b2l_cam_sensor; h.focus = 0xffffffffu;
	int e = uiomove((caddr_t)&h, sizeof(h), uio);
	if (e || uio_resid(uio) <= 0) return e;              /* a header-sized buffer learns the size only */
	static uint8_t line[B2L_CAM_STRIDE];
	for (uint32_t y = 0; y < B2L_CAM_H && uio_resid(uio) > 0 && !e; y++) {
		for (uint32_t x = 0; x < B2L_CAM_W; x += 4) {
			uint32_t v = 64 + x * 800 / B2L_CAM_W + y * 120 / B2L_CAM_H;
			if (((x + (uint32_t)b2l_cam_seq * 8) & 255) < 24) v = 1000;
			uint8_t *o = line + x / 4 * 5;
			o[0] = o[1] = o[2] = o[3] = (uint8_t)(v >> 2);
			o[4] = (uint8_t)((v & 3) * 0x55);
		}
		user_ssize_t n = uio_resid(uio) < (user_ssize_t)B2L_CAM_STRIDE ? uio_resid(uio) : (user_ssize_t)B2L_CAM_STRIDE;
		e = uiomove((caddr_t)line, (int)n, uio);
	}
	return e;
}
static int
b2l_hcam_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct { uint32_t command, bytes, a, b, c, d; } c;
	if (uio_resid(uio) < (user_ssize_t)sizeof(c)) return EINVAL;
	int e = uiomove((caddr_t)&c, sizeof(c), uio);
	if (e) return e;
	if (c.command == 3 && c.a <= 4) b2l_cam_sensor = c.a;  /* HAKIOS_CAMERA_SENSOR: the frames say which was asked */
	else b2l_camstream_command(c.command, c.a, c.b, c.c);
	uio_setresid(uio, 0);                                 /* what follows (a kept picture) is not used */
	return 0;
}
static const struct cdevsw b2l_hcam_cdevsw = {
	.d_open = b2l_haud_open, .d_close = b2l_hcam_close, .d_read = b2l_hcam_read,
	.d_write = b2l_hcam_write, .d_ioctl = eno_ioctl, .d_stop = eno_stop,
	.d_reset = eno_reset, .d_ttys = NULL, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_reserved_1 = eno_getc,
	.d_reserved_2 = eno_putc, .d_type = 0,
};

static void
b2l_audio_seed(vfs_context_t ctx)
{
	int on = 1;
	PE_parse_boot_argn("b2l_audio_ios", &on, sizeof(on));
	if (!on) { printf("B2L AUDIO: ios side disabled (b2l_audio_ios=0)\n"); return; }
	int hmaj = cdevsw_add(-1, &b2l_hhap_cdevsw);
	void *hnode = hmaj < 0 ? NULL : devfs_make_node(makedev(hmaj, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-haptic");
	printf("B2L HAPTIC: /dev/hakios-haptic major=%d node=%d\n", hmaj, hnode != NULL);
	int mmaj = cdevsw_add(-1, &b2l_hmic_cdevsw);
	void *mnode = mmaj < 0 ? NULL : devfs_make_node(makedev(mmaj, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-mic");
	printf("B2L MIC: /dev/hakios-mic major=%d node=%d\n", mmaj, mnode != NULL);
	int tmaj = cdevsw_add(-1, &b2l_htorch_cdevsw);
	void *tnode = tmaj < 0 ? NULL : devfs_make_node(makedev(tmaj, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-torch");
	printf("B2L TORCH: /dev/hakios-torch major=%d node=%d\n", tmaj, tnode != NULL);
	int cmaj = cdevsw_add(-1, &b2l_hcam_cdevsw);
	void *cnode = cmaj < 0 ? NULL : devfs_make_node(makedev(cmaj, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-camera");
	printf("B2L CAMERA: /dev/hakios-camera (test pattern) major=%d node=%d\n", cmaj, cnode != NULL);
	b2l_camstream_reserve();
	int major = cdevsw_add(-1, &b2l_haud_cdevsw);
	void *node = major < 0 ? NULL : devfs_make_node(makedev(major, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-audio");
	int e = 0, moved = 0;
	/* An older bundle (or the empty directory a boot without SYSTEM:/b2l-audio-v3 left behind) is moved aside
	 * first. If that backup name is already taken (a boot failed after moving once), try the next name; never
	 * let a taken backup name block publication. */
	if (b2l_layout_exists(B2L_HAUD_DRV "/." B2L_HAUD_V, ctx) != 1 && b2l_layout_exists(B2L_HAUD_DRV, ctx) == 1) {
		static char backup[160];
		for (unsigned i = 0; i < 16; i++) {
			if (i == 0)
				snprintf(backup, sizeof(backup), "/System/Library/Audio/Plug-Ins/HakiosAudio.driver.before-" B2L_HAUD_V);
			else
				snprintf(backup, sizeof(backup), "/System/Library/Audio/Plug-Ins/HakiosAudio.driver.before-" B2L_HAUD_V "-%u", i + 1);
			if (b2l_layout_exists(backup, ctx) == 1) continue;
			e = b2l_kernel_rename_excl(B2L_HAUD_DRV, backup, ctx);
			if (!e) { moved = 1; break; }
			if (e != EEXIST) break;
		}
		if (!moved) e = 0;   /* publish into the directory as it is */
	}
	if (!e) e = b2l_apps_directory(B2L_HAUD_DRV, ctx);
	if (!e) e = b2l_gl_publish_one(B2L_HAUD_V "/HakiosAudio", B2L_HAUD_DRV "/HakiosAudio", B2L_HAUD_DRV "/.HakiosAudio", ctx);
	if (!e) e = b2l_gl_publish_one(B2L_HAUD_V "/Info.plist", B2L_HAUD_DRV "/Info.plist", B2L_HAUD_DRV "/.Info.plist", ctx);
	if (!e) e = b2l_apps_directory(B2L_HAUD_DRV "/." B2L_HAUD_V, ctx);
	printf("B2L AUDIO: ios-seed /dev/hakios-audio major=%d node=%d plug-in %s older-moved-aside=%d publication error=%d\n",
	    major, node != NULL, B2L_HAUD_V, moved, e);
}
#endif
