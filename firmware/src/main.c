/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-xchord standalone firmware for the M-VAVE FM-1: one compilation unit for the platform and the app, as
 * AMBx's main.c (Felucca's layout, as X0X / AMB-1: the HAL is header-only, so everything that touches it is
 * here). The BLE stack is a unit of its own (ble/amb_ble.c, tools/build.py). Order matters. */
#include <stdint.h>
#ifndef EN_BLE
#define EN_BLE 1                  /* Bluetooth LE MIDI (Optimist's stack, src/ble/) */
#endif
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
/* the keys' force (0.2): Velo's sensing (sense.c, as fm1-dock carries it) on the scan's analog rows */
static void xc_analog(uint32_t col, uint32_t rowbit, uint32_t v, uint32_t driven);
static int xc_analog_drive(uint32_t col, uint32_t rowbit);
#define FM1_INPUT_ANALOG(col, rowbit, v, driven) xc_analog(col, rowbit, v, driven)
#define FM1_INPUT_DRIVE(col, rowbit) xc_analog_drive(col, rowbit)
#include "fm1_input.h"
#include "sense.c"
static void xc_analog(uint32_t col, uint32_t rowbit, uint32_t v, uint32_t driven)   /* (the scan's ISR) */
{
    int id = FM1_KEYMAP[rowbit][col];
    if (id >= 14)
        sense_sample((uint32_t)id - 14u, v, fm1_ticks(), (int)driven);
}
static int xc_analog_drive(uint32_t col, uint32_t rowbit)
{
    int id = FM1_KEYMAP[rowbit][col];
    return id >= 14 && sense_want_drive((uint32_t)id - 14u);
}
#include "fm1_timer.h"
#include "fm1_audio.h"
#include "fm1_lcd_hw.h"
#include "fm1_flash.h"
#include "fm1_xip.h"

#include "libc.c"
#include "lcd.c"
#include "gfx.c"

static volatile uint32_t fm1_ms;  /* milliseconds since boot (TIMER4-based, TIMER5 ISR) */
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")

#include "app/plat.h"

#ifndef EN_VERSION
#define EN_VERSION "DEV"
#endif
#define FELUCCA_OTA 1             /* M-UPGRADE update entry: keeps the web installer and fm1_install.py working */
#define FELUCCA_CDC 0
#define FELUCCA_UAC 0             /* no USB audio (0.4's preview sound is the FM-1's own output only) */
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_800"     /* package identity (tools/build.py) */
#endif
#include "usb.c"
#include "midi_uart.c"            /* the TRS jack's MIDI in (0.4: the clock for EXT sync), Felucca's */

static uint8_t flash_ok;          /* JEDEC id matched at boot */
static void audio_silence(void);
static int st_read(uint32_t off, void *dst, uint32_t n)   /* 256-byte IRQ-off windows */
{
    uint8_t *d = dst;
    while (n) {
        uint32_t k = n > 256u ? 256u : n, f = irq_save();
        int rc = FL_FAR(fl_read_ram)(off, d, k);
        irq_restore(f);
        if (rc)
            return rc;
        off += k;
        d += k;
        n -= k;
    }
    return 0;
}
static int st_erase(uint32_t off)
{
    uint32_t took;
    if (!FL_STORE_OK(off, 0x1000u))
        return -8;
    audio_silence();
    return fl_erase4k(off, &took);
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    if (!FL_STORE_OK(off, n))
        return -8;
    return fl_write(off, src, n);
}
#include "storage.c"

struct bootguard_s { uint32_t magic, failed, pending; };
extern struct bootguard_s bootguard;
#include "ota.c"
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void ota_idle(void) { fm1_wdt_feed(); }
static int ota_in_area(uint32_t off, uint32_t n) { return FL_IN(off, n, OTA_AREA, OTA_AREA + OTA_AREA_LEN); }
static int ota_erase(uint32_t off)
{
    uint32_t took;
    if (!ota_in_area(off, 0x1000u) || (off & 0xFFFu))
        return -8;
    audio_silence();
    return fl_erase4k(off, &took);
}
static int ota_prog(uint32_t off, const void *p, uint32_t n)
{
    if (!ota_in_area(off, n))
        return -8;
    return fl_write(off, p, n);
}
static int ota_fread(uint32_t off, void *p, uint32_t n) { return st_read(off, p, n); }
static void ota_show(uint32_t step, int32_t code)
{
    static const char *const STEP[] = {"", "PACKAGE", "CHECK HEAD", "LOADER", "CONFIRM", "RESTART"};
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 92, 240, &FONT_S, "UPDATE", C_WHITE, 1);
    if (step < 9u) {
        draw_text_box(0, 124, 240, &FONT_S, STEP[step < 6u ? step : 0], C_HI, 1);
        return;
    }
    draw_text_box(0, 124, 240, &FONT_S, code == 1 ? "DRY RUN OK" : "FAILED", C_HI, 1);
    fm1_delay_ms(1500);
}
static void ota_commit(const uint8_t *parm)
{
    bootguard.pending = 0;                              /* intentional reset */
    bootguard.failed = 0;                               /* a new install starts with a clean slate */
    usb_detach();
    fm1_delay_ms(30);
    fm1_enter_update(parm);
}

#include "app/panel.c"
#if EN_BLE
#include "ble/xc_bt.c"
#endif
#include "xchord.c"               /* the shared core (core/, -Icore) */
#include "xc_synth.c"
#include "xc_app.c"
#include "app/xc_main.c"
