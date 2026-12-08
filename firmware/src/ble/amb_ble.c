/* SPDX-License-Identifier: GPL-3.0-only */
/* AMBx's Bluetooth LE MIDI unit (amb_ble.h): Optimist's stack (ble_stack.c: link layer, host, ATT, BLE-MIDI, the
 * central role at its level 3, the WL82 driver) and its reader of the radio's stored calibration (ble_vm.c), built
 * here as one unit of its own (tools/build.py EN_BLE=1: its RAM in app_ble.ld's BT area), with AMBx's glue:
 *   MIDI in   the stack decodes a host's writes (or, as central, the peripheral's notifications) in the BLE
 *             interrupts into USB-MIDI event packets: channel messages, clock and transport go into in_q; TIMER5
 *             (amb_ble_in) hands them on to midi_in_q, where they act as USB's and the TRS jack's do. No SysEx.
 *   MIDI out  what AMBx sends over USB (amb_ble_out) waits in out_q with its millisecond while the other side listens
 *             (its notifications on, or ours on its characteristic); the stack packs it into the next connection
 *             event, with BLE-MIDI timestamps. When the queue is full the message is dropped, never waited for.
 *   Off       no advertising, no scan, a link left; the notes a gone link left on are ended with note-offs.
 *   Central   (experimental) scans for the BLE-MIDI service, takes a device whose name has "WIDI" in it (else the one
 *             heard most), connects (no pairing: Optimist's BLE_CENTRAL 3), and scans again when the link goes.
 * Interrupts: the stack runs in the two BLE interrupts (29, 45) at AMB_BLE_IRQ_PRIO, above the render (3) and TIMER5
 * (4): the render takes up to a half (5.8 ms) at a time, longer than the link layer's first deadline (the connection's
 * first anchor, 1.25 ms + WinOffset after a CONNECT_IND). Optimist itself runs them at 2, below its audio. The main
 * loop calls the stack only with them held (fm1_ble_irqs_hold), as Optimist's midi_ble.c does. */
#define BLE_API static
#define BLE_DEVICE_NAME "xchord"        /* FM1-xchord: advertised as "xchord" (AMBx's glue, unchanged otherwise) */
#define BLE_NAME_HEX 0
#define BLE_CENTRAL 3                   /* the central role without pairing or encryption (WIDI, controllers) */
#define BLE_DIAG 0                      /* no console here: Optimist's counters and rings compiled out */
#define BLE_HW_IRQ_PRIO 5u              /* (amb_ble.h AMB_BLE_IRQ_PRIO) */
#define FM1_IRQ_UNIT 1                  /* hal/fm1_irq.h without the crash record (main.c's unit has it) */
#ifndef RING_PUBLISH
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#endif
#include "ble_stack.c"
#include "ble_vm.c"
#include "amb_ble.h"

_Static_assert(BLE_HW_IRQ_PRIO == AMB_BLE_IRQ_PRIO, "one priority for the BLE interrupts");
/* the stored calibration is only read (ble_vm.c has no write path); AMBx's own flash writes keep off it: the saves at
 * 0xDC000 / 0xDE000 in FM1-xchord (two sectors each, storage.c) and the update's staging 0xE0000..0xE4FFF (ota.c) */
_Static_assert(BLE_VM_HW >= 0xE5000u && BLE_VM_HW + BLE_VM_HW_SIZE <= 0xFC000u, "the VM is outside AMBx's flash writes");

#define BMQ 64u                         /* MIDI each way (a power of two) */
#define CEN_LISTEN_MS 1500u             /* central: scan at least this long before a pick (names come in scan responses) */
#define CEN_PICK_MS 4000u               /* ... and pick the best heard after this long even without a WIDI */
#define CEN_TRY_MS 5000u                /* initiating: not heard in this long, scan again */
#define CEN_GAP_MS 1000u                /* after a failed attempt or a lost link */
#define CEN_SKIP_MS 60000u              /* a device that wants pairing is passed over this long */

static uint32_t in_q[BMQ], out_q[BMQ], out_ms[BMQ];
static volatile uint32_t in_w, in_r, out_w, out_r;
static volatile uint8_t out_on, release;
static volatile uint32_t n_sent, n_got;
static uint8_t was_conn, up, mode, rf_src;
static uint8_t held[16][16];            /* the notes the other side has on: a bit per note and channel (TIMER5's) */
static struct ble_rf_trims use;

/* ------------------------------------------------------------------ the stack's callbacks (BLE interrupts) --- */

BLE_API void ble_app_state(void)        /* the BLE interrupts, or the main loop with them held */
{
    uint8_t c = (uint8_t)ble_connected();
    out_on = (uint8_t)ble_midi_ready();
    if (!out_on)
        out_r = out_w;                  /* nothing waits for a side that does not listen */
    if (was_conn && !c)
        release = 1;
    was_conn = c;
}

BLE_API int ble_app_midi_peek(uint32_t *pkt, uint32_t *t_ms)
{
    if (out_r == out_w)
        return 0;
    RING_PUBLISH();                     /* the slot read after the index */
    *pkt = out_q[out_r % BMQ];
    *t_ms = out_ms[out_r % BMQ];
    return 1;
}

BLE_API void ble_app_midi_pop(void)
{
    RING_PUBLISH();
    out_r++;
    n_sent++;
}

BLE_API void ble_app_midi_in(uint32_t pkt, uint16_t ts, uint16_t last_ts)
{
    uint32_t cin = pkt & 15u, st = (pkt >> 8) & 0xFFu;
    (void)ts, (void)last_ts;            /* (played when they arrive, as USB's) */
    if (mode == BT_OFF)
        return;
    if (!(cin >= 8u && cin <= 0xEu) && !(cin == 0xFu && (st == 0xF8u || (st >= 0xFAu && st <= 0xFCu))))
        return;                         /* channel messages, clock and transport only (as usb.c takes them) */
    if (in_w - in_r >= BMQ)
        return;
    in_q[in_w % BMQ] = pkt;
    RING_PUBLISH();
    in_w++;
    n_got++;
}

/* ------------------------------------------------------------------------------- MIDI, the firmware's side --- */

void amb_ble_out(uint32_t pkt, uint32_t ms)   /* one producer at a time (amb_bt.c) */
{
    if (!out_on || out_w - out_r >= BMQ)
        return;
    out_q[out_w % BMQ] = pkt;
    out_ms[out_w % BMQ] = ms;
    RING_PUBLISH();
    out_w++;
}

static void note_seen(uint32_t pkt)
{
    uint32_t st = (pkt >> 8) & 0xF0u, ch = (pkt >> 8) & 15u, n = (pkt >> 16) & 0x7Fu;
    if (st == 0x90u && ((pkt >> 24) & 0x7Fu))
        held[ch][n >> 3] |= (uint8_t)(1u << (n & 7u));
    else if (st == 0x80u || st == 0x90u)
        held[ch][n >> 3] &= (uint8_t)~(1u << (n & 7u));
}

static void notes_end(int (*put)(uint32_t pkt))   /* a note-off for each note left on (the next tick if full) */
{
    uint32_t ch, n, left = 0;
    for (ch = 0; ch < 16u; ch++)
        for (n = 0; n < 128u; n++) {
            if (!(held[ch][n >> 3] & (1u << (n & 7u))))
                continue;
            if (put(8u | (0x80u | ch) << 8 | n << 16))
                held[ch][n >> 3] &= (uint8_t)~(1u << (n & 7u));
            else
                left = 1;
        }
    if (!left)
        release = 0;
}

void amb_ble_in(int (*put)(uint32_t pkt))   /* TIMER5 */
{
    while (in_r != in_w) {
        RING_PUBLISH();
        if (!put(in_q[in_r % BMQ]))
            return;                     /* midi_in_q is full: the next tick */
        note_seen(in_q[in_r % BMQ]);
        RING_PUBLISH();
        in_r++;
    }
    if (release)
        notes_end(put);                 /* (after what the other side had sent) */
}

/* ------------------------------------------------------------------------- the central role (main loop) --- */

enum { CP_IDLE, CP_SCAN, CP_TRY, CP_LINK, CP_GAP };
static struct {
    uint8_t phase;
    uint32_t t0, t_end;                 /* the phase's start, its end (ms) */
    uint32_t last_age;
    struct ble_scan_tab tab;
    uint8_t skip[6], skip_rand, skip_on;   /* a device that asked for pairing (BLE_CENTRAL 3 has none) */
    uint32_t skip_until;
    const char *why;                    /* the last attempt's end (0: none) */
} cen;

static int name_has_widi(const char *s)
{
    for (; s[0]; s++)
        if ((s[0] | 0x20) == 'w' && (s[1] | 0x20) == 'i' && (s[2] | 0x20) == 'd' && (s[3] | 0x20) == 'i')
            return 1;
    return 0;
}

/* the device to connect to: a WIDI first, else the one heard most; none (-1) yet */
static int cen_pick(uint32_t ms)
{
    uint8_t idx[BLE_SCAN_N];
    uint32_t n = ble_scan_list(&cen.tab, idx), i, best_hits = 0;
    int best = -1;
    for (i = 0; i < n; i++) {
        const struct ble_found *e = &cen.tab.e[idx[i]];
        if (cen.skip_on && (int32_t)(ms - cen.skip_until) < 0 && e->addr_rand == cen.skip_rand &&
            ble_eq(e->addr, cen.skip, 6))
            continue;
        if (name_has_widi(e->name))
            return idx[i];
        if (best < 0 || e->hits > best_hits) {
            best = idx[i];
            best_hits = e->hits;
        }
    }
    return ms - cen.t0 >= CEN_PICK_MS ? best : -1;
}

static void cen_phase(uint8_t ph, uint32_t ms, uint32_t len)
{
    cen.phase = ph;
    cen.t0 = ms;
    cen.t_end = ms + len;
}

static void cen_scan(uint32_t ms)       /* (the link layer scans by itself whenever enabled, wanted and idle) */
{
    ble_scan_clear(&cen.tab);
    cen_phase(CP_SCAN, ms, 0);
}

static void cen_try(int i, uint32_t ms)
{
    struct ble_peer p;
    int ok;
    ble_zero((uint8_t *)&p, sizeof p);
    ble_cpy(p.addr, cen.tab.e[i].addr, 6);
    p.addr_rand = cen.tab.e[i].addr_rand;
    fm1_ble_irqs_hold(1);
    ok = ble_central_connect(&p);
    fm1_ble_irqs_hold(0);
    if (ok)
        cen_phase(CP_TRY, ms, CEN_TRY_MS);
    else
        cen_phase(CP_GAP, ms, CEN_GAP_MS);
}

static const char *cen_why(uint8_t f)
{
    switch (f) {
    case BLE_CF_NO_MIDI: return "NO MIDI SVC";
    case BLE_CF_NEED_PAIR: return "NEEDS PAIR";
    case BLE_CF_GATT: return "GATT ERROR";
    default: return ble_central_code() == BLE_ERR_CONN_FAILED ? "NO LINK" : "LINK LOST";
    }
}

void amb_ble_poll(uint32_t ms)
{
    uint8_t pdu[2 + 37];
    uint16_t rssi;
    uint8_t n;
    if (!up)
        return;
    while ((n = ble_ll_scan_take(pdu, &rssi)) != 0)   /* (drained in every mode: the ring never fills up) */
        if (mode == BT_CENTRAL && cen.phase == CP_SCAN)
            ble_scan_add(&cen.tab, pdu, n, rssi, ms);
    if (mode != BT_CENTRAL) {
        cen.phase = CP_IDLE;
        return;
    }
    if (ms - cen.last_age >= 1000u) {
        cen.last_age = ms;
        ble_scan_age(&cen.tab, ms);
    }
    switch (cen.phase) {
    case CP_IDLE:
        cen_scan(ms);
        return;
    case CP_SCAN: {
        int i;
        if (ble_connected() || ms - cen.t0 < CEN_LISTEN_MS)
            return;                     /* (a host's link to us is being left: amb_ble_mode) */
        if ((i = cen_pick(ms)) >= 0)
            cen_try(i, ms);
        return;
    }
    case CP_TRY:
        if (ble_central_state() == BLE_CS_SETUP || ble_central_state() == BLE_CS_READY) {
            cen_phase(CP_LINK, ms, 0);
            cen.why = 0;
            return;
        }
        if (ble_ll_initiating() && (int32_t)(ms - cen.t_end) < 0)
            return;
        fm1_ble_irqs_hold(1);           /* not heard in time (or the attempt already ended): scan again */
        ble_central_cancel();
        fm1_ble_irqs_hold(0);
        if (ble_central_fail() != BLE_CF_NONE)
            cen.why = cen_why(ble_central_fail());
        cen_phase(CP_GAP, ms, CEN_GAP_MS);
        return;
    case CP_LINK:
        if (ble_central_state() != BLE_CS_IDLE)
            return;
        cen.why = cen_why(ble_central_fail());
        if (ble_central_fail() == BLE_CF_NEED_PAIR) {
            ble_cpy(cen.skip, bcen.peer.addr, 6);   /* (ble_central.c's: the attempt's peer) */
            cen.skip_rand = bcen.peer.addr_rand;
            cen.skip_on = 1;
            cen.skip_until = ms + CEN_SKIP_MS;
        }
        cen_phase(CP_GAP, ms, CEN_GAP_MS);
        return;
    default:                            /* CP_GAP */
        if ((int32_t)(ms - cen.t_end) >= 0)
            cen_scan(ms);
        return;
    }
}

const char *amb_ble_why(void) { return mode == BT_CENTRAL && cen.why ? cen.why : ""; }

/* ------------------------------------------------------------------------------- on, off, the radio, state --- */

static int vm_rd(void *ctx, uint32_t off, uint8_t *dst, uint32_t n)
{
    return ((amb_ble_rd_fn)ctx)(off, dst, n);
}

uint32_t amb_ble_init(amb_ble_rd_fn rd)
{
    struct ble_vm_info info;
    struct ble_rf_trims vm;
    uint8_t copy[BLE_RF_COPY_SIZE];     /* (no copy is kept: AMBx stores nothing for Bluetooth) */
    int complete, save;
    ble_zero(copy, sizeof copy);
    complete = ble_vm_scan(vm_rd, (void *)rd, &info, &vm, 0, 0);
    rf_src = (uint8_t)ble_rf_choose(complete, &vm, info.area, copy, &use, &save);
    ble_hw_wl82_attach();               /* the two vectors, masked: no BLE / RF register written */
    return rf_src != BLE_RF_NONE;
}

int amb_ble_start(uint32_t m, const uint8_t addr[6])
{
    if (!up) {
        if (rf_src == BLE_RF_NONE)
            return -1;                  /* never transmit uncalibrated (Optimist's rule) */
        fm1_ble_irqs_hold(1);
        ble_init(addr, 1);              /* (a random static address: amb_bt.c makes it from the flash's id) */
        ble_hw_wl82_start(&use);        /* the radio's start-up program and the baseband (hal/fm1_ble.h) */
        up = 1;
        mode = BT_OFF;
    }
    amb_ble_mode(m);
    return 0;
}

void amb_ble_mode(uint32_t m)
{
    if (!up)
        return;
    fm1_ble_irqs_hold(1);
    mode = (uint8_t)m;
    if (m == BT_OFF) {
        if (ble_ll_initiating())
            ble_central_cancel();
        ble_enable(0);                /* advertising or the scan stopped; a link asked to end */
        ble_ll_scan(0);
        release = 1;
    } else if (m == BT_PERIPH) {
        if (ble_ll_initiating() || ble_ll_central())
            ble_central_cancel();       /* (our link out ends; then the link layer advertises) */
        ble_ll_scan(0);
        ble_enable(1);
    } else {
        ble_ll_scan(1);                 /* scan instead of advertising */
        ble_enable(1);
        if (ble_connected() && !ble_ll_central())
            ble_ll_disconnect(BLE_ERR_REMOTE_USER);   /* a host's link to us ends (then: the scan) */
        cen.phase = CP_IDLE;
        cen.why = 0;
    }
    ble_app_state();
    fm1_ble_irqs_hold(0);
}

uint32_t amb_ble_state(void)
{
    if (!up)
        return rf_src == BLE_RF_NONE ? BLES_NOCAL : BLES_OFF;
    if (mode == BT_OFF)
        return BLES_OFF;
    if (ble_connected())
        return ble_midi_ready() ? BLES_CONNECTED : BLES_CONNECTING;
    if (mode == BT_CENTRAL)
        return ble_ll_initiating() ? BLES_CONNECTING : BLES_SCAN;
    return BLES_ADV;
}

void amb_ble_link(uint32_t *interval_us, uint32_t *sent, uint32_t *got)
{
    *interval_us = up ? (uint32_t)ble_ll_interval() * 1250u : 0u;
    *sent = n_sent;
    *got = n_got;
}

uint32_t amb_ble_isr_us(void) { return ble_hw_stat.isr_max_ticks / FM1_TICKS_PER_US; }

void amb_ble_halt(void)                 /* the main loop, before an update writes the flash */
{
    if (!up)
        return;
    fm1_ble_irqs_hold(1);               /* (for the rest of this boot) */
    ble_hw_adv_stop();                  /* whatever runs on the link (advertising, scan, a connection) stops */
    out_on = 0;
    up = 0;                             /* (amb_bt.c never starts it again this boot) */
}
