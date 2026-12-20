#!/usr/bin/env python3
# Renders a design-system preview (project/components/<Name>/preview.html) to a PNG, as its page shows it: the tokens of
# project/tokens.json as CSS variables (the page makes tokens.css from them), 1920 x 720 unless the @dsCard line says
# otherwise. For comparing a preview with a screenshot of the HMI (scripts/ds-shot.sh).
# usage: <python with playwright> scripts/ds-render.py <tokens.json> <preview.html> <out.png>
import json, re, sys
from playwright.sync_api import sync_playwright
tokens, src, out = sys.argv[1:4]
t = json.load(open(tokens))
vals = {}
for fam in ("color", "spacing", "radius", "screen"):
    for tok in t.get(fam, {}).get("tokens", []):
        v = tok["value"]
        vals[tok["name"]] = v if isinstance(v, str) else next(iter(v.values()))
def resolve(v, depth=0):
    m = re.fullmatch(r"\{(.+)\}", v)
    return resolve(vals[m.group(1)], depth + 1) if m and depth < 8 else v
css = ":root{" + "".join("--%s:%s;" % (k, resolve(v)) for k, v in vals.items())
css += "".join("--font-%s:%s;" % (k, v) for k, v in t["type"]["families"].items()) + "}"
html = open(src).read()
m = re.search(r"@dsCard[^>]*?width=(\d+)[^>]*?height=(\d+)", html)
w, h = (int(m.group(1)), int(m.group(2))) if m else (1920, 720)
html = html.replace("<head>", "<head><style>%s</style>" % css, 1) if "<head>" in html else "<style>%s</style>" % css + html
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={"width": w, "height": h})
    pg.set_content(html, wait_until="networkidle")
    pg.screenshot(path=out)
    b.close()
print("rendered", out, "%dx%d" % (w, h))
