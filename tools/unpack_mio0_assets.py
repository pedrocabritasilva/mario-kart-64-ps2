#!/usr/bin/env python3
"""Decompress pre-extracted .mio0 and .tkmk00 blobs into RAW0 at build time."""
import os, re, struct, subprocess, sys

INCBIN_RE = re.compile(r"(\.incbin\s+\")([^\"]+\.(?:mio0|tkmk00)|assets/textures/karts/[^\"]+/palettes/[^\"]+\.bin)(\")")

def unpack_mio0(data):
    if data[:4] == b"RAW0":
        return data
    if data[:4] != b"MIO0":
        raise ValueError("Invalid MIO0 header")
    dest_len, comp_off, raw_off = struct.unpack(">III", data[4:16])
    out = bytearray(dest_len)
    out_pos = bit_pos = 0
    comp_pos, raw_pos = comp_off, raw_off
    while out_pos < dest_len:
        if data[16 + (bit_pos >> 3)] & (0x80 >> (bit_pos & 7)):
            out[out_pos] = data[raw_pos]
            out_pos += 1
            raw_pos += 1
        else:
            b0, b1 = data[comp_pos], data[comp_pos + 1]
            comp_pos += 2
            length = (b0 >> 4) + 3
            dist = (((b0 & 0x0F) << 8) | b1) + 1
            for _ in range(length):
                out[out_pos] = out[out_pos - dist]
                out_pos += 1
        bit_pos += 1
    return b"RAW0" + struct.pack(">III", dest_len, 16, 16) + bytes(out)

def unpack_tkmk00(rel_asset, tkmk_tool, tmp_raw):
    with open(rel_asset, "rb") as af:
        hdr = af.read(16)
    if hdr[:4] == b"RAW0":
        with open(rel_asset, "rb") as af:
            return af.read()
    os.makedirs(os.path.dirname(tmp_raw), exist_ok=True)
    subprocess.run([tkmk_tool, "-d", "-a", "0", rel_asset, tmp_raw], check=True)
    with open(tmp_raw, "rb") as tf:
        raw = tf.read()
    return b"RAW0" + struct.pack(">III", len(raw), 16, 16) + raw


def swap_words_inplace(buf, start, length, width):
    end = min(len(buf), start + length)
    if width == 2:
        for i in range(start, end - 1, 2):
            buf[i], buf[i + 1] = buf[i + 1], buf[i]
    elif width == 4:
        for i in range(start, end - 3, 4):
            buf[i], buf[i + 1], buf[i + 2], buf[i + 3] = buf[i + 3], buf[i + 2], buf[i + 1], buf[i]

def convert_f3dex_segment_textures_le(body, expected_seg):
    """Scan big-endian F3DEX display lists in a compound .mio0 segment and byte-swap RGBA16/IA16/RGBA32/TLUT ranges to LE."""
    ranges = {}  # offset -> (byte_len, width)
    cur_fmt = -1
    cur_siz = -1
    cur_seg = -1
    cur_off = -1
    n = len(body)
    for pos in range(0, n - 7, 8):
        w0 = int.from_bytes(body[pos:pos+4], "big")
        w1 = int.from_bytes(body[pos+4:pos+8], "big")
        op = (w0 >> 24) & 0xFF
        if op == 0xFD:  # G_SETTIMG
            cur_fmt = (w0 >> 21) & 0x7
            cur_siz = (w0 >> 19) & 0x3
            cur_seg = (w1 >> 24) & 0xFF
            cur_off = w1 & 0x00FFFFFF
        elif op == 0xF0 and cur_seg == expected_seg and cur_off >= 0:  # G_LOADTLUT
            count = (((w1 >> 14) & 0x3FF) + 1)
            blen = count * 2
            if cur_off + blen <= n:
                prev = ranges.get(cur_off)
                if prev is None or blen > prev[0]:
                    ranges[cur_off] = (blen, 2)
        elif op == 0xF3 and cur_seg == expected_seg and cur_off >= 0:  # G_LOADBLOCK
            texels = ((w1 >> 12) & 0xFFF) + 1
            if cur_siz in (2, 3) and cur_fmt in (0, 3):
                width = 2 if cur_siz == 2 else 4
                blen = texels * width
                if cur_off + blen <= n:
                    prev = ranges.get(cur_off)
                    if prev is None or blen > prev[0]:
                        ranges[cur_off] = (blen, width)
        elif op == 0xF4 and cur_seg == expected_seg and cur_off >= 0:  # G_LOADTILE
            uls = (w0 >> 12) & 0xFFF
            ult = w0 & 0xFFF
            lrs = (w1 >> 12) & 0xFFF
            lrt = w1 & 0xFFF
            w = ((lrs - uls) >> 2) + 1
            h = ((lrt - ult) >> 2) + 1
            if w > 0 and h > 0 and cur_siz in (2, 3) and cur_fmt in (0, 3):
                width = 2 if cur_siz == 2 else 4
                blen = w * h * width
                if cur_off + blen <= n:
                    prev = ranges.get(cur_off)
                    if prev is None or blen > prev[0]:
                        ranges[cur_off] = (blen, width)
    for off, (blen, width) in sorted(ranges.items()):
        swap_words_inplace(body, off, blen, width)


def build_16bit_symbol_set():
    """Scan C display lists in src/ and assets/ for gDPLoadTextureBlock(..., G_IM_FMT_RGBA/IA, G_IM_SIZ_16b) & gDPLoadTLUT."""
    syms_16 = set()
    load_re = re.compile(r"g(?:s)?DP(?:Load(?:TextureBlock|TextureTile)|SetTextureImage)\s*\(\s*(?:[^,]+,\s*)?([A-Za-z0-9_]+)\s*,\s*(G_IM_FMT_RGBA|G_IM_FMT_IA)\s*,\s*G_IM_SIZ_16b")
    tlut_re = re.compile(r"gDPLoadTLUT(?:_pal256|_pal16)?\s*\(\s*[^,]+,\s*(?:[^,]+,\s*)?([A-Za-z0-9_]+)")
    for root_dir in ("src", "assets"):
        if not os.path.isdir(root_dir):
            continue
        for dp, _, fns in os.walk(root_dir):
            for fn in fns:
                if fn.endswith((".c", ".h")):
                    fpath = os.path.join(dp, fn)
                    try:
                        txt = open(fpath, "r", encoding="utf-8", errors="ignore").read()
                    except OSError:
                        continue
                    for m in load_re.finditer(txt):
                        syms_16.add(m.group(1))
                    for m in tlut_re.finditer(txt):
                        syms_16.add(m.group(1))
    return syms_16

SYM_16BIT_SET = build_16bit_symbol_set()

def convert_asset_to_ps2_le(rel_asset, raw_blob, sym_name=""):
    hdr = raw_blob[:16]
    body = bytearray(raw_blob[16:])
    is_kart_pal = (rel_asset.startswith("assets/textures/karts/") and "/palettes/" in rel_asset)
    is_f3dex_16 = (sym_name != "" and sym_name in SYM_16BIT_SET)
    if any(k in rel_asset for k in (".rgba16.", ".ia16.", ".tlut.")) or "_face_" in rel_asset or is_kart_pal or is_f3dex_16:
        swap_words_inplace(body, 0, len(body), 2)
    elif ".rgba32." in rel_asset:
        swap_words_inplace(body, 0, len(body), 4)
    elif rel_asset.endswith("course_data.mio0"):
        convert_f3dex_segment_textures_le(body, 0x06)
    elif rel_asset.endswith("startup_logo.mio0"):
        convert_f3dex_segment_textures_le(body, 0x04)
    elif rel_asset.endswith("ceremony_data.mio0"):
        convert_f3dex_segment_textures_le(body, 0x0B)
    return hdr + bytes(body)

def main():
    stamp, build_dir, tkmk_tool = sys.argv[1], sys.argv[2], sys.argv[3]
    s_files = sys.argv[4:]
    raw_root = os.path.join(build_dir, "raw_assets")
    gen_root = os.path.join(build_dir, "gen_s")
    unpacked = 0

    for s_path in s_files:
        with open(s_path, "r", encoding="utf-8", errors="replace") as f:
            s_lines = f.readlines()

        cur_sym = ""
        out_lines = []
        for s_line in s_lines:
            stripped = s_line.strip()
            if stripped.startswith("glabel "):
                cur_sym = stripped.split()[1]
            m = INCBIN_RE.search(s_line)
            if m:
                rel_asset = m.group(2)
                out_asset = os.path.join(raw_root, rel_asset)
                if not os.path.exists(out_asset) or os.path.getmtime(out_asset) < os.path.getmtime(rel_asset):
                    os.makedirs(os.path.dirname(out_asset), exist_ok=True)
                    if rel_asset.endswith(".tkmk00"):
                        raw_blob = unpack_tkmk00(rel_asset, tkmk_tool, out_asset + ".tmp")
                        if os.path.exists(out_asset + ".tmp"):
                            os.remove(out_asset + ".tmp")
                    elif rel_asset.endswith(".bin"):
                        with open(rel_asset, "rb") as af:
                            raw_data = af.read()
                        raw_blob = b"RAW0" + struct.pack(">III", len(raw_data), 16, 16) + raw_data
                    else:
                        with open(rel_asset, "rb") as af:
                            raw_blob = unpack_mio0(af.read())
                    raw_blob = convert_asset_to_ps2_le(rel_asset, raw_blob, cur_sym)
                    with open(out_asset, "wb") as of:
                        of.write(raw_blob)
                    unpacked += 1
                s_line = s_line[:m.start(2)] + out_asset.replace("\\", "/") + s_line[m.end(2):]
            out_lines.append(s_line)
        new_text = "".join(out_lines)
        out_s = os.path.join(gen_root, s_path)
        os.makedirs(os.path.dirname(out_s), exist_ok=True)
        if not os.path.exists(out_s) or open(out_s, "r", encoding="utf-8").read() != new_text:
            with open(out_s, "w", encoding="utf-8") as of:
                of.write(new_text)

    os.makedirs(os.path.dirname(stamp), exist_ok=True)
    with open(stamp, "w"):
        pass
    print(f"unpack_assets: {len(s_files)} .s files processed, {unpacked} MIO0/TKMK00 assets unpacked to RAW0")

if __name__ == "__main__":
    main()
