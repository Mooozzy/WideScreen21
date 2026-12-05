$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) {
    throw 'Install Visual Studio or Build Tools with the Desktop development with C++ workload and a Windows SDK.'
}
$visualStudio = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$visualStudio) {
    throw 'The Visual Studio x64 C++ build tools were not found.'
}

$buildDir = Join-Path $PSScriptRoot '.build'
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
$vcvars = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
$batch = Join-Path $buildDir 'build.cmd'

@'
@echo off
call "%~1" >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0..\src"
rc /nologo /fo "..\.build\WideScreen21.res" WideScreen21.rc
set "resource_status=%errorlevel%"
popd
if not "%resource_status%" == "0" exit /b %resource_status%
pushd "%~dp0.."
cl /nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /WX /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_WIN32_WINNT=0x0A00 /Fo".build\\" src\main.cpp src\capture.cpp src\layout.cpp .build\WideScreen21.res /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /OUT:".build\WideScreen21.exe" user32.lib gdi32.lib gdiplus.lib advapi32.lib ole32.lib windowsapp.lib d3d11.lib dxgi.lib dcomp.lib d3dcompiler.lib dwmapi.lib
set "build_status=%errorlevel%"
popd
exit /b %build_status%
'@ | Set-Content -LiteralPath $batch -Encoding Ascii

& $batch $vcvars
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }
Copy-Item -LiteralPath (Join-Path $buildDir 'WideScreen21.exe') -Destination (Join-Path $PSScriptRoot 'WideScreen21.exe') -Force
Write-Output (Join-Path $PSScriptRoot 'WideScreen21.exe')
