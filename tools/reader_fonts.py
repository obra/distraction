"""Build the local reading fonts from the OFL sources listed in books.md."""
from pathlib import Path
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont


def japanese():
    # JIS X 0208, half-width kana and enclosed alphanumerics.
    yield from range(0xff61,0xffa0)
    yield from range(0x2460,0x2500)
    for row in range(1, 85):
        for cell in range(1, 95):
            try:
                yield ord(bytes((row + 160, cell + 160)).decode("euc_jp"))
            except UnicodeDecodeError:
                pass


def prepare(src, dest, weight, codepoints=None):
    font = TTFont(src, recalcTimestamp=False)
    font.flavor = None
    if codepoints:
        options = subset.Options()
        options.layout_features = []
        options.hinting = False
        keep = subset.Subsetter(options=options)
        keep.populate(unicodes=codepoints)
        keep.subset(font)
    instantiateVariableFont(font, {"wght": weight}, inplace=True)
    font.save(Path("fonts") / dest)


if __name__ == "__main__":
    prepare(sys.argv[1], "Japanese.ttf", 480, japanese())
    prepare(sys.argv[2], "Grotesk.ttf", 470)
