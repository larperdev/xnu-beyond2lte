/* Host test of the boot menu logic (boot/xnuloader/XnuLoader/BootMenu.c). */
#include "../boot/xnuloader/XnuLoader/BootMenu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct b2l_menu m;

int
main(void)
{
    /* No key: countdown 5,4,...,1 then a normal boot at exactly 5 s, whatever item was remembered. */
    b2l_menu_init(&m, B2L_MENU_REBOOT, 5000, B2L_START_NORMAL, 1000);
    assert(m.selected == B2L_MENU_REBOOT && b2l_menu_seconds_left(&m, 1000) == 5);
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 1500) == B2L_ACT_NONE);
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 2001) == B2L_ACT_REDRAW && b2l_menu_seconds_left(&m, 2001) == 4);
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 5999) == B2L_ACT_REDRAW);
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 6000) == B2L_ACT_BOOT);
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 9000) == B2L_ACT_NONE);       /* fires once */

    /* Any key stops the countdown; navigation wraps both ways; select returns the item's action. */
    b2l_menu_init(&m, B2L_MENU_COUNT, 5000, B2L_START_NORMAL, 0);
    assert(m.selected == B2L_MENU_BOOT);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 100) == B2L_ACT_REDRAW && m.selected == B2L_MENU_REBOOT && !m.counting);
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 60000) == B2L_ACT_NONE);      /* no boot after a key */
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 200) == B2L_ACT_REDRAW && m.selected == B2L_MENU_BOOT);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 360) == B2L_ACT_REDRAW && m.selected == B2L_MENU_BOOT_MACOS);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 370) == B2L_ACT_BOOT_MACOS);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 540) == B2L_ACT_REDRAW && m.selected == B2L_MENU_HOLD);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 560) == B2L_ACT_HOLD);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 700) == B2L_ACT_REDRAW && m.selected == B2L_MENU_RECOVERY);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 800) == B2L_ACT_RECOVERY);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 1000) == B2L_ACT_REDRAW && m.selected == B2L_MENU_REBOOT);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 1100) == B2L_ACT_REBOOT);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 1300) == B2L_ACT_REDRAW && m.selected == B2L_MENU_BOOT);
    /* "Boot iOS" opens the GPU driver page on the menu's driver (new menus: the default, native); select there boots
     * with the driver under the cursor. */
    assert(m.gpu == B2L_GPU_DEFAULT && B2L_GPU_DEFAULT == B2L_GPU_NATIVE);
    m.gpu = B2L_GPU_OLD;
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 1400) == B2L_ACT_REDRAW && m.gpu_page && m.selected == B2L_GPU_OLD);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 1600) == B2L_ACT_REDRAW && m.selected == B2L_GPU_NATIVE);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 1800) == B2L_ACT_REDRAW && m.selected == B2L_GPU_OLD);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 2000) == B2L_ACT_REDRAW && m.selected == B2L_GPU_PANVK);
    assert(b2l_menu_event(&m, B2L_KEY_BACK, 2200) == B2L_ACT_REDRAW && !m.gpu_page && m.selected == B2L_MENU_BOOT);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 2400) == B2L_ACT_REDRAW && m.gpu_page);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 2600) == B2L_ACT_REDRAW && m.selected == B2L_GPU_PANVK);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 2800) == B2L_ACT_REDRAW && m.selected == B2L_GPU_NATIVE);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 3000) == B2L_ACT_BOOT && m.gpu == B2L_GPU_NATIVE);
    assert(!strcmp(b2l_gpu_name(B2L_GPU_NATIVE), "native") && !strcmp(b2l_gpu_name(B2L_GPU_PANVK), "panvk") &&
           !strcmp(b2l_gpu_name(B2L_GPU_OLD), "old"));
    /* The page opens on the driver the caller remembered; the countdown boots with it, without the page. */
    b2l_menu_init(&m, B2L_MENU_BOOT, 5000, B2L_START_NORMAL, 0);
    m.gpu = B2L_GPU_PANVK;
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 5000) == B2L_ACT_BOOT && m.gpu == B2L_GPU_PANVK && !m.gpu_page);
    b2l_menu_init(&m, B2L_MENU_BOOT, 0, B2L_START_NORMAL, 0);
    m.gpu = B2L_GPU_PANVK;
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 100) == B2L_ACT_REDRAW && m.selected == B2L_GPU_PANVK);

    /* Debounce: the same key within 150 ms is dropped, another key is not, the same key later is taken. */
    b2l_menu_init(&m, B2L_MENU_BOOT, 0, B2L_START_NORMAL, 0);
    assert(!m.counting && b2l_menu_seconds_left(&m, 0) == 0);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 1000) == B2L_ACT_REDRAW && m.selected == 1);
    assert(b2l_menu_event(&m, B2L_KEY_DOWN, 1149) == B2L_ACT_NONE && m.selected == 1);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 1150) == B2L_ACT_REDRAW && m.selected == 0);
    assert(b2l_menu_event(&m, B2L_KEY_UP, 1301) == B2L_ACT_REDRAW && m.selected == 4);
    /* A clock that goes backwards is not a bounce: the key is taken rather than blocked until the clock catches up. */
    assert(b2l_menu_event(&m, B2L_KEY_UP, 10) == B2L_ACT_REDRAW && m.selected == 3);

    /* BACK only stops the countdown. */
    b2l_menu_init(&m, B2L_MENU_HOLD, 5000, B2L_START_NORMAL, 0);
    assert(b2l_menu_event(&m, B2L_KEY_BACK, 10) == B2L_ACT_REDRAW && m.selected == B2L_MENU_HOLD && !m.counting);
    assert(b2l_menu_event(&m, B2L_KEY_BACK, 500) == B2L_ACT_NONE);

    /* Forced starts: no countdown; volume-up start puts the cursor on recovery but does not reboot by itself. */
    b2l_menu_init(&m, B2L_MENU_BOOT, 5000, B2L_START_FORCE_MENU, 0);
    assert(!m.counting && b2l_menu_event(&m, B2L_KEY_NONE, 99999) == B2L_ACT_NONE);
    b2l_menu_init(&m, B2L_MENU_BOOT, 5000, B2L_START_FORCE_RECOVERY, 0);
    assert(!m.counting && m.selected == B2L_MENU_RECOVERY && b2l_menu_event(&m, B2L_KEY_NONE, 99999) == B2L_ACT_NONE);
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 100000) == B2L_ACT_RECOVERY);

    /* A remembered macOS choice only places the cursor: the countdown still boots iOS (B2L_ACT_BOOT). */
    b2l_menu_init(&m, B2L_MENU_BOOT_MACOS, 5000, B2L_START_NORMAL, 0);
    assert(m.selected == B2L_MENU_BOOT_MACOS && m.counting && b2l_menu_event(&m, B2L_KEY_NONE, 5000) == B2L_ACT_BOOT);

    /* B1L-0395: with macOS as the default, the countdown boots macOS; a key still stops it. */
    b2l_menu_init(&m, B2L_MENU_BOOT, 5000, B2L_START_NORMAL, 0);
    m.default_macos = 1;
    assert(b2l_menu_event(&m, B2L_KEY_NONE, 5000) == B2L_ACT_BOOT_MACOS);
    b2l_menu_init(&m, B2L_MENU_BOOT, 5000, B2L_START_NORMAL, 0);
    m.default_macos = 1;
    assert(b2l_menu_event(&m, B2L_KEY_SELECT, 100) == B2L_ACT_REDRAW && m.gpu_page && !m.counting);

    /* An out-of-range remembered value falls back to boot. */
    b2l_menu_init(&m, 77, 5000, B2L_START_NORMAL, 0);
    assert(m.selected == B2L_MENU_BOOT);
    puts("boot menu: countdown, wrap, select, GPU driver page, debounce, back, forced starts PASS");
    return 0;
}
