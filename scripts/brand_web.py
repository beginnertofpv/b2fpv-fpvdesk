#!/usr/bin/env python3
"""fpvDESK Web: B2FPV's look and words over fpvDROID's built web receiver (its build/web/site).

Usage: brand_web.py SITE_DIR REPO_DIR [test]
Edits fpvDROID's page in place, by exact text: if fpvDROID changes a piece of it, the build stops here and says
which, instead of shipping a half-branded page. The receiver itself (worker.js, app.js, fpvdroid.wasm) is fpvDROID's.
"""
import shutil
import sys
from pathlib import Path

site, repo = Path(sys.argv[1]), Path(sys.argv[2])
TEST = len(sys.argv) > 3 and sys.argv[3] == "test"  # the page of the version being tried out (site/test)
RELEASES = "https://github.com/beginnertofpv/b2fpv-fpvdesk/releases"
PROJECT = "https://github.com/beginnertofpv/b2fpv-fpvdesk"


def edit(name, pairs):
    p = site / name
    s = p.read_text()
    for old, new in pairs:
        # (a tuple: what one version of fpvDROID or another has there)
        old = next((o for o in (old if isinstance(old, tuple) else (old,)) if o in s), None)
        if old is None:
            sys.exit(f"brand_web: the piece for '{new[:60]}' is no longer in {name}: update scripts/brand_web.py")
        s = s.replace(old, new, 1)
    p.write_text(s)


edit("index.html", [
    ("<title>fpvDROID</title>", "<title>fpvDESK Web | B2FPV</title>"),
    (('content="Analog FPV video receiver in the browser: a TP-Link Archer T4U v3, T3U or T3U Plus over WebUSB."',
      'content="Analog FPV video receiver in the browser: a TP-Link Archer T4U v3, T3U, T3U Plus or T5U Plus, or a '
      'BUFFALO WI-U3-866DHP, over WebUSB."'),
     'content="B2FPV fpvDESK Web: watch analog FPV video in your browser with a cheap RTL8812BU USB Wi-Fi adapter. '
     'No goggles, no receiver."'),
    ('<link rel="icon" href="icon.svg" type="image/svg+xml">', '<link rel="icon" href="icon.png" type="image/png">'),
    ('<link rel="stylesheet" href="style.css">',
     '<link rel="stylesheet" href="style.css">\n<link rel="stylesheet" href="b2fpv.css">'),
    ("<h1>fpvDROID</h1>", '<h1><span class="b2">B2FPV</span> fpvDESK Web</h1>'),
    ('<p class="lead" id="card-text">Analog FPV video in your browser.</p>',
     '<p class="lead" id="card-text">Analog FPV video in your browser. No goggles, no receiver.</p>'),
    (("Plug in your TP-Link Archer T4U v3, T3U or T3U Plus, then click Connect.",
      "Plug in your TP-Link Archer T4U v3, T3U, T3U Plus or T5U Plus, or BUFFALO WI-U3-866DHP, then click Connect."),
     "Plug your RTL8812BU adapter (TP-Link Archer T4U v3, T3U, T3U Plus, or a 0bda:b812 one) into a USB 3 port, "
     "then click Connect."),
    ('<a href="#" id="guide-link">First time on Windows?</a></p>\n  </div>',
     '<a href="#" id="guide-link">First time on Windows?</a></p>\n'
     '    <p class="links"><a href="' + RELEASES + '" target="_blank" rel="noopener">Get the desktop app</a>'
     '<span class="dot">/</span><a href="https://b2fpv.com" target="_blank" rel="noopener">b2fpv.com</a></p>\n'
     '    <p class="credit">The receiver is <a href="https://github.com/Auburn/fpvDROID" target="_blank" '
     'rel="noopener">fpvDROID</a>\'s. GPL-2.0, <a href="' + PROJECT + '" target="_blank" rel="noopener">source</a>.</p>\n'
     '  </div>'),
])
edit("app.js", [
    ("card('fpvDROID needs Chrome or Edge on a computer",
     "card('fpvDESK Web needs Chrome or Edge on a computer"),
])
# the chip's in-place stall fix (fpvDROID arms it only on Android): from the first run, as the desktop app does
edit("worker.js", [
    ("  const m = await createFpvDroid({\n",
     "  const m = await createFpvDroid({\n"
     "    preRun: [(M) => { if (M.ENV && !('WSDR_WEDGE_US' in M.ENV)) M.ENV.WSDR_WEDGE_US = '100'; }],\n"),
])

if TEST:
    edit("index.html", [
        ("fpvDESK Web</h1>", "fpvDESK Web <small>test version</small></h1>"),
        ('<meta charset="utf-8">', '<meta charset="utf-8">\n<meta name="robots" content="noindex">'),
    ])

shutil.copy(repo / "web" / "b2fpv.css", site / "b2fpv.css")
shutil.copy(repo / "assets" / "icon.png", site / "icon.png")
(site / "fonts").mkdir(exist_ok=True)
for f in ["BebasNeue-Regular.ttf", "BarlowCondensed-Medium.ttf", "BarlowCondensed-SemiBold.ttf",
          "OFL-BebasNeue.txt", "OFL-BarlowCondensed.txt"]:
    shutil.copy(repo / "assets" / "fonts" / f, site / "fonts" / f)
print(f"brand_web: {site} is fpvDESK Web")
