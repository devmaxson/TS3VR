# Third-party software

Open **Terms & privacy** in **TS3VR-Setup.exe** to read the included license texts and Windows notices offline. The component menu is available before installation and during maintenance. The installer uses a local copy of the game to generate the game-specific UI and hand resources.

| Component | Purpose | Notices |
| --- | --- | --- |
| [DXVK 3.1.1](https://github.com/doitsujin/dxvk) | Graphics translation | zlib/libpng |
| [OpenXR Loader 1.1.60](https://github.com/KhronosGroup/OpenXR-SDK) | OpenXR runtime access | Apache 2.0 and [JsonCpp](https://github.com/open-source-parsers/jsoncpp) notices |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) | Build-time declarations | MIT |
| [CPython 3.10.11](https://www.python.org/) | Offline resource preparation | Python license and bundled notices, including Windows runtime components, libffi and bzip2. Additional notices cover Expat and libmpdec. The liblzma component of XZ Utils 5.2.5 is public domain. |
| [NumPy 2.2.6](https://numpy.org/) | Local geometry and image calculations | NumPy license and bundled notices including OpenBLAS, LAPACK and runtime terms |
| [Pillow 11.3.0](https://python-pillow.org/) | Local image processing | Pillow license and bundled notices |

The resource generator uses selected Python modules and extensions with an isolated search path. Examples of build-machine paths were removed from the packaged NumPy configuration. The installer requires no separate Python installation. The Windows runtime components remain subject to Microsoft’s applicable terms.

The project’s [player permissions](PERMISSIONS.txt) apply to the authors’ original work. Third-party components retain their own licenses. The game, brands and other materials of third parties remain the property of their respective rights holders.
