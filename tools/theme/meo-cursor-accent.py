#!/usr/bin/env python3
"""Generate and apply a dynamic-accent variant of the bundled Fluent cursor theme.

Pure Python standard library (no Pillow/ImageMagick required). Neutral
black/white pointer glyphs are symlinked directly from the matching Fluent
light/dark base theme; only cursors containing blue/cyan accent pixels (such as
the spinning progress/wait ring) are recolored to the active Meo accent while
preserving their original luminance gradient.
"""
import argparse
import colorsys
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path


def parse_hex_color(value: str):
    cleaned = value.strip().lstrip("#")
    if len(cleaned) == 6 and all(c in "0123456789abcdefABCDEF" for c in cleaned):
        return int(cleaned[0:2], 16), int(cleaned[2:4], 16), int(cleaned[4:6], 16)
    return None


def read_ini_value(path: Path, section: str, key: str) -> str:
    if not path.is_file():
        return ""
    in_section = False
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            in_section = line[1:-1] == section
            continue
        if in_section and "=" in line:
            k, v = line.split("=", 1)
            if k.strip() == key:
                return v.strip()
    return ""


def detect_accent_rgb(config_home: Path):
    kdeglobals = config_home / "kdeglobals"
    for section, key in (
        ("General", "AccentColor"),
        ("Colors:Selection", "BackgroundNormal"),
    ):
        val = read_ini_value(kdeglobals, section, key)
        if not val:
            continue
        m = re.match(r"^\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)", val)
        if m:
            return int(m.group(1)), int(m.group(2)), int(m.group(3))
        hx = parse_hex_color(val)
        if hx:
            return hx
    return 103, 80, 164  # Meo default Material violet fallback


def detect_dark_mode(config_home: Path) -> bool:
    scheme = read_ini_value(config_home / "kdeglobals", "General", "ColorScheme")
    return "dark" in scheme.lower()


def find_base_theme(dark: bool) -> Path:
    name = "Fluent-dark-cursors" if dark else "Fluent-cursors"
    script_dir = Path(__file__).resolve().parent
    candidates = [
        Path("/usr/share/icons") / name,
        Path.home() / ".local/share/icons" / name,
        script_dir.parents[1] / "themes/cursors" / name,
    ]
    for c in candidates:
        if (c / "cursors").is_dir():
            return c
    raise FileNotFoundError(f"Base cursor theme {name} not found")


def recolor_xcursor_bytes(data: bytes, target_h: float, target_s: float):
    """Recolor blue/cyan accent pixels inside an Xcursor binary. Returns (new_bytes, changed)."""
    if len(data) < 16 or data[:4] != b"Xcur":
        return data, False
    _, header_sz, _, ntoc = struct.unpack_from("<4sIII", data, 0)
    out = bytearray(data)
    changed = False
    offset = header_sz
    for _ in range(ntoc):
        ctype, _, pos = struct.unpack_from("<III", data, offset)
        offset += 12
        if ctype != 0xFFFD0002:
            continue
        hsz, _, _, _, w, h, _, _, _ = struct.unpack_from("<9I", data, pos)
        px_start = pos + hsz
        px_end = px_start + w * h * 4
        if px_end > len(out):
            continue
        for i in range(px_start, px_end, 4):
            a = out[i + 3]
            if a < 16:
                continue
            # Premultiplied BGRA -> straight RGB 0..1
            inv_a = 255.0 / a
            b = min(255.0, out[i] * inv_a) / 255.0
            g = min(255.0, out[i + 1] * inv_a) / 255.0
            r = min(255.0, out[i + 2] * inv_a) / 255.0
            hue, sat, val = colorsys.rgb_to_hsv(r, g, b)
            deg = hue * 360.0
            # Fluent's spinner ring & accent dot live in the cyan/blue band (165..245 deg)
            if 165.0 <= deg <= 245.0 and sat >= 0.20:
                new_s = min(1.0, max(0.35, sat * (0.45 + 0.55 * target_s)))
                # Keep original value gradient so ring shading stays smooth
                new_v = min(1.0, max(0.28, val))
                nr, ng, nb = colorsys.hsv_to_rgb(target_h, new_s, new_v)
                out[i] = min(255, int(round(nb * a)))
                out[i + 1] = min(255, int(round(ng * a)))
                out[i + 2] = min(255, int(round(nr * a)))
                changed = True
    return bytes(out), changed


def build_dynamic_theme(base_dir: Path, dest_dir: Path, rgb: tuple[int, int, int]):
    tr, tg, tb = rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0
    target_h, target_s, _ = colorsys.rgb_to_hsv(tr, tg, tb)
    if target_s < 0.15:
        target_s = 0.65

    stage_dir = dest_dir.with_name(dest_dir.name + ".staging")
    if stage_dir.exists():
        shutil.rmtree(stage_dir)
    cursors_out = stage_dir / "cursors"
    cursors_out.mkdir(parents=True, exist_ok=True)

    (stage_dir / "index.theme").write_text(
        "[Icon Theme]\n"
        "Name=Meo Fluent Dynamic\n"
        f"Comment=Fluent cursor with Meo dynamic accent #{rgb[0]:02x}{rgb[1]:02x}{rgb[2]:02x}\n",
        encoding="utf-8",
    )

    base_cursors = base_dir / "cursors"
    # First pass: handle real files; second pass: preserve symlinks
    entries = list(base_cursors.iterdir())
    for entry in entries:
        if entry.is_symlink():
            continue
        if not entry.is_file():
            continue
        raw = entry.read_bytes()
        recolored, changed = recolor_xcursor_bytes(raw, target_h, target_s)
        dst = cursors_out / entry.name
        if changed:
            dst.write_bytes(recolored)
        else:
            os.symlink(str(entry.resolve()), str(dst))

    for entry in entries:
        if entry.is_symlink():
            target = os.readlink(entry)
            os.symlink(target, str(cursors_out / entry.name))

    if dest_dir.exists():
        shutil.rmtree(dest_dir)
    stage_dir.rename(dest_dir)


def apply_cursor_theme(theme_name: str, config_home: Path):
    kcminputrc = config_home / "kcminputrc"
    if shutil.which("kwriteconfig6"):
        subprocess.run(
            ["kwriteconfig6", "--file", str(kcminputrc), "--group", "Mouse", "--key", "cursorTheme", theme_name],
            check=False,
        )
    if shutil.which("qdbus6") or shutil.which("qdbus"):
        qdbus = shutil.which("qdbus6") or shutil.which("qdbus")
        subprocess.run([qdbus, "org.kde.KWin", "/KWin", "org.kde.KWin.reconfigure"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)


def main():
    parser = argparse.ArgumentParser(description="Apply Meo Fluent cursor mode (follow-theme or dynamic accent)")
    parser.add_argument("--mode", choices=["follow-theme", "dynamic", "custom"], default="")
    parser.add_argument("--dark", choices=["auto", "light", "dark"], default="auto")
    parser.add_argument("--color", default="", help="Override accent hex color (#RRGGBB)")
    parser.add_argument("--out-dir", default="", help="Override destination directory (for preview/testing)")
    parser.add_argument("--no-apply", action="store_true", help="Only generate theme without editing kcminputrc")
    args = parser.parse_args()

    config_home = Path(os.environ.get("XDG_CONFIG_HOME") or (Path.home() / ".config"))
    mode = args.mode or read_ini_value(config_home / "meo-shellrc", "Appearance", "CursorMode") or "follow-theme"
    if mode == "custom":
        return 0

    dark = detect_dark_mode(config_home) if args.dark == "auto" else (args.dark == "dark")

    if mode == "follow-theme":
        theme_name = "Fluent-dark-cursors" if dark else "Fluent-cursors"
        if not args.no_apply:
            apply_cursor_theme(theme_name, config_home)
        return 0

    # mode == "dynamic"
    rgb = parse_hex_color(args.color) if args.color else detect_accent_rgb(config_home)
    if not rgb:
        rgb = (103, 80, 164)
    base_dir = find_base_theme(dark)
    data_home = Path(os.environ.get("XDG_DATA_HOME") or (Path.home() / ".local/share"))
    dest_dir = Path(args.out_dir) if args.out_dir else (data_home / "icons/Meo-Fluent-Dynamic")
    build_dynamic_theme(base_dir, dest_dir, rgb)
    if not args.no_apply:
        apply_cursor_theme("Meo-Fluent-Dynamic", config_home)
    return 0


if __name__ == "__main__":
    sys.exit(main())
