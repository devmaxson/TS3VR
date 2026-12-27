[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$GameDirectory,
    [Parameter(Mandatory)][string]$ReferenceRoot,
    [Parameter(Mandatory)][string]$S3piRoot,
    [Parameter(Mandatory)][string]$WorldInfoPackage,
    [Parameter(Mandatory)][string]$OutputPath,
    [Parameter(Mandatory)][string]$BuildDirectory
)
$ErrorActionPreference='Stop'
if ([IO.Path]::GetFullPath($WorldInfoPackage) -eq [IO.Path]::GetFullPath($OutputPath)) {throw 'Use a separate output package.'}
$project=Split-Path -Parent $PSScriptRoot
$compiler=Join-Path $env:WINDIR 'Microsoft.NET/Framework/v3.5/csc.exe'
New-Item $BuildDirectory -ItemType Directory -Force | Out-Null
$assembly=Join-Path $BuildDirectory 'TS3VR.Options.dll'
$source=(Get-Item -LiteralPath "$project/src/managed/TS3VR.Options/OptionsDialog.cs").FullName
$ReferenceRoot=(Get-Item -LiteralPath $ReferenceRoot).FullName
& $compiler /noconfig /nologo /target:library /platform:x86 /optimize+ /nostdlib+ "/reference:$ReferenceRoot\mscorlib.dll" "/reference:$ReferenceRoot\SimIFace.dll" "/reference:$ReferenceRoot\UI.dll" "/out:$assembly" $source
if ($LASTEXITCODE) {throw 'Options assembly did not compile.'}
& python -B "$PSScriptRoot/build_vr_options_resources.py" "$GameDirectory/Game/Bin/UI/UI.package" $BuildDirectory
if ($LASTEXITCODE) {throw 'Stock option layout or translations missing.'}
foreach ($name in 'Interfaces','Package','ScriptResource') { Add-Type -Path "$S3piRoot/s3pi.$name.dll" }
$pkg=[s3pi.Package.Package]::OpenPackage(1,$WorldInfoPackage,$false)
$streams=New-Object 'System.Collections.Generic.List[System.IO.Stream]'
try {
    $stream=[IO.File]::OpenRead($assembly)
    try {
        $script=[ScriptResource.ScriptResource]::new(1,$null)
        $script.Assembly=[IO.BinaryReader]::new($stream)
        $bytes=[byte[]]$script.AsBytes
    } finally { $stream.Dispose() }
    $records=@([pscustomobject]@{type=0x073faa07;instance='5626e7464159bf6';name=''})
    $records+=Get-Content "$BuildDirectory/records.json" -Raw | ConvertFrom-Json
    foreach ($r in $records) {
        if ($r.name) { $bytes=[IO.File]::ReadAllBytes((Join-Path $BuildDirectory $r.name)) }
        $key=[s3pi.Interfaces.TGIBlock]::new(0,$null,[uint32]$r.type,[uint32]0,[uint64]::Parse($r.instance,[Globalization.NumberStyles]::HexNumber))
        $inputStream=[IO.MemoryStream]::new($bytes,$false)
        $streams.Add($inputStream)
        if (-not $pkg.AddResource($key,$inputStream,$false)) {throw "Duplicate or invalid resource $($r.instance)"}
    }
    $pkg.SaveAs($OutputPath)
} finally {
    [s3pi.Package.Package]::ClosePackage(1,$pkg)
    foreach ($stream in $streams) {$stream.Dispose()}
}
Get-FileHash -LiteralPath $OutputPath
