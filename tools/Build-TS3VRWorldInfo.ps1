[CmdletBinding()]
param(
    [string]$OutputPath,
    [string]$AnalysisRoot,
    [string]$BuildDirectory,
    [switch]$PlayerBuild
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = Split-Path -Parent $PSScriptRoot
if (-not $OutputPath) {
    $OutputPath = Join-Path $ProjectRoot 'runtime\managed\TS3VR_WorldInfo.package'
}

$SourcePath = Join-Path $ProjectRoot 'src\managed\TS3VR.WorldInfo\WorldInfo.cs'
if (-not $AnalysisRoot) { $AnalysisRoot = Join-Path $ProjectRoot 'dependencies' }
$AssemblyReferenceRoot = Join-Path $AnalysisRoot 'extracted\assemblies'
$S3piRoot = Join-Path $AnalysisRoot 'reference-src\s3pi\S3PI-Library-DLLs'
$Compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v3.5\csc.exe'
if (-not $BuildDirectory) { $BuildDirectory = Join-Path $ProjectRoot 'build\managed\TS3VR.WorldInfo' }
$AssemblyPath = Join-Path $BuildDirectory 'TS3VR.WorldInfo.dll'

foreach ($RequiredPath in @(
    $SourcePath,
    (Join-Path $AssemblyReferenceRoot 'SimIFace.dll'),
    (Join-Path $S3piRoot 's3pi.Interfaces.dll'),
    (Join-Path $S3piRoot 's3pi.Package.dll'),
    (Join-Path $S3piRoot 's3pi.ScriptResource.dll'),
    $Compiler
)) {
    if (-not (Test-Path -LiteralPath $RequiredPath)) {
        throw "Required world-info build input is missing: $RequiredPath"
    }
}

New-Item -ItemType Directory -Path $BuildDirectory -Force | Out-Null
New-Item -ItemType Directory -Path (Split-Path -Parent $OutputPath) -Force | Out-Null

$symbols = if ($PlayerBuild) { '/define:TS3VR_PLAYER' } else { '/define:TS3VR_DEV' }
& $Compiler $symbols /noconfig /nologo /target:library /platform:x86 /optimize+ /nostdlib+ `
    "/reference:$(Join-Path $AssemblyReferenceRoot 'mscorlib.dll')" `
    "/reference:$(Join-Path $AssemblyReferenceRoot 'UI.dll')" `
    "/out:$AssemblyPath" `
    "/reference:$(Join-Path $AssemblyReferenceRoot 'SimIFace.dll')" `
    "/reference:$(Join-Path $AssemblyReferenceRoot 'Sims3GameplaySystems.dll')" `
    "/reference:$(Join-Path $AssemblyReferenceRoot 'Sims3GameplayObjects.dll')" `
    $SourcePath (Join-Path $ProjectRoot "src/managed/TS3VR.WorldInfo/Presentation.cs") (Join-Path $ProjectRoot "src/managed/TS3VR.WorldInfo/SaveObserver.cs") (Join-Path $ProjectRoot "src/managed/TS3VR.WorldInfo/TooltipPresentation.cs") (Join-Path $ProjectRoot "src/managed/TS3VR.WorldInfo/SimGrip.cs")
if ($LASTEXITCODE -ne 0) {
    throw "C# world-info compilation failed with exit code $LASTEXITCODE."
}

Add-Type -Path (Join-Path $S3piRoot 's3pi.Interfaces.dll')
Add-Type -Path (Join-Path $S3piRoot 's3pi.Package.dll')
Add-Type -Path (Join-Path $S3piRoot 's3pi.ScriptResource.dll')

$AssemblyStream = [IO.File]::OpenRead($AssemblyPath)
try {
    $ScriptResource = [ScriptResource.ScriptResource]::new(1, $null)
    $ScriptResource.Assembly = [IO.BinaryReader]::new($AssemblyStream)
    $ResourceBytes = [byte[]]$ScriptResource.AsBytes
}
finally {
    $AssemblyStream.Dispose()
}

$Package = [s3pi.Package.Package]::NewPackage(1)
$ScriptResourceKey = [s3pi.Interfaces.TGIBlock]::new(
    0,
    $null,
    [uint32]0x073FAA07,
    [uint32]0,
    # Sims ResourceUtils.HashString64("TS3VR_WorldInfo")
    [uint64]::Parse('AABD51C380FF1D1C', [Globalization.NumberStyles]::HexNumber))
$ResourceStream = [IO.MemoryStream]::new($ResourceBytes, $false)
try {
    $null = $Package.AddResource($ScriptResourceKey, $ResourceStream, $false)
    $TuningXml = @'
<?xml version="1.0" encoding="utf-8"?>
<base>
  <Current_Tuning>
    <kInstantiator value="True" />
  </Current_Tuning>
</base>
'@
    $TuningBytes = [Text.Encoding]::UTF8.GetBytes($TuningXml)
    $TuningStream = [IO.MemoryStream]::new($TuningBytes, $false)
    try {
        $TuningResourceKey = [s3pi.Interfaces.TGIBlock]::new(
            0,
            $null,
            [uint32]0x0333406C,
            [uint32]0,
            # Sims ResourceUtils.HashString64("TS3VR.WorldInfo.Bridge")
            [uint64]::Parse('80775E9C8076E494', [Globalization.NumberStyles]::HexNumber))
        $null = $Package.AddResource($TuningResourceKey, $TuningStream, $false)
        $Package.SaveAs($OutputPath)
    }
    finally {
        $TuningStream.Dispose()
    }
}
finally {
    $ResourceStream.Dispose()
    [s3pi.Package.Package]::ClosePackage(1, $Package)
}

$Result = [pscustomobject]@{
    Package = (Resolve-Path -LiteralPath $OutputPath).Path
    PackageSha256 = (Get-FileHash -LiteralPath $OutputPath -Algorithm SHA256).Hash
    Assembly = (Resolve-Path -LiteralPath $AssemblyPath).Path
    AssemblySha256 = (Get-FileHash -LiteralPath $AssemblyPath -Algorithm SHA256).Hash
    ResourceType = '0x073FAA07'
    ResourceGroup = '0x00000000'
    ScriptResourceInstance = '0xAABD51C380FF1D1C'
    TuningResourceInstance = '0x80775E9C8076E494'
}
$Result
