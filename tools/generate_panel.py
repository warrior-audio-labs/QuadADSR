#!/usr/bin/env python3
"""Generate res/QuadADSR.svg from the frozen panel coordinates (Control Spec)."""
import pathlib

PX_W, PX_H = 630.0, 380.0
MM_W, MM_H = 213.4, 128.5
FX, FY = MM_W / PX_W, MM_H / PX_H

ROWS = [70, 152, 234, 316]
CLUSTERS = [140, 260, 380, 500]
STAGES = ["A", "D", "S", "R"]

def text(x_px, y_px, s, size=2.2, anchor="middle", bold=False, fill="#d7dde2"):
    w = ' font-weight="bold"' if bold else ""
    return (f'<text x="{x_px * FX:.2f}" y="{y_px * FY:.2f}" font-family="Arial, sans-serif" '
            f'font-size="{size}" fill="{fill}" text-anchor="{anchor}"{w}>{s}</text>')

parts = []
parts.append(f'<svg xmlns="http://www.w3.org/2000/svg" width="{MM_W}mm" height="{MM_H}mm" viewBox="0 0 {MM_W} {MM_H}">')
parts.append(f'<rect width="{MM_W}" height="{MM_H}" fill="#1f2630"/>')
parts.append(f'<rect x="0.3" y="0.3" width="{MM_W - 0.6:.1f}" height="{MM_H - 0.6:.1f}" fill="none" stroke="#4a5560"/>')
parts.append(text(PX_W / 2, 16, "Quad ADSR", size=4, bold=True, fill="#f0f0f0"))
for cx, s in zip(CLUSTERS, STAGES):
    parts.append(text(cx, 34, s, size=3.4, bold=True, fill="#f0f0f0"))

for e, y in enumerate(ROWS):
    ly = y - 24
    parts.append(text(6, ly, str(e + 1), size=2.6, anchor="middle", bold=True, fill="#f0f0f0"))
    parts.append(text(30, ly, "Gate"))
    parts.append(text(65, ly, "Loop"))
    for cx, s in zip(CLUSTERS, STAGES):
        parts.append(text(cx - 30, ly, s))
        parts.append(text(cx, ly, f"{s} CV"))
        parts.append(text(cx + 30, ly, f"{s} Amt"))
    parts.append(text(600, ly, "Out"))

parts.append("</svg>")
out = pathlib.Path(__file__).resolve().parent.parent / "res" / "QuadADSR.svg"
out.write_text("\n".join(parts) + "\n")
print("wrote", out)
