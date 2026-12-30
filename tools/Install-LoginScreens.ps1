# Installs the login and server selection screens (with the loading screen) into a client folder, after a dated backup.
# Usage: pwsh tools/Install-LoginScreens.ps1 [-Client <folder>]
param([string]$Client = 'E:\00_Adrian\ROHANPS\NovaROHAN')
$ErrorActionPreference = 'Stop'
if (-not (Test-Path (Join-Path $Client 'novaclient.dll'))) { throw "No novaclient.dll in $Client" }
if (Get-Process -Name 'rohanclient*' -ErrorAction Ignore) { throw 'The game is open. Close it first; nothing was changed.' }
$repo = Split-Path $PSScriptRoot
$files = [ordered]@{ 'novaclient.dll' = 'bin\Autoload\novaclient.dll' }
foreach ($n in 'login.png', 'server.png', 'buttons.png', 'login.ui', 'server.ui') { $files["bitmaps\interface4\loginscreen\$n"] = "src\LoginScreens\art\$n" }
foreach ($n in 'backdrop.png', 'figure.png', 'obsidian.png') { $files["bitmaps\interface4\loadingscreen\$n"] = "src\LoadingScreen\art\$n" }
foreach ($s in $files.Values) { if (-not (Test-Path (Join-Path $repo $s))) { throw "Missing $s; build first. Nothing was changed." } }
$backup = Join-Path $Client ('backup_before_login_screens_' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory $backup | Out-Null
foreach ($f in $files.Keys) {
    $to = Join-Path $Client $f
    if (Test-Path $to) { $keep = Join-Path $backup $f; New-Item -ItemType Directory -Force (Split-Path $keep) | Out-Null; Copy-Item $to $keep }
}
foreach ($f in $files.Keys) {
    $to = Join-Path $Client $f; $from = Join-Path $repo $files[$f]
    New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null; Copy-Item $from $to -Force
    if ((Get-FileHash $to).Hash -ne (Get-FileHash $from).Hash) { throw "Copy of $f is not identical. The backup is in $backup" }
}
"Installed $($files.Count) files. Backup: $backup"
