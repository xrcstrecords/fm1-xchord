/* SPDX-License-Identifier: GPL-3.0-only */
/* app.ld for the BLE test builds (EN_BLE=1): the same map, plus the BLE unit (src/ble/amb_ble.c: Optimist's stack,
 * tools/build.py builds it as build/ble/amb_ble.o). Its code and constants run from XIP with the rest (.text: IRQs
 * are off while the flash is busy, so none of it runs then); its one RAM routine (the radio's crystal ramp,
 * fm1_rf_burst_run) goes in .ram_text with AMBx's. Its data and bss go in the RAM after .ram_text, up to the STATUS
 * area crt0 writes (0x01C07F00): the RAM-run debug reserve is the BLE unit's in these builds. AMBx's own RAM and
 * pool are as in app.ld (main_fm1.c copies .bt_data and clears .bt_bss at boot). */
MEMORY
{
    XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0x8DFBC
    RAMTEXT (rwx): ORIGIN = 0x01C00000, LENGTH = 0x7F00
    RAM    (rwx) : ORIGIN = 0x01C08000, LENGTH = 96K
    POOL   (rw)  : ORIGIN = 0x01C20000, LENGTH = 0x54000
    NOINIT (rw)  : ORIGIN = 0x01C7C000, LENGTH = 0x3D50
}
SECTIONS
{
    .text : { KEEP(*(.text.crt0)) *(.text*) KEEP(*(.rodata.ble_marker)) *(.rodata*) . = ALIGN(4); _etext = .; } > XIP
    .ram_text : { _rt_start = .; KEEP(*(.ram_text*)) . = ALIGN(4); _rt_end = .; } > RAMTEXT AT > XIP
    _rt_load = LOADADDR(.ram_text);
    .bt_data : {
        . = ALIGN(4); _btdata_start = .;
        *amb_ble.o(.data .data.* .sdata .sdata.*)
        . = ALIGN(4); _btdata_end = .;
    } > RAMTEXT AT > XIP
    _btdata_load = LOADADDR(.bt_data);
    .bt_bss (NOLOAD) : {
        . = ALIGN(4); _btbss_start = .;
        *amb_ble.o(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(4); _btbss_end = .;
    } > RAMTEXT
    _bt_ram_end = 0x01C07F00;
    .data : { . = ALIGN(4); _data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); _data_end = .; } > RAM AT > XIP
    _data_load = LOADADDR(.data);
    .bss (NOLOAD) : { _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    .pool (NOLOAD) : { _pool_start = .; *(.pool*) . = ALIGN(4); _pool_end = .; } > POOL
    .noinit (NOLOAD) : { *(.noinit*) } > NOINIT
    _guard0 = 0x01C74000; _ustack_lo = 0x01C74100; _ustack_top = 0x01C7A000;
    _guard1 = 0x01C7A000; _sstack_lo = 0x01C7A100; _sstack_top = 0x01C7C000;
    /DISCARD/ : { *(.comment) *(.note*) }
}
