"""Read-only local Sims GEOM hand extraction. Output is machine-local, not bundled art.

Format cross-check: SmugTomato/blender-sims3-geom (GEOM v5 layout).
This parser is independent and rejects unsupported layouts instead of guessing.
"""
import struct,json,argparse,hashlib,math
from pathlib import Path

def unpack_resource(data,expected):
    if len(data)==expected:return data
    if len(data)<5 or data[1]!=0xfb:raise ValueError('unsupported compression')
    c=5;out=bytearray()
    while c<len(data):
        op=data[c];c+=1;offset=length=0
        if op<0x80:
            b=data[c];c+=1;literal=op&3;length=((op>>2)&7)+3;offset=((op&0x60)<<3)+b+1
        elif op<0xc0:
            b,d=data[c:c+2];c+=2;literal=b>>6;length=(op&63)+4;offset=((b&63)<<8)+d+1
        elif op<0xe0:
            b,d,e=data[c:c+3];c+=3;literal=op&3;length=((op&12)<<6)+e+5;offset=((op&16)<<12)+(b<<8)+d+1
        elif op<0xfc:literal=((op&31)<<2)+4
        else:literal=op&3
        out+=data[c:c+literal];c+=literal
        if offset:
            if offset>len(out):raise ValueError('invalid back reference')
            for _ in range(length):out.append(out[-offset])
        if len(out)>expected:raise ValueError('decompression overflow')
        if op>=0xfc:break
    if len(out)!=expected:raise ValueError(('decompressed length',len(out),expected))
    return bytes(out)

def index(path):
    with Path(path).open('rb') as f:
        h=f.read(96);assert h[:4]==b'DBPF';f.seek(struct.unpack_from('<I',h,64)[0]);b=f.read(struct.unpack_from('<I',h,44)[0])
    flags=struct.unpack_from('<I',b)[0];c=4;const=[]
    for bit in (1,2,4):const.append(struct.unpack_from('<I',b,c)[0] if flags&bit else None);c+=4 if flags&bit else 0
    entries=[]
    for _ in range(struct.unpack_from('<I',h,36)[0]):
        values=[]
        for value in const:
            if value is None:value=struct.unpack_from('<I',b,c)[0];c+=4
            values.append(value)
        lo,offset,size,memory,compression=struct.unpack_from('<5I',b,c);c+=20
        entries.append(dict(type=values[0],group=values[1],instance=values[2]<<32|lo,offset=offset,size=size&0x7fffffff,memory=memory))
    return entries

def resource(path,entry):
    with Path(path).open('rb') as f:f.seek(entry['offset']);return unpack_resource(f.read(entry['size']),entry['memory'])

def names(data):
    version,count=struct.unpack_from('<II',data);assert version==1;c=8;result={}
    for _ in range(count):
        key,size=struct.unpack_from('<QI',data,c);c+=12;result[key]=data[c:c+size].decode('utf-8');c+=size
    return result

def geom(data):
    # RCOL internal block table provides the GEOM offset (one block in this source).
    external,internal=struct.unpack_from('<II',data,12)
    if internal!=1:raise ValueError('expected one GEOM block')
    offset,size=struct.unpack_from('<II',data,20+16*(external+internal))
    if data[offset:offset+4]!=b'GEOM':raise ValueError('GEOM block missing')
    version=struct.unpack_from('<I',data,offset+4)[0]
    if version!=5:raise ValueError(('GEOM version',version))
    shader=struct.unpack_from('<I',data,offset+16)[0];c=offset+20
    if shader:shader_size=struct.unpack_from('<I',data,c)[0];c+=4+shader_size
    merge,sort,vertices,formats=struct.unpack_from('<4I',data,c);c+=16
    layout=[]
    for _ in range(formats):usage,typ,width=struct.unpack_from('<IIB',data,c);c+=9;layout.append((usage,typ,width))
    expected={1:12,2:12,3:8,4:4,5:16,6:12,7:4,10:4}
    if any(expected.get(u)!=w for u,t,w in layout):raise ValueError(('layout',layout))
    verts=[]
    for _ in range(vertices):
        v={}
        for usage,typ,width in layout:
            v[usage]=struct.unpack_from('<'+('B'*width if usage in (4,7) else 'I' if usage==10 else 'f'*(width//4)),data,c);c+=width
        verts.append(v)
    groups,pointsize=struct.unpack_from('<IB',data,c);c+=5
    if groups!=1 or pointsize!=2:raise ValueError('unsupported triangles')
    count=struct.unpack_from('<I',data,c)[0];c+=4
    faces=[struct.unpack_from('<3H',data,c+i*6) for i in range(count//3)];c+=count*2
    skin,bone_count=struct.unpack_from('<II',data,c);c+=8
    bones=struct.unpack_from('<'+'I'*bone_count,data,c)
    return verts,faces,bones,layout

def fnv32(name):
    h=0x811c9dc5
    for byte in name.lower().encode():h=((h*0x1000193)&0xffffffff)^byte
    return h

def current_adult_rig(package):
    # Exact same auRig key: the installed patch overrides the older Granny
    # FullBuild resource with clear RIG 4.2. No guessed decompressor/bind pose.
    path=Path(package).with_name('DeltaBuild0.package')
    entry=next(e for e in index(path) if e['type']==0x8eaf13de and e['group']==0 and e['instance']==15012745806786706619)
    data=resource(path,entry)
    major,minor,count=struct.unpack_from('<3I',data)
    if (major,minor)!=(4,2) or count>1024:raise ValueError('unsupported current adult RIG')
    c=12;bones=[]
    def mul(a,b):
        x,y,z,w=a;X,Y,Z,W=b
        return (w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z)
    def rotate(q,v):return mul(mul(q,(*v,0)),(-q[0],-q[1],-q[2],q[3]))[:3]
    for i in range(count):
        pos=struct.unpack_from('<3f',data,c);q=struct.unpack_from('<4f',data,c+12);scale=struct.unpack_from('<3f',data,c+28);c+=40
        size=struct.unpack_from('<I',data,c)[0];c+=4
        if size>256:raise ValueError('invalid RIG name')
        name=data[c:c+size].decode('utf-8');c+=size
        mirror,parent,h,flags=struct.unpack_from('<iiII',data,c);c+=16
        if parent>=i or parent < -1:raise ValueError('unsupported RIG parent order')
        if any(abs(s-1)>.001 for s in scale):raise ValueError('non-unit adult bind scale')
        if parent>=0:
            p=bones[parent];v=rotate(p['rotation'],pos);pos=tuple(p['position'][k]+v[k] for k in range(3));q=mul(p['rotation'],q)
        bones.append(dict(name=name,position=pos,rotation=q,axis=rotate(q,(0,0,1)),forward=rotate(q,(0,1,0))))
    return {b['name']:b for b in bones},dict(package=str(path),resource=entry,sha256=hashlib.sha256(data).hexdigest(),version=[major,minor],bones=count)

def extract_hand(data,side,rig):
    vertices,faces,bones,layout=geom(data)
    allowed={fnv32(f'b__{side}_Hand__')}
    for finger in ('Thumb','Index','Mid','Ring','Pinky'):
        allowed.update(fnv32(f'b__{side}_{finger}{i}__') for i in range(3))
    keep={i for i,v in enumerate(vertices) if sum(w for a,w in zip(v[4],v[5]) if w>0 and bones[a] in allowed)>.5}
    triangles=[face for face in faces if all(i in keep for i in face)]
    used=sorted(set(i for face in triangles for i in face));remap={v:i for i,v in enumerate(used)}
    if not 50<len(used)<600:raise ValueError(('unexpected hand size',len(used)))
    joint_names=[f'b__{side}_Hand__']+[f'b__{side}_{finger}{i}__' for finger in ('Thumb','Index','Mid','Ring','Pinky') for i in range(3)]
    hashes=[fnv32(n) for n in joint_names]
    def center(h):
        weighted=[(v[1],sum(w for a,w in zip(v[4],v[5]) if w>0 and bones[a]==h)) for v in vertices]
        total=sum(w for p,w in weighted)
        if total<.01:raise ValueError('missing native finger weights')
        return tuple(sum(p[k]*w for p,w in weighted)/total for k in range(3))
    def sub(a,b):return tuple(x-y for x,y in zip(a,b))
    def dot(a,b):return sum(x*y for x,y in zip(a,b))
    def unit(v):return tuple(x/math.sqrt(dot(v,v)) for x in v)
    origin=center(hashes[0]);longitudinal=unit(sub(center(hashes[9]),origin))
    thumb=sub(center(hashes[1]),center(hashes[13]));thumb=unit(tuple(thumb[k]-longitudinal[k]*dot(thumb,longitudinal) for k in range(3)))
    # OpenXR +X is OUT of the left palm / INTO the right palm, -Z is
    # pinky->thumb. For this native open-palm anatomy the fingers follow -Y.
    # The old +Y choice reversed both dorsal/palmar normal and fingertips.
    # Derive the signed frame, not an HMD-guessed Euler offset.
    xaxis=(thumb[1]*longitudinal[2]-thumb[2]*longitudinal[1],thumb[2]*longitudinal[0]-thumb[0]*longitudinal[2],thumb[0]*longitudinal[1]-thumb[1]*longitudinal[0])
    def rotate(v):return (-dot(v,xaxis),-dot(v,longitudinal),-dot(v,thumb))
    def position(v):return tuple(x*1.10 for x in rotate(sub(v,origin)))
    pivots=[position(rig[n]['position']) for n in joint_names]
    axes=[]
    for n in joint_names:
        axis=rotate(rig[n]['axis']);forward=rotate(rig[n]['forward'])
        tangent=(axis[1]*forward[2]-axis[2]*forward[1],axis[2]*forward[0]-axis[0]*forward[2],axis[0]*forward[1]-axis[1]*forward[0])
        sign=1 if tangent[0]*(1 if side=='L' else -1)>=0 else -1
        axes.append(tuple(v*sign for v in axis))
    if any(math.sqrt(sum(x*x for x in p))>.3 for p in pivots):raise ValueError('adult bind does not match hand geometry')
    out=[]
    for i in used:
        v=vertices[i];weights=[w if bones[a] in hashes else 0 for a,w in zip(v[4],v[5])];total=sum(weights)
        ids=[hashes.index(bones[a]) if bones[a] in hashes else 0 for a in v[4]]
        out.append(position(v[1])+rotate(v[2])+v[3]+tuple(ids)+tuple(w/total for w in weights))
    index=fnv32(f'b__{side}_Index2__');tips=[i for i in used if sum(w for a,w in zip(vertices[i][4],vertices[i][5]) if w>0 and bones[a]==index)>.9]
    tip_index=min(tips,key=lambda i:position(vertices[i][1])[1]);tip=position(vertices[tip_index][1])
    triangles=[tuple(remap[i] for i in face) for face in triangles]
    # Close only the cut wrist boundary, retaining original finger/hand surfaces.
    edges={};weld={};canonical={}
    for i,v in enumerate(out):
        point=vertices[used[i]][1]
        match=next((j for j in range(i) if sum((point[k]-vertices[used[j]][1][k])**2 for k in range(3))<1e-10),i)
        canonical[i]=canonical.get(match,match)
    for a,b,c in triangles:
        a,b,c=canonical[a],canonical[b],canonical[c]
        for edge in ((a,b),(b,c),(c,a)):
            key=tuple(sorted(edge));edges[key]=edges.get(key,0)+1
    boundary=[edge for edge,count in edges.items() if count==1]
    boundary_vertices=set(i for edge in boundary for i in edge)
    if boundary_vertices:
        center=tuple(sum(out[i][k] for i in boundary_vertices)/len(boundary_vertices) for k in range(3))
        cap=len(out);out.append(center+(0,1,0,0,0)+(0,0,0,0)+(1,0,0,0))
        triangles.extend((b,a,cap) for a,b in boundary)
    return out,triangles,pivots,axes,dict(sourceVertices=len(vertices),handVertices=len(out),triangles=len(triangles),wristBoundaryEdges=len(boundary),indexTipSource=vertices[tip_index][1],logicalTip=tip,indexVertex=remap[tip_index],binding='native GEOM weights and current RIG bind joints/axes; anatomical OpenXR grip axes; 1.10 source scale',pivots=pivots,axes=axes)


def write_hands(package,output):
    entries=index(package);nm={}
    for e in entries:
        if e['type']==0x0166038c:nm.update(names(resource(package,e)))
    matches=[e for e in entries if e['type']==0x015a1849 and nm.get(e['instance'])=='amTopNude_lod1']
    if len(matches)!=1:raise ValueError('unambiguous native adult base source required')
    entry=matches[0];data=resource(package,entry);payload=bytearray(b'TS3HAND4');records=[]
    rig,rig_report=current_adult_rig(package)
    for side in ('L','R'):
        v,f,pivots,axes,record=extract_hand(data,side,rig);records.append(record);payload+=struct.pack('<III',len(v),len(f),record['indexVertex'])
        for pivot in pivots:payload+=struct.pack('<3f',*pivot)
        for axis in axes:payload+=struct.pack('<3f',*axis)
        for vertex in v:payload+=struct.pack('<8f4I4f',*vertex)
        for face in f:payload+=struct.pack('<3I',*face)
    output.parent.mkdir(parents=True,exist_ok=True);output.write_bytes(payload)
    report=dict(package=str(package),resource=entry,name='amTopNude_lod1',resourceSha256=hashlib.sha256(data).hexdigest(),cacheSha256=hashlib.sha256(payload).hexdigest(),hands=records)
    report['nativeRig']=rig_report
    # The GEOM's actual SimSkin MTNF texture references, in its own TGI table.
    ex,inn=struct.unpack_from('<II',data,12);off,size=struct.unpack_from('<II',data,20+16*(ex+inn))
    if struct.unpack_from('<I',data,off+16)[0]!=0x548394b9:raise ValueError('expected native SimSkin source')
    m=off+24;count=struct.unpack_from('<I',data,m+12)[0];refs={}
    for i in range(count):
        key,typ,n,relative=struct.unpack_from('<4I',data,m+16+i*16)
        if typ==4 and n==4:refs[key]=struct.unpack_from('<I',data,m+relative)[0]
    tgi=off+12+struct.unpack_from('<I',data,off+8)[0];keys=[]
    for i in range(struct.unpack_from('<I',data,tgi)[0]):keys.append(struct.unpack_from('<IIQ',data,tgi+4+i*16))
    resolved={};texture_sources=[]
    for package_name in ('FullBuild2.package','DeltaBuild2.package'):
        path=package.with_name(package_name)
        if path.exists():texture_sources.append((path,{(e['type'],e['group'],e['instance']):e for e in index(path)}))
    for name,field,suffix in [('diffuse',0x6cc0fd85,'detail'),('normal',0x6e56548a,'normal'),('specular',0xad528a60,'specular')]:
        key=keys[refs[field]]
        for path,entries in texture_sources:
            if key in entries:
                texture=resource(path,entries[key])
                if texture[:4]!=b'DDS ':raise ValueError('expected native SimSkin DDS')
                output.with_name('ts3vr-stock-hand-'+suffix+'.dds').write_bytes(texture)
                resolved[name]=dict(package=str(path),resource=entries[key],sha256=hashlib.sha256(texture).hexdigest())
    if 'diffuse' not in resolved:raise ValueError('GEOM native diffuse missing')
    ramp_key=(0x00b2d882,0,0x14d0bffaabae3c96)
    for path,entries in texture_sources:
        if ramp_key in entries:
            ramp=resource(path,entries[ramp_key])
            if ramp[:4]!=b'DDS ':raise ValueError('native SkinToneRamp DDS required')
            output.with_name('ts3vr-stock-hand-ramp.dds').write_bytes(ramp)
            resolved['skinRamp']=dict(package=str(path),resource=entries[ramp_key],sha256=hashlib.sha256(ramp).hexdigest())
    report['nativeMaterial']=dict(shader='SimSkin 0x548394b9',textures=resolved,rendered='native diffuse/UV, tangent normal, specular and SkinToneRamp inputs in controlled God-hand VR material; full Stock compositor parity not claimed')
    output.with_suffix('.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))

if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('package',type=Path);ap.add_argument('--inventory',type=Path);ap.add_argument('--output',type=Path);a=ap.parse_args()
    if a.output:write_hands(a.package,a.output);raise SystemExit(0)
    if not a.inventory:ap.error('specify --inventory or --output')
    entries=index(a.package);nm={}
    for entry in entries:
        if entry['type']==0x0166038c:nm.update(names(resource(a.package,entry)))
    found=[dict(e,name=nm.get(e['instance'],'')) for e in entries if e['type']==0x015a1849 and any(word in nm.get(e['instance'],'').lower() for word in ('nude','hand'))]
    a.inventory.parent.mkdir(parents=True,exist_ok=True);a.inventory.write_text(json.dumps(found,indent=2));print(json.dumps(found[:35],indent=2));print('candidates',len(found))
