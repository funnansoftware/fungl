# Keep the pinned CMake and Ninja ahead of Visual Studio's bundled copies.
$tools = (Get-Command cmake.exe, ninja.exe).Source | Split-Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$devShell = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find Common7\Tools\Launch-VsDevShell.ps1
& $devShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$env:PATH = ($tools + $env:PATH) -join ';'

cmake --preset $env:PRESET
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset $env:PRESET --parallel 4
