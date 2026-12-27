"""Assemble the isolated local generator, never precomputed game graphics."""
import re, hashlib, json, os, sys, shutil, zipfile, struct
from pathlib import Path
src=Path(__file__).resolve().parent
def make(repo,out):
    # Use a fixed, minimal offline interpreter, not a local site-packages search path.
    if sys.version_info[:3]!=(3,10,11) or struct.calcsize('P')!=8:
        raise RuntimeError("Use the checked x64 builder")
    home=Path(sys.base_prefix)
    lib=home/'Lib'
    site=lib/'site-packages'
    tools=repo/'tools'
    sys.path.insert(0,str(tools))
    import extract_ts3_hand_mesh as hand
    import build_vr_options_resources as opts
    package=out/'Managed/TS3VR_WorldInfo.package'
    records=hand.index(package)
    tables=opts.strings(repo/'src/managed/TS3VR.Options/strings.tsv')
    if len(records)!=26 or len(tables)!=21:raise ValueError("unexpected resources")
    for e in records:
        if e['type']==opts.STBL:
            if hand.resource(package,e)!=tables[e['instance']>>56]:raise ValueError("unexpected strings")
    layout,=[e for e in records if e['type']==opts.LAYOUT]
    offset,size=layout['offset'],layout['size']
    archive=out/'Generator.zip'
    inventory={}
    with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
        def add(key,content):
            key=str(key).replace('\\','/')
            if key in inventory or '..' in key or ':' in key or key.startswith('/'):raise ValueError(key)
            b=content.read_bytes() if isinstance(content,Path) else content
            inventory[key]=hashlib.sha256(b).hexdigest()
            z.writestr(key,b)
        for name in ('python.exe','python310.dll','python3.dll','vcruntime140.dll','vcruntime140_1.dll','LICENSE.txt'):
            add(name,home/name)
        add('python310._pth',b'.\nLib\nDLLs\n')
        for n in ('pyexpat','_elementtree','_bz2','_lzma','_ctypes','_decimal','_queue','_socket','select','unicodedata'):
            add('DLLs/'+n+'.pyd',home/'DLLs'/(n+'.pyd'))
        add('DLLs/libffi-7.dll',home/'DLLs/libffi-7.dll')
        # Whitelist CPython library roots. Exclude start-up scripts and user content.
        for p in list(lib.glob('*.py'))+[q for d in ('collections','concurrent','ctypes','email','encodings','html','http','importlib','json','logging','re','unittest','urllib','xml','xmlrpc','multiprocessing','asyncio') for q in (lib/d).rglob('*.py')]:
            if p.stem not in ('site','sitecustomize','usercustomize','antigravity','this','turtle','webbrowser') and 'test' not in p.parts:
                add('Lib/'+p.relative_to(lib).as_posix(),p)
        for n in ('numpy','PIL','numpy.libs'):
            for p in (site/n).rglob('*'):
                if not p.is_file() or p.suffix not in ('.pyd','.py','.dll') or set(p.parts)&{'tests','testing_data','f2py','distutils','_pyinstaller'}:continue
                if n=='PIL' and p.suffix=='.pyd' and not p.name.startswith('_imaging.'):continue
                if p.stem.endswith('_tests') or '_tests.' in p.name:continue
                if p==site/'numpy/__config__.py':
                    # Omit the wheel builder's machine-specific paths from public configuration metadata.
                    b,count=re.subn(rb'(?i)r"C:[\\/]Users[\\/][^"\n]*"',b'""',p.read_bytes())
                    if count!=5:raise ValueError('Check NumPy build metadata')
                    add(p.relative_to(site),b)
                else:add(p.relative_to(site),p)
        add('NumPy-License.txt',site/'numpy-2.2.6.dist-info/LICENSE.txt')
        add('Pillow-License.txt',site/'pillow-11.3.0.dist-info/licenses/LICENSE')
        for name in ('extract_ts3_hand_mesh','build_vr_options_resources','build_stock_time_skin','stock_live_art','stock_navigation_art','stock_mode_material','stock_puck_geometry','stock_time_art'):
            p=tools/(name+'.py')
            b=p.read_bytes()
            if name=='extract_ts3_hand_mesh':
                # Geometry only. Neither textures nor a source-path inventory go to disk.
                last=b'output.parent.mkdir(parents=True,exist_ok=True);output.write_bytes(payload)'
                if b.count(last)!=1:raise RuntimeError('Check hand geometry writer')
                b=b[:b.index(last)+len(last)]+b'\n'
            if name=='build_stock_time_skin':
                b=b.replace(b"sorted((game / 'GameData/Shared/Packages').glob('*.package'))",b"[game/'GameData/Shared/Packages'/(n+'.package') for n in ('DeltaBuild0','DeltaBuild1','DeltaBuild2','FullBuild0','FullBuild1','FullBuild2')]")
            add(p.name,b)
        add('symbols.py',src/'symbols.py')
        add('Generate.py',src/'Generate.py')
        add('sources.json',src/'sources.json')
        # Preserve only TS3VR code/tuning/strings and DBPF offsets.
        add('prefix.dat',package.read_bytes()[:offset])
        add('suffix.dat',package.read_bytes()[offset+size:])
    (out/'Generator-Inhalt.json').write_text(json.dumps(inventory,indent=2))
    print(len(inventory),'members',archive.stat().st_size,'bytes',flush=True)
    return archive
