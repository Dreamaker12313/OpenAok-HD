"""Lays out Age of Empires II HD (the 2013 Steam release) as the engine reads it.

Later HD builds keep the archives' members as loose files under
`resources/_common/`; the 2013 release -- and the Chinese retail copies made
from it, which keep `Bin/en/language*.dll` -- ship the original DRS archives
and a handful of loose folders instead. This reads that layout:

  Data/{graphics,interfac,sounds,gamedata,terrain}.drs   copied as they are
  Data/blendomatic_x1.dat                                -> blendomatic.dat
  Data/{BlkEdge,TileEdge}.Dat                            copied as they are
  Data/fonts/*.ttf                                       -> SYSTEM/FONTS, upper case
  Sound/stream/*.mp3                                     -> GAME/SOUND/STREAM, the CD's names
  Bin/<language>/language*.dll                           -> assets/extracted_data/strings.json
  Campaign/cam*.cpn, Campaign/Media                      -> assets/original/Campaign
  Sound/campaign/<language>/*.mp3                        -> GAME/SOUND/CAMPAIGN

The three language DLLs hold the base game, The Conquerors and its 1.0c patch;
they are merged in that order, so the Chinese copy's strings come out whole.
The font table the DLL names (ids 110-211) points at Windows faces that are not
on a phone, so a face the engine does not know is sent to Arial, which the
Android package carries as a CJK-capable font.

Usage:  python3 tools/data/convert_hd2013.py <Age2HD folder>
"""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(ROOT, 'assets', 'original', 'Data')
FONTS = os.path.join(ROOT, 'original_game_1999', 'SYSTEM', 'FONTS')
STREAM = os.path.join(ROOT, 'original_game_1999', 'GAME', 'SOUND', 'STREAM')
STRINGS = os.path.join(ROOT, 'assets', 'extracted_data', 'strings.json')
CAMPAIGN = os.path.join(ROOT, 'assets', 'original', 'Campaign')
NARRATION = os.path.join(ROOT, 'original_game_1999', 'GAME', 'SOUND', 'CAMPAIGN')

sys.path.insert(0, HERE)
import extract_language  # noqa: E402

# The faces Text.cpp opens by name; anything else (the Chinese DLLs' 宋体,
# 楷体_GB2312, 仿宋_GB2312, ...) is not on the disc and goes to Arial.
LATIN_FAMILIES = {
    'Arial', 'Comic Sans MS', 'Georgia', 'Lucida Blackletter', 'Lucida Bright',
    'Lucida Calligraphy', 'Papyrus', 'Poor Richard', 'Viner Hand ITC',
}

# The CD's music names, from src/audio/Music.cpp.
CIV_MUSIC = {
    'random': 'RANDOM.MP3', 'british': 'BRITISH.MP3', 'french': 'FRENCH.MP3',
    'goth': 'GOTH.MP3', 'teuton': 'TEUTON.MP3', 'japanese': 'JAPANESE.MP3',
    'chinese': 'CHINESE.MP3', 'byzantin': 'BYZANTIN.MP3', 'persian': 'PERSIAN.MP3',
    'saracen': 'SARACEN.MP3', 'turk': 'TURK.MP3', 'viking': 'VIKING.MP3',
    'mongol': 'MONGOL.MP3', 'celt': 'CELT.MP3',
    # The Conquerors' civilisations, by dat id 14 to 18.
    'spanish': 'SPANISH.MP3', 'aztecs': 'AZTECS.MP3', 'mayans': 'MAYANS.MP3',
    'huns': 'HUNS.MP3', 'koreans': 'KOREANS.MP3',
}


def copy_archives(source):
    for name in ('graphics.drs', 'interfac.drs', 'sounds.drs', 'terrain.drs'):
        shutil.copyfile(os.path.join(source, 'Data', name), os.path.join(DATA, name))
    # The Conquerors' random maps and its computer player: gamedata_x1.drs.
    # The 1999 gamedata.drs is only the fallback for an AoK-era folder.
    game_data = 'gamedata_x1.drs'
    if not os.path.exists(os.path.join(source, 'Data', game_data)):
        game_data = 'gamedata.drs'
    shutil.copyfile(os.path.join(source, 'Data', game_data), os.path.join(DATA, 'gamedata.drs'))
    # HD's blendomatic is The Conquerors'; the engine reads the 1999 name.
    shutil.copyfile(os.path.join(source, 'Data', 'blendomatic_x1.dat'),
                    os.path.join(DATA, 'blendomatic.dat'))
    for name in ('BlkEdge.Dat', 'TileEdge.Dat'):
        shutil.copyfile(os.path.join(source, 'Data', name), os.path.join(DATA, name))


def copy_fonts(source):
    os.makedirs(FONTS, exist_ok=True)
    folder = os.path.join(source, 'Data', 'fonts')
    for name in os.listdir(folder):
        if name.lower().endswith('.ttf'):
            shutil.copyfile(os.path.join(folder, name), os.path.join(FONTS, name.upper()))


def copy_music(source):
    os.makedirs(STREAM, exist_ok=True)
    stream = os.path.join(source, 'Sound', 'stream')
    pairs = [('open.mp3', 'OPEN.MP3'), ('credits.mp3', 'CREDITS.MP3'),
             ('lost.mp3', 'LOST.MP3'), ('won1.mp3', 'WON1.MP3')]
    for stem, name in CIV_MUSIC.items():
        pairs.append((stem.lower() + '.mp3', name))
    # The in-game playlist: the 1999 score, then The Conquerors' tracks.
    pairs.append(('music1.mp3', 'MUSIC1.MP3'))
    for i in range(1, 8):
        pairs.append(('xmusic%d.mp3' % i, 'MUSIC%d.MP3' % (i + 1)))
    copied = 0
    for stem, name in pairs:
        path = os.path.join(stream, stem)
        if os.path.exists(path):
            shutil.copyfile(path, os.path.join(STREAM, name))
            copied += 1
    print('  music: %d tracks' % copied)


def wanted_campaign_media(name):
    """The art and scripts of the five Age of Kings campaigns, not The
    Conquerors' (x...), which the campaign screen does not list."""
    base = name.upper()
    return base.startswith(('C1S', 'C2S', 'C3S', 'C4S', 'C8S', 'INTRO',
                            'BACKGRD', 'CAM1.', 'CAM2.', 'CAM3.', 'CAM4.', 'CAM8.',
                            # The Conquerors' campaigns.
                            'X1S', 'X2S', 'X3S', 'X4S', 'XC1S', 'XC2S', 'XC3S', 'XC4S',
                            'XACKGRD', 'XCAM1.', 'XCAM2.', 'XCAM3.', 'XCAM4.'))


def copy_campaigns(source):
    """The books (cam*.cpn), their slides and their Chinese narration.

    The engine's campaign screen reads assets/original/Campaign, and Slides
    look for `media/` under it and the narration in GAME/SOUND/CAMPAIGN.
    """
    root = os.path.join(source, 'Campaign')
    if not os.path.isdir(root):
        return
    os.makedirs(CAMPAIGN, exist_ok=True)
    books = 0
    for name in os.listdir(root):
        if name.lower().endswith(('.cpn', '.cpx')):
            shutil.copyfile(os.path.join(root, name), os.path.join(CAMPAIGN, name.lower()))
            books += 1
    media = os.path.join(root, 'Media')
    slides = 0
    if os.path.isdir(media):
        out = os.path.join(CAMPAIGN, 'media')
        os.makedirs(out, exist_ok=True)
        for name in os.listdir(media):
            if wanted_campaign_media(name):
                shutil.copyfile(os.path.join(media, name), os.path.join(out, name))
                slides += 1
    # The Chinese copy keeps the narration in Sound/campaign/zh; the flat
    # folder is the English (or another language's) one.
    voices = 0
    sound = os.path.join(source, 'Sound', 'campaign')
    for folder in ('zh', ''):
        path = os.path.join(sound, folder)
        if not os.path.isdir(path):
            continue
        os.makedirs(NARRATION, exist_ok=True)
        for name in os.listdir(path):
            if name.upper().endswith('.MP3') and wanted_campaign_media(name):
                shutil.copyfile(os.path.join(path, name),
                                os.path.join(NARRATION, name.upper()))
                voices += 1
        if voices:
            break
    print('  campaigns: %d books, %d slides, %d narration tracks' % (books, slides, voices))


def language_folder(source):
    """The folder under Bin that holds the language DLLs."""
    bin_dir = os.path.join(source, 'Bin')
    preferred = os.path.join(bin_dir, 'en')
    if os.path.isdir(preferred):
        return preferred
    for name in sorted(os.listdir(bin_dir)):
        folder = os.path.join(bin_dir, name)
        if os.path.isdir(folder) and os.path.exists(os.path.join(folder, 'language.dll')):
            return folder
    return preferred


def strings(source):
    """Merges the base, Conquerors and 1.0c strings, then maps the fonts."""
    folder = language_folder(source)
    merged = {}
    found = []
    for name in ('language.dll', 'language_x1.dll', 'language_x1_p1.dll'):
        path = os.path.join(folder, name)
        if not os.path.exists(path):
            continue
        part = extract_language.extract(path)
        merged.update(part)
        found.append('%s (%d)' % (name, len(part)))
    if not merged:
        sys.exit('no language DLL under %s' % folder)
    # Windows faces the engine has no file for: draw with the bundled CJK Arial.
    for i in range(34):
        family_id = 110 + i * 3
        family = merged.get(family_id, '')
        if family and family not in LATIN_FAMILIES:
            merged[family_id] = 'Arial'
    os.makedirs(os.path.dirname(STRINGS), exist_ok=True)
    with open(STRINGS, 'w', encoding='utf-8', newline='\n') as fh:
        json.dump({str(k): merged[k] for k in sorted(merged)}, fh,
                  ensure_ascii=False, separators=(',', ':'))
    print('  strings: %d entries from %s' % (len(merged), ', '.join(found)))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    source = sys.argv[1]
    for required in ('Data/graphics.drs', 'Data/empires2_x1_p1.dat',
                     'Sound/stream', 'Bin'):
        if not os.path.exists(os.path.join(source, *required.split('/'))):
            sys.exit('%s not found: give the 2013 Age2HD folder' % required)
    os.makedirs(DATA, exist_ok=True)
    print('  archives, blendomatic and fonts')
    copy_archives(source)
    copy_fonts(source)
    copy_music(source)
    copy_campaigns(source)
    strings(source)
    print('  data laid out from the 2013 HD release')


if __name__ == '__main__':
    main()
