#!/usr/bin/env python3
"""Make b2l_camsensor_setfiles.h: the rear camera sensors' register tables for drivers/camera/B2LCamSensor.h.

The tables are Samsung's (GPL-2.0, the Galaxy S10's camera driver, fimc-is2) and hold the sensors' RAM patches ("TnP",
written through 0x6F12): firmware, which this repository does not carry. So they are made at build time from LineageOS's
android_kernel_samsung_exynos9820 at a pinned commit, each source file checked against its SHA-256, and the output is
git-ignored (drivers/camera/generated/). Without this header the driver still builds: it powers the sensors and reads
their IDs, and says that it has no tables.

Taken, setfile A of each (the device tree's setfile: 2L4 "default" = A unless USE_FLIP_WIDE_SENSOR, which beyond1lte does
not define; 3M3 and 3P9 "setA"):
  S5K2L4  Reset_TnP, Global, mode 5  2016x1512 at 30 (fimc-is-device-module-2l4.c: 4 lanes, 1352 Mb/s)
  S5K3M3  Global,            mode 5  2016x1512 at 30 (fimc-is-device-module-3m3.c: 4 lanes, 1196 Mb/s)
  S5K3P9  Global,            mode 10 2304x1728 at 60 (fimc-is-device-module-3p9.c: 4 lanes, 2054 Mb/s)
Each table is Samsung's u32 triplets as they are: {register, value, bytes}, or {0xF0000001 BURST_ADDR, register, _},
{0xF0000002 BURST_DATA, 16-bit value, _}..., {0xF0000003 DELAY, microseconds, _} (fimc-is-helper-i2c.h).

  usage: mk-camsensor-setfiles.py [--from DIR] [--output FILE]
  --from DIR: the three setA headers already downloaded there (no network); they are checked all the same.
"""
import argparse, hashlib, pathlib, re, sys, urllib.request

COMMIT = '5d7843bef4015ba4bc1d4d65e368cb9b31c62f2d'   # lineage-22.2, 12 December 2026
BASE = ('https://raw.githubusercontent.com/LineageOS/android_kernel_samsung_exynos9820/' + COMMIT +
        '/drivers/media/platform/exynos/fimc-is2/sensor/module_framework/cis/')
FILES = {
    'fimc-is-cis-2l4-setA.h': '858bcedcff68dcd4671a09234a959a36a82ded6b5903ca6f07fa448c95362c7b',
    'fimc-is-cis-3m3-setA.h': 'f1f2c003e0dee60525a6b5bfe35a17a06969d56aa090102f5479fb0ab6130c34',
    'fimc-is-cis-3p9-setA.h': '59e9e8cb37226cf3b25400e3180f6a0ab8d96ceada3164a0b3fa5a89156afac5',
}
# (output name, source file, Samsung's array)
TABLES = [
    ('b2l_cs_2l4_tnp', 'fimc-is-cis-2l4-setA.h', 'sensor_2l4_setfile_A_Reset_TnP'),
    ('b2l_cs_2l4_global', 'fimc-is-cis-2l4-setA.h', 'sensor_2l4_setfile_A_Global'),
    ('b2l_cs_2l4_mode', 'fimc-is-cis-2l4-setA.h', 'sensor_2l4_setfile_A_2016x1512_30fps'),
    ('b2l_cs_3m3_global', 'fimc-is-cis-3m3-setA.h', 'sensor_3m3_setfile_A_Global'),
    ('b2l_cs_3m3_mode', 'fimc-is-cis-3m3-setA.h', 'sensor_3m3_setfile_A_2016x1512_30fps'),
    ('b2l_cs_3p9_global', 'fimc-is-cis-3p9-setA.h', 'sensor_3p9_setfile_A_Global'),
    ('b2l_cs_3p9_mode', 'fimc-is-cis-3p9-setA.h', 'sensor_3p9_setfile_A_2304x1728_60fps'),
]
MODES = {'I2C_MODE_BURST_ADDR': 0xF0000001, 'I2C_MODE_BURST_DATA': 0xF0000002, 'I2C_MODE_DELAY': 0xF0000003}


def table(text, name):
    m = re.search(r'const\s+u32\s+' + re.escape(name) + r'\s*\[\s*\]\s*=\s*\{(.*?)\};', text, re.S)
    if not m:
        sys.exit(f'{name}: not found')
    body = re.sub(r'/\*.*?\*/|//[^\n]*', ' ', m.group(1), flags=re.S)
    if re.search(r'^\s*#', body, re.M):
        sys.exit(f'{name}: has preprocessor lines, not taken as is')
    words = []
    for tok in filter(None, (t.strip() for t in body.split(','))):
        words.append(MODES[tok] if tok in MODES else int(tok, 0))
    if not words or len(words) % 3:
        sys.exit(f'{name}: {len(words)} words, not triplets')
    for i in range(0, len(words), 3):
        reg, _, size = words[i:i + 3]
        # Samsung's writer sends a data run to the address of the BURST_ADDR just before it: nothing else is taken
        if reg == MODES['I2C_MODE_BURST_DATA'] and (i == 0 or words[i - 3] not in (MODES['I2C_MODE_BURST_ADDR'], reg)):
            sys.exit(f'{name}: entry {i // 3} is burst data with no burst address before it')
        if reg not in MODES.values() and (reg > 0xFFFF or size not in (1, 2)):
            sys.exit(f'{name}: entry {i // 3} {words[i:i + 3]} is neither a write of 1 or 2 bytes nor a burst or delay')
    return words


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--from', dest='src', type=pathlib.Path)
    ap.add_argument('--output', type=pathlib.Path,
                    default=pathlib.Path(__file__).resolve().parents[2] / 'drivers/camera/generated/b2l_camsensor_setfiles.h')
    a = ap.parse_args()
    texts = {}
    for f, sha in FILES.items():
        data = (a.src / f).read_bytes() if a.src else urllib.request.urlopen(BASE + f, timeout=60).read()
        got = hashlib.sha256(data).hexdigest()
        if got != sha:
            sys.exit(f'{f}: sha256 {got}, expected {sha}')
        texts[f] = data.decode()
    out = [f'/* Made by tools/host/mk-camsensor-setfiles.py from LineageOS android_kernel_samsung_exynos9820 at {COMMIT}',
           ' * (Samsung, GPL-2.0). Holds sensor firmware patches: never commit this file. */',
           '#define B2L_CAMSENSOR_SETFILES 1']
    for oname, f, name in TABLES:
        w = table(texts[f], name)
        out.append(f'/* {f}: {name}, {len(w) // 3} entries */')
        out.append(f'static const uint32_t {oname}[] = {{')
        out += ['\t' + ', '.join(f'0x{x:x}' for x in w[i:i + 12]) + ',' for i in range(0, len(w), 12)]
        out.append('};')
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_text('\n'.join(out) + '\n')
    print(f'{a.output}: {len(TABLES)} tables')


if __name__ == '__main__':
    main()
