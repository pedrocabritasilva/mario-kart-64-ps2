import re, struct, subprocess, sys, tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox
try:
    from PIL import Image
except ImportError:
    subprocess.check_call([sys.executable, "-m", "pip", "install", "pillow"])
    from PIL import Image

def guess_wh(n, name):
    m = re.search(r"(\d+)x(\d+)", name)
    if m: return int(m.group(1)), int(m.group(2))
    for w in (640, 320, 256, 128, 64, 48, 40, 32, 24, 16, 8):
        if n % w == 0 and (n // w) in (448, 240, 128, 64, 48, 40, 32, 24, 16, 8): return w, n // w
    s = int(n ** 0.5)
    return (s, s) if s * s == n else (n, 1)

def export_incc():
    src = filedialog.askopenfilename(title="Select N64 Texture (.inc.c)", filetypes=[("N64 Texture", "*.inc.c"), ("All Files", "*.*")])
    if not src: return
    vals = [int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", Path(src).read_text(errors="ignore"))]
    if not vals: return messagebox.showerror("Error", "No hex pixel values found.")
    low = src.lower()
    if "rgba32" in low or max(vals) > 0xFFFF:
        w, h = guess_wh(len(vals), low)
        im = Image.frombytes("RGBA", (w, h), b"".join(struct.pack(">I", v & 0xFFFFFFFF) for v in vals))
    elif "ia16" in low:
        w, h = guess_wh(len(vals), low)
        im = Image.frombytes("RGBA", (w, h), b"".join(bytes(((v>>8)&0xFF, (v>>8)&0xFF, (v>>8)&0xFF, v&0xFF)) for v in vals))
    else:
        w, h = guess_wh(len(vals), low)
        im = Image.frombytes("RGBA", (w, h), b"".join(bytes((((v>>11)&0x1F)*255//31, ((v>>6)&0x1F)*255//31, ((v>>1)&0x1F)*255//31, 255 if (v&1) else 0)) for v in vals))
    dst = filedialog.asksaveasfilename(title="Save PNG", defaultextension=".png", initialfile=Path(src).stem.split(".")[0] + ".png", filetypes=[("PNG", "*.png")])
    if dst: im.save(dst); messagebox.showinfo("Exported", f"Saved {im.width}x{im.height} PNG!")

def import_png():
    src = filedialog.askopenfilename(title="Select Edited Image", filetypes=[("Images", "*.png;*.jpg;*.bmp")])
    if not src: return
    dst = filedialog.asksaveasfilename(title="Save Game Texture (.inc.c or splash.raw)", defaultextension=".rgba16.inc.c", filetypes=[("N64 RGBA16", "*.rgba16.inc.c"), ("PS2 Splash RAW (640x448)", "*.raw"), ("N64 RGBA32", "*.rgba32.inc.c"), ("N64 IA16", "*.ia16.inc.c")])
    if not dst: return
    im = Image.open(src).convert("RGBA")
    low = dst.lower()
    if low.endswith(".raw"):
        im = im.resize((640, 448), Image.Resampling.LANCZOS)
        Path(dst).write_bytes(b"".join(bytes((r, g, b, (a + 1) // 2)) for r, g, b, a in im.getdata()))
        return messagebox.showinfo("Imported", f"Saved 640x448 PS2 Splash RAW to:\n{dst}")
    if "rgba32" in low:
        words = [(r<<24)|(g<<16)|(b<<8)|a for r,g,b,a in im.getdata()]
        lines = [", ".join(f"0x{w:08X}" for w in words[i:i+8]) + "," for i in range(0, len(words), 8)]
    elif "ia16" in low:
        words = [(((r+g+b)//3)<<8)|a for r,g,b,a in im.getdata()]
        lines = [", ".join(f"0x{w:04X}" for w in words[i:i+12]) + "," for i in range(0, len(words), 12)]
    else:
        words = [(((r*31//255)<<11)|((g*31//255)<<6)|((b*31//255)<<1)|(1 if a>=128 else 0)) for r,g,b,a in im.getdata()]
        lines = [", ".join(f"0x{w:04X}" for w in words[i:i+12]) + "," for i in range(0, len(words), 12)]
    Path(dst).write_text("\n".join(lines) + "\n")
    messagebox.showinfo("Imported", f"Saved {im.width}x{im.height} game texture!")

root = tk.Tk(); root.title("MK64 PS2 Texture & Splash Tool"); root.geometry("420x200"); root.resizable(False, False)
tk.Label(root, text="Mario Kart 64 PS2 - Two-Way Texture & Splash Tool", font=("Segoe UI", 10, "bold")).pack(pady=12)
tk.Button(root, text="1. Export Game Texture (.inc.c  ->  .png)", width=38, height=2, command=export_incc).pack(pady=5)
tk.Button(root, text="2. Import Edited Image (.png  ->  .inc.c / splash.raw)", width=38, height=2, command=import_png).pack(pady=5)
tk.Label(root, text="Save splash.raw into assets/ps2_splash/ before running make iso", fg="#555").pack(pady=6)
root.mainloop()
