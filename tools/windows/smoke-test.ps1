# smoke-test.ps1 -- TenSense's Windows install tree, run as a user's machine
# would run it: nothing on PATH but Windows's own folders. It says its
# version, ts-analyse finds a committed curve's known strength, the window
# opens and stays open, and it carries the licenses and its icon.
#
#   pwsh tools/windows/smoke-test.ps1 INSTALLED [OPENGL_DIR]
#
# INSTALLED is the tree (bin, share). OPENGL_DIR, if given, holds Mesa's
# opengl32.dll and libgallium_wgl.dll: the runner's own OpenGL is too old for
# VTK, so they go beside TenSense.exe for the window's check and are taken
# away after it.
param(
    [Parameter(Mandatory = $true)][string]$Installed,
    [string]$OpenGL = ""
)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$root = (Resolve-Path $Installed).Path
$bin = Join-Path $root "bin"

function Fail([string]$why) {
    Write-Host "FAIL: $why"
    exit 1
}

$env:PATH = "$env:SystemRoot\system32;$env:SystemRoot;$env:SystemRoot\System32\Wbem"

# Piped, so PowerShell waits for it: TenSense.exe is a window's program.
$version = & (Join-Path $bin "TenSense.exe") --version | Out-String
if (-not ($version -match "^TenSense \d")) { Fail "--version said '$version' (exit $LASTEXITCODE)" }
Write-Host "ok: $($version.Trim())"

foreach ($file in @("$root\share\doc\tensense\NOTICE", "$root\share\doc\tensense\LICENSE",
                    "$root\share\doc\tensense\licenses\MIT.txt",
                    "$bin\platforms\qwindows.dll", "$bin\iconengines\qsvgicon.dll",
                    "$bin\imageformats\qsvg.dll")) {
    if (-not (Test-Path $file)) { Fail "not installed: $file" }
}
Write-Host "ok: the licenses and Qt's plugins are in place"

# Windows draws TenSense's icon, not the blank one it gives a program
# without one (ts-analyse.exe has none).
. (Join-Path $PSScriptRoot "icon.ps1")
$icon = IconPicture (Join-Path $bin "TenSense.exe")
if (SamePicture $icon (IconPicture (Join-Path $bin "ts-analyse.exe"))) { Fail "TenSense.exe has no icon of its own" }
Write-Host "ok: TenSense.exe carries its icon"

$said = & (Join-Path $bin "ts-analyse.exe") --profile iso-6892-1-2019 --area "78.54 mm2" `
    --gauge-length "50 mm" "$here\tests\fixtures\synthetic\ro-continuous.csv" | Out-String
if ($LASTEXITCODE -ne 0 -or -not ($said -match "Rp0\.2 +300 MPa") -or -not ($said -match "Rm +500 MPa")) {
    Write-Host $said
    Fail "ts-analyse did not find Rp0.2 300 MPa and Rm 500 MPa (exit $LASTEXITCODE)"
}
Write-Host "ok: ts-analyse finds Rp0.2 300 MPa and Rm 500 MPa"

# The window: a missing DLL or Qt plugin ends the program at once.
$placed = @()
if ($OpenGL) {
    foreach ($dll in @("opengl32.dll", "libgallium_wgl.dll")) {
        Copy-Item (Join-Path $OpenGL $dll) $bin
        $placed += (Join-Path $bin $dll)
    }
    $env:GALLIUM_DRIVER = "llvmpipe"
}
try {
    $window = Start-Process -FilePath (Join-Path $bin "TenSense.exe") -PassThru
    Start-Sleep -Seconds 15
    if ($window.HasExited) { Fail "the window ended by itself (exit $($window.ExitCode))" }
    $window.Refresh()
    if (-not ($window.MainWindowTitle -match "TenSense")) { Fail "no TenSense window (title '$($window.MainWindowTitle)')" }
    Stop-Process -Id $window.Id -Force
    # Ended, so its DLLs are let go before they are taken away below.
    $window.WaitForExit()
    Write-Host "ok: the window opened and stayed open for 15 s"
} finally {
    foreach ($dll in $placed) { Remove-Item -Force $dll }
}
