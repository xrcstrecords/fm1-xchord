#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""XCHORD for fm1-dock: copies FM1-xchord's shared core and its dock glue into this module directory.
The source of truth is FM1-xchord (core/, dock/); this directory only builds it.

  /usr/bin/python3 -I modules/xchord/take.py <path to fm1-xchord>

then the build (tools/build_mac.sh ...) and tests/emu_test.py. FM1-xchord keeps its own copy of this
script (dock/take.py)."""
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILES = {"core/xchord.c": "xchord.c", "core/xchord.h": "xchord.h", "core/xc_app.c": "xc_app.c",
         "core/xc_app.h": "xc_app.h", "core/xc_synth.c": "xc_synth.c", "core/xc_synth.h": "xc_synth.h",
         "dock/xchord_module.c": "xchord_module.c", "dock/module.cfg": "module.cfg",
         "dock/take.py": "take.py"}


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    src = Path(sys.argv[1]).expanduser().resolve()
    for a, b in FILES.items():
        if not (src / a).is_file():
            raise SystemExit(f"take: {src / a} missing (is {src} FM1-xchord?)")
    for a, b in FILES.items():
        if (src / a).resolve() != (HERE / b).resolve():
            shutil.copyfile(src / a, HERE / b)
    rev = subprocess.run(["git", "-C", str(src), "rev-parse", "--short", "HEAD"], capture_output=True, text=True)
    dirty = subprocess.run(["git", "-C", str(src), "status", "--porcelain", "core", "dock"], capture_output=True,
                           text=True).stdout.strip()
    tag = (rev.stdout.strip() or "unknown") + ("+changes" if dirty else "")
    (HERE / "FROM.txt").write_text(f"FM1-xchord {tag}: core/xchord.[ch], core/xc_app.[ch], core/xc_synth.[ch], "
                                   "dock/xchord_module.c\n")
    print(f"take: XCHORD from FM1-xchord {tag} ({len(FILES)} files)")


if __name__ == "__main__":
    main()
