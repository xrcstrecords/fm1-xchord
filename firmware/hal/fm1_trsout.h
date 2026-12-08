/* SPDX-License-Identifier: GPL-3.0-only */
/* The TRS jack's pin, PH8, as a plain output: for the MIDI-out tester (src/trs_out_test.c, EN_TRSOUT).
 * PH8 is MIDI IN normally (fm1_uart.h: input channel 1 -> UART1 RX); what lies between it and the jack is
 * unknown (no optocoupler seen on the board, 2026-10-18), so the tester finds out.
 *
 * Port H (WL82.h: JL_PORTH at 0x501C0): OUT +0, IN +4, DIR +8 (1 = in), DIE +C, PU +10, PD +14. The
 * TIMER5 ISR may touch port H: every write here is a read-modify-write, so callers hold interrupts off.
 *
 * Later, for a real MIDI out (from the SDK's cpu.a gpio.c bitcode, gpio_output_channle): output channel 0
 * takes its signal from IOMAP_CON1 (0x51020) [11:8], channels 1..3 from IOMAP_CON3 (0x51028) [23:20],
 * [27:24], [31:28] (signal = enum gpio_out_channle & 15, e.g. 1 = UT1_TX). A pin then takes channel n
 * with PU = PD = 1, DIR = out and (OUT, DIE) = (n >> 1, n & 1). */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"

#define FM1_TO_PH_OUT (*(volatile uint32_t *)0x501C0u)
#define FM1_TO_PH_DIR (*(volatile uint32_t *)0x501C8u)
#define FM1_TO_PH_DIE (*(volatile uint32_t *)0x501CCu)
#define FM1_TO_PH_PU  (*(volatile uint32_t *)0x501D0u)
#define FM1_TO_PH_PD  (*(volatile uint32_t *)0x501D4u)
#define FM1_TO_BIT    (1u << 8)

/* PH8 a push-pull output, high (a UART's idle); interrupts off */
FM1_INLINE void fm1_trsout_init(void)
{
    FM1_TO_PH_PU &= ~FM1_TO_BIT;
    FM1_TO_PH_PD &= ~FM1_TO_BIT;
    FM1_TO_PH_DIE &= ~FM1_TO_BIT;
    FM1_TO_PH_OUT |= FM1_TO_BIT;
    FM1_TO_PH_DIR &= ~FM1_TO_BIT;
}

/* interrupts off */
FM1_INLINE void fm1_trsout_set(uint32_t high)
{
    if (high)
        FM1_TO_PH_OUT |= FM1_TO_BIT;
    else
        FM1_TO_PH_OUT &= ~FM1_TO_BIT;
}
