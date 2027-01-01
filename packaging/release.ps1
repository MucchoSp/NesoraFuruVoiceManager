# SPDX-License-Identifier: MIT
# Run with pwsh -NoProfile -File packaging/release.ps1 to isolate the VS environment.
$ErrorActionPreference = 'Stop'
$releaseArgs = $args
if ($releaseArgs -notcontains '--check' -and $releaseArgs -notcontains '--help' -and $releaseArgs -notcontains '-h') {
    $vs = $env:VSINSTALLDIR
    if (!$vs) {
        $locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        $vs = & $locator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (!$vs) { throw 'Visual Studio C++ x64 tools are required.' }
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
        Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
        Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-no_logo -arch=x64 -host_arch=x64'
    }
    $env:VSLANG = '1033'
    $tools = Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake'
    $env:PATH = "$(Join-Path $tools 'CMake/bin');$(Join-Path $tools 'Ninja');$env:PATH"
}
$env:NESORA_RELEASE_PWSH = Join-Path $PSHOME 'pwsh.exe'
& python -B -I -X utf8 (Join-Path $PSScriptRoot 'release.py') @releaseArgs
exit $LASTEXITCODE
