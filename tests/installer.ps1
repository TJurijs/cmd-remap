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

function Test-InstalledPanel {
    # Keep keyboard remapping off while exercising the installed binary.
    $paused = [byte[]]@(8,0,0,0,0,0,0,0)
    New-ItemProperty -LiteralPath $settings -Name Options -PropertyType Binary -Value $paused | Out-Null
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PanelTest {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    public static extern IntPtr FindWindow(string cls, string name);
    [DllImport("user32.dll")]
    public static extern IntPtr GetDlgItem(IntPtr window, int id);
    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern IntPtr SendMessageW(IntPtr hwnd, uint msg, IntPtr wp, IntPtr lp);
}
'@
    $process = Start-Process -FilePath $installed -ArgumentList '-startup' -WindowStyle Hidden -PassThru
    try {
        if (!$process.WaitForInputIdle(5000)) { throw 'Application startup timed out.' }
        for ($i = 0; $i -lt 50; $i++) {
            $window = [PanelTest]::FindWindow('CmdRemap.Tray.1', 'Cmd Remap')
            if ($window -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 100
        }
        if ($window -eq [IntPtr]::Zero -or [PanelTest]::IsWindowVisible($window)) { throw 'Sign-in should start quietly.' }
        # A manual launch while running must reopen the existing panel.
        $second = Start-Process -FilePath $installed -WindowStyle Hidden -PassThru
        if (!$second.WaitForExit(5000) -or $second.ExitCode) { throw 'Second instance failed.' }
        for ($i = 0; $i -lt 50; $i++) {
            $switch = [PanelTest]::GetDlgItem($window, 16)
            if ($switch -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 100
        }
        if ($switch -eq [IntPtr]::Zero) { throw 'Start with Windows switch is missing.' }
        foreach ($enable in @($true, $false, $true)) {
            [void][PanelTest]::SendMessageW($switch, 0x00F5, 0, 0) # BM_CLICK
            if ((Test-Path -LiteralPath $startup) -ne $enable) { throw 'Startup switch failed.' }
        }
        $link = $shell.CreateShortcut($startup)
        if ($link.TargetPath -ne $installed -or $link.Arguments -ne '-startup') {
            throw 'Startup shortcut must open the installed copy quietly.'
        }
    } finally {
        if ($window -and !$process.HasExited) { [void][PanelTest]::SendMessageW($window, 0x0010, 0, 0) }
        if (!$process.WaitForExit(5000)) { throw 'Cmd Remap did not exit.' }
    }
}

Invoke-InstallerTest 'i'
try {
    if (Get-Process -Name CmdRemap -ErrorAction SilentlyContinue) { throw 'Silent install launched the app.' }
    if ((Get-FileHash $installed).Hash -ne (Get-FileHash $exe.FullName).Hash) { throw 'EXE hash mismatch.' }
    if (!(Test-Path -LiteralPath $start)) { throw 'Missing Start menu shortcut.' }
    if (Test-Path -LiteralPath $startup) { throw 'Automatic startup must be opt-in.' }
    $shell = New-Object -ComObject WScript.Shell
    if ($shell.CreateShortcut($start).TargetPath -ne $installed) { throw 'Wrong shortcut target.' }
    Test-InstalledPanel
} finally {
    Invoke-InstallerTest 'x'
}
foreach ($path in $paths) {
    if (Test-Path -LiteralPath $path) { throw "Uninstall left $path behind." }
}
Write-Host 'MSI installation and cleanup passed.'
