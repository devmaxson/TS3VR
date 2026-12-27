"""Build the standalone, per-user TS3VR installer from the tested payload."""
from pathlib import Path
import os,sys, hashlib, subprocess, json, shutil
src=Path(__file__).resolve().parent
repo=Path(sys.argv[1]).resolve()
out=Path(sys.argv[2]).resolve()
deps=Path(sys.argv[3]).resolve()
sdk=deps/'OpenXR-SDK'
recipe=json.loads((src/'recipe.json').read_text('utf-8'))
ref=Path(os.environ['ProgramFiles(x86)'])/Path('Reference Assemblies/Microsoft/Framework/.NETFramework/v4.8')
csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework/v4.0.30319/csc.exe'
read=lambda f:f.read_text(encoding='utf-8-sig')
get=lambda f:json.loads(read(f))
sha=lambda f:hashlib.sha256(f.read_bytes()).hexdigest().upper()
import PackGenerator
files={}
derived={}
generator=PackGenerator.make(repo,out)
def add(target,f,digest=None):
    assert f.is_file() and target not in files
    if digest:assert sha(f)==digest.upper(),target
    files[target]=f
def content(name,body):
    p=out/name
    p.write_bytes(body.encode('ascii'))
    return p
add('G/d3d9.dll',out/'Komponenten/autostart/d3d9.dll')
add('G/TS3VR/d3d9_dxvk.dll',deps/'dxvk/x32/d3d9.dll',recipe['dxvk'])
add('G/TS3VR/DXVK-LICENSE.txt',deps/'dxvk/LICENSE')
add('G/TS3VR/OpenXR-LICENSE.txt',sdk/'LICENSE')
add('G/TS3VR/openxr_loader.dll',out/'Win32/openxr-sdk/src/loader/Release/openxr_loader.dll')
add('G/TS3VR/wineopenxr.dll',out/'Komponenten/wineopenxr.dll')
derived=recipe['generated']
derived['M/Packages/TS3VR_WorldInfo.package']=sha(out/'Managed/TS3VR_WorldInfo.package')
retired=recipe['retired']
add('G/TS3VR/ts3vr_runtime.dll',out/'Komponenten/ts3vr_runtime.dll')
ini='[VR]\r\nMode=Auto\r\n\r\n[OpenXR]\r\nRuntimeJson=\r\n\r\n[Profile]\r\nTS3VR_STEREO_WORLD_REPLAY=1\r\n'
add('G/TS3VR/Start.ini',content('Start.ini',ini))
add('M/Resource.cfg',content('Resource.cfg','Priority 500\r\n'+''.join('PackedFile Packages/'+'*/'*i+'*.package\r\n' for i in range(5))))
add('L/hand-ui-calibration.local.txt',repo/'config/controls.txt')
add('L/hand-ui-calibration.local.txt.panels',src/'DefaultPanels.txt')
builds=get(repo/'config/windows-builds.json')
assert len(builds)==1
p=builds[0]
rows=['namespace TS3VR { internal static class Bundle {',
      'internal const string Build="'+p['id']+'";',
      'internal static readonly string[] Game={'+','.join('"'+x+'"' for x in (p['executable'],p['sha256'],p['scripts'],p['simcore'],p['gameplay']))+'};',
      'internal static readonly System.Collections.Generic.Dictionary<string,string> Files=new System.Collections.Generic.Dictionary<string,string>{']
args=[]
for i,(k,f) in enumerate(files.items()):
    rows.append('{"'+k+'","'+sha(f)+'"},')
    args.append('/resource:"'+str(f)+'",'+k)
for k,expected in derived.items():
    rows.append('{"'+k+'","'+expected+'"},')
def strings(items):
    return ','.join('"'+key+'"' for key in items)
rows+=['};','internal static readonly System.Collections.Generic.Dictionary<string,string> Retired=new System.Collections.Generic.Dictionary<string,string>{']
for k,expected in retired.items():rows.append('{"'+k+'","'+expected+'"},')
rows+=['};','internal static readonly string[] Derived={'+strings(derived)+'};',
       'internal static readonly string[] Inputs={'+strings(get(src/'sources.json'))+'};',
       'internal const string GeneratorHash="'+sha(generator)+'";}}']
args.append('/resource:"'+str(generator)+'",Generator.zip')
assert sorted(files)==recipe['embedded']
(out/'Lokal.json').write_text(json.dumps(derived,indent=2))
(out/'Bundle.g.cs').write_text('\n'.join(rows),encoding='utf8')
(out/'Inhalt.json').write_text(json.dumps({k:sha(f)for k,f in files.items()},indent=2),encoding='utf8')
args.extend(['/nologo','/target:winexe','/optimize+','/platform:anycpu','/codepage:65001','/win32manifest:"'+str(src/'App.manifest')+'"','/win32icon:"'+str(out/'Glas.ico')+'"'])
for name in 'System System.IO.Compression System.Core System.Xml System.Xaml System.Drawing System.Windows.Forms WindowsBase PresentationCore PresentationFramework'.split():
    args.append('/reference:"'+str(ref/(name+'.dll'))+'"')
refs=[a for a in args if a.startswith('/reference:')]
(out/'icon.rsp').write_text('\n'.join(refs+['/nologo','/out:"'+str(out/'Icon.exe')+'"','"'+str(src/'Icon.cs')+'"']),encoding='utf-8-sig')
subprocess.run([str(csc),'/noconfig','@'+str(out/'icon.rsp')],check=True)
icon=subprocess.check_output([str(out/'Icon.exe'),str(src/'Crystal.xaml')])
assert icon[:4]==bytes([0,0,1,0])
(out/'Glas.ico').write_bytes(icon)
import Notices
notices=Notices.build(src,out,sdk,deps/'Vulkan-Headers',deps/'dxvk/LICENSE')
args.append('/resource:"'+str(notices)+'",Notices.txt')
for name in ('Crystal.xaml','Window.xaml','Coast.jpg'):
    args.append('/resource:"'+str(src/name)+'",'+name)
for name in ('Bundle.g.cs','Engine.cs','Maintenance.cs','Setup.cs','LocalResources.cs','Support.cs'):
    args.append('"'+str((out if name.startswith('Bundle') else src)/name)+'"')
exe=out/'TS3VR-Setup.exe'
args.insert(0,'/out:"'+str(exe)+'"')
(out/'setup.rsp').write_text('\n'.join(args),encoding='utf-8-sig')
subprocess.run([str(csc),'/noconfig','@'+str(out/'setup.rsp')],check=True)
print(exe,exe.stat().st_size,sha(exe))

