#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ExePath,
    [Parameter(Mandatory)][string]$OutputPath,
    [ValidatePattern('^[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,5}$')]
    [string]$Version = '1.0.1',
    [string]$WixArchive
)

$ErrorActionPreference = 'Stop'
$exe = (Get-Item -LiteralPath $ExePath).FullName
$icon = (Get-Item -LiteralPath "$PSScriptRoot\..\assets\cmd.ico").FullName
$out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
if ([IO.Path]::GetExtension($out) -ne '.msi') { throw 'OutputPath must end in .msi' }

# The low 32 bits of ProductCode identify the three Windows Installer version
# fields. Different builds of the same version cannot install side by side.
$v = [version]$Version
if ($v.Major -gt 255 -or $v.Minor -gt 255 -or $v.Build -gt 65535 -or $Version -ne $v.ToString()) {
    throw 'Use an MSI version in the range 0.0.0 to 255.255.65535 without leading zeroes.'
}
$versionHex = '{0:X2}{1:X2}{2:X4}' -f $v.Major, $v.Minor, $v.Build

$temp = Get-Item -LiteralPath ([IO.Path]::GetTempPath())
$work = New-Item -ItemType Directory -Path (Join-Path $temp.FullName "CmdRemap-MSI-$([guid]::NewGuid())")
try {
    # Keep the tool local to this build. No global installation or .NET SDK required.
    if (!$WixArchive) {
        $WixArchive = Join-Path $work.FullName 'wix.zip'
        Invoke-WebRequest -UseBasicParsing -Uri 'https://api.nuget.org/v3-flatcontainer/wix/5.0.2/wix.5.0.2.nupkg' -OutFile $WixArchive
    }
    $archive = (Get-Item -LiteralPath $WixArchive).FullName
    $expected = 'F30EF0C74E2A986126539C5780BE93AC24E8136EAF723B1937B26272703AE173'
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $expected) {
        throw 'WiX 5.0.2 package checksum did not match.'
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($archive, "$work\wix")
    $wix = "$work\wix\tools\net6.0\any\wix.dll"
    $msi = "$work\CmdRemap.msi"
    dotnet --roll-forward Major $wix build "$PSScriptRoot\CmdRemap.wxs" -arch x64 -pdbtype none `
        -d "Version=$Version" -d "VersionHex=$versionHex" -d "ExePath=$exe" -d "IconPath=$icon" -out $msi
    if ($LASTEXITCODE) { throw 'WiX failed to build the MSI.' }

    # ICE91 warns about per-user paths in machine-wide installs. This package is per-user only.
    dotnet --roll-forward Major $wix msi validate $msi -sice ICE91
    if ($LASTEXITCODE) { throw 'Windows Installer validation failed.' }
    dotnet --roll-forward Major $wix msi decompile $msi -x "$work\unpacked" -o "$work\verify.wxs"
    if ($LASTEXITCODE) { throw 'Could not extract the MSI for verification.' }
    $payload = Get-FileHash -LiteralPath "$work\unpacked\File\CmdRemapExe" -Algorithm SHA256
    if ($payload.Hash -ne (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash) {
        throw 'The packaged executable differs from the original.'
    }

    $null = New-Item -ItemType Directory -Path (Split-Path -Parent $out) -Force
    Copy-Item -LiteralPath $msi -Destination $out -Force
    Write-Host "Built and verified $out"
} finally {
    $folder = Get-Item -LiteralPath $work.FullName
    if ($folder.Parent.FullName -eq $temp.FullName.TrimEnd('\') -and $folder.Name -match '^CmdRemap-MSI-[0-9a-f-]{36}$') {
        Remove-Item -LiteralPath $folder.FullName -Recurse -Force
    }
}
