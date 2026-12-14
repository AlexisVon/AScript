#!/usr/bin/env python3
"""AScript Brand & Icon Generator — Unit-Space Geometric SVG / PNG / ICO.

Inherits the exact 60-degree / golden-ratio geometry and
Obsidian & Aurora-Cyan-Violet palette from the ALX VON monogram.

Generates three cohesive marks:
  1. Project logo  (doc/images/logo.svg, logo.png)            — Rhombus Monogram 'AS'
  2. GUI app icon  (res/gui/icons/axc-gui.svg, .png, .ico)    — Hexagonal Microkernel 'AS'
  3. CLI app icon  (res/cli/axc-cli.svg, .ico; doc/images/)   — Prism Chevron 'A>'

Usage:
  py tools/gen_logo.py            # generates SVGs, PNGs (via Edge/Chrome/rsvg), and ICOs
  py tools/gen_logo.py --svg-only # generates SVGs only (no browser/rasterizer required)
"""
import argparse
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PHI = (math.sqrt(5.0) - 1.0) / 2.0  # 0.61803398875
SQRT3 = math.sqrt(3.0)


def poly(pts, close=False):
    d = "M " + " L ".join(f"{x:.4f},{y:.4f}" for x, y in pts)
    return d + (" Z" if close else "")


def seg(a, b):
    return f"M {a[0]:.4f},{a[1]:.4f} L {b[0]:.4f},{b[1]:.4f}"


COMMON_DEFS = """  <defs>
    <radialGradient id="bg-obsidian" cx="50%" cy="44%" r="68%">
      <stop offset="0%" stop-color="#171C2B" />
      <stop offset="62%" stop-color="#0B0E16" />
      <stop offset="100%" stop-color="#050609" />
    </radialGradient>
    <linearGradient id="sigil-grad" gradientUnits="userSpaceOnUse" x1="-45" y1="-85" x2="45" y2="85">
      <stop offset="0%" stop-color="#FFFFFF" />
      <stop offset="52%" stop-color="#C8E6FF" />
      <stop offset="100%" stop-color="#9D8CFF" />
    </linearGradient>
    <linearGradient id="core-grad" gradientUnits="userSpaceOnUse" x1="-25" y1="-40" x2="25" y2="55">
      <stop offset="0%" stop-color="#70E1F5" />
      <stop offset="55%" stop-color="#8EC5FF" />
      <stop offset="100%" stop-color="#B084FF" />
    </linearGradient>
    <linearGradient id="core-grad-vivid" gradientUnits="userSpaceOnUse" x1="-30" y1="-35" x2="30" y2="45">
      <stop offset="0%" stop-color="#6BF0FF" />
      <stop offset="50%" stop-color="#70C8FF" />
      <stop offset="100%" stop-color="#B380FF" />
    </linearGradient>
    <linearGradient id="frame-grad" gradientUnits="userSpaceOnUse" x1="0" y1="-92" x2="0" y2="92">
      <stop offset="0%" stop-color="#E2F1FF" stop-opacity="0.72" />
      <stop offset="50%" stop-color="#9D8CFF" stop-opacity="0.45" />
      <stop offset="100%" stop-color="#70E1F5" stop-opacity="0.65" />
    </linearGradient>
    <linearGradient id="badge-rim" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#C8E6FF" stop-opacity="0.38" />
      <stop offset="50%" stop-color="#9D8CFF" stop-opacity="0.18" />
      <stop offset="100%" stop-color="#70E1F5" stop-opacity="0.42" />
    </linearGradient>
    <filter id="aurora-glow" x="-30%" y="-30%" width="160%" height="160%">
      <feGaussianBlur stdDeviation="1.4" result="blur" />
      <feMerge>
        <feMergeNode in="blur" />
        <feMergeNode in="SourceGraphic" />
      </feMerge>
    </filter>
    <filter id="strong-glow" x="-40%" y="-40%" width="180%" height="180%">
      <feGaussianBlur stdDeviation="2.4" result="blur" />
      <feMerge>
        <feMergeNode in="blur" />
        <feMergeNode in="SourceGraphic" />
      </feMerge>
    </filter>
  </defs>"""


def build_project_logo_svg():
    """1. Project Logo: Rhombus Monogram 'AS' (direct sibling of ALX VON)."""
    SIDE = 100.0
    H = SIDE * SQRT3 / 2.0  # 86.6025
    W = SIDE / 2.0          # 50.0
    SCALE = 0.88
    SW = 1.45

    T, L, R, B = (0.0, -H), (-W, 0.0), (W, 0.0), (0.0, H)
    FRAME_K = 1.062
    FT, FL, FR, FB = (0.0, -H * FRAME_K), (-W * FRAME_K, 0.0), (W * FRAME_K, 0.0), (0.0, H * FRAME_K)

    BAR_K = 1.0 - PHI
    BAR_Y = -H + BAR_K * H  # -53.5233
    BAR_X = W * BAR_K       # 19.0983

    SY = 32.0
    SDX = SY / SQRT3
    SMID = 15.5
    S_TOP_LEFT_X = -SMID + SDX
    S_TOP_RIGHT_X = 21.5
    S_PTS = [
        (S_TOP_RIGHT_X, -SY),
        (S_TOP_LEFT_X, -SY),
        (-SMID, 0.0),
        (SMID, 0.0),
        (-S_TOP_LEFT_X, SY),
        (-S_TOP_RIGHT_X, SY),
    ]

    TICK_GAP = 6.5
    EQ_L = [L, (-SMID - TICK_GAP, 0.0)]
    EQ_R = [(SMID + TICK_GAP, 0.0), R]

    OCT_CY = 62.5
    OCT_R = 5.8
    oct_pts = [
        (OCT_R * math.cos(-math.pi / 2 + 2 * math.pi * k / 8),
         OCT_CY + OCT_R * 1.15 * math.sin(-math.pi / 2 + 2 * math.pi * k / 8))
        for k in range(8)
    ]

    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="-100 -100 200 200">
  <!-- AScript Project Logo: Rhombus Monogram 'AS' -->
{COMMON_DEFS}
  <rect x="-96" y="-96" width="192" height="192" rx="32" fill="url(#bg-obsidian)" stroke="url(#badge-rim)" stroke-width="1.0" />
  <circle cx="0" cy="0" r="89.0" fill="none" stroke="#FFFFFF" stroke-opacity="0.06" stroke-width="0.4" stroke-dasharray="1.6 2.6" />
  <g transform="scale({SCALE:.4f})" fill="none" stroke-linecap="round" stroke-linejoin="miter" stroke-miterlimit="10">
    <path d="{poly([FT, FR, FB, FL], close=True)}" stroke="url(#frame-grad)" stroke-width="{SW * 0.62:.4f}" />
    <g stroke="url(#sigil-grad)" stroke-width="{SW * 1.15:.4f}" filter="url(#aurora-glow)">
      <path d="{poly([L, T, R, B], close=True)}" />
      <path d="{seg((-BAR_X, BAR_Y), (BAR_X, BAR_Y))}" stroke-width="{SW * 1.05:.4f}" />
    </g>
    <g stroke="url(#sigil-grad)" stroke-opacity="0.42" stroke-width="{SW * 0.70:.4f}">
      <path d="{seg(*EQ_L)}" />
      <path d="{seg(*EQ_R)}" />
    </g>
    <path d="{poly(S_PTS)}" stroke="url(#core-grad-vivid)" stroke-width="{SW * 1.75:.4f}" filter="url(#aurora-glow)" />
    <path d="{poly(S_PTS)}" stroke="#E6FBFF" stroke-opacity="0.60" stroke-width="{SW * 0.50:.4f}" />
    <path d="{poly(oct_pts, close=True)}" stroke="url(#core-grad)" stroke-width="{SW * 0.78:.4f}" stroke-opacity="0.78" />
    <circle cx="0" cy="0" r="{SW * 1.45:.4f}" fill="#70E1F5" filter="url(#aurora-glow)" />
    <circle cx="0" cy="0" r="{SW * 0.70:.4f}" fill="#FFFFFF" />
  </g>
</svg>
"""


def build_gui_logo_svg():
    """2. GUI App Icon: Hexagonal Microkernel 'AS' (transparent outside hexagon)."""
    R_HEX = 82.0
    R_FRAME = 90.0
    SW = 2.75

    def hex_pts(r):
        return [
            (r * math.cos(-math.pi / 2 + k * math.pi / 3),
             r * math.sin(-math.pi / 2 + k * math.pi / 3))
            for k in range(6)
        ]

    outer_hex = hex_pts(R_FRAME)
    main_hex = hex_pts(R_HEX)

    A_TOP = (0.0, -58.0)
    A_BOT_Y = 39.0
    A_BOT_X = (A_BOT_Y - A_TOP[1]) / SQRT3
    A_L = (-A_BOT_X, A_BOT_Y)
    A_R = (A_BOT_X, A_BOT_Y)

    SCY = 10.0
    SH = 22.5
    SMW = 12.2
    SDX = SH / SQRT3
    S_TL_X = -SMW + SDX
    S_TR_X = 13.8
    S_PTS = [
        (S_TR_X, SCY - SH),
        (S_TL_X, SCY - SH),
        (-SMW, SCY),
        (SMW, SCY),
        (-S_TL_X, SCY + SH),
        (-S_TR_X, SCY + SH),
    ]

    CB_Y = SCY
    CB_X = (CB_Y - A_TOP[1]) / SQRT3
    GAP = 7.2
    CB_L = [(-CB_X, CB_Y), (-SMW - GAP, CB_Y)]
    CB_R = [(SMW + GAP, CB_Y), (CB_X, CB_Y)]

    spokes = [
        ((vx, vy), (vx * (R_HEX - 9.0) / R_HEX, vy * (R_HEX - 9.0) / R_HEX))
        for vx, vy in main_hex
    ]

    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="-100 -100 200 200">
  <!-- AScript GUI Icon (axc-gui): Hexagonal Microkernel 'AS' -->
{COMMON_DEFS}
  <g fill="none" stroke-linecap="round" stroke-linejoin="miter" stroke-miterlimit="10">
    <!-- Obsidian hexagonal body (transparent outside for crisp taskbar/window silhouette) -->
    <path d="{poly(outer_hex, close=True)}" fill="url(#bg-obsidian)" stroke="url(#frame-grad)" stroke-width="{SW * 0.48:.4f}" />
    <path d="{poly(main_hex, close=True)}" stroke="url(#sigil-grad)" stroke-width="{SW * 1.15:.4f}" filter="url(#aurora-glow)" />
    <g stroke="url(#frame-grad)" stroke-opacity="0.45" stroke-width="{SW * 0.45:.4f}">
      {"".join(f'<path d="{seg(a, b)}" />' for a, b in spokes)}
    </g>
    <g stroke="url(#sigil-grad)" stroke-width="{SW * 1.55:.4f}" filter="url(#aurora-glow)">
      <path d="{poly([A_L, A_TOP, A_R])}" />
      <path d="{seg(*CB_L)}" stroke-width="{SW * 1.15:.4f}" />
      <path d="{seg(*CB_R)}" stroke-width="{SW * 1.15:.4f}" />
    </g>
    <path d="{poly(S_PTS)}" stroke="url(#core-grad-vivid)" stroke-width="{SW * 1.85:.4f}" filter="url(#strong-glow)" />
    <path d="{poly(S_PTS)}" stroke="#EEFCFF" stroke-opacity="0.62" stroke-width="{SW * 0.55:.4f}" />
    <circle cx="0" cy="{SCY:.4f}" r="{SW * 1.15:.4f}" fill="#70E1F5" filter="url(#aurora-glow)" />
    <circle cx="0" cy="{SCY:.4f}" r="{SW * 0.55:.4f}" fill="#FFFFFF" />
  </g>
</svg>
"""


def build_cli_logo_svg():
    """3. CLI App Icon: Prism Chevron 'A>' (obsidian squircle tile, transparent corners)."""
    SW = 4.4
    TILE = 88.0
    TILE_RX = 24.0

    A_TOP = (0.0, -45.0)
    A_BY = 39.0
    A_DX = (A_BY - A_TOP[1]) / SQRT3
    A_L = (-A_DX, A_BY)
    A_R = (A_DX, A_BY)

    CHEV_TIP = (12.0, 10.0)
    CHEV_LEN = 26.5
    CDX = CHEV_LEN * SQRT3 / 2.0
    CDY = CHEV_LEN * 0.5
    CHEV_PTS = [
        (CHEV_TIP[0] - CDX, CHEV_TIP[1] - CDY),
        CHEV_TIP,
        (CHEV_TIP[0] - CDX, CHEV_TIP[1] + CDY),
    ]

    DH = 65.0
    DW = DH / SQRT3
    DCY = -3.0
    DIAM = [(0.0, DCY - DH), (DW, DCY), (0.0, DCY + DH), (-DW, DCY)]

    def a_right(y):
        return ((y - A_TOP[1]) / SQRT3, y)

    DOT_Y = CHEV_TIP[1]
    DOT_POS = a_right(DOT_Y)
    A_R_GAP = 10.5

    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="-100 -100 200 200">
  <!-- AScript CLI Icon (axc-cli): Prism Chevron 'A>' -->
{COMMON_DEFS}
  <defs>
    <linearGradient id="tile-bg" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#181E2E" />
      <stop offset="55%" stop-color="#0C0F18" />
      <stop offset="100%" stop-color="#06080D" />
    </linearGradient>
    <linearGradient id="tile-rim" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#C8E6FF" stop-opacity="0.48" />
      <stop offset="50%" stop-color="#9D8CFF" stop-opacity="0.24" />
      <stop offset="100%" stop-color="#70E1F5" stop-opacity="0.50" />
    </linearGradient>
    <linearGradient id="prism-fill" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#70E1F5" stop-opacity="0.10" />
      <stop offset="100%" stop-color="#9D8CFF" stop-opacity="0.02" />
    </linearGradient>
  </defs>
  <rect x="{-TILE:.4f}" y="{-TILE:.4f}" width="{TILE*2:.4f}" height="{TILE*2:.4f}" rx="{TILE_RX:.4f}" fill="url(#tile-bg)" stroke="url(#tile-rim)" stroke-width="1.4" />
  <g fill="none" stroke-linecap="round" stroke-linejoin="miter" stroke-miterlimit="10">
    <path d="{poly(DIAM, close=True)}" stroke="url(#frame-grad)" stroke-opacity="0.30" stroke-width="0.9" />
    <path d="{poly([A_L, A_TOP, A_R], close=True)}" fill="url(#prism-fill)" stroke="none" />
    <g stroke="url(#sigil-grad)" stroke-width="{SW * 1.25:.4f}" filter="url(#aurora-glow)">
      <path d="{poly([A_L, A_TOP, a_right(DOT_Y - A_R_GAP)])}" />
      <path d="{seg(a_right(DOT_Y + A_R_GAP), A_R)}" />
    </g>
    <path d="{poly(CHEV_PTS)}" stroke="url(#core-grad-vivid)" stroke-width="{SW * 1.30:.4f}" stroke-linejoin="round" filter="url(#strong-glow)" />
    <path d="{poly(CHEV_PTS)}" stroke="#EEFCFF" stroke-opacity="0.62" stroke-width="{SW * 0.35:.4f}" stroke-linejoin="round" />
    <circle cx="{DOT_POS[0]:.4f}" cy="{DOT_POS[1]:.4f}" r="3.8" fill="#70E1F5" filter="url(#aurora-glow)" />
    <circle cx="{DOT_POS[0]:.4f}" cy="{DOT_POS[1]:.4f}" r="1.7" fill="#FFFFFF" />
  </g>
</svg>
"""


def find_rasterizer():
    rsvg = shutil.which("rsvg-convert")
    if rsvg:
        return ("rsvg", rsvg)
    candidates = [
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        shutil.which("msedge"),
        shutil.which("google-chrome"),
        shutil.which("chromium"),
    ]
    for c in candidates:
        if c and os.path.exists(c):
            return ("chromium", c)
    return (None, None)


def render_svg_to_png(rasterizer, svg_path, png_path, size, profile_dir):
    kind, exe = rasterizer
    os.makedirs(os.path.dirname(png_path), exist_ok=True)
    if kind == "rsvg":
        subprocess.run(
            [exe, "-w", str(size), "-h", str(size), "-o", png_path, svg_path],
            check=True,
        )
        return

    # Wrap SVG in a zero-margin transparent HTML page so Chromium renders exact size with alpha
    svg_text = open(svg_path, "r", encoding="utf-8").read()
    html_path = os.path.join(profile_dir, f"render_{size}.html")
    html = (
        "<!DOCTYPE html><html><head><meta charset='utf-8'>"
        "<style>*{margin:0;padding:0;}html,body{background:transparent!important;"
        f"width:{size}px;height:{size}px;overflow:hidden;}}"
        f"svg{{display:block;width:{size}px;height:{size}px;}}</style>"
        f"</head><body>{svg_text}</body></html>"
    )
    open(html_path, "w", encoding="utf-8").write(html)
    url = "file:///" + html_path.replace("\\", "/")
    subprocess.run(
        [
            exe,
            "--headless=new",
            "--disable-gpu",
            "--no-first-run",
            "--hide-scrollbars",
            "--default-background-color=00000000",
            f"--user-data-dir={profile_dir}",
            f"--window-size={size},{size}",
            "--force-device-scale-factor=1",
            f"--screenshot={png_path}",
            url,
        ],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )


def pack_ico(png_entries, ico_path):
    """Pack multiple (size, png_bytes) pairs into a standard PNG-compressed Windows .ico."""
    os.makedirs(os.path.dirname(ico_path), exist_ok=True)
    count = len(png_entries)
    header = struct.pack("<HHH", 0, 1, count)
    dir_entries = []
    offset = 6 + 16 * count
    blobs = []
    for size, data in png_entries:
        dim = 0 if size >= 256 else size
        dir_entries.append(struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset))
        offset += len(data)
        blobs.append(data)
    with open(ico_path, "wb") as f:
        f.write(header)
        for e in dir_entries:
            f.write(e)
        for b in blobs:
            f.write(b)


def write_text(rel_path, content):
    full = os.path.join(ROOT, rel_path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)
    print("wrote", rel_path)
    return full


def main():
    ap = argparse.ArgumentParser(description="Generate AScript SVG, PNG, and ICO brand assets.")
    ap.add_argument("--svg-only", action="store_true", help="Only write SVG files")
    args = ap.parse_args()

    # 1. Write SVGs
    logo_svg = write_text("doc/images/logo.svg", build_project_logo_svg())
    gui_svg = write_text("res/gui/icons/axc-gui.svg", build_gui_logo_svg())
    cli_svg = write_text("res/cli/axc-cli.svg", build_cli_logo_svg())

    if args.svg_only:
        return

    rasterizer = find_rasterizer()
    if not rasterizer[0]:
        print("ERROR: no rsvg-convert, Edge, or Chrome found for PNG/ICO rendering.", file=sys.stderr)
        sys.exit(1)
    print(f"rasterizer: {rasterizer[0]} ({rasterizer[1]})")

    with tempfile.TemporaryDirectory(prefix="ascript_logo_") as tmp:
        prof = os.path.join(tmp, "prof")
        os.makedirs(prof, exist_ok=True)

        # Project logo PNG (512px for README / docs)
        logo_png = os.path.join(ROOT, "doc/images/logo.png")
        render_svg_to_png(rasterizer, logo_svg, logo_png, 512, prof)
        print("wrote doc/images/logo.png")

        # GUI icon PNG (256px for Qt QIcon) + multi-size ICO
        gui_png_256 = os.path.join(ROOT, "res/gui/icons/axc-gui.png")
        render_svg_to_png(rasterizer, gui_svg, gui_png_256, 256, prof)
        print("wrote res/gui/icons/axc-gui.png")

        ico_sizes = [16, 24, 32, 48, 64, 128, 256]
        gui_entries = []
        for sz in ico_sizes:
            p = gui_png_256 if sz == 256 else os.path.join(tmp, f"gui_{sz}.png")
            if sz != 256:
                render_svg_to_png(rasterizer, gui_svg, p, sz, prof)
            gui_entries.append((sz, open(p, "rb").read()))
        pack_ico(gui_entries, os.path.join(ROOT, "res/gui/icons/axc-gui.ico"))
        print("wrote res/gui/icons/axc-gui.ico")

        # CLI icon PNG (256px) + multi-size ICO
        cli_png_256 = os.path.join(ROOT, "res/cli/axc-cli.png")
        render_svg_to_png(rasterizer, cli_svg, cli_png_256, 256, prof)
        print("wrote res/cli/axc-cli.png")

        cli_entries = []
        for sz in ico_sizes:
            p = cli_png_256 if sz == 256 else os.path.join(tmp, f"cli_{sz}.png")
            if sz != 256:
                render_svg_to_png(rasterizer, cli_svg, p, sz, prof)
            cli_entries.append((sz, open(p, "rb").read()))
        pack_ico(cli_entries, os.path.join(ROOT, "res/cli/axc-cli.ico"))
        print("wrote res/cli/axc-cli.ico")


if __name__ == "__main__":
    main()
