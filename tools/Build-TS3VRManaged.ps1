# Single private development package. A bridge-only package lacks the Options dialog.
[CmdletBinding()]
param(
    [switch]$PlayerBuild,
    [Parameter(Mandatory)][string]$GameDirectory,
    [Parameter(Mandatory)][string]$OutputPath,
    [Parameter(Mandatory)][string]$BuildDirectory,
    [string]$AnalysisRoot = (Join-Path (Split-Path -Parent $PSScriptRoot) 'dependencies')
)
$ErrorActionPreference='Stop'
$bridge = Join-Path $BuildDirectory 'WorldInfoOnly.package'
if ([IO.Path]::GetFullPath($bridge) -eq [IO.Path]::GetFullPath($OutputPath)) {throw 'Use a distinct output file.'}
& "$PSScriptRoot/Build-TS3VRWorldInfo.ps1" -PlayerBuild:$PlayerBuild -OutputPath $bridge -AnalysisRoot $AnalysisRoot -BuildDirectory (Join-Path $BuildDirectory 'Bridge')
& "$PSScriptRoot/Build-TS3VROptions.ps1" -GameDirectory $GameDirectory -OutputPath $OutputPath -WorldInfoPackage $bridge -ReferenceRoot (Join-Path $AnalysisRoot 'extracted/assemblies') -S3piRoot (Join-Path $AnalysisRoot 'reference-src/s3pi/S3PI-Library-DLLs') -BuildDirectory (Join-Path $BuildDirectory 'Options')
