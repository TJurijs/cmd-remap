#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$Zig = 'zig',
    [switch]$Release,
    [string]$WixArchive
)

$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    foreach ($directory in 'build', 'dist') {
        New-Item -ItemType Directory -Force -Path $directory | Out-Null
    }

    $target = 'x86_64-windows-gnu'
    $flags = @('-target', $target, '-std=c11', '-DUNICODE', '-D_UNICODE',
               '-DWIN32_LEAN_AND_MEAN', '-Wall', '-Wextra', '-Werror', '-Isrc')
    & $Zig cc @flags -O2 tests/remap_test.c src/remap.c -o build/remap-test.exe
    if ($LASTEXITCODE) { throw 'Could not compile the keyboard tests.' }
    & .\build\remap-test.exe
    if ($LASTEXITCODE) { throw 'Keyboard tests failed.' }

    $objects = @()
    foreach ($name in 'app', 'remap', 'panel', 'startup') {
        $objects += "build/$name.obj"
        & $Zig cc @flags -Oz -ffreestanding -fno-stack-protector -c "src/$name.c" -o "build/$name.obj"
        if ($LASTEXITCODE) { throw "Could not compile $name.c." }
    }
    & $Zig rc /I . /I src /fo build/app.res src/app.rc
    if ($LASTEXITCODE) { throw 'Resource compilation failed.' }
    & $Zig cc @flags -O2 tests/panel_test.c build/app.res -o build/panel-test.exe -ldwmapi -lgdi32 -luser32 -ladvapi32
    if ($LASTEXITCODE) { throw 'Could not compile the panel tests.' }
    & .\build\panel-test.exe
    if ($LASTEXITCODE) { throw 'Panel tests failed.' }
    $link = @('-target', $target, '-O', 'ReleaseSmall', '-fstrip', '-fentry=mainCRTStartup',
              '--subsystem', 'windows', '-femit-bin=dist/CmdRemap.exe', '-lkernel32', '-luser32',
              '-lshell32', '-lgdi32', '-ladvapi32', '-lole32', '-ldwmapi', '-lwtsapi32')
    & $Zig build-exe @objects build/app.res @link
    if ($LASTEXITCODE) { throw 'Linking CmdRemap.exe failed.' }
    $exe = Get-Item -LiteralPath 'dist/CmdRemap.exe'
    $version = $exe.VersionInfo.ProductVersion
    if (!$version) { throw 'Missing executable version.' }
    Write-Host "Built Cmd Remap $version ($($exe.Length) bytes)"

    if ($Release) {
        $base = "CmdRemap-$version-x64"
        & .\packaging\build-msi.ps1 -ExePath $exe.FullName -OutputPath "dist/$base.msi" -Version $version -WixArchive $WixArchive
        $files = @($exe, (Get-Item -LiteralPath "dist/$base.msi"))
        $files | ForEach-Object {
            $hash = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            "$hash  $($_.Name)"
        } | Set-Content -LiteralPath 'dist/SHA256SUMS.txt' -Encoding ascii
    }
} finally {
    Pop-Location
}
