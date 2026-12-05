#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make Shapes' site for GitHub Pages (https://alects.github.io/shapes-fm1/; FoMni's generator):

  index.html                    what FoMni-1 is, how it plays, and the ways in: try, install, download, source
  img/                          screenshots (docs/img)
  emu/                          FoMni-1 in the browser (build/emu, from web/emu/build.sh), with fm1-reader's
                                words.js and voice in emu/reader/ (the screen in words)
  words/                        the screen reader's words files (web/words, from firmware/words.tsv)
  install/index.html            the web installer (web/shapes_installer.html, with fm1pkg.js, fm1ota.js and
                                the package's metadata inlined; Chrome or Edge, Web MIDI)
  firmware/shapes-VERSION.fwsc    the package the installer writes; also the download

  tools/make_pages.py build/shapes-0.1-beta.fwsc 0.1-beta OUT_DIR

The package must be a release build (./build.sh --release X.Y): its identity, FM-1_7XXYYZZ, is what
the installer checks the download against and what the FM-1 reports after the install."""
import html
import json
import re
import shutil
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SRC / "web"))
from make_site import product_of, strip_module  # noqa: E402  (Felucca's: the package format)

REPO = "https://github.com/" + __import__("os").environ.get("GITHUB_REPOSITORY", "alects/shapes-fm1")

LANDING = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Shapes · a calm music toy for the FM-1</title>
<meta name="description" content="Shapes turns the M-VAVE FM-1 into a calm music toy for a small child: every key plays, chords are shapes on a ring.">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;600&family=Barlow+Semi+Condensed:wght@600;700&display=swap">
<style>
/* light: --muted, --accent-ink and --teal darkened just enough for 4.5:1 on the cream; --accent (the bright coral)
   only for the big title */
:root { --ground: #faf4e8; --ink: #48392f; --muted: #6e5c4b; --rule: #e6dccb; --accent: #e0683a; --accent-ink: #b84a1e; --teal: #1b776e;
        --card: #fffaf1; --focus: #1f6fd1; color-scheme: light; }
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) { --ground: #1c1814; --ink: #f2e8d8; --muted: #b3a28e; --rule: #3a322a; --accent: #f28a5a; --accent-ink: #f28a5a; --teal: #4cc3b6; --card: #26201b; --focus: #79adff; color-scheme: dark; }
}
:root[data-theme="dark"] { --ground: #1c1814; --ink: #f2e8d8; --muted: #b3a28e; --rule: #3a322a; --accent: #f28a5a; --accent-ink: #f28a5a; --teal: #4cc3b6; --card: #26201b; --focus: #79adff; color-scheme: dark; }
:focus-visible { outline: 3px solid var(--focus); outline-offset: 2px; }
body { background: var(--ground); color: var(--ink); margin: 0; padding-inline: 16px; padding-block: 48px 64px;
       font: 400 17px/1.6 "Barlow", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 42rem; margin: 0 auto; }
h1 { font: 700 3rem/1 "Barlow Semi Condensed", "Barlow", sans-serif; margin: 0 0 .5rem; color: var(--accent); }
h2 { font: 700 1.4rem "Barlow Semi Condensed", "Barlow", sans-serif; margin: 2.2rem 0 .6rem; }
.lede { font-size: 1.15rem; margin: 0 0 1.6rem; max-width: 36rem; }
.shots { display: grid; grid-template-columns: repeat(auto-fit, minmax(150px, 1fr)); gap: 12px; margin: 0 0 1.8rem; }
.shots img { width: 100%; height: auto; border-radius: 14px; image-rendering: pixelated; box-shadow: 0 1px 0 var(--rule), 0 6px 18px rgba(72, 57, 47, .12); }
.status { border: 1px solid var(--rule); background: var(--card); border-radius: 14px; padding: 12px 16px; margin: 0 0 1.6rem; }
.ways { display: grid; gap: 12px; margin: 0 0 1rem; }
.ways a { display: block; text-decoration: none; color: var(--ink); background: var(--card); border: 1px solid var(--rule);
          border-radius: 14px; padding: 14px 18px; }
.ways a:hover, .ways a:focus-visible { border-color: var(--accent-ink); }
.ways strong { font: 600 1.25rem "Barlow Semi Condensed", "Barlow", sans-serif; color: var(--accent-ink); display: block; }
.ways span { color: var(--muted); font-size: .95rem; }
table { border-collapse: collapse; width: 100%; font-size: .95rem; }
th, td { border-top: 1px solid var(--rule); padding: 8px 10px 8px 0; vertical-align: top; text-align: left; }
th { font-weight: 600; white-space: nowrap; color: var(--teal); }
p.small { color: var(--muted); font-size: .9rem; }
a { color: var(--accent-ink); }
footer { max-width: 42rem; margin: 0 auto; }
code { font-size: .9em; }
ul.pages { padding-left: 1.2rem; margin: 0 0 1rem; }
ul.pages li { margin: 0 0 .4rem; }
ul.pages b { color: var(--teal); }
.video { position: relative; aspect-ratio: 16 / 9; max-width: 100%; margin: 0 0 1.4rem; border-radius: 14px; overflow: hidden; background: #000; }
.video iframe { position: absolute; inset: 0; width: 100%; height: 100%; border: 0; }
</style>
</head>
<body>
<main>
<h1>Shapes</h1>
<p class="lede">Shapes turns your M-VAVE FM-1 into a calm music toy for a small child. Every key plays a kalimba tine.
The notes light points on a ring; held together they make a shape, and the shape's name is the chord. A friend in the
middle answers on the harp, and in the games a band grows under her as she plays.</p>
<div class="shots">
  <img src="img/ring.png" width="240" height="240" alt="The ring: C, E and G joined into a triangle, the chord's name C above the friend">
  <img src="img/songs.png" width="240" height="240" alt="Songs: Twinkle's path on the ring as she plays it">
  <img src="img/staff.png" width="240" height="240" alt="The staff: what she played, written down in 4/4">
</div>
<div class="status"><strong>Version __VERSION__.</strong> You install and remove it the same way as Felucca, FoMni and
X0X, and the installer can always put M-VAVE's own firmware back. Install at your own risk.</div>
<nav class="ways" aria-label="Get Shapes">
  <a href="emu/"><strong>Try it in the browser</strong><span>Play it right here, with sound. It runs the same code as the FM-1.</span></a>
  <a href="install/"><strong>Install</strong><span>Connect your FM-1 by USB and install from Chrome or Edge. There's nothing to install on your computer.</span></a>
  <a href="firmware/__PKG__"><strong>Download __PKG__</strong><span>For the command-line installer: <code>python3 tools/fm1_install.py __PKG__</code></span></a>
  <a href="__REPO__"><strong>Source</strong><span>On GitHub under GPL-3.0; the toy's core is MIT. Built on FoMni by Charles Vestal, with
  FiMba-1's kalimba by jadamsowers, on Felucca's platform by Leo Kuroshita (Hügelton Instruments); the harp, chord and bass
  voices after Jan125's Chordian.</span></a>
</nav>

<h2 id="playing">For her</h2>
<table aria-labelledby="playing">
<tr><th scope="row">Every key</th><td>Plays. Nothing she plays is wrong: in the games the toy chooses the note, in Keys every key slides into the key.</td></tr>
<tr><th scope="row">KNOB 1</th><td>In free play, turns the shape: every note a half step up or down.</td></tr>
<tr><th scope="row">EDIT</th><td>In free play, mirrors the shape: a major chord becomes its minor, and back.</td></tr>
</table>
<h2 id="grownups">For grown-ups: hold HOME</h2>
<p>Hold HOME for a moment and a band at the bottom of the screen shows the settings. Turn or press, and let HOME go: it is saved.</p>
<table aria-labelledby="grownups">
<tr><th scope="row">ALGORITHM</th><td>The game: free play, songs, shapes, play along, keys &amp; feelings, goodnight.</td></tr>
<tr><th scope="row">PRESETS</th><td>The song, or in Keys the feeling.</td></tr>
<tr><th scope="row">SELECT</th><td>In Keys the home note, round the circle of fifths; otherwise the staff's tempo.</td></tr>
<tr><th scope="row">KNOB 1–4</th><td>Ring or staff; the theme; the kalimba's tines (steel, brass, bronze, aluminium, bamboo, glass); the band's level.</td></tr>
<tr><th scope="row">Buttons</th><td>ARP chord keys · SEQ she plays the tune or the chords · SEL any key or follow the lights · REC play along waits or keeps going · PLAY the click · EDIT C D E or Do Re Mi · GLO the map · FX the friend answers · ENV the key lights · LFO the clef · OCT− OCT+ the loudest it may go.</td></tr>
<tr><th scope="row">Update mode</th><td>HOME, OCT− and OCT+ held for 5 seconds (the web installer doesn't need it).</td></tr>
</table>
</main>
<footer>
<p class="small">To go back to the official firmware, use "Back to the stock firmware" in the installer, or
M-VAVE's own updater, M-UPGRADE, from <a href="https://www.m-vave.com/download">m-vave.com/download</a>. M-VAVE and FM-1 are
trademarks of their owners. Shapes is not affiliated with M-VAVE.</p>
</footer>
</body>
</html>
"""


def main(pkg, version, out):
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_7\d{6}", product):
        raise SystemExit(f"{pkg}: identity {product!r}: make a release build (./build.sh --release X.Y)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no update loader in it")
    name = f"shapes-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    if out.exists():
        shutil.rmtree(out)
    for d in ("install", "firmware"):
        (out / d).mkdir(parents=True)
    shutil.copy(pkg, out / "firmware" / name)
    page = (SRC / "web" / "shapes_installer.html").read_text(encoding="utf-8").replace("__REPO__", REPO)
    lib = strip_module((SRC / "web" / "fm1pkg.js").read_text(encoding="utf-8")) + "\n" + \
        strip_module((SRC / "web" / "fm1ota.js").read_text(encoding="utf-8"))
    meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + name})
    for mark in ("/*LIB*/", "/*META*/"):
        if page.count(mark) != 1:
            raise SystemExit(f"shapes_installer.html must contain {mark} once")
    (out / "install" / "index.html").write_text(page.replace("/*LIB*/", lib).replace("/*META*/", meta), encoding="utf-8")
    shutil.copytree(SRC / "docs" / "img", out / "img", dirs_exist_ok=True)
    (out / "index.html").write_text(LANDING.replace("__VERSION__", html.escape(version)).replace("__PKG__", name)
                                    .replace("__REPO__", REPO), encoding="utf-8")
    emu = SRC / "build" / "emu"
    if not (emu / "shapes.wasm").exists():
        raise SystemExit("no build/emu/shapes.wasm: run web/emu/build.sh (Emscripten or zig cc)")
    if not (emu / "reader" / "words.js").exists():
        print("site: no build/emu/reader/ (fm1-reader): the emulator reads its screen as plain text")
    shutil.copytree(emu, out / "emu")
    (out / "emu" / "index.html").write_text((emu / "index.html").read_text(encoding="utf-8").replace("@REPO@", REPO),
                                            encoding="utf-8")
    # the screen reader's words files (fm1-reader): every one ever made, for the devices that point at them
    shutil.copytree(SRC / "web" / "words", out / "words")
    (out / ".nojekyll").write_text("")
    print(f"site: {out}: index.html, install/ ({product}), emu/, words/, firmware/{name} ({len(raw)} B)")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
