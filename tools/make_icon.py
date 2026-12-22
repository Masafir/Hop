"""Génère assets/hop.png et assets/hop.ico (Pillow requis)."""
import io
import struct
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

S = 1024
root = Path(__file__).resolve().parent.parent / "assets"
root.mkdir(exist_ok=True)


def shape(draw_on):
    """Masque en niveaux de gris, dessiné en double taille puis réduit pour des bords lisses."""
    m = Image.new("L", (S * 2, S * 2), 0)
    draw_on(ImageDraw.Draw(m))
    return m.resize((S, S), Image.LANCZOS)


def box(*v):
    return tuple(x * 2 for x in v)


def fade(top, bottom):
    """Dégradé vertical de transparence."""
    return Image.linear_gradient("L").resize((S, S)).point(lambda v: int(top + (bottom - top) * v / 255))


def paint(img, color, mask):
    img.paste(Image.new("RGB", (S, S), color), (0, 0), mask)


def draw(bold):
    """`bold` : traits épaissis et sans détails fins, pour les petites tailles."""
    # Fond : des taches de couleur fondues, comme un écran vu à travers la barre.
    bg = Image.new("RGB", (S, S), (52, 60, 190))
    d = ImageDraw.Draw(bg)
    d.ellipse((-260, -300, 620, 560), fill=(64, 150, 255))
    d.ellipse((480, -260, 1300, 500), fill=(150, 80, 245))
    d.ellipse((420, 480, 1300, 1320), fill=(255, 92, 128))
    d.ellipse((-320, 560, 500, 1340), fill=(24, 196, 190))
    d.ellipse((640, 760, 1240, 1300), fill=(255, 176, 84))
    bg = bg.filter(ImageFilter.GaussianBlur(150))

    tile = shape(lambda m: m.rounded_rectangle(box(40, 40, 984, 984), radius=460, fill=255))
    img = bg.copy()
    # Reflet du haut de la tuile.
    paint(img, (255, 255, 255), fade(70, 0))

    cx, cy, r = 450, 440, 236
    w = 92 if bold else 66
    lens = shape(lambda m: m.ellipse(box(cx - r, cy - r, cx + r, cy + r), fill=255))
    ring = shape(lambda m: m.ellipse(box(cx - r - w // 2, cy - r - w // 2, cx + r + w // 2, cy + r + w // 2),
                                     outline=255, width=w * 2))
    a, b = cx + r * 0.72 + w * 0.30, 800
    hw = w * 1.32

    def handle_on(m):
        m.line(box(a, a - 10, b, b - 10), fill=255, width=int(hw * 2))
        for x in (a, b):
            m.ellipse(box(x - hw / 2, x - 10 - hw / 2, x + hw / 2, x - 10 + hw / 2), fill=255)

    glass = ImageChops.lighter(ring, shape(handle_on))

    # Ombre douce sous la loupe.
    shadow = ImageChops.offset(glass, 0, 26).filter(ImageFilter.GaussianBlur(30))
    paint(img, (20, 16, 70), shadow.point(lambda v: int(v * 0.45)))

    # Lentille : l'arrière-plan agrandi et ravivé, plus un voile clair.
    zoom = bg.crop((cx - 330, cy - 330, cx + 330, cy + 330)).resize((S, S)).rotate(180)
    zoom = ImageEnhance.Brightness(ImageEnhance.Color(zoom).enhance(1.25)).enhance(1.12)
    img.paste(zoom, (0, 0), lens)
    paint(img, (255, 255, 255), ImageChops.multiply(lens, fade(150, 0)))
    if not bold:
        # Éclat en croissant dans la lentille.
        outer = shape(lambda m: m.ellipse(box(cx - 188, cy - 188, cx + 188, cy + 188), fill=255))
        inner = shape(lambda m: m.ellipse(box(cx - 166, cy - 150, cx + 226, cy + 242), fill=255))
        paint(img, (255, 255, 255), ImageChops.subtract(outer, inner).point(lambda v: int(v * 0.85)))

    # Monture et manche : blanc, à peine translucide vers le bas.
    paint(img, (255, 255, 255), ImageChops.multiply(glass, fade(255, 255 if bold else 222)))

    # Tranche brillante de la tuile, vive en haut.
    if not bold:
        edge = shape(lambda m: m.rounded_rectangle(box(44, 44, 980, 980), radius=452, outline=255, width=16))
        paint(img, (255, 255, 255), ImageChops.multiply(edge, fade(210, 40)))
    out = img.convert("RGBA")
    out.putalpha(tile)
    return out


icon, small = draw(False), draw(True)
icon.resize((256, 256), Image.LANCZOS).save(root / "hop.png")


def dib(img):
    """Entrée ICO au format bitmap (BGRA + masque) : celui qu'attendent la barre des tâches
    et l'Explorateur pour les petites tailles. Pillow n'écrit que du PNG."""
    w, h = img.size
    header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    px = img.load()
    rows = []
    for y in range(h - 1, -1, -1):  # de bas en haut
        rows.append(b"".join(struct.pack("BBBB", px[x, y][2], px[x, y][1], px[x, y][0], px[x, y][3]) for x in range(w)))
    stride = ((w + 31) // 32) * 4
    mask = bytearray()
    for y in range(h - 1, -1, -1):
        bits = bytearray(stride)
        for x in range(w):
            if px[x, y][3] == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bits
    return header + b"".join(rows) + bytes(mask)


sizes = [16, 20, 24, 32, 40, 48, 64, 96, 256]
entries = []
for s in sizes:
    img = (small if s <= 32 else icon).resize((s, s), Image.LANCZOS)
    if s == 256:
        buf = io.BytesIO()
        img.save(buf, "PNG")
        entries.append((s, buf.getvalue()))
    else:
        entries.append((s, dib(img)))
out = struct.pack("<HHH", 0, 1, len(entries))
offset = 6 + 16 * len(entries)
for s, data in entries:
    out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(data), offset)
    offset += len(data)
(root / "hop.ico").write_bytes(out + b"".join(d for _, d in entries))
print("ok")
