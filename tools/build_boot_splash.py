#!/usr/bin/env python3
import sys, struct, zlib
from pathlib import Path

W, H = 704, 448

def read_png_rgba(path):
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8
    idat = bytearray()
    w = h = bit_depth = color_type = 0
    plte = None
    while pos < len(data):
        ln, ctype = struct.unpack(">I4s", data[pos:pos+8])
        chunk = data[pos+8:pos+8+ln]
        pos += 12 + ln
        if ctype == b"IHDR":
            w, h, bit_depth, color_type, _, _, _ = struct.unpack(">IIBBBBB", chunk)
        elif ctype == b"PLTE":
            plte = chunk
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    raw = zlib.decompress(bytes(idat))
    bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    stride = w * bpp
    out = bytearray(w * h * 4)
    prev = bytearray(stride)
    idx = 0
    for y in range(h):
        ftype = raw[idx]; idx += 1
        row = bytearray(raw[idx:idx+stride]); idx += stride
        if ftype == 1:
            for i in range(bpp, stride): row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif ftype == 2:
            for i in range(stride): row[i] = (row[i] + prev[i]) & 0xFF
        elif ftype == 3:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xFF
        prev = row
        dst_row = y * w * 4
        if color_type == 6:
            out[dst_row:dst_row + w * 4] = row
        elif color_type == 2:
            for x in range(w):
                out[dst_row + x*4:dst_row + x*4 + 4] = bytes((row[x*3], row[x*3+1], row[x*3+2], 255))
        elif color_type == 3 and plte:
            for x in range(w):
                pi = row[x] * 3
                out[dst_row + x*4:dst_row + x*4 + 4] = bytes((plte[pi], plte[pi+1], plte[pi+2], 255))
        elif color_type == 0:
            for x in range(w):
                v = row[x]
                out[dst_row + x*4:dst_row + x*4 + 4] = bytes((v, v, v, 255))
    return w, h, out

def main():
    png_path = Path(sys.argv[1])
    bin_path = Path(sys.argv[2])
    hdr_path = Path(sys.argv[3])
    asm_path = Path(sys.argv[4])

    if not png_path.exists():
        bin_path.write_bytes(b"")
        hdr_path.write_text("#ifndef PS2_BOOT_SPLASH_H\n#define PS2_BOOT_SPLASH_H\n#define HAS_PS2_BOOT_SPLASH 0\n#define PS2_BOOT_SPLASH_W 704\n#define PS2_BOOT_SPLASH_H 448\n#endif\n")
        asm_path.write_text(".section .rodata\n.globl ps2_boot_splash_data\nps2_boot_splash_data:\n")
        return

    sw, sh, src = read_png_rgba(png_path)
    scale = min(W / sw, H / sh)
    nw, nh = int(sw * scale), int(sh * scale)
    ox, oy = (W - nw) // 2, (H - nh) // 2
    raw = bytearray(W * H * 4)
    for i in range(3, len(raw), 4):
        raw[i] = 0x80
    for y in range(nh):
        sy = min(sh - 1, int(y * sh / nh))
        for x in range(nw):
            sx = min(sw - 1, int(x * sw / nw))
            si = (sy * sw + sx) * 4
            di = ((oy + y) * W + (ox + x)) * 4
            raw[di]     = src[si]
            raw[di + 1] = src[si + 1]
            raw[di + 2] = src[si + 2]
            raw[di + 3] = min(0x80, src[si + 3] >> 1)

    bin_path.write_bytes(raw)
    hdr_path.write_text(f"#ifndef PS2_BOOT_SPLASH_H\n#define PS2_BOOT_SPLASH_H\n#define HAS_PS2_BOOT_SPLASH 1\n#define PS2_BOOT_SPLASH_W {W}\n#define PS2_BOOT_SPLASH_H {H}\n#endif\n")
    asm_path.write_text(f'.section .rodata\n.align 6\n.globl ps2_boot_splash_data\nps2_boot_splash_data:\n    .incbin "{bin_path.as_posix()}"\n')

if __name__ == "__main__":
    main()
