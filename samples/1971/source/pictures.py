"""Small files for the pictures of the game: PNG with a palette for cut-out plants, JPG for everything without alpha."""
from PIL import Image

from geometry import ROOT

# Largest side of pictures that nobody sees from less than some metres; the others stay as they were made
SIDES = {"tufts": 512, "fronds": 512, "twig_jute": 512, "twig_bush": 768, "twig_jack": 768, "twig_fine": 768, "blades": 512}


def fitted(im, name):
    for old in (ROOT / "images").glob(name + ".*"):                  # it may have had another format
        old.unlink()
    side = SIDES.get(name.removesuffix("_normal"), 0)
    k = side / max(im.size) if side else 1
    return im if k >= 1 else im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)


def save_png(im, name, colours=256):
    """256 colours with their alpha are enough for leaves and paper, and make the file about a quarter as large."""
    im = fitted(im.convert("RGBA"), name).quantize(colours, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    im.save(ROOT / "images" / (name + ".png"), optimize=True)


def save_jpg(im, name, quality=None):
    """Normal maps and packed pictures keep all their channels sharp."""
    exact = name.endswith(("_normal", "_packed", "_data"))
    fitted(im, name).save(ROOT / "images" / (name + ".jpg"), quality=quality or (80 if exact else 86), subsampling=0 if exact else 2, optimize=True)
