/* SPDX-License-Identifier: GPL-3.0-only */
/* AMBx's Bluetooth LE MIDI unit (amb_ble.c): Optimist's stack and its WL82 driver (w0ts/optimist, this directory's
 * ble_*.c, hal/fm1_ble.h; README.md) compiled as a unit of its own, so its RAM can go where app_ble.ld puts it, with
 * AMBx's glue around it. The rest of the firmware (amb_bt.c, in main.c's unity build) calls only this:
 *
 *   amb_ble_init(rd)          once at boot: the radio's stored calibration read from stock's VM (flash reads only,
 *                             through rd), the two BLE vectors attached masked. No BLE / RF register is written.
 *                             -> 1 the calibration is there (the radio can start), 0 not (it never starts: NO CAL)
 *   amb_ble_start(mode, a)    the main loop, the first time the option is not Off: the radio's start-up, the stack
 *                             with address a (random static), then amb_ble_mode(mode) -> 0, or -1 without calibration
 *   amb_ble_mode(mode)        the main loop: BT_OFF (no advertising, links left), BT_PERIPH, BT_CENTRAL
 *   amb_ble_poll(ms)          the main loop, often: the central role's scan, pick and connect
 *   amb_ble_in(put)           TIMER5: MIDI from the air into put (1 = taken), and note-offs for what a gone link left
 *   amb_ble_out(pkt, ms)      a USB-MIDI event packet AMBx sends (the caller makes it one producer at a time)
 *   amb_ble_state()           BLES_* (ble_modes.h)
 *   amb_ble_link(...)         the link's interval (us, 0 without one), MIDI messages sent and received
 *   amb_ble_isr_us()          the longest BLE interrupt so far (us)
 *   amb_ble_halt()            an update begins: the link stopped, the BLE interrupts masked for good (this boot) */
#pragma once
#include <stdint.h>
#include "ble_modes.h"

#define AMB_BLE_IRQ_PRIO 5u                 /* the BLE interrupts (29, 45): above the render (3) and TIMER5 (4) */

typedef int (*amb_ble_rd_fn)(uint32_t off, void *dst, uint32_t n);   /* raw flash (SPI) -> 0 ok */

uint32_t amb_ble_init(amb_ble_rd_fn rd);
int amb_ble_start(uint32_t mode, const uint8_t addr[6]);
void amb_ble_mode(uint32_t mode);
void amb_ble_poll(uint32_t ms);
void amb_ble_in(int (*put)(uint32_t pkt));
void amb_ble_out(uint32_t pkt, uint32_t ms);
uint32_t amb_ble_state(void);
void amb_ble_link(uint32_t *interval_us, uint32_t *sent, uint32_t *got);
uint32_t amb_ble_isr_us(void);
const char *amb_ble_why(void);              /* the central role's last failure ("NEEDS PAIR"), or "" */
void amb_ble_halt(void);
