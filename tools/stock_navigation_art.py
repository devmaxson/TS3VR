"""Append the installed Navigation button states to the hand UI atlas."""

from PIL import Image, ImageFilter

from build_vr_options_resources import prop
from stock_live_art import stock_mode_eye_levels


TAB_COUNT = 8
STATE_COUNT = 4
CELL_WIDTH, CELL_HEIGHT = 100, 80
VISIBLE_SIZE = (43, 35)
SPRITE_SIZE = tuple(d * 2 for d in VISIBLE_SIZE)


def navigation_tabs(navigation, find, picture):
    """Render the exposed portion of each Stock tab in its original RGBA."""
    for column in range(TAB_COUNT):
        button = find(navigation, 0x1BA48C01 + column)
        drawable = prop(button, 'ButtonDrawable').find('object')
        face, symbol = prop(drawable, 'Drawables').findall('object')
        art = [picture(v.get('key')) for v in prop(face, 'Image')[:STATE_COUNT]]
        glyph = picture(prop(symbol, 'Image').get('key'))
        colors = [int(v.text, 16) for v in prop(symbol, 'StateColors')[:STATE_COUNT]]
        if (len(art) != STATE_COUNT or len(colors) != STATE_COUNT
                or any(image.size != (43, 50) for image in art)
                or glyph.size != (33, 33)
                or prop(symbol, 'AlignmentHorizontal').get('value') != '3'
                or prop(symbol, 'AlignmentVertical').get('value') != '1'):
            raise ValueError(f'Unsupported Stock Navigation layout for tab {column}')
        # Stock Navigation uses white masks. Refine their coverage separately
        # so the glass, corners and state colours never enter the sharpen pass.
        coverage = glyph.getchannel('A').resize(
            (glyph.width * 2, glyph.height * 2), Image.Resampling.LANCZOS)
        coverage = coverage.filter(ImageFilter.UnsharpMask(radius=1.1, percent=55, threshold=3))
        for state, (background, argb) in enumerate(zip(art, colors)):
            rgb = tuple((argb >> shift) & 255 for shift in (16, 8, 0))
            opacity = argb >> 24
            colored = Image.new('RGBA', coverage.size, rgb)
            colored.putalpha(coverage if opacity == 255 else coverage.point(lambda a: a * opacity // 255))
            # The panel underneath covers the authored bottom of the tab.
            # Use only the exposed portion and preserve its alpha and the
            # original top-centred icon placement.
            cropped = background.crop((0, 0, *VISIBLE_SIZE)).convert('RGBa')
            tile = cropped.resize(SPRITE_SIZE, Image.Resampling.LANCZOS).convert('RGBA')
            tile.alpha_composite(colored, ((tile.width - colored.width) // 2, 0))
            yield column, state, tile


def add_navigation_tabs(atlas, navigation, find, picture):
    result = Image.new('RGBA', (atlas.width, atlas.height + STATE_COUNT * CELL_HEIGHT))
    result.paste(atlas)
    for column, state, sprite in navigation_tabs(navigation, find, picture):
        result.paste(stock_mode_eye_levels(sprite),
                     (column * CELL_WIDTH + 7, atlas.height + state * CELL_HEIGHT + 5))
    return result
