#!/usr/bin/env python3
import subprocess
from pathlib import Path
cmd = [str(Path.home() / "pocketnt-lab/scripts/pocketnt-update.sh"), "--verify"]
out = subprocess.run(cmd, capture_output=True, text=True).stdout
try:
    import termuxgui as tg
    with tg.Connection() as c:
        a = tg.Activity(c); l = tg.LinearLayout(a); t = tg.TextView(a, out, l); b = tg.Button(a, "Refresh", l)
        while True:
            e = c.events.get()
            if e.type == tg.Event.click and e.value["id"] == b.id:
                t.settext(subprocess.run(cmd, capture_output=True, text=True).stdout)
            elif e.type == tg.Event.destroy:
                break
except Exception:
    print(out)
