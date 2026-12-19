# Checks a Windows PC and prints the Dark Liquid Glass apply order.
# Does not install Windhawk or change mod settings.
# Usage: powershell -ExecutionPolicy Bypass -File .\install.ps1

$ErrorActionPreference = "Stop"

function Get-WindowsBuild {
    $cv = Get-ItemProperty "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion"
    $build = 0
    [void][int]::TryParse([string]$cv.CurrentBuild, [ref]$build)
    return [pscustomobject]@{
        ProductName = [string]$cv.ProductName
        DisplayVersion = [string]$cv.DisplayVersion
        Build = $build
        InstallationType = [string]$cv.InstallationType
    }
}

function Test-DarkMode {
    $personalize = Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize" -ErrorAction SilentlyContinue
    if (-not $personalize) { return $false }
    return ($personalize.AppsUseLightTheme -eq 0 -and $personalize.SystemUsesLightTheme -eq 0)
}

function Test-Transparency {
    $personalize = Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize" -ErrorAction SilentlyContinue
    if (-not $personalize) { return $false }
    return ($personalize.EnableTransparency -eq 1)
}

function Test-EnergySaver {
    $status = Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\Power" -ErrorAction SilentlyContinue
    if (-not $status) { return $false }
    return ($status.EnergySaverState -eq 1)
}

function Get-StartThemeFile([int]$build) {
    if ($build -ge 26100) {
        return "themes\start-redesigned.yaml"
    }
    return "themes\start-classic.yaml"
}

$os = Get-WindowsBuild
$failed = $false

Write-Host "Dark Liquid Glass check"
Write-Host ("Windows: {0} {1} build {2}" -f $os.ProductName, $os.DisplayVersion, $os.Build)

if ($os.Build -lt 22000) {
    Write-Host "This pack needs Windows 11 build 22000 or later. The Windows 11 stylers do not run on this build."
    $failed = $true
} else {
    Write-Host "Windows 11 build check passed."
}

if (Test-DarkMode) {
    Write-Host "Dark mode is on for apps and the system."
} else {
    Write-Host "Turn on dark mode: Settings > Personalization > Colors > Choose your mode > Dark."
    $failed = $true
}

if (Test-Transparency) {
    Write-Host "Transparency effects are on."
} else {
    Write-Host "Turn on transparency: Settings > Personalization > Colors > Transparency effects."
    $failed = $true
}

if (Test-EnergySaver) {
    Write-Host "Energy saver is on. Turn it off so the glass can stay live."
    $failed = $true
} else {
    Write-Host "Energy saver is off."
}

$startFile = Get-StartThemeFile $os.Build
Write-Host ""
Write-Host "Apply order"
Write-Host "1. Install Windhawk: winget install -e --id RamenSoftware.Windhawk"
Write-Host "2. In Windhawk, create a new mod, paste mods\dark-liquid-glass.wh.cpp, compile it, and enable it. Do not open the .wh.cpp file from disk in the Windhawk editor."
Write-Host "3. Disable Windows 11 styler mods and Dark mode context menus if they are already installed."
Write-Host "4. Restart Explorer, then reopen Start, Search, Notification Center, File Explorer, and Settings."
Write-Host "5. Check the taskbar, Start, Search, notifications, Quick Settings, Explorer menus, Settings, Notepad, and a Win32 menu."
Write-Host ""
Write-Host "This pack is one mod. It draws the glass and clears the shell fills itself."
Write-Host "Stable Windhawk 1.7.3 has no command-line tool. Use the Windhawk window."
Write-Host "Do not install Translucent Windows for this pack. The glass mod draws the material."

$cli = Get-Command windhawk-cli -ErrorAction SilentlyContinue
if (-not $cli) {
    $candidates = @(
        "$env:ProgramFiles\Windhawk\windhawk-cli.exe",
        "${env:ProgramFiles(x86)}\Windhawk\windhawk-cli.exe"
    )
    foreach ($path in $candidates) {
        if ($path -and (Test-Path $path)) {
            $cli = Get-Item $path
            break
        }
    }
}

if ($cli) {
    Write-Host ""
    Write-Host "windhawk-cli was found. Compile mods\dark-liquid-glass.wh.cpp as a local mod in the Windhawk window. This script does not write mod settings."
} else {
    Write-Host "windhawk-cli was not found, which is expected on Windhawk 1.7.3."
}

if ($failed) {
    exit 1
}

exit 0
