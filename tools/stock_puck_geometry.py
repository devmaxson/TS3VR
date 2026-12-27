"""High-resolution paths measured in the installed desktop Puck's native texels."""
import math
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SCALE = 20

def points(coords):
    return [(round(x*SCALE), round(y*SCALE)) for x,y in coords]

def polygon(target, coords, colour):
    ImageDraw.Draw(target).polygon(points(coords), fill=colour)

def mode_outline(control, fallback):
    # Buy is the chair and standing lamp. Build is the roller and saw. Their
    # straight edges cross several whole texels in the 25-pixel source glyphs.
    if control not in (0x8FEFFA02,0x8FEFFA03):
        return fallback
    mask=Image.new('L',fallback.size)
    if control==0x8FEFFA03:
        polygon(mask, [(12,6.8),(15.9,1.3),(19.9,1.3),(23.8,6.8)],255)
        polygon(mask, [(17.2,6),(19,6),(19,20.2),(17.2,20.2)],255)
        polygon(mask, [(1.4,8.2),(2.3,7.3),(5.5,7.5),(7.7,8.4),(9.3,10.1),
                       (10.4,12.7),(11.3,19.5),(19.8,19.3),(21.3,19.7),
                       (22.2,20.7),(22.1,22.2),(20.8,23.5),(20.8,29.8),
                       (19.1,29.8),(19,27.7),(8.2,27.7),(7.8,29.8),(6.1,29.8),
                       (6.2,21.1),(5.2,17.4)],255)
    else:
        polygon(mask, [(11.9,2.1),(13.1,.9),(14.6,1),(23.6,6.2),(24,7.3),
                       (23.3,9),(22.4,9.7),(21.5,9.6),(12.3,4.4),(11.6,3.4)],255)
        polygon(mask, [(12.2,2.8),(10.7,4.2),(15.6,9.4),(15.5,10.9),
                       (12.6,13.8),(11.6,12.6),(14.4,10),(9.5,4.9),
                       (9.5,3.9),(11.4,2.3)],255)
        polygon(mask, [(11.6,12),(13.6,13.5),(6,23),(4.9,23.5),(3.8,22.9),
                       (3.4,21.8),(3.9,20.6)],255)
        polygon(mask, [(1,5.6),(3.9,2.8),(9.7,10.5),(5.6,16.3),
                       (5.2,14.4),(4.7,14.5),(4.5,13.2),(3.8,13.1),
                       (3.7,11.8),(3,11.7),(2.7,10.3),(2,10.2)],255)
        polygon(mask, [(14,16),(19.3,22.1),(18.7,23.1),(13.2,26),
                       (11.4,24.3),(9,23.1)],255)
        polygon(mask, [(14.2,19.3),(16.5,21.9),(13.2,23.1),(12.8,22.3)],0)
    return mask

def native_light_field(stock,blocked=None):
    """Continue the installed sprite's RGB underneath reconstructed alpha edges."""
    pixels=stock.load()
    threshold=max(1,round(stock.getchannel('A').getextrema()[1]*.83))
    valid=[(x,y,pixels[x,y][:3]) for y in range(stock.height) for x in range(stock.width)
           if pixels[x,y][3]>=threshold and (blocked is None or not blocked.getpixel((x,y)))]
    field=stock.convert('RGB')
    if valid:
        for y in range(stock.height):
            for x in range(stock.width):
                if pixels[x,y][3]>=threshold and (blocked is None or not blocked.getpixel((x,y))):
                    continue
                nearest=sorted((((x-i)**2+(y-j)**2,colour) for i,j,colour in valid),key=lambda p:p[0])[:12]
                weights=[1/(1+dist)**1.5 for dist,_ in nearest]
                field.putpixel((x,y),tuple(round(sum(w*c[ch] for w,(_,c) in zip(weights,nearest))/sum(weights))
                                          for ch in range(3)))
    return field.resize((stock.width*SCALE,stock.height*SCALE),Image.Resampling.BICUBIC)

def match_native_light(guide, stock):
    """Preserve native optical density and alpha at the measured texel scale."""
    native=native_light_field(stock)
    # Restore broad source highlights inside the new geometry. Alpha belongs
    # to the subpixel contour: a second interpolation of original alpha gives
    # thin duplicate edges on the 20-pixel cubes and on the direction tip.
    alpha=guide.getchannel('A')
    ink=Image.blend(guide.convert('RGB'),native,.74)
    ink.putalpha(alpha)
    return ink


def cell(icon,size,padding=10):
    bb=icon.getchannel('A').getbbox()
    out=Image.new('RGBA',(size,size))
    if bb:
        icon=icon.crop(bb)
        scale=(size-padding)/max(icon.size)
        dim=tuple(max(1,round(n*scale)) for n in icon.size)
        icon=icon.convert('RGBa').resize(dim,Image.Resampling.LANCZOS).convert('RGBA')
        out.paste(icon,((size-icon.width)//2,(size-icon.height)//2))
    return out

# Puck 8FEFFA0F / 10 in the 1600 x 900 HUD. The pale trough separating
# arrow, glass and the opposite cap belongs to the surrounding panel.
# Use that space as transparency, in sprite pixels, in both directions.
_FLOOR_RX, _FLOOR_RY = 18., 16.9
_FLOOR_CUT = 24.65
_FLOOR_AXIS = 25.60


def floor_masks(size, down):
    # Both cuts have a slight corner radius. The triangle has a softly
    # convex base and short round joins, not the sharp tip of a polygon.
    def path(seq):
        return points([(x,_FLOOR_AXIS-y if down else y) for x,y in seq])
    def curve(a,b,c):
        return [tuple((1-t)**2*u+2*t*(1-t)*v+t*t*w for u,v,w in zip(a,b,c))
                for t in (i/20 for i in range(21))]
    tip=Image.new("L",size)
    arrow=(curve((21.02,1.98),(21.50,1.60),(21.98,1.98))+
           curve((26.46,5.46),(26.87,5.93),(26.15,5.93))+
           curve((26.15,5.93),(21.50,5.69),(16.85,5.93))+
           curve((16.85,5.93),(16.13,5.93),(16.54,5.46)))
    ImageDraw.Draw(tip).polygon(path(arrow), fill=255)
    dome=Image.new("L",size)
    arc=[(21.5+_FLOOR_RX*math.sin(t),_FLOOR_CUT-_FLOOR_RY*math.cos(t))
         for t in (1.51*i/128 for i in range(-128,129))]
    edge=curve(arc[-1],(39.50,_FLOOR_CUT),(38.40,_FLOOR_CUT))
    rim=arc+edge+[(43-x,y) for x,y in reversed(edge)]
    ImageDraw.Draw(dome).polygon(path(rim), fill=255)
    return tip,dome


def floor_glass(stock, down):
    """Render the inner glass at atlas resolution, without the Puck surround.

    Anchor colours are measured inside each installed 43px state. No sample
    from the outer hull, a direction triangle or a house is stretched over
    the cap. The highlight is an arc on the upper glass only.
    """
    import numpy as np
    y,x=np.ogrid[:stock.height*SCALE,:stock.width*SCALE]
    x=((x.astype(np.float32)+.5)/SCALE-21.5)/_FLOOR_RX
    y=(y.astype(np.float32)+.5)/SCALE
    v=(_FLOOR_CUT-(_FLOOR_AXIS-y if down else y))/_FLOOR_RY
    r=np.sqrt(x*x+v*v)
    def rgb(i,j):
        return np.asarray(stock.getpixel((i,j))[:3],dtype=np.float32)
    def mix(a,b,t):
        return a+(b-a)*np.clip(t,0,1)[...,None]
    def band(distance,width):
        return np.exp(-.5*(distance/width)**2)

    # The cyan reflection lights the flat edge of the top cap, and the
    # belly of the lower cap. Carry the shadow all the way to the cut edge.
    if down:
        side=mix(rgb(9,7),rgb(33,7),.5+.65*x)
        base=mix(rgb(35,2),side,v*1.95)
        base=mix(base,rgb(21,16),(v-.54)*2.3)
        edge=mix(rgb(5,4),rgb(36,6),.5+.65*x)
        base=mix(base,edge,.91*band(r-1,.104))
        base=mix(base,rgb(21,1),.87*band(v,.058))
        base=mix(base,rgb(21,14),.80*band(x,.63)*band(v-.56,.26))
        glass=mix(base,rgb(21,12),band(x,.51)*band(v-.54,.145))
        glass=mix(glass,rgb(21,15),.53*band(r-.897,.033)*v)
    else:
        side=mix(rgb(9,18),rgb(33,18),.5+.65*x)
        shade=mix(rgb(6,23),rgb(37,23),.5+.65*x)
        base=mix(side,rgb(23,10),v**2)
        base=mix(base,shade,.92*band(r-1,.112))
        base=mix(base,rgb(21,8),.88*band(r-1,.065)*v)
        glass=mix(base,rgb(21,23),band(x,.445)*band(v-.12,.214))
        # Elliptical specular streak near the upper left and a narrow core.
        angle=np.arctan2(-x,v)
        arc=band(angle-.57,.33)
        glass=mix(glass,rgb(18,10),.68*arc*band(r-.835,.097))
        glass=mix(glass,rgb(14,11),arc*band(r-.835,.029))
    return Image.fromarray(np.rint(glass).clip(0,255).astype(np.uint8)).convert("RGBA")


def floor_control(stock,size,down):
    # The original cap is a half ellipse. Sample the optical material from
    # the installed state, with the direction triangle and house above it.
    if stock.size not in ((43,26),(43,27)):
        return cell(stock,size)
    w,h=stock.size
    result=Image.new('RGBA',(w*SCALE,h*SCALE))
    def colour(x,y):
        return (*stock.getpixel((x,y))[:3],255)
    direction,dome=floor_masks(result.size,down)
    alpha=ImageChops.lighter(direction,dome)
    result.putalpha(alpha)
    symbol=Image.new('RGBA',result.size)
    ink=colour(15,8) if down else colour(15,20)
    # Window and door centres are opaque in all eight sprites. Reproduce
    # their own falloff from interior texels only (no dark jamb bleeding).
    def aperture(left,top,right,bottom,x,y):
        rect=points([(left,top),(right,bottom)])
        (x0,y0),(x1,y1)=rect
        patch=stock.crop((x,y,x+(3 if down else 1 if x==18 else 2),y+(4 if down else 3))).convert("RGB")
        symbol.paste(patch.resize((x1-x0,y1-y0),Image.Resampling.BILINEAR),(x0,y0))
    if down:
        polygon(symbol,[(13.3,5.2),(29.6,5.2),(29.6,11.8),(23.9,11.8),
                        (23.9,7.1),(19.2,7.1),(19.2,11.8),(13.3,11.8)],ink)
        aperture(19.2,7.1,23.95,11.85,20,8)
    else:
        polygon(symbol,[(10.9,18.3),(21.2,12.1),(25.4,14.6),(25.4,12.5),
                        (28.1,12.5),(28.1,16.1),(31.4,18.2),(29.2,18.3),
                        (29.2,21.9),(13.2,21.9),(13.2,18.3)],ink)
        for x,source in ((17.2,18),(23.1,23)):
            aperture(x,17.6,x+2.6,21.1,source,18)
    result.alpha_composite(symbol)
    prior = match_native_light(result,stock)
    glass=floor_glass(stock,down)
    # Keep a clean vector silhouette on both the opaque and disabled house.
    house_ink=Image.blend(prior.convert("RGB"),symbol.convert("RGB"),.65)
    glass.paste(house_ink,(0,0),symbol.getchannel('A'))
    tip=Image.new('RGBA',prior.size,colour(21,22 if down else 4))
    glass.paste(tip,(0,0),direction)
    glass.putalpha(alpha)
    # A monotone area resolve avoids the Lanczos halo in the transparent
    # gutter, which is magnified by the second sampling pass in the HUD.
    bounds=glass.getchannel("A").getbbox()
    width=size-10
    height=round(width*(bounds[3]-bounds[1])/(bounds[2]-bounds[0]))
    tile=Image.new("RGBA",(size,size))
    cap=glass.crop(bounds).convert("RGBa").resize((width,height),Image.Resampling.BOX)
    tile.paste(cap.convert("RGBA"),((size-width)//2,(size-height)//2))
    return tile

def wall_cube(stock,mode):
    if stock.size!=(20,20):
        return stock.resize(tuple(n*SCALE for n in stock.size),Image.Resampling.BICUBIC)
    mask=Image.new('L',(20*SCALE,20*SCALE))
    if mode==2:
        polygon(mask,[(.9,11.7),(10.4,6.8),(19.8,11.7),(10.3,16.7)],255)
    elif mode==0:
        polygon(mask,[(1.3,7.7),(9.8,2.4),(9.8,7.6),(5.9,10.1)],255)
        polygon(mask,[(10.8,2.4),(18.9,7.2),(14.5,9.9),(10.8,7.7)],255)
        polygon(mask,[(1.3,8.8),(10.1,13.6),(18.9,8.9),(18.9,13.6),
                      (10,18.5),(1.3,13.5)],255)
        polygon(mask,[(7.2,10.1),(10,8.7),(13,10.2),(10,11.8)],255)
    else:
        polygon(mask,[(1.7,7.4),(10.2,2.4),(18.8,7.4),(14,10.3),
                      (14,15.6),(10.2,17.7),(6.4,15.7),(6.4,10.3)],255)
        polygon(mask,[(1.3,8.7),(5.2,10.9),(5.2,15),(1.3,12.8)],255)
        polygon(mask,[(15.4,10.7),(19,8.6),(19,12.8),(15.4,14.8)],255)
    field=native_light_field(stock)
    opacity=stock.getchannel('A').getextrema()[1]
    field.putalpha(mask.point(lambda a:a*opacity//255))
    return field


def wall_control(face,size,cube=None):
    if face.size!=(42,42):
        return cell(face,size)
    out=Image.new('RGBA',(42*SCALE,42*SCALE))
    pen=ImageDraw.Draw(out)
    pen.ellipse(points([(5.5,10.6),(31.4,36.6)]),fill=face.getpixel((18,23)),
                outline=face.getpixel((17,11)),width=round(1.23*SCALE))
    # High-resolution TS3VR direction marks. They share the wall control's
    # face state and reserve a clear gap from the ring.
    for coords,source,opacity in [
        ([(25.1,9.3),(32.2,9.3),(32.2,16.9)],(31,11),224),
        ([(30.0,5.6),(35.5,5.6),(35.5,11.2)],(34,7),205)
    ]:
        rgb=face.getpixel(source)[:3]
        polygon(out,coords,(*rgb,opacity))
    if cube is not None:
        # Alpha bounds describe the actual icon, including its asymmetric
        # footprint. Align this centre with the circle in both axes.
        box=cube.getchannel('A').getbbox()
        if box:
            x=round(18.45*SCALE-(box[0]+box[2])*.5)
            y=round(23.6*SCALE-(box[1]+box[3])*.5)
            out.alpha_composite(cube,(x,y))
    return cell(out,size,padding=34)
