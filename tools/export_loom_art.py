"""Export the checked-in Loom masters. Only needed when the artwork changes."""
from io import BytesIO
from pathlib import Path
import struct

from PIL import Image, ImageDraw
from resvg_py import svg_to_bytes


root = Path(__file__).resolve().parents[1]
brand = root / "app/shell/resources/loom"
wizard = root / "packaging/windows/art"


def mark(variant, width):
    source = brand / f"Loom-Mark-{variant}.svg"
    return Image.open(BytesIO(svg_to_bytes(svg_path=str(source), width=width))).convert("RGBA")


def main():
    for theme, variant, background in [
        ("light", "Black", "#eeeae0"), ("dark", "White", "#252624")
    ]:
        mark(variant, 512).save(brand / f"mark-{theme}.png")
        welcome = Image.new("RGBA", (492, 942), background)
        emblem = mark(variant, 374)
        welcome.alpha_composite(emblem, (59, (welcome.height - emblem.height) // 2))
        name = "welcome.png" if theme == "light" else "welcome-dark.png"
        welcome.convert("RGB").save(wizard / name, optimize=True)

    icon = Image.new("RGBA", (512, 512))
    ImageDraw.Draw(icon).rounded_rectangle((4, 4, 507, 507), 105, fill="#eeeae0", outline="#a7a69c", width=5)
    emblem = mark("Black", 424)
    icon.alpha_composite(emblem, (44, (512 - emblem.height) // 2))
    icon.resize((256, 256), Image.Resampling.LANCZOS).save(brand / "app-icon.png")
    sizes = (16, 24, 32, 48, 64, 128, 256)
    entries, frames = [], []
    offset = 6 + 16 * len(sizes)
    for size in sizes:
        png = BytesIO()
        icon.resize((size, size), Image.Resampling.LANCZOS).save(png, format="PNG")
        frame = png.getvalue()
        dimension = size if size < 256 else 0
        entries.append(struct.pack("<BBBBHHII", dimension, dimension, 0, 0, 1, 32, len(frame), offset))
        frames.append(frame)
        offset += len(frame)
    header = struct.pack("<HHH", 0, 1, len(frames))
    (brand / "app.ico").write_bytes(header + b"".join(entries + frames))


if __name__ == "__main__":
    main()
