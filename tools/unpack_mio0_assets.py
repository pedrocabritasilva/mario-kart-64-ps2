#!/usr/bin/env python3
"""Decompress pre-extracted .mio0 and .tkmk00 blobs into RAW0 at build time."""
import os, re, struct, subprocess, sys

INCBIN_RE = re.compile(r'(\.incbin\s+")([^"]+\.(?:mio0|tkmk00))(")')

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

def main():
    stamp, build_dir, tkmk_tool = sys.argv[1], sys.argv[2], sys.argv[3]
    s_files = sys.argv[4:]
    raw_root = os.path.join(build_dir, "raw_assets")
    gen_root = os.path.join(build_dir, "gen_s")
    unpacked = 0

    for s_path in s_files:
        with open(s_path, "r", encoding="utf-8", errors="replace") as f:
            text = f.read()

        def repl(m):
            nonlocal unpacked
            rel_asset = m.group(2)
            out_asset = os.path.join(raw_root, rel_asset)
            if not os.path.exists(out_asset) or os.path.getmtime(out_asset) < os.path.getmtime(rel_asset):
                os.makedirs(os.path.dirname(out_asset), exist_ok=True)
                if rel_asset.endswith(".tkmk00"):
                    raw_blob = unpack_tkmk00(rel_asset, tkmk_tool, out_asset + ".tmp")
                    if os.path.exists(out_asset + ".tmp"):
                        os.remove(out_asset + ".tmp")
                else:
                    with open(rel_asset, "rb") as af:
                        raw_blob = unpack_mio0(af.read())
                if any(k in rel_asset for k in (".rgba16.", ".ia16.", ".tlut.")):
                    hdr = raw_blob[:16]
                    body = bytearray(raw_blob[16:])
                    for bi in range(0, len(body) - 1, 2):
                        body[bi], body[bi + 1] = body[bi + 1], body[bi]
                    raw_blob = hdr + bytes(body)
                with open(out_asset, "wb") as of:
                    of.write(raw_blob)
                unpacked += 1
            return m.group(1) + out_asset.replace("\\", "/") + m.group(3)

        new_text = INCBIN_RE.sub(repl, text)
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
