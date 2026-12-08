/* SPDX-License-Identifier: GPL-3.0-only
 * Boot, ISRs and main loop adapted from AMBx's main_fm1.c (branch ble-optimist), itself from X0X's and Felucca's
 * main.c / audio.c, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hugelton Instruments. */
/* FM1-xchord on the FM-1: boot (WDT first, boot-loop guard, guards), LCD, input (TIMER5 10 kHz), audio (ALNK0: the
 * preview sound, core/xc_synth.c, silent when SOUND is OFF), USB-MIDI and the TRS jack's MIDI in, Bluetooth LE
 * MIDI; then the main loop: the panel and the MIDI clock into the app (core/xc_app.c), the strum, the sequencer,
 * the autosave, the screen at up to ~30 frames/s. */
extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _pool_start[], _pool_end[], _rt_start[], _rt_end[], _rt_load[];
#if EN_BLE
extern uint32_t _btdata_start[], _btdata_end[], _btdata_load[], _btbss_start[], _btbss_end[];   /* app_ble.ld */
#endif

/* --------------------------------------------------------------- audio --- */
#define HALF_FRAMES 256u                            /* 5.8 ms at 44.1 kHz */
#define HALF_WORDS (HALF_FRAMES * 2u)
static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));
static xc_app_t app;
static volatile int32_t master_q12 = 2048;          /* the MASTER pot as a gain, Q12 (the main loop's) */
volatile uint32_t xc_audio_us;                      /* the last half's render time (fm1t memr / the emulator) */
volatile uint32_t xc_draw_us_max;                   /* the longest screen update (one xc_app_draw call) */
static volatile uint8_t app_ready;                  /* the app set up: the timer ISR may run its sequencer */
static volatile uint8_t in_timer;                   /* the app runs in the timer ISR now (p_midi: Bluetooth later) */
#if EN_BLE
#define BQ 64u                                      /* the timer ISR's MIDI for Bluetooth, for the main loop */
static uint32_t ble_q[BQ];
static volatile uint32_t ble_qw, ble_qr;
#endif

/* the preview sound into the free half, then as fm1-dock's platform.c: the MASTER pot, the clip, Q15 -> the
 * codec's 24 bits 6 dB under its full scale */
void fm1_alnk0_irq(void)                            /* via isr_alnk0 (hal/fm1_isr.S) */
{
    uint8_t p = fm1_audio_pending();
    fm1_audio_ack_aux(p);
    if (p & FM1_AUDIO_HALF) {
        int32_t *o = &abuf[fm1_audio_free_half() * HALF_WORDS];
        uint32_t i, t0 = fm1_ticks();
        for (i = 0; i < HALF_WORDS; i++)
            o[i] = 0;
        xc_app_audio(&app, o, HALF_FRAMES);
        for (i = 0; i < HALF_WORDS; i++) {
            int32_t v = (o[i] * master_q12) >> 12;
            o[i] = (v > 32767 ? 32767 : v < -32767 ? -32767 : v) << 7;
        }
        xc_audio_us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
        fm1_audio_ack_half();
    }
}
extern void isr_alnk0(void);

static void audio_init(void)
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3);
}
static void audio_silence(void)                     /* IRQs off (a flash erase): the DMA would loop stale audio */
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
}

/* ------------------------------------------------------------ timer --- */
void fm1_timer5_irq(void)
{
    static uint32_t sub;
    fm1_timer5_ack();
    fm1_input_tick();
    if (sub % 5u == 0u) {                           /* 2 kHz: all USB SIE traffic lives here */
        usb_poll();
        uart_midi_poll();                           /* the TRS jack: the same queue */
#if EN_BLE
        ble_midi_poll();                            /* Bluetooth's MIDI in: the same queue */
#endif
    }
    if (++sub == 10u)
        sub = 0;
    {
        static uint32_t last, acc;
        uint32_t now = fm1_ticks();
        acc += now - last;
        last = now;
        while (acc >= 1000u * FM1_TICKS_PER_US) {
            acc -= 1000u * FM1_TICKS_PER_US;
            fm1_ms++;
        }
    }
    /* 0.4.1: the sequencer here, off the main loop (a screen update no longer delays a step): the MIDI clock in at
     * 2 kHz as it arrives, the INT tempo and the strum every ms; what they send goes straight into the USB-MIDI
     * queue this ISR drains. A main loop call that changes the voices holds them off (xc_app_t.busy) for <1 ms */
    if (app_ready) {
        static uint32_t seen_ms;
        if (sub % 5u == 1u) {                       /* (after the 2 kHz polls: what they queued) */
            while (mi_r != mi_w) {
                uint32_t st = (midi_in_q[mi_r % MQ] >> 8) & 0xFFu;
                int ok;
                in_timer = 1;
                ok = xc_app_isr_clock(&app, st, fm1_ms);
                in_timer = 0;
                if (!ok)
                    break;                          /* (busy: the rest next time) */
                mi_r++;
            }
        }
        if (fm1_ms != seen_ms) {
            seen_ms = fm1_ms;
            in_timer = 1;
            xc_app_isr(&app, fm1_ms);
            in_timer = 0;
        }
    }
}
extern void isr_timer5(void);

/* ------------------------------------------------------- the platform --- */

static void p_cv_begin(int32_t w, int32_t h, uint16_t bg) { cv_begin((uint32_t)w, (uint32_t)h, bg); }
static void p_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { cv_rect(x, y, w, h, c); }
static void p_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t c) { cv_text(x, y, big ? &FONT_L : &FONT_S, s, c); }
static int32_t p_text_w(uint32_t big, const char *s) { return text_w(big ? &FONT_L : &FONT_S, s); }
static void p_cv_blit(int32_t x, int32_t y) { cv_blit((uint32_t)x, (uint32_t)y); }

/* LEDs: the picture built off-line and copied one byte per column (Felucca: clearing and relighting would let the
 * 10 kHz scan catch the dark gap and flicker). The levels (hal/fm1_input.h, fm1-dock's scan): lit; the glow
 * (fm1_led_dim, a 4 us pulse a frame, ~1/24); the in-scale keys at the light setting: 1 the glow's pulse, 2 a
 * 12 us pulse (~1/8; both the fm1_led_bg layer), 3 lit one frame in three (~1/3), 4 one in two (fm1_led_fg).
 * The same steps as the dock's led_level (hb_module.h HB_LED_L1..L4). */
static uint8_t led_pos[FM1_NKEY];
static void led_pos_init(void)
{
    uint32_t id, p, r;
    for (id = 0; id < FM1_NKEY; id++) {
        led_pos[id] = 0xFF;
        for (p = 0; p < FM1_NCOL; p++)
            for (r = 1; r < 5u; r++)
                if (FM1_KEYMAP[r][p] == (int8_t)id)
                    led_pos[id] = (uint8_t)((p << 3) | r);
    }
}
static uint32_t xb_of_label(uint32_t b) { return b < B_OCTDN ? b + 2u : b - B_OCTDN; }   /* B_* -> XB_* */
static void p_leds(const uint8_t *keys, const uint8_t *buttons, uint32_t light)
{
    uint8_t nl[FM1_NCOL] = {0}, dl[FM1_NCOL] = {0}, sl[FM1_NCOL] = {0};
    uint32_t i, c, pulse = light <= 2u;
    for (i = 0; i < NB + NKEYS; i++) {
        uint32_t id = i < NB ? panel.btn[i] : 14u + (i - NB);
        uint32_t v = i < NB ? buttons[xb_of_label(i)] : keys[i - NB];
        uint8_t q = led_pos[id];
        if (i == B_PLAY)                            /* PLAY's green LED (keyless position col 8, row PA5) */
            q = (uint8_t)((8u << 3) | 1u);
        if (q == 0xFF || !v)
            continue;
        if (v == XL_LIT)
            nl[q >> 3] |= (uint8_t)(1u << (q & 7u));
        else if (v == XL_SCALE)
            sl[q >> 3] |= (uint8_t)(1u << (q & 7u));
        else
            dl[q >> 3] |= (uint8_t)(1u << (q & 7u));
    }
    fm1_led_bg_ns = (uint16_t)(!pulse ? 0u : light <= 1u ? FM1_GLOW_NS : 12000u);
    fm1_led_fg_div = (uint8_t)(pulse ? 0u : light == 3u ? 3u : 2u);
    for (c = 0; c < FM1_NCOL; c++) {
        fm1_led[c] = nl[c];
        fm1_led_dim[c] = dl[c];
        fm1_led_bg[c] = pulse ? sl[c] : 0u;
        fm1_led_fg[c] = pulse ? 0u : sl[c];
    }
}

/* the last 256 note-ons' times (fm1_ticks, 24 MHz): the emulator tests read them for the sequencer's jitter */
volatile uint32_t xc_mon[256], xc_mon_n;
static void p_midi(uint32_t st, uint32_t d1, uint32_t d2)   /* a USB-MIDI packet, cable 0: USB and Bluetooth */
{
    uint32_t pkt = st >> 4 | st << 8 | d1 << 16 | d2 << 24;
    if ((st & 0xF0u) == 0x90u && d2)
        xc_mon[xc_mon_n++ & 255u] = fm1_ticks();
    midi_out_event(pkt);
#if EN_BLE
    if (!in_timer) {
        ble_midi_out(pkt);
    } else if (ble_qw - ble_qr < BQ) {              /* (ble_midi_out turns the IRQs on: not in the timer ISR) */
        ble_q[ble_qw % BQ] = pkt;
        RING_PUBLISH();
        ble_qw++;
    }
#endif
}
#if EN_BLE
static void ble_q_drain(void)                       /* the main loop: the timer ISR's MIDI to Bluetooth */
{
    while (ble_qr != ble_qw) {
        ble_midi_out(ble_q[ble_qr % BQ]);
        ble_qr++;
    }
}
#endif

int plat_store_load(uint32_t obj, void *dst, uint32_t max) { return flash_ok ? st_load(obj, dst, max) : -1; }
int plat_store_save(uint32_t obj, const void *src, uint32_t len) { return flash_ok ? st_save(obj, src, len) : -9; }
/* one object at 0xFE000: the settings, then the 16 preset slots and the sequence played, packed (0.4: 220 + 2,936
 * B of a sector's 3,840; 0.3's 216 + 2,944 unpacked are read, and written again as 0.4's). Either save writes all
 * of it from the app */
#define REC_V3 (XC_SETTINGS_V2 + XC_PRESET_V3 * XC_NPRESETS)   /* 0.2 .. 0.3's record */
static union {
    struct {
        xc_settings_t s;
        uint8_t store[XC_STORE_SIZE];
    } r;
    uint8_t raw[REC_V3];
} rec;
static int p_save(const void *p, uint32_t n)
{
    (void)p;
    (void)n;
    rec.r.s = app.x.s;
    xc_store_pack(&app.x, app.pre, rec.r.store);
    return plat_store_save(OBJ_SET, &rec.r, sizeof rec.r);
}
static int p_save_presets(const void *p, uint32_t n) { return p_save(p, n); }

#if EN_BLE
static void p_bt_mode(uint32_t m) { ble_set_mode(m); }
static const char *p_bt_state(void)
{
    static char b[40];
    const char *w = ble_state_why();
    uint32_t i = 0;
    const char *s = ble_state_name(ble_state());
    while (*s && i < 20u)
        b[i++] = *s++;
    if (w[0]) {
        b[i++] = ' ';
        while (*w && i < 38u)
            b[i++] = *w++;
    }
    b[i] = 0;
    return b;
}
#endif

static const xc_plat_t PLAT = {p_cv_begin, p_cv_rect, p_cv_text, p_text_w, p_cv_blit, p_leds, p_midi, p_save,
                               p_save_presets,
#if EN_BLE
                               p_bt_mode, p_bt_state,
#else
                               0, 0,
#endif
                               "XCHORD " EN_VERSION, 1, 0};   /* (the timer ISR polls the sequencer) */

/* ------------------------------------------------------------- boot --- */
#define BOOTGUARD_MAGIC 0x42475244u
struct bootguard_s bootguard __attribute__((section(".noinit")));
static uint8_t safe_mode;                           /* two failed boots: no app, USB on (safe_main) */
static uint32_t crash_seen __attribute__((section(".noinit")));

static void hexs(char *b, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(v >> (28u - 4u * i)) & 15u];
    b[8] = 0;
}

static void fm1_fault(const fm1_crash_t *c)
{
    char b[12];
    uint32_t t0;
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 8, 240, &FONT_S, "XCHORD CRASH", C_WHITE, 1);
    hexs(b, c->vec);
    draw_text_box(10, 40, 220, &FONT_S, b, C_WHITE, 0);
    hexs(b, c->pc);
    draw_text_box(10, 60, 220, &FONT_S, b, C_WHITE, 0);
    hexs(b, c->rets);
    draw_text_box(10, 80, 220, &FONT_S, b, C_WHITE, 0);
    t0 = fm1_ticks();
    while ((uint32_t)(fm1_ticks() - t0) < 4000u * 1000u * FM1_TICKS_PER_US)
        ;
    fm1_reboot();
}

static void enter_uboot(const char *why)
{
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 110, 240, &FONT_S, why, C_WHITE, 1);
    fm1_delay_ms(20);
    usb_detach();
    fm1_delay_ms(30);
    bootguard.pending = 0;                          /* intentional reset: not a failed boot */
    fm1_enter_uboot();
}

/* SAFE MODE: it crashed (or hung) twice while starting. Nothing of the app runs; USB is on, so an installer and
 * M-UPGRADE can reach it. PLAY tries again. The chip's own update mode stays the last resort (fm1_cstart). */
static void safe_main(void)
{
    uint32_t t0, play;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 18, 240, &FONT_B, "XCHORD SAFE MODE", C_HI, 1);
    draw_text_box(0, 52, 240, &FONT_S, "IT CRASHED TWICE", C_WHITE, 1);
    draw_text_box(0, 72, 240, &FONT_S, "WHILE STARTING.", C_WHITE, 1);
    draw_text_box(0, 102, 240, &FONT_S, "USB IS ON: REINSTALL.", C_WHITE, 1);
    draw_text_box(0, 172, 240, &FONT_S, "PLAY: TRY AGAIN", C_HI, 1);
    fm1_input_init();
    panel_init();
    usb_start();
    fm1_timer5_start(isr_timer5, 1);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    play = 1u << panel.btn[B_PLAY];
    t0 = fm1_ms;
    for (;;) {
        fm1_wdt_feed();
        usb_retry(fm1_ms);
        if (bootguard.pending && fm1_ms - t0 > 10000u)
            bootguard.pending = 0;
        if ((fm1_in.buttons & play) && fm1_ms - t0 > 500u) {
            bootguard.failed = 0;
            bootguard.pending = 0;
            usb_detach();
            fm1_delay_ms(30);
            fm1_reboot();
        }
        ota_service();
        if (usb.ota_req) {
            usb.ota_req = 0;
            if (flash_ok)
                ota_session();
        }
        if (usb.uboot_req)
            enter_uboot("UBOOT (USB)");
    }
}

static void splash(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    cv_begin(240, 64, C_BLACK);
    {
        int32_t w = text_w(&FONT_L, "xchord");
        cv_text((240 - w) / 2, 0, &FONT_L, "xchord", RGB(255, 184, 70));
        w = text_w(&FONT_S, "chords for the FM-1  " EN_VERSION);
        cv_text((240 - w) / 2, 42, &FONT_S, "chords for the FM-1  " EN_VERSION, RGB(150, 150, 158));
    }
    cv_blit(0, 88);
    lcd_sync();
}

/* ------------------------------------------------------------- the panel --- */
static uint32_t keys_prev;
static uint32_t sense_mask, sense_held;             /* the keys whose force is sensed (0..19); those down */

/* Velo's sensing with fm1-dock's settings for it (dock.c sense_defaults: DRIVE 2, curve 0.70, lightest 1000) */
static void sense_start(void)
{
    uint32_t c;
    for (c = 0; c < FM1_NCOL; c++) {                /* the keys on the analog rows PA7 / PA8 */
        if (FM1_KEYMAP[3][c] >= 14) sense_mask |= 1u << (FM1_KEYMAP[3][c] - 14);
        if (FM1_KEYMAP[4][c] >= 14) sense_mask |= 1u << (FM1_KEYMAP[4][c] - 14);
    }
    sense_init(sense_mask);
    sn_cfg.d_curve = 70;
    sn_cfg.d_ceil = 1000;
    sn_cfg.drive = 2;
    sense_cal_reset();
    fm1_an.drive = 2;
    fm1_an.con = (uint16_t)FM1_ADC_CON(7, 2);      /* (CS-1's: divider 7, delay 2) */
}
static void panel_poll(void)
{
    uint32_t rel, pr = fm1_input_edges(&rel), id, keys, quick, k, e;
    for (id = 0; id < 14u; id++) {                  /* matrix button id -> its label -> fm1-dock's id */
        uint32_t lbl;
        if (!(((pr | rel) >> id) & 1u))
            continue;
        for (lbl = 0; lbl < NB && panel.btn[lbl] != id; lbl++)
            ;
        if (lbl == NB)
            continue;
        if ((pr >> id) & 1u)
            xc_app_button(&app, xb_of_label(lbl), 1);
        if ((rel >> id) & 1u)
            xc_app_button(&app, xb_of_label(lbl), 0);
    }
    keys = fm1_in.notes & ((1u << NKEYS) - 1u);
    quick = fm1_input_note_edges() & ~keys & ~keys_prev;   /* pressed and let go between two passes */
    for (k = 0; k < NKEYS; k++) {                   /* the top row (no force sensing): the scan's edges */
        uint32_t b = 1u << k;
        if (sense_mask & b)
            continue;
        if ((keys & ~keys_prev & b) || (quick & b))
            xc_app_key(&app, k, 1, 0);              /* (velocity 0: the app's FIXED one) */
        if ((keys_prev & ~keys & b) || (quick & b))
            xc_app_key(&app, k, 0, 0);
    }
    keys_prev = keys;
    {   /* the bottom two rows: from their landing, with its velocity (as fm1-dock's main loop) */
        sense_ev_t se;
        while (sense_take(&se)) {
            uint32_t b = 1u << se.key;
            if (se.key >= NKEYS || !(sense_mask & b))
                continue;
            if (se.type == EV_ON && !(sense_held & b)) {
                sense_held |= b;
                xc_app_key(&app, se.key, 1, se.vel ? se.vel : 1u);
            } else if (se.type == EV_OFF && (sense_held & b)) {
                sense_held &= ~b;
                xc_app_key(&app, se.key, 0, 0);
            }
        }
    }
    {
        static const uint8_t ROLE[NE] = {XK_SELECT, XK_ALGORITHM, XK_PRESETS, XK_K1, XK_K2, XK_K3, XK_K4};
        for (e = 0; e < NE; e++) {
            int32_t c = fm1_enc_take(panel.enc[e]) * panel.dir[e];
            if (c)
                xc_app_enc(&app, ROLE[e], c);
        }
    }
    /* (MIDI in, the clock: the timer ISR takes it, 0.4.1) */
    if (fm1_an.master_ok) {                         /* the MASTER pot: the preview's volume (the scan converts it) */
        static int32_t knob = 512 * 16;
        uint32_t k10;
        knob += ((int32_t)fm1_an.master * 16 - knob) / 8;
        k10 = (uint32_t)(knob / 16);
        master_q12 = (int32_t)((k10 * k10) >> 8);
    }
}

static void fm1_main(void)
{
    int n;
    {
        uint32_t f = irq_save();
        flash_ok = FL_FAR(fl_jedec_ram)() == 0x856014u;   /* the expected 1 MiB part, else RAM only */
        irq_restore(f);
        if (flash_ok)
            ota_boot_cleanup();
    }
    lcd_init();
    palette_set(1);
    splash();
    if (safe_mode)
        safe_main();                                /* never returns */
#if EN_BLE
    ble_crashed = fm1_crash.magic == FM1_CRASH_MAGIC && fm1_crash.count != crash_seen;
#endif
    if (fm1_crash.magic == FM1_CRASH_MAGIC && fm1_crash.count != crash_seen) {
        char b[16];                                 /* a crash since the last boot: say so, a moment */
        crash_seen = fm1_crash.count;
        b[0] = 'P';
        b[1] = 'C';
        b[2] = ' ';
        hexs(b + 3, fm1_crash.pc);
        draw_text_box(0, 176, 240, &FONT_S, "RESTARTED AFTER A CRASH", RGB(255, 80, 60), 1);
        draw_text_box(0, 196, 240, &FONT_S, b, C_GRAY, 1);
        fm1_wdt_feed();
        fm1_delay_ms(2500);
        fm1_wdt_feed();
    }
    fm1_input_init();
    panel_init();
    led_pos_init();
    sense_start();
    n = plat_store_load(OBJ_SET, &rec, sizeof rec);
    if (n == (int)sizeof rec.r) {
        xc_app_init(&app, &PLAT, &rec.r.s, sizeof rec.r.s, rec.r.store, sizeof rec.r.store, 0);
    } else if (n == (int)REC_V3) {                  /* 0.2 .. 0.3's */
        xc_app_init(&app, &PLAT, rec.raw, XC_SETTINGS_V2, rec.raw + XC_SETTINGS_V2, REC_V3 - XC_SETTINGS_V2, 0);
    } else {                                        /* 0.1's settings (0xDE000, now the dock's area): read only */
        n = plat_store_load(OBJ_SET_V01, &rec.r.s, sizeof rec.r.s);
        xc_app_init(&app, &PLAT, n > 0 ? &rec.r.s : 0, n > 0 ? (uint32_t)n : 0u, 0, 0, 0);
    }
    xc_seed(&app.x, fm1_ticks());
    app_ready = 1;
    uart_midi_init();                              /* before TIMER5: it read-modify-writes port H too */
    audio_init();
    usb_start();
    /* above ALNK0 (3): the key / encoder / LED matrix is scanned one column per tick */
    fm1_timer5_start(isr_timer5, 4);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    fm1_delay_ms(30);
    if ((fm1_in.buttons & 3u) == 3u)
        panel_setup();                              /* OCT- + OCT+ held at power-on */
#if EN_BLE
    ble_boot(app.x.s.bt);                           /* (not with HOME held, nor after a crash with the radio on) */
#endif
    fm1_delay_ms(300);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    keys_prev = fm1_in.notes & ((1u << NKEYS) - 1u);
    fm1_input_edges(0);
    fm1_input_note_edges();
    xc_app_tick(&app, fm1_ms);
    xc_app_draw(&app, 1);

    for (;;) {
        fm1_wdt_feed();
        usb_retry(fm1_ms);
        if (fm1_ms > 30000u && bootguard.pending) {     /* a crash or hang in the first 30 s counts */
            bootguard.pending = 0;
            bootguard.failed = 0;
        }
        {   /* OCT- + OCT+ held 5 s: update mode (Felucca's, unchanged) */
            static uint32_t t0, shown;
            uint32_t both = (1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]);
            if ((fm1_in.buttons & both) != both) {
                if (shown)
                    xc_app_draw(&app, 1);
                shown = 0;
                t0 = fm1_ms;
            } else if (fm1_ms - t0 > 2000u && fm1_ms - t0 <= 5000u) {
                uint32_t left = (5000u - (fm1_ms - t0) + 999u) / 1000u;
                if (left != shown) {
                    char d[20] = "UPDATE MODE IN 0..";
                    d[15] = (char)('0' + left);
                    draw_text_box(0, 112, 240, &FONT_S, d, C_HI, 1);
                    shown = left;
                }
            } else if (fm1_ms - t0 > 5000u) {
                enter_uboot("UBOOT");
            }
        }
        ota_service();                              /* M-UPGRADE handshake (other SysEx is dropped) */
        if (usb.ota_req) {
            usb.ota_req = 0;
            xc_app_release(&app);
#if EN_BLE
            ble_halt();                             /* an update: the radio quiet for the rest of this boot */
#endif
            if (flash_ok)
                ota_session();                      /* returns only if nothing was committed */
            xc_app_draw(&app, 1);
        }
        if (usb.uboot_req)
            enter_uboot("UBOOT (USB)");
#if EN_BLE
        ble_q_drain();
        ble_poll();                                 /* Bluetooth's central role: scan, pick, connect */
        if (ble_forced_off()) {                     /* it failed before: Off, saved */
            app.x.s.bt = 0;
            app.x.changed++;
        }
#endif
        app.now = fm1_ms;
        panel_poll();
        xc_app_tick(&app, fm1_ms);
        {
            uint32_t t0 = fm1_ticks(), us;
            xc_app_draw(&app, 0);
            us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
            if (us > xc_draw_us_max)
                xc_draw_us_max = us;
        }
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d, p3, src, wdt;
    fm1_time_init();
    fm1_reset_reason();
    p3 = fm1_boot.p3_rst;
    src = fm1_boot.rst_src;
    wdt = fm1_boot.wdt_con;
    fm1_wdt_arm(0x0D);
    if (bootguard.magic != BOOTGUARD_MAGIC) {
        bootguard.magic = BOOTGUARD_MAGIC;
        bootguard.failed = 0;
        bootguard.pending = 0;
        crash_seen = 0;
    }
    if (bootguard.pending)
        bootguard.failed++;
    bootguard.pending = 1;
    if (bootguard.failed >= 4u) {                   /* safe mode failed too: the chip's own update mode */
        bootguard.failed = 0;
        bootguard.pending = 0;
        fm1_enter_uboot();
    }
    p3 |= (bootguard.failed >= 2u) << 8;            /* two failed boots: safe mode (kept past the .bss clear) */
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (d = _pool_start; d < _pool_end; d++)
        *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++)
        *d = *s;
#if EN_BLE
    for (d = _btbss_start; d < _btbss_end; d++)     /* the BLE unit's RAM (app_ble.ld) */
        *d = 0;
    for (s = _btdata_load, d = _btdata_start; d < _btdata_end; s++, d++)
        *d = *s;
#endif
    fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    safe_mode = (uint8_t)(p3 >> 8);
    fm1_boot.p3_rst = (uint8_t)p3;
    fm1_boot.rst_src = src;
    fm1_boot.wdt_con = (uint8_t)wdt;
    fm1_main();
    for (;;)
        ;
}
