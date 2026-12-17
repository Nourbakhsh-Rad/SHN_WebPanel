#!/usr/bin/env python3
"""Builds preview-<Example>.html for every example that has a mock/<Example>.js file.

Re-run after changing an index.html. Other web files are read live (just reload the page).
"""
import pathlib, re

here = pathlib.Path(__file__).resolve().parent
for mock in sorted((here / "mock").glob("*.js")):
    name = mock.stem
    data = here.parents[1] / "examples" / name / "data"
    src = (data / "index.html").read_text(encoding="utf-8")
    src = src.replace("<head>", f'<head>\n<base href="../../examples/{name}/data/">', 1)
    scripts = "".join(f'<script src="../../../extras/data-preview/{p}"></script>\n'
                      for p in (f"mock/{name}.js", "preview_mock.js"))
    src = src.replace('<script src="qr.js"></script>', scripts + '<script src="qr.js"></script>', 1)
    src = re.sub(r"<title>.*?</title>", f"<title>Preview: {name}</title>", src, count=1, flags=re.S)
    (here / f"preview-{name}.html").write_text(src, encoding="utf-8")
    print(f"preview-{name}.html written")
