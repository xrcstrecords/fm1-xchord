# Bluetooth LE MIDI: Optimist's stack, and AMBx's glue

## Taken from Optimist

The `ble_*.c` / `ble_*.h` files here (all but `amb_*` and `ble_modes.h`), `rf_share.h`, and
`../../hal/fm1_ble.h`, `fm1_ble_rf.h`, `ble_rf_tables_v15.h` are [Optimist](https://github.com/w0ts/optimist)'s,
taken **unchanged** from its commit `d47332762a47afdd724ca704c481adb1c010716e` (2026-10-27; the last change to
these files there: `9fa3ff3f`, 2026-10-26). So are its host tests `tests/ble_*_test.c` (prim, midi, stack, driver,
scan, scan_driver, central, central_driver) and `tests/ble_fake/`, and, for reference, `docs/optimist/BLE-STACK.md`
and `BLE-HW-FACTS.md` (the design, the register facts and their provenance).

- **Licence**: Optimist's Bluetooth files are `GPL-3.0-only OR MPL-2.0` (their SPDX lines; Optimist's
  LICENSING.md). AMBx uses them under GPL-3.0-only, its own licence.
- **Provenance** (Optimist's own account, BLE-STACK.md §1): written from the Bluetooth Core Specification (5.x, LE 1M)
  and the MIDI Association's BLE-MIDI 1.0; the WL82 driver from a fact sheet that a separate reader made from the
  vendor's binaries; no vendor code was copied.
- **The radio's start-up tables** (`hal/ble_rf_tables_v15.h`) are data captured from M-VAVE's stock V15 firmware
  running in an emulator (Optimist's `tools/ble_rf_capture.py`): JieLi's and M-VAVE's values, Apache-2.0
  (GPL-3.0-compatible). `tools/build.py` pins the file's SHA-256 and copies it to `build/gen/ble_rf_tables.h`.
- Not taken: Optimist's firmware glue (`io/midi/midi_ble.c`, `ble_devices.c`, `ble_connect.c`, its UI), the
  pairing it builds at its other levels (not compiled here), Bluetooth Classic, the console tools.

To update: copy the same files from a newer Optimist commit, run `tests/run_tests.sh` and `logs/build_both.sh`
(which runs `tests/ble_emu_test.py`), note the commit here.

## AMBx's own (GPL-3.0-only)

- `amb_ble.c` / `amb_ble.h`: the unit built around the stack (as fm1-dock's `hx.c` is): Optimist's `ble_stack.c` and
  `ble_vm.c` with AMBx's settings (`BLE_CENTRAL 3`: the central role without pairing; `BLE_DIAG 0`; the name
  "AMBx"; the interrupts at priority 5), the MIDI rings, Off / Peripheral / Central, the central role's
  scan-pick-connect (a "WIDI" first), the state for the UI, the update's halt. A separate object, so
  `firmware/app_ble.ld` can put its RAM after `.ram_text`.
- `amb_bt.c`: the firmware's side, in `main.c`'s unity build: the boot guard, HOME at power-on, the address (from
  the flash's unique id: the same every boot, nothing stored), MIDI to and from `midi_in_q` / `plat_midi_out`,
  the state names and the page's note.
- `ble_modes.h`: the Setup option (`BT_*`) and the states (`BLES_*`), shared with the UI and the simulator.
- `tests/host/amb_ble_test.c` (the glue on Optimist's fake engine), `tests/ble_emu_test.py` (the image in fm1-emu),
  `tests/ble_guard_test.py`, `tests/scenarios_ble/` (the page in the simulator).

docs/BLE.md has the design, the build, the owner's test plan and the recovery.
