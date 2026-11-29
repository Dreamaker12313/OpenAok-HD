"""Makes the CJK face the Android package draws with.

The Chinese releases' LANGUAGE.DLL names Windows faces (宋体, 楷体_GB2312,
仿宋_GB2312) that a phone does not have. The package puts this subset at
`fonts/Arial.ttf`, where Text.cpp looks for the face the DLL calls Arial.

It takes a system CJK font -- Noto CJK on Android and Linux, Microsoft YaHei on
Windows, PingFang on macOS -- keeps the characters the game's strings use plus
GB 2312's common 3,755, and writes a small CFF font. Needs fontTools:

    python3 -m pip install fonttools
    OPENAOK_CJK_SOURCE=/path/to/NotoSerifCJK-Regular.ttc \\
        python3 tools/data/make_cjk_font.py

Without a source named, the usual system paths are tried.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
STRINGS = os.path.join(ROOT, 'assets', 'extracted_data', 'strings.json')
OUT = os.path.join(HERE, 'fonts', 'NotoSerifCJKsc-Subset.ttf')

SOURCES = [
    # Android, and Linux distributions that package Noto CJK.
    '/system/fonts/NotoSerifCJK-Regular.ttc',
    '/system/fonts/NotoSansCJK-Regular.ttc',
    '/system/fonts/SysSans-Hans-Regular.ttf',
    '/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc',
    '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc',
    '/usr/share/fonts/noto-cjk/NotoSerifCJK-Regular.ttc',
    # Windows, macOS.
    'C:/Windows/Fonts/msyh.ttc', 'C:/Windows/Fonts/simsun.ttc',
    '/System/Library/Fonts/PingFang.ttc',
]

# The face of a collection to take: Simplified Chinese where it has one.
FACE_HINTS = (' SC', ' Simplified', 'Hans', 'YaHei', 'SimSun', 'PingFang SC')


def find_source():
    named = os.environ.get('OPENAOK_CJK_SOURCE')
    if named:
        if not os.path.exists(named):
            sys.exit('no such font: %s' % named)
        return named
    for path in SOURCES:
        if os.path.exists(path):
            return path
    sys.exit('no CJK font found; set OPENAOK_CJK_SOURCE to one (Noto Serif CJK works)')


def want_characters():
    """The characters the interface's text uses, ASCII, and GB 2312's first set."""
    chars = set(chr(i) for i in range(0x20, 0x7f))
    chars |= set('，。！？：；、“”‘’（）《》【】—…·　％＋－×÷')
    for high in range(0xB0, 0xD8):        # GB 2312 level 1: 3,755 common hanzi
        for low in range(0xA1, 0xFF):
            try:
                chars.add(bytes([high, low]).decode('gb2312'))
            except UnicodeDecodeError:
                pass
    if os.path.exists(STRINGS):
        with open(STRINGS, encoding='utf-8') as fh:
            chars |= set(''.join(json.load(fh).values()))
    chars.discard('\n')
    return chars


def pick_face(collection):
    for face in collection.fonts:
        names = ' '.join(filter(None, (
            face['name'].getDebugName(1), face['name'].getDebugName(4),
            face['name'].getDebugName(6))))
        if any(hint in names for hint in FACE_HINTS):
            return face, names
    return collection.fonts[0], collection.fonts[0]['name'].getDebugName(4)


def main():
    try:
        from fontTools import subset
        from fontTools.ttLib import TTFont, TTCollection
    except ImportError:
        sys.exit('fontTools is needed: python3 -m pip install fonttools')

    source = find_source()
    if source.lower().endswith(('.ttc', '.otc')):
        face, name = pick_face(TTCollection(source, lazy=False))
    else:
        face, name = TTFont(source, lazy=False), None
    if name is None:
        name = face['name'].getDebugName(4)
    print('face: %s' % name)

    characters = want_characters()
    options = subset.Options()
    options.hinting = True
    options.recalc_bounds = True
    options.recalc_timestamp = False
    options.name_IDs = ['*']
    options.name_legacy = True
    options.notdef_outline = True
    options.glyph_names = False
    subsetter = subset.Subsetter(options=options)
    subsetter.populate(unicodes=[ord(c) for c in characters])
    subsetter.subset(face)

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    face.save(OUT)
    print('%d characters -> %s (%d KB)' % (len(characters), OUT, os.path.getsize(OUT) // 1024))


if __name__ == '__main__':
    main()
