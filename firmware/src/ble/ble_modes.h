/* SPDX-License-Identifier: GPL-3.0-only */
/* Bluetooth's Setup option and its states: shared by the firmware (amb_bt.c, amb_ble.c), the UI and the simulator.
 * (BT_*, not BLE_*: Optimist's stack has a BLE_CENTRAL setting of its own, ble_cfg.h) */
#pragma once

enum { BT_OFF, BT_PERIPH, BT_CENTRAL, BT_NMODES };               /* the Setup option */
/* what it is doing (NOCAL last: the numbers of the others are as the JieLi build had them) */
enum { BLES_OFF, BLES_START, BLES_ADV, BLES_SCAN, BLES_CONNECTING, BLES_CONNECTED,
       BLES_FAILED, BLES_SKIPPED, BLES_NOCAL, BLES_NSTATES };
