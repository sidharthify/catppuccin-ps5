"""Cuts the fixed weights the PS5's interface needs out of variable Google Sans.

usage: fonts.py <GoogleSans[GRAD,opsz,wght].ttf> <console font folder> <output folder>
"""
import sys
from pathlib import Path

from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

# The interface only uses these two. Google Sans starts at 400.
WEIGHTS = {'GoogleSans-Regular': (400, 'SST-Light'), 'GoogleSans-Bold': (700, 'SST-Bold')}


def match_line_height(font, original):
    """Gives lines the height of Sony's font, or text gets cut off."""
    scale = font['head'].unitsPerEm / original['head'].unitsPerEm
    for table, names in {
        'hhea': ('ascent', 'descent', 'lineGap'),
        'OS/2': ('sTypoAscender', 'sTypoDescender', 'sTypoLineGap', 'usWinAscent', 'usWinDescent'),
    }.items():
        for name in names:
            setattr(font[table], name, round(getattr(original[table], name) * scale))


def keep_characters(font, original):
    options = Options(layout_features=['kern', 'mark', 'mkmk', 'ccmp', 'locl'], name_IDs=['*'], notdef_outline=True)
    subsetter = Subsetter(options)
    subsetter.populate(unicodes=original.getBestCmap())
    subsetter.subset(font)


def main(source, originals, output):
    Path(output).mkdir(parents=True, exist_ok=True)
    for name, (weight, replaces) in WEIGHTS.items():
        original = TTFont(Path(originals) / f'{replaces}.otf')
        font = instantiateVariableFont(TTFont(source), {'wght': weight, 'GRAD': 0, 'opsz': 18})
        match_line_height(font, original)
        keep_characters(font, original)
        font.save(Path(output) / f'{name}.ttf')
        missing = sorted(set(original.getBestCmap()) - set(font.getBestCmap()))
        print(f'{name}: weight {weight}, {len(missing)} of {len(original.getBestCmap())} characters missing:',
              ''.join(map(chr, missing[:80])))


main(*sys.argv[1:])
