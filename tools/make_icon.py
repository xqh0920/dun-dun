"""Create app.ico from the 3D pet idle frame (transparent, square, multi-size)."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "skeleton-widgets" / "assets" / "pet3d" / "idle_00.png"
OUT = ROOT / "skeleton-widgets" / "app.ico"
PREVIEW = ROOT / "skeleton-widgets" / "app-256.png"

img = Image.open(SRC).convert("RGBA")
bbox = img.getbbox()
if bbox is None:
    raise SystemExit("no opaque pixels")
img = img.crop(bbox)

side = max(img.width, img.height)
pad = int(side * 0.10)
canvas = Image.new("RGBA", (side + pad * 2, side + pad * 2), (0, 0, 0, 0))
canvas.alpha_composite(img, ((canvas.width - img.width) // 2,
                             (canvas.height - img.height) // 2))
canvas = canvas.resize((256, 256), Image.LANCZOS)
canvas.save(PREVIEW)

canvas.save(OUT, format="ICO",
            sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print("wrote", OUT)
print("preview", PREVIEW)
