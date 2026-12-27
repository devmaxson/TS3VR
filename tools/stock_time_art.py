"""Reconstruct the five v2 Sims time glyphs and their insets at hand-atlas resolution.

All colours come from the installed art. Coordinates for the glyph contours below
are in the 19/20 by 31 source sprites; no filtered HUD pixels enter a tile.
"""
from PIL import Image, ImageChops, ImageDraw, ImageFilter

# A speed tile has eight samples per source design unit. Draw masks at twice
# that resolution before downsampling. Clear margins isolate neighbouring cells.
SPEED_SIZE = (160, 184)
READOUT_SIZE = (400, 88)
# The shared outer radius is measured on the accepted speed plate at 2x.
# Both images fit by height in their 40 mm / 26 mm hand_ui_global_widgets slots.
SPEED_OUTER_RADIUS_2X = 53
READOUT_OUTER_RADIUS_2X = round(SPEED_OUTER_RADIUS_2X * READOUT_SIZE[1] * 40 / (SPEED_SIZE[1] * 26))
ATLAS_SIZE = (800, 4 * SPEED_SIZE[1] + READOUT_SIZE[1])


def gradient(size, colours):
    """Expand a measured one-dimensional sRGB profile onto a smooth surface."""
    strip = Image.new("RGB", (1, len(colours)))
    strip.putdata(colours)
    return strip.resize(size, Image.Resampling.BILINEAR).convert("RGBA")


def round_mask(size, box, radius):
    mask = Image.new("L", size)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius=radius, fill=255)
    return mask


def layer(image, paint, mask):
    image.paste(paint, (0, 0), mask)


def centre_profile(image, x, top, bottom):
    return [image.getpixel((x, y))[:3] for y in range(top, bottom)]


def speed_plate(hud):
    size = (320, 368)
    image = Image.new("RGBA", size)
    rail = centre_profile(hud, 367, 128, 151)
    outer = round_mask(size, (8, 10, 311, 357), SPEED_OUTER_RADIUS_2X)
    layer(image, gradient(size, [rail[2], rail[12], rail[-1]]), outer)
    rim = round_mask(size, (12, 14, 307, 352), SPEED_OUTER_RADIUS_2X - 4)
    upper_lip = hud.getpixel((366, 107))[:3]
    layer(image, gradient(size, [upper_lip, rail[7], rail[16], rail[-2]]), rim)
    inside = round_mask(size, (17, 20, 302, 345), SPEED_OUTER_RADIUS_2X - 9)
    layer(image, gradient(size, rail), inside)
    return image


def glyph_mask(column, size):
    """Fit the Live v2 silhouettes and centre their visible ink inside the face."""
    # Geometry is measured in original sprite pixels; smooth the short corners
    # before the one-time downsample. The plate and the original hit slots stay put.
    scale = 32
    mask = Image.new("L", (size[0]*2, size[1]*2))
    draw = ImageDraw.Draw(mask)

    def xy(x, y):
        return (round((mask.width-1)/2 + scale*x), round((mask.height-1)/2 + scale*y))

    def bar(x, width, height, radius):
        draw.rounded_rectangle((*xy(x-width/2, -height/2), *xy(x+width/2, height/2)),
                               radius=round(scale*radius), fill=255)

    def arrow(left, width, height):
        # Independent fillets: the trailing corners are softly rounded while
        # the small leading point stays distinct even on the three-chevron mark.
        half = height/2
        tip = left+width
        back_cut = min(.72, half*.16)
        tip_cut = .28
        slope = half/width
        points = [(left,-half+back_cut)]

        def corner(control, end):
            start = points[-1]
            for i in range(1,9):
                t = i/8
                points.append(tuple((1-t)**2*a+2*(1-t)*t*b+t*t*c
                                    for a,b,c in zip(start,control,end)))

        corner((left,-half), (left+back_cut,-half+slope*back_cut))
        points.append((tip-tip_cut,-slope*tip_cut))
        corner((tip,0), (tip-tip_cut,slope*tip_cut))
        points.append((left+back_cut,half-slope*back_cut))
        corner((left,half), (left,half-back_cut))
        draw.polygon([xy(x,y) for x,y in points], fill=255)

    if column==0:
        bar(-2.48,3.45,9.0,1.30)
        bar(2.48,3.45,9.0,1.30)
    elif column==4:
        # The stock tip meets the terminal stroke. Leave a fraction of a
        # source pixel clear so the two marks read separately on the wrist.
        arrow(-5.18,7.0,8.35)
        bar(3.79,2.80,9.0,.76)
    else:
        width,height,pitch = ((10.8,12.6,0), (7.55,8.50,6.12), (5.82,6.55,4.96))[column-1]
        left = -(width+(column-1)*pitch)/2
        for i in range(column):
            arrow(left+i*pitch,width,height)

    # A triangle's area sits behind its bounding-box centre. Split the
    # difference, guarded to < 1 original pixel on any of the five buttons.
    box = mask.getbbox()
    weights = list(mask.resize((mask.width,1),Image.Resampling.BOX).getdata())
    ink_x = sum(x*w for x,w in enumerate(weights))/sum(weights)
    bounds_x = (box[0]+box[2]-1)/2
    shift = round(max(-.85*scale,min(.85*scale,(mask.width-1)/2 - .5*(ink_x+bounds_x))))
    if shift:
        mask = ImageChops.offset(mask,shift,0)
    return mask.resize(size,Image.Resampling.LANCZOS)


def glyph_colours(sprite):
    # Ignore the source drop shadow and the partially covered fringe. Each
    # scanline contributes the colour of the brightest opaque interior pixel.
    colours = []
    for y in range(sprite.height):
        row = [sprite.getpixel((x,y)) for x in range(sprite.width)]
        candidates = [p for p in row if p[3]>=220 and max(p[:3])>=125]
        if candidates:
            colours.append(max(candidates,key=lambda p: sum(p[:3]))[:3])
    if not colours:
        raise ValueError("No solid glyph interior in stock speed sprite")
    return colours


def speed_tile(plate, mask, sprite):
    tile = plate.copy()
    if sprite is not None:
        # Keep the outline itself sharp. The shadow has its own softer mask.
        shadow = ImageChops.offset(mask, 2, 8).filter(ImageFilter.GaussianBlur(6))
        tile.alpha_composite(Image.composite(Image.new("RGBA",tile.size,(10,22,47,158)),
                                             Image.new("RGBA",tile.size),shadow))
        left, top, right, bottom = mask.getbbox()
        paint = Image.new("RGBA",tile.size)
        paint.paste(gradient((right-left,bottom-top),glyph_colours(sprite)),(left,top))
        layer(tile,paint,mask)
    return tile.resize(SPEED_SIZE,Image.Resampling.LANCZOS)


def text_field(stock, box, interior, *, clock):
    # Fit the outline as a rounded path. Use the clean central scanline of the
    # stock illustration for the bezel and inset rather than cropping its sides.
    w,h=READOUT_SIZE
    double=(w*2,h*2)
    x0,y0,x1,y1=box
    x=(x0+x1)//2
    field=Image.new("RGBA",double)
    full=centre_profile(stock,x,y0,y1)
    rim = [full[1], full[2], full[-3]] if clock else [full[2],full[-2],full[-3]]
    outline = [full[4],full[3],full[4]] if clock else [full[0],full[-1],full[-3]]
    layer(field,gradient(double,outline),round_mask(double,(4,4,2*w-5,2*h-5),READOUT_OUTER_RADIUS_2X))
    layer(field,gradient(double,rim),round_mask(double,(7,7,2*w-8,2*h-8),READOUT_OUTER_RADIUS_2X - 3))
    t,b=interior
    # Equal bezels on the two readouts, inside the transparent atlas gutter.
    inset=(11,11,2*w-12,2*h-12)
    face=Image.new("RGBA",double)
    face.paste(gradient((inset[2]-inset[0]+1,inset[3]-inset[1]+1),
                        centre_profile(stock,x,y0+t,y0+b)),inset[:2])
    layer(field,face,round_mask(double,inset,READOUT_OUTER_RADIUS_2X - 7))
    return field.resize(READOUT_SIZE,Image.Resampling.LANCZOS)
