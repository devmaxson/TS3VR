# Building TS3VR

Use Windows x64, Visual Studio 2022 with the Desktop development with C++ workload, the Windows SDK, CMake 3.24 or newer, PowerShell 7, .NET Framework 3.5 and the .NET Framework 4.8 Developer Pack. The game and the native libraries are **Win32**.

Start in a clean source checkout. Use separate, untracked directories for build output and dependencies. For the native build, place [OpenXR-SDK 1.1.60](https://github.com/KhronosGroup/OpenXR-SDK) and [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) under `dependencies/OpenXR-SDK` and `dependencies/Vulkan-Headers`. Include their license files and JsonCpp.

```powershell
$root = (Get-Location).Path
$out = Join-Path $root 'out'
$deps = Join-Path $root 'dependencies'
cmake -S . -B "$out/Win32" -A Win32 "-DTS3VR_BIN_DIR=$out/Komponenten" "-DTS3VR_OPENXR_SDK=$deps/OpenXR-SDK" "-DTS3VR_VULKAN_INCLUDE=$deps/Vulkan-Headers/include"
cmake --build "$out/Win32" --config Release --target player ts3vr_start_tests ts3vr_controller_interaction_tests ts3vr_hand_ui_presentation_tests ts3vr_material_tests --parallel 3
& "$out/Komponenten/ts3vr_controller_interaction_tests.exe"
& "$out/Komponenten/ts3vr_hand_ui_presentation_tests.exe" --queue-start profile tools/setup/DefaultPanels.txt
& "$out/Komponenten/ts3vr_hand_ui_presentation_tests.exe" --queue-drag
```

The full hand presentation suite without flags also needs the locally generated hand mesh at `runtime/bin/ts3vr-stock-hands.bin`. It is not part of this repository.

## Managed bridge and local resource generator

Use your own installation of the supported game. Set the environment variable `TS3_GAME` to the base game directory containing `Game` and `GameData`. The bridge references the game's script assemblies, which you must supply locally.

* Place the original game script references (including mscorlib, UI, SimIFace, Sims3GameplaySystems and Sims3GameplayObjects) in `dependencies/extracted/assemblies`. Use the game assemblies, not the desktop framework equivalents.
* Put the full s3pi library DLL set, including System.Custom.dll, s3pi.Interfaces.dll, s3pi.Package.dll and s3pi.ScriptResource.dll, in `dependencies/reference-src/s3pi/S3PI-Library-DLLs`.
* Use 64-bit CPython 3.10.11 with NumPy 2.2.6 and Pillow 11.3.0 installed into that clean interpreter. The installer generator reads the interpreter's standard installation layout.
* Supply [DXVK 3.1.1](https://github.com/doitsujin/dxvk/releases/tag/v3.1.1) with its unmodified x32/d3d9.dll and LICENSE in `dependencies/dxvk`.

```powershell
New-Item -ItemType Directory -Force "$out/Managed" | Out-Null
pwsh -NoProfile -File tools/Build-TS3VRManaged.ps1 -PlayerBuild -GameDirectory "$env:TS3_GAME" -OutputPath "$out/Managed/TS3VR_WorldInfo.package" -BuildDirectory "$out/ManagedBuild" -AnalysisRoot "$deps"
python -B tools/setup/Build.py "$root" "$out" "$deps"
```

The installer is written to `out/TS3VR-Setup.exe`. The release download is named `TS3VR-0.9.1-Setup.exe`. The intermediate package contains a locally derived layout. The packer removes it and packages a recipe so each player's installer reconstructs it from their own game.

Do not upload build directories, unpacked resources, game files or installed copies. Before distributing a build, check the exact dependencies, review the [notices](THIRD-PARTY-NOTICES.md), inspect the embedded resources and test installation and removal on a separate fixture. Timestamps, toolchain revisions and archive metadata may change binary hashes.
