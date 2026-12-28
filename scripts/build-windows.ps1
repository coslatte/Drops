[CmdletBinding()]
param([switch]$DownloadCompiler)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-Location (Split-Path -Parent $PSScriptRoot)

if ($DownloadCompiler) {
    $archive = Join-Path $env:TEMP 'blood-0.0.23-windows-x86_64.zip'
    $toolchain = Join-Path $env:TEMP ("drops-compiler-" + [guid]::NewGuid().ToString('N'))
    Invoke-WebRequest 'https://github.com/anomalyco/blood/releases/download/v0.0.23/blood-0.0.23-windows-x86_64.zip' -OutFile $archive
    if ((Get-FileHash -Algorithm SHA256 $archive).Hash -ne '5db3eb5c56217271f373b0000e5e6f8943a2eb22bf043af9d9da8aa95a2869dc') {
        throw 'The Blood download does not match the pinned SHA-256 digest.'
    }
    Expand-Archive -LiteralPath $archive -DestinationPath $toolchain
    $compiler = Get-ChildItem -Path $toolchain -Recurse -File -Filter blood.exe | Select-Object -First 1
    $store = Get-ChildItem -Path $toolchain -Recurse -File -Filter sysroot.k2 | Select-Object -First 1
    if (!$compiler -or !$store) { throw 'The Blood archive is missing the compiler or the standard library.' }
    $env:BLOOD_STD_STORE = $store.DirectoryName
    $env:PATH = "$($compiler.DirectoryName);$env:PATH"
}
if (!$env:VCToolsInstallDir) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install Visual Studio Build Tools with Desktop development with C++ and the Windows SDK.' }
    Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
}
$env:BLOOD_CC = (Get-Command clang.exe).Source
$env:BLOOD_CPU = 'x86-64'
$null = Get-Command lld-link.exe
$null = Get-Command git.exe
$output = New-Item -ItemType Directory -Force -Path 'dist/windows'
& blood.exe pkg fetch
if ($LASTEXITCODE) { throw 'Blood could not fetch its locked dependencies.' }
& blood.exe build drops.main --release -o (Join-Path $output.FullName 'Drops.exe')
if ($LASTEXITCODE) { throw 'Drops compilation failed.' }
Copy-Item README.md $output.FullName -Force
Copy-Item licenses $output.FullName -Recurse -Force
Compress-Archive -Path 'dist/windows/*' -DestinationPath 'dist/Drops-windows-x86_64.zip' -Force
