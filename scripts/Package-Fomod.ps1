#Requires -Version 7.0
param(
    [string]$Version = '1.1.0',
    [string]$DllPath = '',
    [string]$IniPath = '',
    [string]$OutDir = ''
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$utf8NoBom = [System.Text.UTF8Encoding]::new($false)

$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $IniPath) {
    $IniPath = Join-Path $repoRoot 'contrib\Config\SafeSave.ini'
}
if (-not $OutDir) {
    $OutDir = Join-Path $repoRoot 'dist'
}
if (-not $DllPath) {
    $candidates = @(
        (Join-Path $repoRoot 'contrib\PluginRelease\sfse\plugins\SafeSave.dll'),
        (Join-Path $repoRoot 'build\release\SafeSave.dll'),
        (Join-Path $repoRoot 'build\RelWithDebInfo\SafeSave.dll'),
        (Join-Path $repoRoot 'build\SafeSave.dll')
    )
    $DllPath = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
}

if (-not $DllPath -or -not (Test-Path -LiteralPath $DllPath -PathType Leaf)) {
    throw 'SafeSave.dll not found. Build the plugin first or pass -DllPath <path-to-SafeSave.dll>.'
}
if (-not (Test-Path -LiteralPath $IniPath -PathType Leaf)) {
    throw "SafeSave.ini not found: $IniPath"
}

$infoTemplate = Join-Path $repoRoot 'packaging\fomod\info.xml'
$configTemplate = Join-Path $repoRoot 'packaging\fomod\ModuleConfig.xml'
if (-not (Test-Path -LiteralPath $infoTemplate -PathType Leaf)) { throw "Missing: $infoTemplate" }
if (-not (Test-Path -LiteralPath $configTemplate -PathType Leaf)) { throw "Missing: $configTemplate" }

$infoContent = [System.IO.File]::ReadAllText($infoTemplate, $utf8NoBom)
$infoContent = [regex]::Replace($infoContent, '<Version MachineVersion="[^"]*">[^<]*</Version>', "<Version MachineVersion=`"$Version.0`">$Version</Version>")
$configContent = [System.IO.File]::ReadAllText($configTemplate, $utf8NoBom)
$configContent = [regex]::Replace($configContent, '<moduleName>SafeSave - Papyrus-Safe Save Deferral Gate \(v[^)]*\)</moduleName>', "<moduleName>SafeSave - Papyrus-Safe Save Deferral Gate (v$Version)</moduleName>")

[xml]$null = $infoContent
[xml]$cfgXml = $configContent

$iniText = [System.IO.File]::ReadAllText($IniPath, $utf8NoBom)
if ($iniText -notmatch 'bShowHudNotifications\s*=\s*true') {
    throw 'Expected bShowHudNotifications = true in stock SafeSave.ini'
}
if ($iniText -notmatch 'bVerboseLogging\s*=\s*false') {
    throw 'Expected bVerboseLogging = false in stock SafeSave.ini'
}

$silentIniText = [regex]::Replace($iniText, '^; SafeSave v\S+ --', "; SafeSave v$Version (Silent HUD Preset) --", 1)
$silentIniText = [regex]::Replace($silentIniText, 'bShowHudNotifications\s*=\s*true', 'bShowHudNotifications = false', 1)

$verboseIniText = [regex]::Replace($iniText, '^; SafeSave v\S+ --', "; SafeSave v$Version (Verbose Diagnostics Preset) --", 1)
$verboseIniText = [regex]::Replace($verboseIniText, 'bVerboseLogging\s*=\s*false', 'bVerboseLogging = true', 1)

$stage = Join-Path $env:TEMP ("safesave_fomod_" + [guid]::NewGuid().ToString('N'))
try {
    $dirs = @(
        (Join-Path $stage 'fomod'),
        (Join-Path $stage '00_Core\SFSE\Plugins'),
        (Join-Path $stage '01_Config_Default\SFSE\Plugins'),
        (Join-Path $stage '02_Config_SilentHUD\SFSE\Plugins'),
        (Join-Path $stage '03_Config_Verbose\SFSE\Plugins')
    )
    foreach ($d in $dirs) { New-Item -ItemType Directory -Path $d -Force | Out-Null }

    [System.IO.File]::WriteAllText((Join-Path $stage 'fomod\info.xml'), $infoContent, $utf8NoBom)
    [System.IO.File]::WriteAllText((Join-Path $stage 'fomod\ModuleConfig.xml'), $configContent, $utf8NoBom)
    Copy-Item -LiteralPath $DllPath -Destination (Join-Path $stage '00_Core\SFSE\Plugins\SafeSave.dll') -Force
    Copy-Item -LiteralPath $IniPath -Destination (Join-Path $stage '01_Config_Default\SFSE\Plugins\SafeSave.ini') -Force
    [System.IO.File]::WriteAllText((Join-Path $stage '02_Config_SilentHUD\SFSE\Plugins\SafeSave.ini'), $silentIniText, $utf8NoBom)
    [System.IO.File]::WriteAllText((Join-Path $stage '03_Config_Verbose\SFSE\Plugins\SafeSave.ini'), $verboseIniText, $utf8NoBom)

    foreach ($fileNode in $cfgXml.SelectNodes('//file')) {
        $srcRel = $fileNode.GetAttribute('source')
        $dstRel = $fileNode.GetAttribute('destination')
        if (-not (Test-Path -LiteralPath (Join-Path $stage $srcRel) -PathType Leaf)) {
            throw "ModuleConfig.xml references missing source: $srcRel"
        }
        if ($dstRel -match '^Data[\\/]') {
            throw "FOMOD destination must be relative to Data: $dstRel"
        }
    }

    New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
    $outZip = Join-Path $OutDir "SafeSave_v${Version}_FOMOD.zip"
    if (Test-Path -LiteralPath $outZip) { Remove-Item -LiteralPath $outZip -Force }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory($stage, $outZip, [System.IO.Compression.CompressionLevel]::Optimal, $false)

    $zipHash = (Get-FileHash -LiteralPath $outZip -Algorithm SHA256).Hash
    $dllHash = (Get-FileHash -LiteralPath $DllPath -Algorithm SHA256).Hash
    Write-Host "[PASS] Built FOMOD archive: $outZip"
    Write-Host "       ZIP SHA-256: $zipHash"
    Write-Host "       DLL SHA-256: $dllHash"
}
finally {
    if (Test-Path -LiteralPath $stage) {
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    }
}
