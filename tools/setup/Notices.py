"""Assemble the offline reader from the exact player dependencies."""
from pathlib import Path
import zipfile

def build(source, output, sdk, vulkan, dxvk):
    local=source/'notices'
    pages=[]
    def add(name,text):
        if isinstance(text,Path):
            text=text.read_bytes()
        if isinstance(text,bytes):
            text=text.decode('utf-8-sig')
        text=text.replace('\f','\n\n').replace('\r\r\n','\n').replace('\r\n','\n').replace('\r','\n').strip()
        assert len(text)>120 and '\f' not in text and '\x00' not in text
        pages.append(name+'\n'+text+'\n')
    add('Use of TS3VR',local/'PlayerTerms.txt')
    add('Privacy & support',local/'Privacy.txt')
    add('Nutzung und Datenschutz',local/'Hinweise.txt')
    add('Included components',"""TS3VR uses the following third-party software. Each component remains under its own terms. Select a component above for the full bundled notices.

DXVK 3.1.1 • D3D9 translation
https://github.com/doitsujin/dxvk

OpenXR Loader 1.1.60 • Khronos Group
Includes JsonCpp. Vulkan headers are used at build time.
https://github.com/KhronosGroup/OpenXR-SDK
https://github.com/open-source-parsers/jsoncpp
https://github.com/KhronosGroup/Vulkan-Headers

The offline installer includes a subset of CPython 3.10.11 for Windows, including libffi, bzip2, liblzma (public domain, XZ Utils 5.2.5), Expat and libmpdec, plus NumPy 2.2.6 and Pillow 11.3.0. Only required library groups and selected extensions are packaged. A private search path is set for the interpreter. Build-system path examples in NumPy configuration have been removed. See the accompanying notices for bundled dependencies including OpenBLAS, LAPACK and the GCC runtime exception.
https://www.python.org/
https://numpy.org/
https://python-pillow.org/

Microsoft Visual C++ runtime components are copyright Microsoft Corporation and are provided subject to their own terms for use with this Windows software. See also the Windows section of the Python notice.
https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files

The installer reads data from your copy of the game to generate local resources. Neither buying the game nor installing this mod gives you permission from this project to redistribute those resources.""")
    add('DXVK',dxvk)
    add('OpenXR Loader','Copyright (c) 2017-2026 The Khronos Group Inc.\nCopyright (c) 2017-2019 Valve Corporation\nCopyright (c) 2017-2019 LunarG, Inc.\n\n'+(sdk/'LICENSE').read_text('utf-8-sig'))
    add('JsonCpp',sdk/'src/external/jsoncpp/LICENSE')
    add('Vulkan headers','Copyright 2015-2026 The Khronos Group Inc.\n\n'+(vulkan/'LICENSES/MIT.txt').read_text('utf-8-sig'))
    with zipfile.ZipFile(output/'Generator.zip') as archive:
        for name,path in [('Python for Windows','LICENSE.txt'),('NumPy and dependencies','NumPy-License.txt'),('Pillow and dependencies','Pillow-License.txt')]:
            add(name,archive.read(path))
    add('Expat',local/'Expat.txt')
    add('libmpdec',local/'Libmpdec.txt')
    result=output/'Notices.txt'
    result.write_bytes('\f'.join(pages).encode('utf-8'))
    return result
