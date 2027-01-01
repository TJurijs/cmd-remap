# Intended only for a fresh GitHub-hosted Windows runner.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'This test installs software. Run it on a disposable GitHub-hosted runner.'
}
$exe = Get-Item -LiteralPath "$PSScriptRoot\..\dist\CmdRemap.exe"
$version = $exe.VersionInfo.ProductVersion
$msi = Get-Item -LiteralPath "$PSScriptRoot\..\dist\CmdRemap-$version-x64.msi"
$installed = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs\Cmd Remap\CmdRemap.exe'
$start = Join-Path ([Environment]::GetFolderPath('Programs')) 'Cmd Remap.lnk'
$startup = Join-Path ([Environment]::GetFolderPath('Startup')) 'Cmd Remap.lnk'
$settings = 'HKCU:\Software\CmdRemap'
$paths = $installed, $start, $startup, $settings
foreach ($path in $paths) {
    if (Test-Path -LiteralPath $path) { throw "Pre-existing installation at $path" }
}

function Invoke-InstallerTest([string]$Action) {
    $log = Join-Path $env:RUNNER_TEMP "cmd-remap-$Action.log"
    $arguments = "/$Action `"$($msi.FullName)`" /qn /norestart /l*v `"$log`""
    $result = Start-Process -FilePath 'msiexec.exe' -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
    if ($result.ExitCode -ne 0) {
        Select-String -LiteralPath $log -Pattern 'Return value 3' -Context 15,0
        throw "Windows Installer failed with code $($result.ExitCode)."
    }
}

Invoke-InstallerTest 'i'
try {
    if ((Get-FileHash $installed).Hash -ne (Get-FileHash $exe.FullName).Hash) { throw 'EXE hash mismatch.' }
    if (!(Test-Path -LiteralPath $start)) { throw 'Missing Start menu shortcut.' }
    if (Test-Path -LiteralPath $startup) { throw 'Automatic startup must be opt-in.' }
    $shell = New-Object -ComObject WScript.Shell
    if ($shell.CreateShortcut($start).TargetPath -ne $installed) { throw 'Wrong shortcut target.' }
    # Exercise removal of optional user data without launching a live keyboard hook.
    Copy-Item -LiteralPath $start -Destination $startup
    New-ItemProperty -LiteralPath $settings -Name Options -PropertyType Binary -Value ([byte[]]::new(8)) | Out-Null
} finally {
    Invoke-InstallerTest 'x'
}
foreach ($path in $paths) {
    if (Test-Path -LiteralPath $path) { throw "Uninstall left $path behind." }
}
Write-Host 'MSI installation and cleanup passed.'
