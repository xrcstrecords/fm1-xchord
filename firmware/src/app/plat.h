/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-xchord standalone: the panel's labels and the flash objects (AMBx's plat.h, cut down to what panel.c,
 * storage.c and xc_main.c use). */
#pragma once
#include <stdint.h>

/* panel controls, by printed label (panel.c turns them into matrix ids; the same table as AMB-1 / AMBx) */
enum { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC,
       B_OCTDN, B_OCTUP, NB };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, NE };

#define NKEYS 27                       /* F3 .. G5 */

/* persistent storage (storage.c: A/B sectors, CRC, torn-write safe) */
int plat_store_load(uint32_t obj, void *dst, uint32_t max);   /* bytes loaded, < 0 = none / bad */
int plat_store_save(uint32_t obj, const void *src, uint32_t len);   /* 0 = ok */
enum { OBJ_SET, OBJ_PANEL, OBJ_SET_V01, OBJ_NOBJ };  /* (OBJ_PANEL 1, as AMBx: the same calibration record) */
/* flash (storage.c): OBJ_SET 0xFE000 (one sector, 0.2), OBJ_PANEL 0xDC000 (2 sectors), OBJ_SET_V01 0.1's
 * settings at 0xDE000 / 0xDF000 (read only: a 0.1 save is taken once, never written there again) */
