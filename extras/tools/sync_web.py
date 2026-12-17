#!/usr/bin/env python3
"""Copies the shared web core (extras/web) into every example's data folder.

  python extras/tools/sync_web.py          update the examples
  python extras/tools/sync_web.py --check  fail if a copy is out of date (used by CI)

Extra *.js files in a data folder are added to its index.html automatically.
"""
import pathlib, sys

root = pathlib.Path(__file__).resolve().parents[2]
web = root / "extras" / "web"
core = {f.name for f in web.iterdir()} | {"app.js"}
check, stale = "--check" in sys.argv, []

for data in sorted(root.glob("examples/*/data")):
    for src in sorted(web.iterdir()):
        content = src.read_bytes()
        if src.name == "index.html":
            extra = "".join(f'<script src="{f.name}"></script>\n'
                            for f in sorted(data.glob("*.js")) if f.name not in core)
            content = content.replace(b'<script src="app.js">', extra.encode() + b'<script src="app.js">')
        dst = data / src.name
        if not dst.exists() or dst.read_bytes() != content:
            stale.append(str(dst.relative_to(root)))
            if not check:
                dst.write_bytes(content)

print("\n".join(stale) or "All examples are up to date.")
sys.exit(1 if check and stale else 0)
