"""Prepare the installed Puck's controls and Navigation's overlay icons for the hand atlas."""
from stock_puck_geometry import cell as fit_sprite, floor_control, mode_outline, wall_control, wall_cube
from stock_mode_material import LAYERS, TILE, mode_material
from statistics import median
import numpy as np
from PIL import Image, ImageChops, ImageFilter

PUCK = (0x8FEFFA04, 0x8FEFFA02, 0x8FEFFA03, 0x8FEFFA07, 0x8FEFFA0C,
        0x8FEFFA0D, 0x8FEFFA0E, 0x8FEFFA0F, 0x8FEFFA10)
CELL = 88
LIVE_TOP = 824
MODE_SIZE = 192
MODE_TOP = LIVE_TOP + 5 * CELL
NAV_TOP = MODE_TOP + 3 * MODE_SIZE
PUCK_TOP = NAV_TOP + 2 * MODE_SIZE
PUCK_SIZE = 160
HD_SIZE = 248
FACE_TOP = PUCK_TOP + 12 * HD_SIZE
MODE_FACE_TOP = FACE_TOP + PUCK_SIZE
SKEWER_TOP = MODE_FACE_TOP + 3 * PUCK_SIZE


def mode_mask(glyph):
    # The normal Puck face is light cyan over navy. Reconstruct the 50%
    # coverage contour before applying colour; interpolating straight-alpha
    # source RGB would carry the dark desktop bezel into the visible edges.
    coverage = glyph.getchannel('R').point(lambda r: max(0, min(255, (r - 51) * 2.65)))
    scale = 20
    mask = coverage.resize((glyph.width * scale, glyph.height * scale), Image.Resampling.BICUBIC)
    mask = mask.filter(ImageFilter.GaussianBlur(scale * .15)).point(lambda a: 255 if a >= 128 else 0)
    return mask, coverage


def stock_mode_eye_levels(image):
    """Provide the matching linear input for the Stock Eye presentation curve."""
    # The opaque desktop pixels match the authored RGB. The runtime first
    # decodes this atlas as sRGB and then applies Stock x*1.4/(x+.4) to the eye.
    # Invert those two stages only for these button assets, without a colour grade.
    output = np.arange(256) / 255.0
    linear = 0.4 * output / (1.4 - output)
    encoded = np.where(linear <= 0.0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - 0.055)
    ramp = np.rint(encoded * 255).astype(int).tolist()
    return image.point(ramp * 3 + list(range(256)))


def puck_base(art):
    # Fit only the opaque normal material, before its bevel and glyph.
    pixels = np.asarray(art)
    samples = []
    for y, row in enumerate(pixels):
        opaque = np.flatnonzero(row[:, 3] >= 238)
        if len(opaque) < art.width * .4:
            continue
        x = (opaque - opaque[0]) / (opaque[-1] - opaque[0])
        colors = row[opaque, :3]
        for u, rgb in zip(x, colors):
            if .14 < u < .84 and 50 < max(rgb) and rgb[0] < 115:
                samples.append((u, y / art.height, *rgb))
    data = np.array(samples)
    # A robust low-order fit preserves the stock variation over the plate
    # without carrying over the original texels or the symbol's excess light.
    x, y = data[:,0]-.5, data[:,1]
    weights = np.column_stack((np.ones(len(x)), y, y*y, x))
    colors = data[:,2:]
    for _ in range(3):
        fit, _, _, _ = np.linalg.lstsq(weights, colors, rcond=None)
        error = np.max(np.abs(weights @ fit - colors), axis=1)
        keep = error <= max(6, np.percentile(error, 80))
        weights, colors = weights[keep], colors[keep]
    yy, xx = np.mgrid[0:PUCK_SIZE, 0:PUCK_SIZE] / (PUCK_SIZE - 1)
    basis = np.stack((np.ones_like(yy), .12 + .76*yy, (.12+.76*yy)**2, xx-.5),axis=-1)
    display = np.clip(basis @ fit, 0, 255) / 255.0
    linear = 255 * .4 * display / (1.4 - display)
    # The hand atlas stores 8-bit linear values. A distributed ordered
    # quantizer prevents visible contour bands in the narrow dark ramp.
    bayer = np.array([[0,2],[3,1]])
    for _ in range(2):
        bayer = np.block([[4*bayer,4*bayer+2],[4*bayer+3,4*bayer+1]])
    noise = np.tile((bayer+.5)/64, (PUCK_SIZE//8,PUCK_SIZE//8))
    q = np.floor(linear + noise[...,None]) / 255
    srgb = np.where(q <= .0031308, q*12.92, 1.055*q**(1/2.4)-.055)
    return Image.fromarray(np.rint(srgb*255).astype(np.uint8)).convert('RGBA')


def sharp_mode_cell(mask, source_coverage, source_state, crisp=False):
    # The original states carry distinct blue, white and disabled ramps.
    # Sample opaque ink only, so state changes leave the silhouette stationary.
    samples = list(zip(source_coverage.getdata(), source_state.convert('RGB').getdata()))
    bands = []
    for band in range(4):
        lo, hi = band * source_state.height // 4, (band + 1) * source_state.height // 4
        colours = [rgb for a, rgb in samples[lo*source_state.width:hi*source_state.width] if a >= 210]
        if not colours:
            colours = [rgb for a, rgb in samples if a >= 190]
        if not colours:
            return Image.new('RGBA',(MODE_SIZE,MODE_SIZE))
        bands.append(tuple(round(median(rgb[i] for rgb in colours)) for i in range(3)))
    strip = Image.new('RGB',(1,len(bands)))
    strip.putdata(bands)
    ink = strip.resize(mask.size,Image.Resampling.BILINEAR).convert('RGBA')
    ink.putalpha(mask)
    ink = ink.crop(mask.getbbox())
    ink.thumbnail((MODE_SIZE-16,MODE_SIZE-16),Image.Resampling.LANCZOS)
    cell = Image.new('RGBA',(MODE_SIZE,MODE_SIZE))
    cell.paste(ink,((MODE_SIZE-ink.width)//2,(MODE_SIZE-ink.height)//2))
    shadow = Image.new('RGBA', cell.size, '#101f49')
    offset = ImageChops.offset(cell.getchannel('A'), 1, 2 if crisp else 3)
    shadow.putalpha(offset.filter(ImageFilter.GaussianBlur(1.0 if crisp else 2.4)).point(
        lambda alpha: alpha * (.34 if crisp else .57)))
    shadow.alpha_composite(cell)
    return shadow


def add_live_controls(time_atlas, puck, navigation, find, picture):
    material_top = SKEWER_TOP + PUCK_SIZE
    atlas = Image.new('RGBA', (800, material_top + LAYERS * TILE))
    atlas.paste(time_atlas, (0, 0))

    def put_hd(index, tile):
        atlas.paste(tile, ((index % 3) * HD_SIZE, PUCK_TOP + (index // 3) * HD_SIZE))

    # Inner glyph bounds of the three angled EA buttons. The bezel is
    # specific to the lower-left desktop Puck and does not belong to the glyph.
    bounds = ((23, 8, 43, 41), (10, 7, 35, 34), (13, 7, 38, 38))
    for col, control in enumerate(PUCK):
        obj = find(puck, control)
        frames = obj.find(".//prop[@name='ButtonDrawable']//prop[@name='Image']")
        keys = [v.get('key') for v in frames]
        states = [picture(key) if key else None for key in keys[:4]]
        normal = states[0]
        if col < 3:
            region = normal.crop(bounds[col])
            mask, coverage = mode_mask(region)
            mask = mode_outline(control, mask)
            atlas.paste(puck_base(normal), (4 * PUCK_SIZE, MODE_FACE_TOP + col * PUCK_SIZE))
        for row in range(4):
            art = states[row] if states[row] is not None else normal
            if col < 3:
                cell = sharp_mode_cell(mask, coverage, art.crop(bounds[col]), crisp=True)
                if row == 1 and not keys[row]:
                    cell.putalpha(cell.getchannel('A').point(lambda alpha: alpha * .50))
                atlas.paste(stock_mode_eye_levels(cell), (row * MODE_SIZE, MODE_TOP + col * MODE_SIZE))
                if row == 0:
                    layers, _ = mode_material(states, bounds[col], cell)
                    for layer, tile in enumerate(layers[2:], start=2):
                        atlas.paste(tile, (col * TILE, material_top + layer * TILE))
                    if control == 0x8FEFFA03:
                        # The Stock Buy face supplies one common background.
                        # Every slot keeps its own fitted symbol glow.
                        for mode in range(3):
                            for layer, tile in enumerate(layers[:2]):
                                atlas.paste(tile, (mode * TILE, material_top + layer * TILE))
            else:
                index = (col - 3) * 4 + row
                if col>=7:
                    tile = floor_control(art, HD_SIZE, col==8)
                elif col==3:
                    tile = wall_control(art, HD_SIZE)
                else:
                    tile = fit_sprite(wall_cube(art,col-4), HD_SIZE)
                put_hd(index,tile)
    trigger = find(puck, 0x8FEFFA07)
    triggers = [v.get('key') for v in trigger.find(".//prop[@name='ButtonDrawable']//prop[@name='Image']")][:4]
    for mode in range(3):
        overlay = find(puck, 0x8FEFFA12 + mode)
        key = overlay.find(".//prop[@name='Image']").get('key')
        glyph = picture(key)
        for state, face in enumerate(triggers):
            put_hd(24+mode*4+state, wall_control(picture(face), HD_SIZE, wall_cube(glyph, mode)))

    # Actual Skewer control 3 (normal, rollover, selected) and control 2
    # (the neutral mask tinted with the current Sim's Stock ShadeColor).
    for col,key in enumerate(('57412df81676585a','5d5a23ec928f9634',
                              'faca1a39c5224f0e','d5940577fa0f214b')):
        frame=picture('2f7d0004:00000000:'+key).convert('RGBa')
        frame=frame.resize((PUCK_SIZE,PUCK_SIZE),Image.Resampling.LANCZOS).convert('RGBA')
        atlas.paste(frame,(col*PUCK_SIZE,SKEWER_TOP))

    # Real unlettered HUD material. Sample inside the opaque bounds so the
    # glass reflections survive while the desktop frame can stay in its HUD.
    # The dark Puck panel supplies the reflected highlight and base blue.
    size = (PUCK_SIZE, PUCK_SIZE)
    dark = picture('2f7d0004:00000000:62c74404f752ddea')
    dark = dark.crop((5,26,84,140)).convert('RGB').resize(size,Image.Resampling.LANCZOS)
    glass_frames = [
        (0x133438CF8A8B7CA1, .34),  # glb_btn_hud_iconbased_norm
        (0x61E57A7DA8148EBB, .30),  # glb_btn_hud_iconbased_disabled
        (0x133438CF8A8B7CA1, .46),
        (0x93DE5313775182C1, .44),  # glb_btn_hud_iconbased_active
    ]
    for state, (key, weight) in enumerate(glass_frames):
        sheen = picture(f'2f7d0004:00000000:{key:016x}')
        sheen = sheen.crop((5,3,29,24)).convert('RGB').resize(size,Image.Resampling.LANCZOS)
        atlas.paste(Image.blend(dark,sheen,weight).convert('RGBA'),(state*PUCK_SIZE,FACE_TOP))
    for col in range(8):
        obj = find(navigation, 0x1BA48C01 + col)
        overlay = next(p for p in obj.iter('prop') if p.get('name') == 'Image' and p.get('key'))
        glyph = picture(overlay.get('key'))
        coverage = glyph.getchannel('A')
        # Navigation overlays use solid white ink on a transparent ground.
        # Keep their original shapes and holes when magnified on a spatial card.
        mask = coverage.resize((glyph.width * 12, glyph.height * 12), Image.Resampling.BICUBIC)
        # Small highlight lines on the chest and backpack use partial alpha
        # inside the silhouette. Preserve that shading when refining the edge.
        mask = mask.filter(ImageFilter.GaussianBlur(2)).point(
            lambda a: round(255 * (a / 255) ** 2 * (3 - 2 * a / 255)))
        # People, star and profile are silhouettes; their contours carry all
        # of the information. The other overlays also have interior linework.
        if col in (4, 6, 7):
            mask = mask.point(lambda a: 255 if a >= 128 else 0)
        if mask.getbbox():
            cell = sharp_mode_cell(mask, coverage, glyph)
            atlas.paste(cell, ((col % 4) * MODE_SIZE, NAV_TOP + (col // 4) * MODE_SIZE))
    return atlas
