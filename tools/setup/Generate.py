"""Produce player-local files. No downloads, external programs or game writes."""
from pathlib import Path
import hashlib, sys, struct, io, json
from PIL import Image
import extract_ts3_hand_mesh as hand
import build_stock_time_skin as time_skin
from build_vr_options_resources import layout
from symbols import collect, CELL, MOTIFS

def require(test):
    if not test:
        raise ValueError("incompatible resource")

def gem(raw):
    # This profile has one triangle list with delta-coded indices, 20 byte
    # vertices, signed short positions and BGRA-packed normals.
    _, _, _, refs, count = struct.unpack_from('<5I', raw)
    blocks = {}
    for i in range(count):
        pos, size = struct.unpack_from('<II',raw,20+16*(refs+count)+8*i)
        blocks[raw[pos:pos+4]] = raw[pos:pos+size]
    vertices, indices = blocks[b'VBUF'], blocks[b'IBUF']
    require(struct.unpack_from('<I',blocks[b'VRTF'],8)[0]==20 and
            struct.unpack_from('<I',indices,8)[0]==1 and (len(indices)-16)%6==0)
    out = bytearray(b'TS3GEM01'+struct.pack('<I',(len(indices)-16)//2))
    idx = 0
    def normal(n):
        return (n-127)/128 if n else -1.
    for delta, in struct.iter_unpack('<h',indices[16:]):
        idx += delta
        require(0 <= idx < (len(vertices)-16)//20)
        x,y,z,w,b,g,r,a=struct.unpack_from('<4h4B',vertices,16+20*idx)
        out += struct.pack('<6f',x/w,y/w,z/w,normal(r),normal(g),normal(b))
    return out

def generate(game, out):
    src=Path(__file__).parent
    packages=game/'GameData/Shared/Packages'
    ui=game/'Game/Bin/UI/UI.package'
    def phase(n):
        (out/'phase').write_text(str(n),encoding='ascii')
    phase(1)
    # Admitted package bytes are pinned to this profile before decoding.
    for name,expected in json.loads((src/'sources.json').read_text('ascii')).items():
        h=hashlib.sha256()
        with (game/name).open('rb') as f:
            for buf in iter(lambda:f.read(1024*1024),b''):
                h.update(buf)
        require(h.hexdigest()==expected)
    phase(2)
    import contextlib
    with contextlib.redirect_stdout(io.StringIO()):
        hand.write_hands(packages/'FullBuild0.package',out/'ts3vr-stock-hands.bin')
    phase(3)
    records=collect(packages)
    def original(key):
        return hand.resource(*records[key])
    (out/'plumbob.bin').write_bytes(gem(original('PlumbBob')))
    atlas=Image.new('RGBA',(8*CELL,4*CELL))
    for i,key in enumerate(MOTIFS):
        img=Image.open(io.BytesIO(original('balloon_'+key))).convert('RGBA')
        img=img.crop(img.getchannel('A').getbbox())
        img.thumbnail((CELL-14,CELL-14),Image.Resampling.LANCZOS)
        atlas.paste(img,((i%8)*CELL+(CELL-img.width)//2,(i//8)*CELL+(CELL-img.height)//2))
    atlas.save(out/'motifs.png')
    phase(4)
    time_skin.extract(game,out/'time-controls.png')
    phase(5)
    built=layout(ui)
    (out/'TS3VR_WorldInfo.package').write_bytes((src/'prefix.dat').read_bytes()+built+(src/'suffix.dat').read_bytes())
    phase(6)

if __name__=='__main__':
    generate(Path(sys.argv[1]), Path(sys.argv[2]))
