/* SPDX-License-Identifier: GPL-3.0-only */
/* Bluetooth LE MIDI, the firmware's half: AMBx's amb_bt.c (branch ble-optimist) for FM1-xchord (the Setup option
 * is xchord's settings' bt, the boot guard's forced Off goes there through ble_forced_off()). Part of main.c's unity
 * build, after usb.c (midi_in_q) and the HAL; the stack is a unit of its own (amb_ble.c, Optimist's, through
 * amb_ble.h).
 *
 * Boot guard: a record in .noinit says the radio ran ("armed"). A boot that follows a crash or a watchdog reset while
 * it was armed starts without it ("OFF: FAILED BEFORE"), and the option goes to Off (kept by the next save).
 * HOME held at power-on skips it for that boot. Safe mode never calls ble_boot. Without the radio's stored
 * calibration (stock's VM at 0xE8000, only read) the radio is never started: NO CALIBRATION. */
#include "ble/amb_ble.h"

#define BLE_MARKER "XCHORD-BLE-OPTIMIST-BUILD" /* in every BLE image (tools/build.py checks it) */
#define BLEG_MAGIC 0x424C4547u                 /* "BLEG" */
static struct { uint32_t magic, armed; } bleg __attribute__((section(".noinit")));
static const char ble_marker[] __attribute__((used, section(".rodata.ble_marker"))) = BLE_MARKER;

static uint8_t ble_st = BLES_OFF, ble_inited, ble_started, ble_off_set, ble_halted;
static uint8_t ble_crashed;                    /* this boot follows a crash (fm1_main sets it) */
static uint8_t ble_cal;                        /* the stored calibration is there */
static const char *ble_why = "";

/* ------------------------------------------------------------------- MIDI --- */
void ble_midi_out(uint32_t pkt)                /* plat_midi_out: the audio ISR or the main loop */
{
    if (!ble_started)
        return;
    fm1_irq_off();                             /* two producers (the render preempts the main loop) */
    amb_ble_out(pkt, fm1_ms);
    fm1_irq_on();
}

static int ble_put(uint32_t pkt)               /* into midi_in_q, as usb.c and the TRS jack do (TIMER5) */
{
    if (mi_w - mi_r >= MQ)
        return 0;
    midi_in_q[mi_w % MQ] = pkt;
    RING_PUBLISH();
    mi_w++;
    return 1;
}
static void ble_midi_poll(void)                /* TIMER5, beside usb_poll */
{
    if (ble_started)
        amb_ble_in(ble_put);
}

/* --------------------------------------------------------------- start --- */
static int ble_flash_rd(uint32_t off, void *dst, uint32_t n) { return flash_ok ? st_read(off, dst, n) : -1; }

static void ble_init_once(void)
{
    if (ble_inited)
        return;
    ble_inited = 1;
    ble_cal = (uint8_t)amb_ble_init(ble_flash_rd);   /* (flash reads; the vectors attached, masked) */
}

/* a static random address from the flash's unique id (the top two bits set, as a static address has them): the
 * same every boot, and nothing stored */
static void ble_make_mac(uint8_t mac[6])
{
    uint8_t uid[16];
    uint32_t h = 2166136261u, g = 0x9E3779B9u, i, f = irq_save();
    FL_FAR(fl_uid_ram)(uid);
    irq_restore(f);
    for (i = 0; i < 16u; i++) {
        h = (h ^ uid[i]) * 16777619u;
        g = (g ^ uid[15u - i]) * 2246822519u;
    }
    for (i = 0; i < 4u; i++)
        mac[i] = (uint8_t)(h >> (8u * i));
    mac[4] = (uint8_t)g;
    mac[5] = (uint8_t)((g >> 8) | 0xC0u);
}

static void ble_start(uint32_t mode)           /* the main loop */
{
    uint8_t mac[6];
    ble_init_once();
    if (!ble_cal) {
        ble_st = BLES_NOCAL;
        return;
    }
    ble_st = BLES_START;
    bleg.armed = 1;                            /* (a crash or a hang from here: the next boot without it) */
    ble_make_mac(mac);
    amb_ble_start(mode, mac);
    ble_started = 1;
}

void ble_boot(uint32_t mode)                   /* fm1_main, after the power-on combos */
{
    if (bleg.magic != BLEG_MAGIC) {
        bleg.magic = BLEG_MAGIC;
        bleg.armed = 0;
    }
    if (bleg.armed && (ble_crashed || (fm1_boot.p3_rst & (1u << 2)))) {
        bleg.armed = 0;                        /* once: the boot after this one tries again if asked */
        ble_st = BLES_SKIPPED;
        ble_why = "OFF: FAILED BEFORE";
        ble_off_set = 1;                       /* Off from now on (xc_main.c saves it: ble_forced_off) */
        return;
    }
    bleg.armed = 0;
    if ((fm1_in.buttons >> panel.btn[B_HOME]) & 1u) {  /* HOME held at power-on: not this boot (letting go */
        ble_st = BLES_SKIPPED;                         /* shows the Garden, the page it starts on anyway) */
        ble_why = "SKIPPED (HOME HELD)";
        return;
    }
    ble_init_once();
    if (mode != BT_OFF)
        ble_start(mode);
    else if (!ble_cal)
        ble_st = BLES_OFF;
}

void ble_halt(void)                            /* the main loop: an update is about to write the flash */
{
    if (!ble_started || ble_halted)
        return;
    amb_ble_halt();
    ble_started = 0;
    ble_halted = 1;
    bleg.armed = 0;
    ble_st = BLES_FAILED;                      /* (shown so; not counted as a failure) */
    ble_why = "STOPPED FOR AN UPDATE";
}

void ble_set_mode(uint32_t mode)               /* the Setup option, from the main loop */
{
    if (ble_halted)
        return;
    if (!ble_started) {
        if (mode != BT_OFF)
            ble_start(mode);                   /* the first time on: the radio starts now */
        else if (ble_st == BLES_NOCAL || ble_st == BLES_SKIPPED)
            ble_st = BLES_OFF;
        return;
    }
    amb_ble_mode(mode);
    bleg.armed = mode != BT_OFF;
}

static void ble_poll(void)                     /* the main loop */
{
    if (!ble_started)
        return;
    amb_ble_poll(fm1_ms);
    ble_st = (uint8_t)amb_ble_state();
}

uint32_t ble_state(void) { return ble_st; }

const char *ble_state_name(uint32_t st)
{
    static const char *const N[BLES_NSTATES] = {"OFF", "STARTING", "ADVERTISING", "SCANNING", "CONNECTING",
                                                "CONNECTED", "FAILED", "SKIPPED", "NO CALIBRATION"};
    return st < BLES_NSTATES ? N[st] : "?";
}
const char *ble_state_why(void) { return ble_why; }
int ble_forced_off(void)
{
    int r = ble_off_set;
    ble_off_set = 0;
    return r;
}

void ble_link(uint32_t *interval_us, uint32_t *sent, uint32_t *got)
{
    if (!ble_inited) {
        *interval_us = *sent = *got = 0;
        return;
    }
    amb_ble_link(interval_us, sent, got);
}

void ble_note(char *b)                         /* for the Bluetooth page's rule (about 10 characters) */
{
    const char *w;
    uint32_t v, i;
    if (ble_halted) {
        str_cpy(b, "UPDATE", 8);
        return;
    }
    if (ble_st == BLES_NOCAL) {
        str_cpy(b, "NO CAL", 8);               /* (stock's VM at 0xE8000 not found) */
        return;
    }
    if (!ble_started) {
        b[0] = 0;
        return;
    }
    w = amb_ble_why();
    if (w[0]) {
        str_cpy(b, w, 12);                     /* the central role's last failure ("NEEDS PAIR" ...) */
        return;
    }
    v = amb_ble_isr_us();                      /* the longest BLE interrupt: "ISR 45 US" */
    str_cpy(b, "ISR ", 5);
    i = 4;
    if (v >= 1000u)
        b[i++] = (char)('0' + v / 1000u % 10u);
    if (v >= 100u)
        b[i++] = (char)('0' + v / 100u % 10u);
    if (v >= 10u)
        b[i++] = (char)('0' + v / 10u % 10u);
    b[i++] = (char)('0' + v % 10u);
    str_cpy(b + i, " US", 4);
}
