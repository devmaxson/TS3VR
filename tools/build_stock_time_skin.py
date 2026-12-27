"""Extract the installed game's time strip, speed sprites and funds field for TS3VR."""
import argparse
import io
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image
from stock_time_art import (ATLAS_SIZE, SPEED_SIZE, READOUT_SIZE, glyph_mask,
                            speed_plate, speed_tile, text_field)
from build_vr_options_resources import index, prop, resource


def add_entry_controls(atlas, menu, tutorial, puck, find, picture):
    """Build only from this installation. Keep the existing Puck cells intact."""
    from stock_live_art import MODE_SIZE, mode_mask, sharp_mode_cell, stock_mode_eye_levels
    from stock_mode_material import mode_material
    top = atlas.height
    result = Image.new("RGBA", (atlas.width, top + MODE_SIZE * 3 + 112))
    result.paste(atlas)
    # The icon on the face of each long button differs from the little
    # secondary badge on the label. Use the same state pipeline as Live.
    for index, (control, bounds) in enumerate(((0xAB001, (21, 5, 47, 32)),
                                               (0xAB003, (17, 10, 41, 31)))):
        button = prop(find(menu, control), 'ButtonDrawable')
        frames = button.find(".//prop[@name='Image'][@count='8']")
        keys = [v.get('key') for v in frames]
        states = [picture(key) if key else None for key in keys[:4]]
        mask, coverage = mode_mask(states[0].crop(bounds))
        for row, frame in enumerate(states):
            cell = sharp_mode_cell(mask, coverage, (frame or states[0]).crop(bounds), crisp=True)
            if row == 1 and not frame:
                cell.putalpha(cell.getchannel('A').point(lambda alpha: alpha * .50))
            result.paste(stock_mode_eye_levels(cell), (row*MODE_SIZE, top+index*MODE_SIZE))
            if row == 0:
                layers, _ = mode_material(states, bounds, cell)
                for layer, glow in enumerate(layers[2:]):
                    halo = glow.convert("RGBa").resize((MODE_SIZE, MODE_SIZE), Image.Resampling.LANCZOS)
                    result.paste(halo.convert("RGBA"), ((index*2+layer)*MODE_SIZE, top+2*MODE_SIZE))

    # Use the actual stretchable tutorial skin and the three layers of
    # the native Next button. A composed screen crop includes a square
    # of the old text/background and no longer matches the new layout.
    y = top + MODE_SIZE * 3
    panel = prop(find(tutorial, 0x0B), 'FillDrawable')
    bubble = picture(panel.find(".//prop[@name='Image']/value").get('key'))
    button = prop(find(tutorial, 3), 'ButtonDrawable')
    plates = button.find(".//prop[@name='Image'][@count='8']")
    glyph = button.find(".//object[@cls='IconDrawable']")
    if bubble.size != (105, 106) or glyph is None:
        raise ValueError('Unrecognized tutorial artwork')
    result.paste(stock_mode_eye_levels(bubble), (0, y))
    mark = picture(prop(glyph, 'Image').get('key')).getchannel('A')
    colors = prop(glyph, 'StateColors')
    scale = float(prop(glyph, 'Scale').get('value'))
    glow = picture(button.find(".//prop[@name='GlowMask']").get('key'))
    for i, plate in enumerate(list(plates)[:4]):
        face = picture(plate.get('key'))
        if face.size != (52, 52):
            raise ValueError('Unrecognized tutorial button size')
        face = face.convert("RGBa").resize((104, 104), Image.Resampling.LANCZOS).convert("RGBA")
        if i == 2:
            face.alpha_composite(glow.resize(face.size, Image.Resampling.LANCZOS))
        size = round(mark.width * scale * 2)
        arrow = Image.new('RGBA', (size, size), '#' + colors[i].text[-6:])
        arrow.putalpha(mark.resize(arrow.size, Image.Resampling.LANCZOS))
        face.alpha_composite(arrow, ((104-size)//2, (104-size)//2))
        result.paste(stock_mode_eye_levels(face), (112+i*112, y))

    # The full camera puck behind Options would otherwise show up as
    # a square in VR. The four button states have their own transparency.
    options = prop(find(puck, 0x8FEFFA16), 'ButtonDrawable')
    frames = options.find(".//prop[@name='Image'][@count='8']")
    for i, plate in enumerate(list(frames)[:4]):
        icon = picture(plate.get('key')).convert("RGBa")
        icon = icon.resize((58, 58), Image.Resampling.LANCZOS).convert("RGBA")
        result.paste(stock_mode_eye_levels(icon), (561+60*i, y+1))
    return result


def add_entry_choice(atlas, menu, find, picture):
    """Use the alternate native household menu's real Choose Household icon."""
    from stock_live_art import MODE_SIZE, mode_mask, sharp_mode_cell, stock_mode_eye_levels
    from stock_mode_material import mode_material
    bounds = (16, 8, 41, 33)
    button = prop(find(menu, 0xAB002), 'ButtonDrawable')
    frames = button.find(".//prop[@name='Image'][@count='8']")
    states = [picture(v.get('key')) if v.get('key') else None for v in list(frames)[:4]]
    if states[0] is None or any(frame and frame.size != (200, 44) for frame in states):
        raise ValueError('Unrecognized Choose Household button artwork')
    top = atlas.height
    result = Image.new("RGBA", (atlas.width, top + MODE_SIZE * 2))
    result.paste(atlas)
    mask, coverage = mode_mask(states[0].crop(bounds))
    for row, frame in enumerate(states):
        cell = sharp_mode_cell(mask, coverage, (frame or states[0]).crop(bounds), crisp=True)
        if row == 1 and not frame:
            cell.putalpha(cell.getchannel('A').point(lambda alpha: alpha * .50))
        result.paste(stock_mode_eye_levels(cell), (row * MODE_SIZE, top))
        if row == 0:
            layers, _ = mode_material(states, bounds, cell)
            for layer, glow in enumerate(layers[2:]):
                halo = glow.convert("RGBa").resize((MODE_SIZE, MODE_SIZE), Image.Resampling.LANCZOS)
                result.paste(halo.convert("RGBA"), (layer * MODE_SIZE, top + MODE_SIZE))
    return result


def add_wish_offer(atlas, hud, find, picture):
    """Rectify the installed offer wells, leaving the live wish icon untouched."""
    from stock_live_art import stock_mode_eye_levels
    parent = {child: node for node in hud.iter('object')
              for child in list(prop(node, 'Children') or ())}
    staging = find(hud, 0x06F5B804)
    windows = (parent[staging], find(hud, 0x06F5B875))
    sizes = ((66, 44), (73, 50))
    top = atlas.height
    result = Image.new("RGBA", (atlas.width, top + 128))
    result.paste(atlas)
    for index, (window, size) in enumerate(zip(windows, sizes)):
        sprite = picture(prop(window, 'FillDrawable').find('.//*[@key]').get('key'))
        if sprite.size != size:
            raise ValueError('Unrecognized wish offer material')
        # The original left and right edges advance ten source pixels from
        # top to bottom. This transformation is for the backing only.
        rectified = sprite.transform((size[0] - 10, size[1]), Image.Transform.AFFINE,
                                     (1, 10 / (size[1] - 1), 0, 0, 1, 0),
                                     resample=Image.Resampling.BICUBIC)
        rectified = rectified.convert("RGBa").resize((160, 128), Image.Resampling.LANCZOS).convert("RGBA")
        result.paste(stock_mode_eye_levels(rectified), (index * 160, top))
    return result


def extract(game, destination):
    packages = [game / 'Game/Bin/UI/UI.package']
    packages += sorted((game / 'GameData/Shared/Packages').glob('*.package'))
    entries = {}
    for package in packages:
        for record in index(package):
            # DeltaBuild can contain a one-byte DBPF tombstone for a stock
            # illustration. Read the actual art from the underlying FullBuild.
            if record['memory'] == 0xffffffff:
                continue
            key = record['type'], record['instance']
            if key not in entries:
                entries[key] = package, record

    def layout(instance):
        return ET.fromstring(resource(*entries[0x025C95B6, instance]))

    def installed_image(kind, instance):
        data = resource(*entries[kind, instance])
        return Image.open(io.BytesIO(data)).convert('RGBA')

    def picture(key):
        return installed_image(0x2F7D0004, int(key.split(':')[-1], 16))

    def find(root, control):
        return next(obj for obj in root.iter('object') if prop(obj, 'ControlID') is not None
                    and int(prop(obj, 'ControlID').get('value'), 0) == control)

    def backplate(root, control, ancestor_count):
        parents = {child: obj for obj in root.iter('object')
                   for child in list(prop(obj, 'Children') or ())}
        obj = find(root, control)
        for _ in range(ancestor_count):
            obj = parents[obj]
        return picture(prop(obj, 'FillDrawable').find('.//*[@key]').get('key'))

    roots = [layout(n) for n in (0x9A559D7F4B361E31, 0xFE17EDF468D0FDFB)]
    time_layout = next(r for r in roots if r.find(".//prop[@value='0x47e97a02']") is not None)
    funds_layout = next(r for r in roots if r.find(".//prop[@value='0x8feffa05']") is not None)
    hud = backplate(time_layout, 0x47E97A02, 2)
    puck = backplate(funds_layout, 0x8FEFFA05, 1)
    if hud.size != (636, 165) or puck.size != (177, 159):
        raise ValueError('Unrecognized original HUD artwork proportions')
    # All five original buttons have the same StdDrawable state layout. The
    # last five slots reference exactly the same active art for the stock v2 set.
    # Preserve the absent disabled sprite and the distinct normal/hover colours.
    atlas = Image.new("RGBA", ATLAS_SIZE)
    plate = speed_plate(hud)
    for column in range(5):
        obj = find(time_layout, 0x47E97A01 + column)
        keys = [v.get("key") for v in obj.find(".//prop[@name='Image']")]
        if len(keys) != 8 or keys[1] or len(set(keys[3:])) != 1:
            raise ValueError("Unrecognized original time button states")
        mask = glyph_mask(column, plate.size)
        for row, key in enumerate(keys[:4]):
            sprite = picture(key) if key else None
            if sprite is not None and sprite.size != ((19 if column in (0,2) else 20),31):
                raise ValueError("Unrecognized time glyph silhouette")
            atlas.paste(speed_tile(plate, mask, sprite), (column*SPEED_SIZE[0], row*SPEED_SIZE[1]))
    field_y = 4*SPEED_SIZE[1]
    atlas.paste(text_field(hud, (317,106,415,131), (5,21), clock=True), (0,field_y))
    atlas.paste(text_field(puck, (77,126,167,146), (1,16), clock=False), (READOUT_SIZE[0],field_y))
    destination.parent.mkdir(exist_ok=True, parents=True)
    from stock_live_art import add_live_controls
    from stock_navigation_art import add_navigation_tabs
    navigation = layout(0xC086AC09D045DA7A)
    atlas = add_live_controls(atlas, funds_layout, navigation, find, picture)
    atlas = add_navigation_tabs(atlas, navigation, find, picture)
    # Older layouts can still present the native panels without the extra artwork.
    try:
        atlas = add_entry_controls(atlas, layout(0x7AC79C6420270382),
                                   layout(0x16D942AC743A975D), funds_layout, find, picture)
    except (KeyError, StopIteration, ValueError, IndexError, AttributeError, OSError, TypeError):
        pass
    else:
        try:
            atlas = add_entry_choice(atlas, layout(0x328AAD955F9784F0), find, picture)
        except (KeyError, StopIteration, ValueError, IndexError, AttributeError, OSError, TypeError):
            pass
        else:
            try:
                atlas = add_wish_offer(atlas, time_layout, find, picture)
            except (KeyError, StopIteration, ValueError, IndexError, AttributeError, OSError, TypeError):
                pass
    atlas.save(destination)


if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('game', type=Path)
    args.add_argument('destination', type=Path)
    ns = args.parse_args()
    extract(ns.game, ns.destination)
