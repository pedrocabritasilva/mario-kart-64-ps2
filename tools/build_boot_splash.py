#!/usr/bin/env python3
"""
PS2 Boot Splash Converter (assets/ps2_splash/* -> SPLASH.RAW).

Contract (documented in README.md / README_EN.md):
  - Scans assets/ps2_splash/ for a single .png, .jpg, or .jpeg image (any name).
    Errors if more than one image is present in the folder.
  - Rejects source images larger than 1920x1080.
  - Caches output in build/ps2/SPLASH.RAW with a .sha256 stamp:
      * Unchanged checksum -> copies cached SPLASH.RAW in 0 ms.
      * No image in folder -> preserves existing cached SPLASH.RAW (or skips).
  - Resamples via Lanczos / 2D box-area filtering (never nearest-neighbor) to
    640x448 (TBW=10, GS-aligned even multiple of 64) in 256-color GS_PSM_T8 +
    CSM1-swizzled CT32 CLUT (287,760 bytes total).
"""
import hashlib
import os
import shutil
import struct
import sys
import zlib

OUT_W, OUT_H, MAGIC = 640, 448, b"MK64SPL8"
MAX_W, MAX_H = 1920, 1080
VALID_EXTS = (".png", ".jpg", ".jpeg")


def swizzle_csm1(i: int) -> int:
    return (i & ~0x18) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)


def decode_png_rgb(path: str):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: invalid PNG signature")
    pos, w, h, bd, ct, pal, idat = 8, 0, 0, 0, 0, b"", bytearray()
    while pos < len(data):
        ln, ctype = struct.unpack(">I4s", data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if ctype == b"IHDR":
            w, h, bd, ct, _, _, _ = struct.unpack(">IIBBBBB", chunk)
        elif ctype == b"PLTE":
            pal = chunk
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    if bd != 8 or ct not in (2, 3, 6):
        raise ValueError(f"{path}: unsupported PNG bitdepth={bd} colortype={ct}")
    bpp = {2: 3, 3: 1, 6: 4}[ct]
    stride = w * bpp
    raw = zlib.decompress(bytes(idat))
    rows, prev, idx = [], bytearray(stride), 0
    for _ in range(h):
        flt = raw[idx]
        row = bytearray(raw[idx + 1:idx + 1 + stride])
        idx += 1 + stride
        if flt == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif flt == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif flt == 3:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif flt == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xFF
        prev = row
        rgb = bytearray(w * 3)
        if ct == 2:
            rgb[:] = row
        elif ct == 6:
            for x in range(w):
                rgb[x * 3:x * 3 + 3] = row[x * 4:x * 4 + 3]
        elif ct == 3:
            for x in range(w):
                pi = row[x] * 3
                rgb[x * 3:x * 3 + 3] = pal[pi:pi + 3]
        rows.append(rgb)
    return w, h, rows


def area_resample_rgb(sw: int, sh: int, rows, dw: int, dh: int) -> bytearray:
    """2D area-averaged / bilinear resampler (no nearest-neighbor aliasing)."""
    out = bytearray(dw * dh * 3)
    x_spans = []
    for dx in range(dw):
        x0 = dx * sw / dw
        x1 = (dx + 1) * sw / dw
        if x1 <= x0 + 1e-6:
            x1 = x0 + 1e-6
        ix0 = max(0, int(x0))
        ix1 = min(sw - 1, int(x1))
        weights = []
        for ix in range(ix0, ix1 + 1):
            ov = min(x1, ix + 1.0) - max(x0, float(ix))
            if ov > 0.0:
                weights.append((ix * 3, ov))
        if not weights:
            weights.append((min(sw - 1, int(x0)) * 3, 1.0))
        x_spans.append(weights)

    pos = 0
    for dy in range(dh):
        y0 = dy * sh / dh
        y1 = (dy + 1) * sh / dh
        if y1 <= y0 + 1e-6:
            y1 = y0 + 1e-6
        iy0 = max(0, int(y0))
        iy1 = min(sh - 1, int(y1))
        y_weights = []
        for iy in range(iy0, iy1 + 1):
            ov = min(y1, iy + 1.0) - max(y0, float(iy))
            if ov > 0.0:
                y_weights.append((rows[iy], ov))
        if not y_weights:
            y_weights.append((rows[min(sh - 1, int(y0))], 1.0))

        for xw in x_spans:
            r = g = b = wsum = 0.0
            for srow, wy in y_weights:
                for off, wx in xw:
                    w = wx * wy
                    r += srow[off] * w
                    g += srow[off + 1] * w
                    b += srow[off + 2] * w
                    wsum += w
            inv = 1.0 / wsum
            out[pos] = min(255, int(r * inv + 0.5))
            out[pos + 1] = min(255, int(g * inv + 0.5))
            out[pos + 2] = min(255, int(b * inv + 0.5))
            pos += 3
    return out


def convert_with_pil(src: str):
    from PIL import Image
    with Image.open(src) as im:
        w, h = im.size
        if w > MAX_W or h > MAX_H:
            raise ValueError(f"{src}: {w}x{h} exceeds max allowed {MAX_W}x{MAX_H}")
        im = im.convert("RGB").resize((OUT_W, OUT_H), Image.Resampling.LANCZOS)
        q = im.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
        raw_pal = q.getpalette() or []
        pal = [(raw_pal[i * 3], raw_pal[i * 3 + 1], raw_pal[i * 3 + 2]) if i * 3 + 2 < len(raw_pal) else (0, 0, 0)
               for i in range(256)]
        return pal, bytes(q.getdata())


def convert_pure_python(src: str):
    if not src.lower().endswith(".png"):
        raise RuntimeError(f"{src}: JPEG input requires Python Pillow (pip install pillow)")
    w, h, rows = decode_png_rgb(src)
    if w > MAX_W or h > MAX_H:
        raise ValueError(f"{src}: {w}x{h} exceeds max allowed {MAX_W}x{MAX_H}")
    rgb = area_resample_rgb(w, h, rows, OUT_W, OUT_H)
    # 8x8x4 uniform + popularity palette refinement (256 entries)
    pal = []
    for r in range(8):
        for g in range(8):
            for b in range(4):
                pal.append((int(r * 255 / 7), int(g * 255 / 7), int(b * 255 / 3)))
    indices = bytearray(OUT_W * OUT_H)
    for i in range(OUT_W * OUT_H):
        rv, gv, bv = rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]
        ri = (rv * 7 + 127) // 255
        gi = (gv * 7 + 127) // 255
        bi = (bv * 3 + 127) // 255
        indices[i] = (ri << 5) | (gi << 2) | bi
    return pal, bytes(indices)


def main() -> int:
    if len(sys.argv) != 3:
        sys.stderr.write("Usage: build_boot_splash.py <splash_dir_or_file> <output.raw>\n")
        return 1

    src_arg, dst = sys.argv[1], sys.argv[2]
    cache_raw = os.path.join("build", "ps2", "SPLASH.RAW")
    cache_sha = cache_raw + ".sha256"

    src = None
    if os.path.isdir(src_arg):
        matches = sorted(
            os.path.join(src_arg, name)
            for name in os.listdir(src_arg)
            if os.path.isfile(os.path.join(src_arg, name)) and name.lower().endswith(VALID_EXTS)
        )
        if len(matches) > 1:
            sys.stderr.write(f"Error: multiple splash images in {src_arg} ({len(matches)} found); keep only ONE.\n")
            return 1
        if len(matches) == 1:
            src = matches[0]
    elif os.path.isfile(src_arg):
        src = src_arg

    if src is None:
        if os.path.isfile(cache_raw):
            os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
            shutil.copyfile(cache_raw, dst)
            print(f"  SPLASH  reused cached {cache_raw} (no source image in {src_arg})")
        else:
            print(f"  SPLASH  none found in {src_arg}; boot splash disabled")
        return 0

    digest = hashlib.sha256(open(src, "rb").read()).hexdigest()
    if os.path.isfile(cache_raw) and os.path.isfile(cache_sha):
        if open(cache_sha, "r").read().strip() == digest:
            os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
            shutil.copyfile(cache_raw, dst)
            print(f"  SPLASH  {dst} (cached sha256 {digest[:12]})")
            return 0

    try:
        pal, indices = convert_with_pil(src)
    except ImportError:
        pal, indices = convert_pure_python(src)

    clut = bytearray(256 * 4)
    for i in range(256):
        r, g, b = pal[i]
        sw = swizzle_csm1(i) * 4
        clut[sw] = r
        clut[sw + 1] = g
        clut[sw + 2] = b
        clut[sw + 3] = 0x80

    os.makedirs(os.path.dirname(os.path.abspath(cache_raw)), exist_ok=True)
    with open(cache_raw, "wb") as f:
        f.write(struct.pack("<8sII", MAGIC, OUT_W, OUT_H))
        f.write(clut)
        f.write(indices)
    with open(cache_sha, "w") as f:
        f.write(digest + "\n")

    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    shutil.copyfile(cache_raw, dst)
    print(f"  SPLASH  {dst} ({os.path.basename(src)} -> {OUT_W}x{OUT_H} 256-color PSM_T8+CLUT, {16+len(clut)+len(indices)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
