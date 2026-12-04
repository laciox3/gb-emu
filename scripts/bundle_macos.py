#!/usr/bin/env python3
"""
Packages the built `gb_emu` binary on macOS into a standalone `gb_emu.app` bundle
(including all Homebrew SDL2 / SDL3 / SDL2_ttf / FreeType / HarfBuzz dylibs,
a generated Retina AppIcon.icns, Info.plist with .gb document association,
ad-hoc codesigning, and an optional .dmg installer image).
"""

import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path


def sdf_rbox(x: float, y: float, hx: float, hy: float, r: float) -> float:
    qx = abs(x) - (hx - r)
    qy = abs(y) - (hy - r)
    return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - r


def make_icon_png_bytes(size: int) -> bytes:
    buf = bytearray(size * size * 4)
    half = size * 0.5
    scale = size / 512.0

    for py in range(size):
        y = (py + 0.5 - half) / scale
        row_off = py * size * 4
        for px in range(size):
            x = (px + 0.5 - half) / scale

            # macOS squircle background (412x412 inside 512x512 canvas)
            d_bg = sdf_rbox(x, y, 206.0, 206.0, 92.0)
            if d_bg > 1.0:
                continue

            bg_cov = min(max(0.5 - d_bg * scale, 0.0), 1.0)

            # Subtle vertical gradient (#303030 top -> #222222 bottom)
            t = (y + 206.0) / 412.0
            base_g = 48.0 * (1.0 - t) + 34.0 * t

            # Handheld geometric icon in center
            r_gb = 44.0 if (x > 0.0 and y > 0.0) else 16.0
            d_gb = sdf_rbox(x, y, 88.0, 120.0, r_gb)

            r_scr = 20.0 if (x > 0.0 and (y + 40.0) > 0.0) else 10.0
            d_scr = sdf_rbox(x, y + 40.0, 64.0, 46.0, r_scr)

            d_dh = sdf_rbox(x + 40.0, y - 50.0, 25.0, 8.2, 3.0)
            d_dv = sdf_rbox(x + 40.0, y - 50.0, 8.2, 25.0, 3.0)
            d_dpad = min(d_dh, d_dv)

            d_bb = math.hypot(x - 27.0, y - 58.0) - 12.5
            d_ba = math.hypot(x - 55.0, y - 43.0) - 12.5

            ca, sa = 0.9063, 0.4226
            sx1 = (x + 12.5) * ca - (y - 92.0) * sa
            sy1 = (x + 12.5) * sa + (y - 92.0) * ca
            sx2 = (x - 12.5) * ca - (y - 92.0) * sa
            sy2 = (x - 12.5) * sa + (y - 92.0) * ca
            d_sel = sdf_rbox(sx1, sy1, 10.0, 3.5, 3.0)
            d_sta = sdf_rbox(sx2, sy2, 10.0, 3.5, 3.0)

            cutouts = min(d_scr, d_dpad, d_bb, d_ba, d_sel, d_sta)
            d_icon = max(d_gb, -cutouts)
            fg_cov = min(max(0.5 - d_icon * scale, 0.0), 1.0)

            fg_g = 224.0
            c = int(round(base_g * (1.0 - fg_cov) + fg_g * fg_cov))
            a = int(round(bg_cov * 255.0))

            idx = row_off + px * 4
            buf[idx] = c
            buf[idx + 1] = c
            buf[idx + 2] = c
            buf[idx + 3] = a

    def png_chunk(tag: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw_rows = bytearray()
    stride = size * 4
    for row_y in range(size):
        raw_rows.append(0)
        raw_rows.extend(buf[row_y * stride : (row_y + 1) * stride])

    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
        + png_chunk(b"IDAT", zlib.compress(bytes(raw_rows), 6))
        + png_chunk(b"IEND", b"")
    )


def build_icns(dest_icns: Path) -> None:
    entries = [
        (b"icp5", 32),
        (b"icp6", 64),
        (b"ic07", 128),
        (b"ic08", 256),
        (b"ic09", 512),
    ]
    body = bytearray()
    for tag, px in entries:
        png_data = make_icon_png_bytes(px)
        body.extend(tag)
        body.extend(struct.pack(">I", 8 + len(png_data)))
        body.extend(png_data)

    icns_bytes = b"icns" + struct.pack(">I", 8 + len(body)) + bytes(body)
    dest_icns.write_bytes(icns_bytes)


def otool_deps(binary: Path) -> list[str]:
    out = subprocess.check_output(["otool", "-L", str(binary)], text=True)
    lines = out.strip().splitlines()[1:]
    deps = []
    for line in lines:
        dep = line.strip().split(" (", 1)[0].strip()
        if dep:
            deps.append(dep)
    return deps


def is_system_lib(dep: str) -> bool:
    return dep.startswith("/System/") or dep.startswith("/usr/lib/")


def resolve_dep_path(dep: str, loader_dir: Path, rpaths: list[Path]) -> Path | None:
    if dep.startswith("@rpath/"):
        rel = dep[len("@rpath/") :]
        for rp in rpaths:
            cand = rp / rel
            if cand.exists():
                return cand.resolve()
    elif dep.startswith("@loader_path/"):
        cand = loader_dir / dep[len("@loader_path/") :]
        if cand.exists():
            return cand.resolve()
    elif dep.startswith("/"):
        cand = Path(dep)
        if cand.exists():
            return cand.resolve()
    return None


def bundle_dylibs(exe_path: Path, frameworks_dir: Path) -> None:
    frameworks_dir.mkdir(parents=True, exist_ok=True)

    brew_prefixes = []
    for p in ("/opt/homebrew/lib", "/usr/local/lib"):
        if Path(p).is_dir():
            brew_prefixes.append(Path(p))

    bundled: dict[str, Path] = {}
    queue: list[Path] = [exe_path]

    # sdl2-compat loads libSDL3.dylib dynamically via dlopen("@loader_path/libSDL3.dylib")
    for prefix in brew_prefixes:
        sdl3 = prefix / "libSDL3.dylib"
        if sdl3.exists():
            dst = frameworks_dir / "libSDL3.dylib"
            shutil.copyfile(sdl3.resolve(), dst)
            os.chmod(dst, 0o755)
            subprocess.run(["install_name_tool", "-id", "@rpath/libSDL3.dylib", str(dst)], check=True)
            bundled["libSDL3.dylib"] = dst
            queue.append(dst)
            break

    processed: set[Path] = set()

    while queue:
        target = queue.pop(0)
        if target in processed:
            continue
        processed.add(target)

        deps = otool_deps(target)
        for dep in deps:
            if is_system_lib(dep):
                continue

            dep_name = Path(dep).name
            if target != exe_path and dep_name == target.name:
                continue

            if dep_name not in bundled:
                src = resolve_dep_path(dep, target.parent, brew_prefixes)
                if src is None:
                    raise RuntimeError(f"Cannot resolve dependency {dep} for {target}")
                dst = frameworks_dir / dep_name
                shutil.copyfile(src, dst)
                os.chmod(dst, 0o755)
                subprocess.run(["install_name_tool", "-id", f"@rpath/{dep_name}", str(dst)], check=True)
                bundled[dep_name] = dst
                queue.append(dst)

            subprocess.run(
                ["install_name_tool", "-change", dep, f"@rpath/{dep_name}", str(target)],
                check=True,
            )

    subprocess.run(
        ["install_name_tool", "-add_rpath", "@executable_path/../Frameworks", str(exe_path)],
        check=False,
        stderr=subprocess.DEVNULL,
    )
    for dylib in bundled.values():
        subprocess.run(
            ["install_name_tool", "-add_rpath", "@loader_path", str(dylib)],
            check=False,
            stderr=subprocess.DEVNULL,
        )


INFO_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key>
    <string>gb_emu</string>
    <key>CFBundleDisplayName</key>
    <string>gb_emu</string>
    <key>CFBundleIdentifier</key>
    <string>io.github.laciox3.gb-emu</string>
    <key>CFBundleVersion</key>
    <string>1.2.1</string>
    <key>CFBundleShortVersionString</key>
    <string>1.2.1</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleExecutable</key>
    <string>gb_emu</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>LSMinimumSystemVersion</key>
    <string>12.0</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>CFBundleDocumentTypes</key>
    <array>
        <dict>
            <key>CFBundleTypeName</key>
            <string>Game Boy ROM</string>
            <key>CFBundleTypeRole</key>
            <string>Viewer</string>
            <key>LSHandlerRank</key>
            <string>Alternate</string>
            <key>CFBundleTypeExtensions</key>
            <array>
                <string>gb</string>
                <string>GB</string>
            </array>
        </dict>
    </array>
</dict>
</plist>
"""


def main() -> None:
    if len(sys.argv) < 3:
        print("Usage: bundle_macos.py <path/to/gb_emu_binary> <output_dir> [--zip <out.zip>] [--dmg <out.dmg>]")
        sys.exit(1)

    bin_path = Path(sys.argv[1]).resolve()
    out_dir = Path(sys.argv[2]).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    # Assemble & sign in /tmp to avoid iCloud Drive FileProvider extended attributes breaking codesign
    with tempfile.TemporaryDirectory(dir="/tmp") as build_stage:
        stage_root = Path(build_stage)
        app_dir = stage_root / "gb_emu.app"

        contents = app_dir / "Contents"
        macos_dir = contents / "MacOS"
        frameworks_dir = contents / "Frameworks"
        resources_dir = contents / "Resources"

        macos_dir.mkdir(parents=True)
        frameworks_dir.mkdir(parents=True)
        resources_dir.mkdir(parents=True)

        (contents / "Info.plist").write_text(INFO_PLIST, encoding="utf-8")

        exe_dst = macos_dir / "gb_emu"
        shutil.copyfile(bin_path, exe_dst)
        os.chmod(exe_dst, 0o755)

        print("Generating AppIcon.icns...")
        build_icns(resources_dir / "AppIcon.icns")

        print("Bundling dynamic libraries...")
        bundle_dylibs(exe_dst, frameworks_dir)

        print("Ad-hoc signing gb_emu.app...")
        subprocess.run(["xattr", "-cr", str(app_dir)], check=False)
        for dylib in sorted(frameworks_dir.glob("*.dylib")):
            subprocess.run(["codesign", "--force", "--sign", "-", str(dylib)], check=True)
        subprocess.run(["codesign", "--force", "--sign", "-", str(app_dir)], check=True)
        subprocess.run(["codesign", "--verify", "--deep", "--strict", str(app_dir)], check=True)

        # Sanity check: ensure zero /opt/homebrew or /usr/local paths remain
        for check_bin in [exe_dst, *frameworks_dir.glob("*.dylib")]:
            for dep in otool_deps(check_bin):
                if dep.startswith("/opt/homebrew") or dep.startswith("/usr/local"):
                    raise RuntimeError(f"Unbundled path {dep} remains in {check_bin}")

        if "--zip" in sys.argv:
            zip_idx = sys.argv.index("--zip")
            zip_path = Path(sys.argv[zip_idx + 1]).resolve()
            if zip_path.exists():
                zip_path.unlink()
            subprocess.run(
                ["ditto", "-c", "-k", "--norsrc", "--keepParent", str(app_dir), str(zip_path)],
                check=True,
            )
            print(f"Created app archive: {zip_path}")

        if "--dmg" in sys.argv:
            dmg_idx = sys.argv.index("--dmg")
            dmg_path = Path(sys.argv[dmg_idx + 1]).resolve()
            if dmg_path.exists():
                dmg_path.unlink()

            dmg_stage = stage_root / "dmg_stage"
            dmg_stage.mkdir()
            shutil.copytree(app_dir, dmg_stage / "gb_emu.app", symlinks=True)
            os.symlink("/Applications", dmg_stage / "Applications")
            subprocess.run(
                [
                    "hdiutil",
                    "create",
                    "-volname",
                    "gb_emu",
                    "-srcfolder",
                    str(dmg_stage),
                    "-ov",
                    "-format",
                    "UDZO",
                    str(dmg_path),
                ],
                check=True,
            )
            print(f"Created disk image: {dmg_path}")

        final_app = out_dir / "gb_emu.app"
        if final_app.exists():
            shutil.rmtree(final_app)
        shutil.copytree(app_dir, final_app, symlinks=True)
        print(f"Created standalone app bundle: {final_app}")


if __name__ == "__main__":
    main()
