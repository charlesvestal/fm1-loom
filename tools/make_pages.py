#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Make the LOOM-8 site for GitHub Pages (https://charlesvestal.github.io/fm1-loom/):

  index.html                    what LOOM-8 is, and the ways in: try, install, download, manual, source
  manual/index.html             docs/MANUAL.md as a page (tools/make_manual.py), its screenshots in img/
  img/                          screenshots (docs/img)
  emu/                          LOOM-8 in the browser (app/build/emu, from ./build.sh --web)
  words/                        the screen reader's words files (app/web/words, from app/words.tsv)
  install/index.html            the web installer (fm1-base's web/installer.html, with fm1ports.js, fm1pkg.js, fm1ota.js and
                                the package's metadata inlined; Chrome or Edge, Web MIDI)
  backup/index.html             backup and restore in the browser (fm1-base's web/backup/index.html: the projects and
                                the user presets; the samples, app/web/backup/extras.js, in a section of the file)
  samples/index.html            the user sample bank in the browser (app/web/samples/: add, replace, rename, reorder,
                                remove; fm1ports.js and loom_samples.js inlined)
  export/index.html             a project's song or a scene as a WAV, from a backup file or read from the FM-1, in the
                                browser (app/web/export/: the page, worker.js and render.js; extras.js written beside them
                                for the backup's samples; the emulator's app.wasm, fetched from ../emu/app.wasm; "Read from
                                the FM-1": export_lib() inlined)
  firmware/loom-VERSION.fwsc    the package the installer writes; also the download
  firmware/loom-VERSION-res.bin the resource region beside it, which the installer writes after it
  firmware/m-bootloader-X.Y.fwsc  m-bootloader (MIT, fm1-base's web/m-bootloader), offered after the firmware

  tools/make_pages.py app/build/loom-0.1.fwsc 0.1 OUT_DIR [app/build/loom-card-0.1.fwsc]
  (with the card build's package: install/card/, its installer, and firmware/loom-card-VERSION.fwsc beside the other)

The package must be a release build (./build.sh --release X.Y): its identity, FM-1_10XXYYZZ, is what
the installer checks the download against and what the FM-1 reports after the install."""
import hashlib
import html
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SRC / "base" / "tools"))
import changelog  # noqa: E402  (what's new: the releases' notes)
import make_site as base_site  # noqa: E402  (fm1-base's: the installer, the backup page, the package format)
from make_site import product_of, strip_module  # noqa: E402

REPO = "https://github.com/charlesvestal/fm1-loom"
# the site's palette: black and white, as the pages' own stylesheets (the export page's), with LOOM-8's magenta for
# links and buttons; the eight track inks (app/pages.c THEMES[0]) only in the header's threads. Every page of the site
# wears it (dress()), whatever names its own stylesheet gives the colours, with a header to go between them.
TRACKS = ["#e6b432", "#d66030", "#a0aa46", "#46aaa0", "#6e96c8", "#b46e96", "#d2aa78", "#96be96"]
PALETTE = {
    "light": {"bg": "#f4f3f1", "card": "#ffffff", "now": "#e8e7e4", "rule": "#dcdbd8", "muted": "#5f5f67", "ink": "#1c1c20",
              "accent": "#b0285f", "on": "#ffffff", "teal": "#2a7a72", "bad": "#b3261e", "focus": "#2f5f9a", "wave": "#9a9aa2"},
    "dark": {"bg": "#000000", "card": "#141418", "now": "#26262c", "rule": "#2e2e34", "muted": "#a2a2aa", "ink": "#ebebee",
             "accent": "#ff5caa", "on": "#1a0010", "teal": "#46aaa0", "bad": "#ff8a80", "focus": "#8fb4e0", "wave": "#5a5a62"},
}


MCARD = "https://github.com/jvitkauskas/m-card"   # the m-card mod (a microSD card for the FM-1): the card build needs it

def tokens(p):
    """the palette under every name the site's pages use for it (the landing's, the manual's, the installer's, the
    backup's, the emulator's, the samples page's)"""
    names = {"bg": ("ground", "bg"), "card": ("card", "panel"), "now": ("now",), "rule": ("rule", "line"),
             "muted": ("muted", "dim"), "ink": ("ink", "fg"), "accent": ("accent",), "on": ("on-accent", "keytext"),
             "teal": ("teal",), "bad": ("bad", "red"), "focus": ("focus",), "wave": ("wave",)}
    out = [f"--{n}: {p[k]};" for k, ns in names.items() for n in ns]
    out.append(f"--key: {p['ink']};")
    return " ".join(out)


SITE_CSS = """<style>
:root { --panel-lit: #e6b432; --panel-lit-ink: #18120e; --panel-lit-white: #f0d58a; --panel-lit-black: #46aaa0;
        --panel-dim: #6b5a2e; --panel-dim-white: #e4d8b4; --panel-dim-black: #8fbdb7; }   /* (the FM-1's lights: fm1panel.js; as app/web/emu) */
:root { %s color-scheme: light; }
@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) { %s color-scheme: dark; } }
:root[data-theme="dark"] { %s color-scheme: dark; }
.lm-top { max-width: 64rem; margin: 0 auto 28px; display: flex; flex-wrap: wrap; align-items: center; gap: .3rem 1.4rem;
          padding: 14px 0 12px; border-bottom: 1px solid var(--rule); font: 600 1rem/1.4 "Barlow", "Helvetica Neue", Arial, sans-serif; }
.lm-top .lm-brand { display: inline-flex; align-items: center; gap: .55rem; color: var(--ink); text-decoration: none;
                    font: 700 1.35rem/1 "Barlow Semi Condensed", "Barlow", sans-serif; letter-spacing: .02em; }
.lm-top .lm-threads { display: inline-flex; gap: 3px; }
.lm-top .lm-threads i { width: 4px; height: 18px; border-radius: 2px; }
.lm-top nav { display: flex; flex-wrap: wrap; gap: .2rem 1.1rem; margin-left: auto; }
.lm-top nav a { color: var(--muted); text-decoration: none; padding: 2px 0; border-bottom: 2px solid transparent; }
.lm-top nav a:hover, .lm-top nav a:focus-visible { color: var(--ink); }
.lm-top nav a[aria-current="page"] { color: var(--ink); border-bottom-color: var(--accent); }
@media (max-width: 520px) { .lm-top nav { margin-left: 0; width: 100%%; } }
</style>""" % (tokens(PALETTE["light"]), tokens(PALETTE["dark"]), tokens(PALETTE["dark"]))

SECTIONS = [("emu/", "Try it"), ("manual/", "Manual"), ("install/", "Install"), ("samples/", "Samples"), ("presets/", "Presets"),
            ("backup/", "Backup"), ("export/", "Export"), ("changes/", "What's new")]   # (no Mirror since 0.19: the firmware has no mirroring)


# what's new: the notes on the installers' pages and on changes/ (tools/changelog.py)
NOTES_CSS = """
  .changes h3 { font-size: 16px; font-weight: 600; margin: 24px 0 8px; }
  .changes h4 { font-size: 14px; font-weight: 600; color: var(--dim); margin: 16px 0 6px; }
  .changes ul { margin: 0 0 14px; padding-left: 20px; }
  .changes li { margin: 0 0 6px; }
  .changes a, .which a { color: var(--accent); }
  .changes { overflow-wrap: anywhere; }
"""
CHANGES_STYLE = """<style>
  body { background: var(--bg); color: var(--fg); margin: 0; padding: 0 16px;
         font: 16px/1.6 "Barlow", -apple-system, BlinkMacSystemFont, "Helvetica Neue", Arial, sans-serif; }
  main { max-width: 42rem; margin: 0 auto; padding: 16px 0 64px; }
  h1 { font: 700 2.2rem/1.1 "Barlow Semi Condensed", "Barlow", sans-serif; margin: 0 0 12px; }
  p { margin: 0 0 14px; }
  a { color: var(--accent); }
  :focus-visible { outline: 3px solid var(--focus); outline-offset: 2px; }
  details { border-top: 1px solid var(--rule); padding: 0 0 4px; }
  details:last-child { border-bottom: 1px solid var(--rule); }
  summary { cursor: pointer; padding: 12px 0; }
  summary h2 { display: inline; font-size: 19px; font-weight: 600; margin: 0 10px 0 4px; }
  summary time { color: var(--dim); font-size: 14px; }
""" + NOTES_CSS + "</style>"


def dress(page, here):
    """a page of the site in the app's colours, with the site's header; here: its section ("" the front page)"""
    up = "../" * here.count("/")                     # (install/card/: two folders down)
    threads = "".join(f'<i style="background:{c}"></i>' for c in TRACKS)
    links = "".join(f'<a href="{up}{d}"' + (' aria-current="page"' if here.startswith(d) else "") + f">{t}</a>"
                    for d, t in SECTIONS)
    links += f'<a href="{REPO}">Source</a>'
    top = (f'<header class="lm-top"><a class="lm-brand" href="{up or "./"}"' + (' aria-current="page"' if not here else "") +
           f'><span class="lm-threads" aria-hidden="true">{threads}</span>LOOM-8</a>'
           f'<nav aria-label="LOOM-8">{links}</nav></header>')
    if page.count("</head>") != 1 or not re.search(r"<body[^>]*>", page):
        raise SystemExit(f"dress: {here or 'index'}: no head or body")
    page = page.replace("</head>", SITE_CSS + "</head>")
    return re.sub(r"(<body[^>]*>)", lambda m: m.group(1) + top, page, count=1)

LANDING = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>LOOM-8</title>
<meta name="description" content="LOOM-8 turns the M-VAVE FM-1 into a pocket groovebox, with eight tracks, a sequencer of up to 256 steps with tricks and locks, weave, throws, a conductor and a song.">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;600&family=Barlow+Semi+Condensed:wght@600;700&display=swap">
<style>
:root { --ground: #f4f3f1; --ink: #1c1c20; --muted: #66666e; --rule: #dcdbd8; --card: #ffffff; --accent: #c8306f; color-scheme: light; }
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) { --ground: #000; --ink: #ebebee; --muted: #9a9aa2; --rule: #2e2e34; --card: #141418; --accent: #ff5caa; color-scheme: dark; }
}
:root[data-theme="dark"] { --ground: #000; --ink: #ebebee; --muted: #9a9aa2; --rule: #2e2e34; --card: #141418; --accent: #ff5caa; color-scheme: dark; }
body { background: var(--ground); color: var(--ink); margin: 0; padding-inline: 16px; padding-block: 48px 64px;
       font: 400 17px/1.6 "Barlow", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 42rem; margin: 0 auto; }
h1 { font: 700 3rem/1 "Barlow Semi Condensed", "Barlow", sans-serif; margin: 0 0 .7rem; }
h2 { font: 700 1.4rem "Barlow Semi Condensed", "Barlow", sans-serif; margin: 2.2rem 0 .6rem; }
.threads { display: flex; gap: 6px; margin: 0 0 1.4rem; }
.threads span { flex: 1; height: 6px; border-radius: 3px; }
.lede { font-size: 1.15rem; margin: 0 0 1.6rem; max-width: 36rem; }
.video { aspect-ratio: 16 / 9; margin: 0 0 1.4rem; border-radius: 14px; overflow: hidden; border: 1px solid var(--rule); background: #000; }
.video iframe { width: 100%; height: 100%; border: 0; display: block; }
.shots { display: grid; grid-template-columns: repeat(auto-fit, minmax(150px, 1fr)); gap: 12px; margin: 0 0 1.8rem; }
.shots img { width: 100%; height: auto; border-radius: 14px; image-rendering: pixelated; border: 1px solid var(--rule); }
.status { border: 1px solid var(--rule); background: var(--card); border-radius: 14px; padding: 12px 16px; margin: 0 0 1.6rem; }
.ways { display: grid; gap: 12px; margin: 0 0 1rem; }
.ways a { display: block; text-decoration: none; color: var(--ink); background: var(--card); border: 1px solid var(--rule);
          border-radius: 14px; padding: 14px 18px; }
.ways a:hover, .ways a:focus-visible { border-color: var(--accent); outline: none; }
.ways strong { font: 600 1.25rem "Barlow Semi Condensed", "Barlow", sans-serif; color: var(--accent); display: block; }
.ways span { color: var(--muted); font-size: .95rem; }
ul.feat { padding-left: 1.2rem; }
ul.feat li { margin: 0 0 .5rem; }
p.small { color: var(--muted); font-size: .9rem; }
a { color: var(--accent); }
code { font-size: .9em; }
</style>
</head>
<body>
<main>
<h1>LOOM-8</h1>
<div class="threads" aria-hidden="true">__THREADS__</div>
<p class="lede">LOOM-8 turns your M-VAVE FM-1 into a pocket groovebox. Fill eight tracks with synths, samples,
chopped-up breaks or drums, and sequence them over as many as 256 steps, with tricks and parameter locks on any step. Then weave
two patterns together to get a third.</p>
<div class="video"><iframe src="https://www.youtube-nocookie.com/embed/d84QXnfulRE" title="LOOM-8 video" loading="lazy"
  allow="accelerometer; autoplay; clipboard-write; encrypted-media; gyroscope; picture-in-picture" allowfullscreen referrerpolicy="strict-origin-when-cross-origin"></iframe></div>
<div class="shots">
  <img src="img/screen-beat-playing.png" width="240" height="240" alt="The Steps page on T1, the kit, playing: the hats in pink, the playhead lit">
  <img src="img/screen-arrange.png" width="240" height="240" alt="Arrange: every track's pattern in its own color, the scene number large at the right">
  <img src="img/screen-weave.png" width="240" height="240" alt="The Weave page: the patterns of T2 and T3 above the result, each step in the color of the track it comes from">
</div>
<div class="status"><strong>Version __VERSION__.</strong> You install and remove it like any other fm1-base
firmware, and the installer can always put M-VAVE's own firmware back. Install at your own risk.</div>
<nav class="ways" aria-label="Get LOOM-8">
  <a href="emu/"><strong>Try it in the browser</strong><span>Play it right here, with sound. It runs the same code as the FM-1, so you don't need one.</span></a>
  <a href="manual/"><strong>Read the manual</strong><span>Start with the ten-minute quick start, then look up any page or gesture.</span></a>
  <a href="install/"><strong>Install</strong><span>Connect your FM-1 by USB and install from Chrome or Edge. There's nothing to install on your computer.</span></a>
  <a href="samples/"><strong>Samples</strong><span>Load up to 32 of your own samples onto the FM-1, and rename, reorder or swap them any time.</span></a>
  <a href="presets/"><strong>Presets</strong><span>Send preset packs to the FM-1's 64 user presets.</span></a>
  <a href="backup/"><strong>Backup</strong><span>Save your projects, presets and samples to a file, and load them back later.</span></a>
  <a href="export/"><strong>Export</strong><span>Make a WAV of a song or a scene from one of your projects, or its stems, in your browser.</span></a>
  <a href="firmware/__PKG__"><strong>Download __PKG__</strong><span>For the command-line installer: <code>python3 base/tools/fm1_install.py __PKG__</code></span></a>
  <a href="__REPO__"><strong>Source</strong><span>On GitHub under GPL-3.0 (most files are MPL-2.0). Built on fm1-base and felucca-bsp, which grew out of Felucca by Leo Kuroshita (Hügelton Instruments).</span></a>
</nav>

<h2>What's in it</h2>
<ul class="feat">
  <li><b>Eight tracks</b>, each with eight patterns of up to 256 steps. Give a track one of nine synths: knit (an everyday subtractive voice with supersaw unison, oscillator sync, cross-modulation and an analog knob), rayon (FM, with an optional second pair of operators), jacquard (wavetables), bellows (an organ), tartan (Chordism's chords: four voices a key, morphing), lace (a resonator: bars, bells, bowls, glass and strings, struck, blown or bowed), cane and voile (physical models and voices from Mutable Instruments Braids) or acid (a TB-303 bass line, with accent and slide). Or play the sample bank with sample, chop up breaks with slice, spin it into clouds of grains with tulle, put eleven drums on the black keys with the kit, or play another synth over USB or Bluetooth with midi. Start from 176 factory presets, and save 64 of your own (or bring them in as preset packs).</li>
  <li>Add <b>tricks</b> to any step: pulse, hold, multiply, ramps, bends, jumps, skips and more. <b>Lock</b> any knob to its own value on any step.</li>
  <li><b>Weave</b> two patterns together. They can take turns bar by bar or step by step, or one can play its rhythm with the other's notes.</li>
  <li>Use the <b>players</b> to arpeggiate, to strum a recorded chord from a single key, or to hold notes.</li>
  <li>Use <b>the conductor</b> to lead your tracks through a key, a scale and a chord progression.</li>
  <li>Hold a key for a <b>throw</b>: a stutter, an echo, a build-up or another momentary effect, on the drums or the rest of the band. There are twelve for each, and you can record them as you play.</li>
  <li>Mix it with two <b>send effects</b> (the reverb's modes include the PlayStation's own reverbs), EQ and a compressor on the master. Then arrange it into a <b>song</b> of up to thirty-two <b>scenes</b>.</li>
  <li>The FM-1 can read its screen aloud with <a href="https://charlesvestal.github.io/fm1-reader/">FM-1 Screen Reader</a>.</li>
</ul>
<p class="small">To go back to the official firmware, use "Back to the stock firmware" in the installer, or
M-VAVE's own updater, M-UPGRADE, from <a href="https://www.m-vave.com/download">m-vave.com/download</a>. LOOM-8
owes a lot of its way of working to teenage engineering's OP-XY. M-VAVE, FM-1 and OP-XY are trademarks of their
owners; LOOM-8 is not affiliated with any of them.</p>
</main>
</body>
</html>
"""


CARD_ID = "FM-1_16"                             # the card build's identity (tools/card_conf.py id_prefix)


def both_extras():
    """the backup page's EXTRAS for both builds: the standard build's (app/web/backup/extras.js: the sample bank) and
    LOOM-8 SD's (app/web/backup/card_extras.js: a backup's samples to the card), each in a function of its own;
    EXTRAS.pick(identity) gives the FM-1 found its own, EXTRAS itself is the standard build's (a file opened before an
    FM-1 is found)"""
    std = (strip_module((SRC / "app" / "web" / "samples" / "loom_samples.js").read_text(encoding="utf-8")) + "\n" +
           (SRC / "app" / "web" / "backup" / "parts.js").read_text(encoding="utf-8") + "\n" +
           (SRC / "app" / "web" / "backup" / "extras.js").read_text(encoding="utf-8"))
    return ("const EXTRAS = (() => {\nconst STD = (() => {\n" + std + "})();\nconst SD = (() => {\n" +
            card_js("backup/parts.js", "backup/card_parts.js", "backup/card_extras.js") + "})();\n" +
            f"return Object.assign(STD.slice(), {{ left: STD.left, parts: STD.parts, pick: (id) => (String(id).startsWith(\"{CARD_ID}\") ? SD : STD) }});\n" +
            "})();")


def backup_tools(conf=None):
    """fm1-base's tool pages filled in for LOOM-8 (base_site.tool_pages): one backup page for both builds (its
    identities FM-1_10 and FM-1_16, both_extras())"""
    conf = conf or base_site.read_conf(SRC / "app" / "fm1.toml")
    note = ("\n  <li>The samples go in the file too. A restore sends them after LOOM-8 has said yes on its screen, which "
            "takes about 20 seconds more. An older backup has no samples, so a restore from it leaves the samples as they "
            "are.</li>\n  <li>On LOOM-8 SD, your samples are files on the card, so they aren't in the file. A backup "
            "holds your three projects, your presets and your kits. To keep your samples too, copy the card's "
            "<code>FM1</code> and <code>samples</code> folders to your computer, with a card reader or the m-card's "
            "drive mode. If your card is a USB drive, plug it into your computer and copy the same folders.</li>\n  "
            "<li>To move to LOOM-8 SD, back up here, install LOOM-8 SD, then restore the backup. The restore copies its "
            "samples to the card's <code>/samples/LOOM-8 bank</code> folder. Turn the FM-1 off and on after the "
            "restore to load them.</li>\n  <li>To make a WAV of a song or a scene from a backup, use "
            "<a href=\"../export/\">the export page</a>.</li>")
    terminal = ("You can also do it from a terminal, in LOOM-8's repository: <code>python3 base/tools/fm1_backup.py</code> "
                "for the projects and presets (the same files: it leaves their samples alone), and "
                "<code>python3 tools/loom_samples.py backup</code> / <code>restore</code> for the samples (its restore "
                "takes this page's files too).")
    return base_site.tool_pages(SRC / "app", dict(conf, id_prefix=conf["id_prefix"] + "|" + CARD_ID),
                                {"NAME": "LOOM-8", "EXTRAS_JS": both_extras(), "EXTRA": note, "TERMINAL": terminal})


def export_lib(backup_page=None):
    """the export page's /*LIB*/ (its "Read from the FM-1"): one function, USB, holding fm1-base's web/fm1ports.js and
    app/web/samples/loom_samples.js (seekLink, notFound: LOOM-8 found as the samples page finds it), the backup page's
    protocol (PB) and its Link, as the filled-in backup page has them (between its "backup protocol" markers: what
    fm1-base tests), its EXTRAS (both_extras(): LOOM-8 SD's leave the samples out), fm1-base's web/fm1files.js (CardFiles),
    LOOM-8 SD's card (SD: app/web/card_samples/sfz.js and app/web/export/sdcard.js), then app/web/export/usb.js;
    -> { readFM1, projectCard, PB }"""
    page = backup_page or backup_tools()["backup/index.html"]
    m = re.search(r"// --- backup protocol: begin[^\n]*\n(.*?)// --- backup protocol: end", page, re.S)
    k = re.findall(r"^// one MIDI in/out pair with a SysEx queue.*?^\}\n", page, re.S | re.M)
    if not m or len(k) != 1 or "const PB = " not in m.group(1):
        raise SystemExit("export_lib: base/web/backup/index.html: no backup protocol markers or no one Link class")
    samples = strip_module((SRC / "app" / "web" / "samples" / "loom_samples.js").read_text(encoding="utf-8"))
    return ("const USB = (() => {\n\"use strict\";\n" + base_site.ports_js() + "\n" + samples + "\n" + m.group(1) +
            both_extras() + "\nconst QLink = (() => {\n" + k[0] + "return Link;\n})();\n" + files_js() +
            "const SD = (() => {\n" + strip_module((SRC / "app" / "web" / "card_samples" / "sfz.js").read_text(encoding="utf-8")) +
            "\n" + strip_module((SRC / "app" / "web" / "export" / "sdcard.js").read_text(encoding="utf-8")) +
            "\nreturn { cardFolder, projectNeeds, projectCard };\n})();\n" +
            (SRC / "app" / "web" / "export" / "usb.js").read_text(encoding="utf-8") +
            "return { readFM1, projectCard, PB };\n})();")


def web_tables():
    """the presets page's tables (app/web/presets/convert.js T): the simulator's webtables (knit's defaults, a preset's
    layout, the converters' parameters and their lists' names), as JSON; the simulator built if it is not"""
    import subprocess
    import tempfile
    host = SRC / "app" / "build" / "host" / "loom_host"
    if not host.exists():
        subprocess.run(["sh", "build.sh", "--host"], cwd=SRC, check=True)
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "w.xy").write_text(f"wait 50\nwebtables {Path(d) / 't.json'}\n")
        subprocess.run([str(host), str(Path(d) / "w.xy"), d], check=True, capture_output=True,
                       env={**__import__("os").environ, "LOOM_LOAD": "0"})
        return (Path(d) / "t.json").read_text().strip()


def files_js():
    """fm1-base's web/fm1files.js in a function of its own (its names kept from the pages' others) -> its exports"""
    body = strip_module((SRC / "base" / "web" / "fm1files.js").read_text(encoding="utf-8"))
    return ("const { CardFiles, CardError, PortLink, findCard, DriveFiles, chooseDrive, cfCrc32 } = (() => {\n" + body +
            "\nreturn { CardFiles, CardError, PortLink, findCard, DriveFiles, chooseDrive, cfCrc32 };\n})();\n")


def card_page_lib():
    """the card samples page's code: fm1ports.js, fm1files.js, csp.js (the packer), sfz.js, sf2.js and instrument.js (the
    instruments), the packer's table"""
    return (base_site.ports_js() + "\n" + files_js() + "\n" +
            "".join(strip_module((SRC / "app" / "web" / "card_samples" / f).read_text(encoding="utf-8")) + "\n"
                    for f in ("csp.js", "sfz.js", "sf2.js", "instrument.js")) +
            (SRC / "app" / "web" / "sampler_app.js").read_text(encoding="utf-8") +
            "\nconst DD4_LUT = null;\n")                 # (the old format's table: the packer needs none now)


def card_js(*parts):
    """the card build's page code: app/web/samples/loom_samples.js, fm1files.js, app/web/card_migrate.js, then parts"""
    return (strip_module((SRC / "app" / "web" / "samples" / "loom_samples.js").read_text(encoding="utf-8")) + "\n" +
            files_js() + strip_module((SRC / "app" / "web" / "card_migrate.js").read_text(encoding="utf-8")) + "\n" +
            "\n".join((SRC / "app" / "web" / q).read_text(encoding="utf-8") for q in ("sampler_app.js", *parts)))


def factory_files(out):
    """LOOM-8's own sounds as the card build's files (tools/factory_files.py), in firmware/factory/ with index.json
    (each one's name, size and CRC-32: the card installer checks what it fetched)"""
    sys.path.insert(0, str(SRC / "tools"))
    import factory_files as ff
    import zlib
    d = out / "firmware" / "factory"
    d.mkdir(parents=True)
    index = []
    for name, x, rate, root, loop in ff.files():
        f = d / f"{name}.wav"
        ff.wav(f, x, rate, root, loop)
        b = f.read_bytes()
        index.append({"name": f.name, "size": len(b), "crc": zlib.crc32(b)})
    for name, b in ff.cymbals():                 # (the 909 cymbals, packed: app/lcard.c LC_909)
        (d / name).write_bytes(b)
        index.append({"name": name, "size": len(b), "crc": zlib.crc32(b)})
    (d / "index.json").write_text(json.dumps(index), encoding="utf-8")


def sampler_files(out):
    """The Sampler (app/sampler) in firmware/sampler/ with index.json, as factory_files"""
    import zlib
    d = out / "firmware" / "sampler"
    d.mkdir(parents=True)
    index = []
    for f in sorted((SRC / "app" / "sampler").iterdir()):
        b = f.read_bytes()
        (d / f.name).write_bytes(b)
        index.append({"name": f.name, "size": len(b), "crc": zlib.crc32(b)})
    (d / "index.json").write_text(json.dumps(index), encoding="utf-8")


def card_backup(out):
    """backup/card/, LOOM-8 SD's own backup page until 0.39: a redirect to the one backup page (old links)"""
    (out / "backup" / "card").mkdir(parents=True)
    (out / "backup" / "card" / "index.html").write_text(
        '<!doctype html>\n<meta charset="utf-8">\n<title>Backup · LOOM-8</title>\n'
        '<meta http-equiv="refresh" content="0; url=../">\n<link rel="canonical" href="../">\n'
        '<p>The backup page works for LOOM-8 SD too: <a href="../">open it</a>.</p>\n', encoding="utf-8")


def card_install(card, version, out, page, lib, boot, boot_name):
    """the card build's installer (install/card/): its package and resource region beside the standard build's, the same
    installer with the card build's own steps (app/web/install_card.js: LOOM-8's sounds to the card, and the user's
    samples from a standard LOOM-8 if they want)"""
    card = Path(card)
    raw = card.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_16\d{6}", product):
        raise SystemExit(f"{card}: identity {product!r}: make a release card build (./build.sh --card --release X.Y)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{card}: no update loader in it")
    name = f"loom-card-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    shutil.copy(card, out / "firmware" / name)
    res_src, res_name = card.with_name(card.stem + "-res.bin"), Path(name).stem + "-res.bin"
    if not res_src.exists():
        raise SystemExit(f"make_pages: no {res_src} (./build.sh --card --release writes it)")
    shutil.copy(res_src, out / "firmware" / res_name)
    meta = json.dumps({"version": version + " (card)", "product": product, "pkg": "../../firmware/" + name,
                       "backup": True, "res": "../../firmware/" + res_name,
                       "boot": {"pkg": "../../firmware/" + boot_name, "version": base_site.MBOOT_VERSION,
                                "sha256": hashlib.sha256(boot.read_bytes()).hexdigest()}})
    warn = '<p data-t="warn">'
    page = page.replace('href="../', 'href="../../').replace(warn, '<p class="note"><b>LOOM-8 SD needs a card</b>: '
                        'a microSD card in the <a href="' + MCARD + '">m-card</a>, a mod that adds a card slot to the '
                        'FM-1, or a USB drive. Without either, install <a href="../">the standard build</a>. LOOM-8 SD '
                        'keeps its samples, LOOM-8\'s own sounds and the 909\'s cymbals on the card.</p>\n'
                        '  <p>Before you install:</p>\n  <ul>\n'
                        '    <li>Use a card or drive of 32 GB or less, formatted FAT32. Cards and drives of 64 GB and '
                        'more come formatted exFAT, which LOOM-8 SD can\'t read: format them FAT32 first.</li>\n'
                        '    <li>With the m-card, put the card in the m-card before you install. At the end, the '
                        'installer copies LOOM-8\'s sounds to it through the FM-1.</li>\n'
                        '    <li>With a USB drive (a USB stick, or a microSD card in a card reader), install with no '
                        'm-card in the FM-1 and plug the drive into this computer. At the end, the installer copies '
                        'LOOM-8\'s sounds to it. Then plug it into the FM-1 through a powered OTG cable.</li>\n'
                        '  </ul>\n  <p>LOOM-8 SD plays samples from the card\'s <code>/samples</code> folder and keeps '
                        'the projects you are not using on the card.</p>\n  ' + warn, 1)
    (out / "install" / "card").mkdir(parents=True)
    app_js = "(() => {\n" + card_js("install_card.js") + "\nreturn { before, after };\n})()"
    (out / "install" / "card" / "index.html").write_text(
        page.replace("/*LIB*/", lib).replace("/*META*/", meta).replace("/*APP*/", app_js), encoding="utf-8")
    factory_files(out)
    sampler_files(out)
    return name


def main(pkg, version, out, card=None):
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_10\d{6}", product):
        raise SystemExit(f"{pkg}: identity {product!r}: make a release build (./build.sh --release X.Y)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no update loader in it")
    name = f"loom-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    if out.exists():
        shutil.rmtree(out)
    for d in ("install", "firmware", "backup"):
        (out / d).mkdir(parents=True)
    shutil.copy(pkg, out / "firmware" / name)
    # the resource region (fm1.toml resources), checked, beside it: the installer writes it after
    res_src, res_name = pkg.with_name(pkg.stem + "-res.bin"), Path(name).stem + "-res.bin"
    if not res_src.exists():
        raise SystemExit(f"make_pages: no {res_src} (./build.sh --release writes it; gh release download it with the package)")
    sys.path.insert(0, str(SRC / "base" / "tools"))
    from fm1_resources import ResError, payload_of
    try:
        payload_of(res_src.read_bytes())
    except ResError as e:
        raise SystemExit(f"make_pages: {res_src}: {e}")
    shutil.copy(res_src, out / "firmware" / res_name)
    # m-bootloader (MIT), which the installer offers after the firmware, with its licence (as fm1-base's sites)
    boot = SRC / "base" / "web" / "m-bootloader" / f"fm1-uboot-{base_site.MBOOT_VERSION}.fwsc"
    boot_name = f"m-bootloader-{base_site.MBOOT_VERSION}.fwsc"
    shutil.copy(boot, out / "firmware" / boot_name)
    shutil.copy(SRC / "base" / "web" / "m-bootloader" / "LICENSE", out / "firmware" / "m-bootloader-LICENSE.txt")
    for lic in sorted((SRC / "base" / "LICENSES").glob("*.txt")):   # fm1-base's parts under other licences (the JieLi
        shutil.copy(lic, out / "firmware" / lic.name)               # SDK files, the Bluetooth stack's Apache / BSD parts)
    page = (SRC / "base" / "web" / "installer.html").read_text(encoding="utf-8")
    lib = "\n".join(strip_module((SRC / "base" / "web" / f).read_text(encoding="utf-8"))   # (as fm1-base's make_site)
                     for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
    meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + name,
                       "backup": True,                              # (the site's backup page: the installer links it)
                       "res": "../firmware/" + res_name,           # (the resource region: written after the firmware)
                       "boot": {"pkg": "../firmware/" + boot_name, "version": base_site.MBOOT_VERSION,
                                "sha256": hashlib.sha256(boot.read_bytes()).hexdigest()}})
    for mark in ("/*LIB*/", "/*META*/"):
        if page.count(mark) != 1:
            raise SystemExit(f"base/web/installer.html must contain {mark} once")
    conf = base_site.read_conf(SRC / "app" / "fm1.toml")
    credits = conf.get("credits", "").replace("Built on fm1-base and felucca-bsp, from Felucca by Leo Kuroshita (Hügelton "
                                              "Instruments). ", "")        # (the page says that part itself)
    for key, val in (("RES", conf["resources_what"]), ("RES_JA", conf["resources_what_ja"]),   # (fm1.toml)
                     ("NAME", "LOOM-8"), ("REPO", REPO), ("REPO_SHORT", REPO.replace("https://", "")),
                     ("LICENSE", conf.get("licence", "MPL-2.0")), ("CREDITS", " " + credits if credits else "")):
        page = page.replace("{{" + key + "}}", val)
    # what's new: this version's notes under the installer, a line at its top; every version's on changes/
    rel = changelog.releases(REPO)
    intro, stock = '<p data-t="intro">', '<h2 data-t="stockh">'
    for mark in (intro, stock):
        if page.count(mark) != 1:
            raise SystemExit(f"base/web/installer.html must contain {mark} once")
    page = page.replace(intro, changelog.line(rel, version) + "\n  " + intro)
    page = page.replace(stock, changelog.latest(rel, version, REPO) + "\n  " + stock)
    # since 0.7 the breaks are a pack for the user bank: say so where the firmware is installed
    warn = '<p data-t="warn">'
    if page.count(warn) != 1:
        raise SystemExit(f"base/web/installer.html must contain {warn} once")
    page = page.replace("</style>", "  .note { border-left: 4px solid var(--accent); padding: 4px 0 4px 12px; }\n" + NOTES_CSS + "</style>", 1)
    # the installer's own steps for LOOM-8 (base/web/installer.html APP): the factory set into the sample bank
    app_js = ("(() => {\n" + strip_module((SRC / "app" / "web" / "samples" / "loom_samples.js").read_text(encoding="utf-8"))
              + "\n" + (SRC / "app" / "web" / "install_app.js").read_text(encoding="utf-8") + "\nreturn { before, after };\n})()")
    if page.count("/*APP*/") != 1:
        raise SystemExit("base/web/installer.html must contain /*APP*/ once")
    (out / "install" / "index.html").write_text(page.replace("/*LIB*/", lib).replace("/*META*/", meta)
                                                .replace("/*APP*/", app_js), encoding="utf-8")
    if card:                                      # the card build's own installer (install/card/), linked from the other
        card_install(card, version, out, page, lib, boot, boot_name)
        f = out / "install" / "index.html"
        f.write_text(f.read_text(encoding="utf-8").replace(warn, '<p class="note">Have the <a href="' + MCARD + '">m-card</a> mod in your FM-1, '
                     'or a USB drive and a powered OTG cable? Install <a href="card/">LOOM-8 SD</a> instead: samples '
                     'from a card or drive, and room for bigger projects. Otherwise, stay with this build.</p>'
                     '\n  ' + warn, 1), encoding="utf-8")
    # the backup page's own section: the sample bank (app/web/backup/extras.js on the samples page's code)
    tools = backup_tools(conf)
    card_backup(out)
    (out / "backup" / "index.html").write_text(tools["backup/index.html"], encoding="utf-8")
    # the samples page, its bank code (app/web/samples/loom_samples.js) inlined after fm1-base's web/fm1ports.js (it
    # finds the FM-1 as the installer and the backup page do)
    spage = (SRC / "app" / "web" / "samples" / "index.html").read_text(encoding="utf-8")
    if spage.count("/*LIB*/") != 1:
        raise SystemExit("app/web/samples/index.html must contain /*LIB*/ once")
    slib = (base_site.ports_js() + "\n" +
            strip_module((SRC / "app" / "web" / "samples" / "loom_samples.js").read_text(encoding="utf-8")))
    (out / "samples").mkdir()
    (out / "samples" / "index.html").write_text(spage.replace("/*LIB*/", slib + "\n" + "\n".join(   # (the kit maker:
        strip_module((SRC / "app" / "web" / f).read_text(encoding="utf-8"))       # presets.js's kit messages, kit.js)
        for f in ("presets/presets.js", "samples/kit.js"))), encoding="utf-8")
    shutil.copy(SRC / "app" / "web" / "samples" / "kitdata.json", out / "samples" / "kitdata.json")
    if card:                                      # the card build's samples page (samples/card/): /samples on the card
        cpage = (SRC / "app" / "web" / "card_samples" / "index.html").read_text(encoding="utf-8")
        if cpage.count("/*LIB*/") != 1:
            raise SystemExit("app/web/card_samples/index.html must contain /*LIB*/ once")
        (out / "samples" / "card").mkdir()
        (out / "samples" / "card" / "index.html").write_text(
            cpage.replace("/*LIB*/", card_page_lib()), encoding="utf-8")
    # the presets page (app/web/presets/): preset packs into U1 .. U64, through the samples page's Link
    ppage = (SRC / "app" / "web" / "presets" / "index.html").read_text(encoding="utf-8")
    if ppage.count("/*LIB*/") != 1:
        raise SystemExit("app/web/presets/index.html must contain /*LIB*/ once")
    (out / "presets").mkdir()
    (out / "presets" / "index.html").write_text(ppage.replace("/*LIB*/", slib + "\n" + strip_module(
        (SRC / "app" / "web" / "presets" / "presets.js").read_text(encoding="utf-8")) + "\n" + strip_module(
        (SRC / "app" / "web" / "presets" / "convert.js").read_text(encoding="utf-8"))).replace(
        "/*TABLES*/", "const T = " + web_tables() + ";"), encoding="utf-8")
    # the break pack (out of the firmware since 0.7): the samples page's "Add the breaks" fetches these
    import gen_samples
    import sampleio
    # LOOM-8's own sounds (out of the firmware since 0.8): the installer and the samples page add them to the bank
    # (with the breaks, breaks.bin, when the bank has none of the user's samples)
    (out / "samples" / "factory.bin").write_bytes(sampleio.user_bank(gen_samples.factory_set()))
    (out / "samples" / "breaks.bin").write_bytes(sampleio.user_bank(gen_samples.breaks()))
    (out / "samples" / "breaks").mkdir()
    for brk, f, _, _ in gen_samples.RECORDINGS:
        shutil.copy(gen_samples.SAMPLE_DIR / f, out / "samples" / "breaks" / f"{brk}.wav")
    shutil.copytree(SRC / "docs" / "img", out / "img")
    threads = "".join(f'<span style="background:{c}"></span>' for c in TRACKS)
    landing = LANDING
    if card:                                      # (the card build: its installer beside the other)
        landing = landing.replace('''  <a href="samples/">''', '''  <a href="install/card/"><strong>Install LOOM-8 SD</strong><span>Needs a FAT32 card of 32 GB or less: a microSD card in the m-card mod, or a USB drive. Samples play from the card, and your projects can be bigger.</span></a>
  <a href="samples/">''', 1)
    (out / "index.html").write_text(landing.replace("__VERSION__", html.escape(version)).replace("__PKG__", name)
                                    .replace("__REPO__", REPO).replace("__THREADS__", threads), encoding="utf-8")
    (out / "manual").mkdir()
    subprocess.run([sys.executable, str(SRC / "tools" / "make_manual.py"), str(SRC / "docs" / "MANUAL.md"),
                    str(out / "manual" / "index.html")], check=True)
    for f in (out / "manual" / "index.html",):    # the manual's pictures are the site's img/
        f.write_text(f.read_text(encoding="utf-8").replace('src="img/', 'src="../img/'), encoding="utf-8")
    emu = SRC / "app" / "build" / "emu"
    if not (emu / "app.wasm").exists():
        raise SystemExit("no app/build/emu/app.wasm: run ./build.sh --web (needs Zig: base/tools/setup_toolchain.sh)")
    shutil.copytree(emu, out / "emu")
    # the export page: its worker and render.js as they are, and extras.js, the backup page's EXTRAS as a module for the
    # module worker (worker.js imports it: its default export returns them)
    (out / "export").mkdir()
    for f in ("worker.js", "render.js"):
        shutil.copy(SRC / "app" / "web" / "export" / f, out / "export" / f)
    epage = (SRC / "app" / "web" / "export" / "index.html").read_text(encoding="utf-8")
    if epage.count("/*LIB*/") != 1:
        raise SystemExit("app/web/export/index.html must contain /*LIB*/ once")
    (out / "export" / "index.html").write_text(epage.replace("/*LIB*/", export_lib(tools["backup/index.html"])),
                                               encoding="utf-8")
    if card:                                      # LOOM-8 SD's export: its own wasm, the card in memory (render.js boot)
        cw = SRC / "build" / "card-emu" / "app.wasm"
        if not cw.exists():
            raise SystemExit(f"no {cw}: tools/publish_pages.sh builds it (LOOM_CARD=1 base/tools/build.py app --web)")
        shutil.copy(cw, out / "export" / "card.wasm")
    (out / "export" / "extras.js").write_text(
        "// SPDX-License-Identifier: MPL-2.0\n// written by tools/make_pages.py: app/web/samples/loom_samples.js and "
        "app/web/backup/extras.js, as the backup page has them\nexport default () => {\n" +
        strip_module((SRC / "app" / "web" / "samples" / "loom_samples.js").read_text(encoding="utf-8")) + "\n" +
        (SRC / "app" / "web" / "backup" / "extras.js").read_text(encoding="utf-8") + "};\n", encoding="utf-8")
    # the screen reader's words files (fm1-reader): every one ever made, for the devices that point at them
    shutil.copytree(SRC / "app" / "web" / "words", out / "words")
    (out / "changes").mkdir()
    (out / "changes" / "index.html").write_text(changelog.page(rel, REPO, CHANGES_STYLE), encoding="utf-8")
    pages = [("index.html", ""), ("manual/index.html", "manual/"), ("install/index.html", "install/"),
             ("backup/index.html", "backup/"), ("samples/index.html", "samples/"),
             ("export/index.html", "export/"), ("emu/index.html", "emu/"), ("changes/index.html", "changes/")]
    if card:
        pages += [("install/card/index.html", "install/card/"), ("samples/card/index.html", "samples/card/")]
    for path, here in pages:
        f = out / path
        f.write_text(dress(f.read_text(encoding="utf-8"), here), encoding="utf-8")
    (out / ".nojekyll").write_text("")
    print(f"site: {out}: index.html, manual/, install/ ({product}), backup/, samples/, export/, emu/, words/, firmware/{name} ({len(raw)} B)")


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    main(*sys.argv[1:5])
