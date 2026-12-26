param(
    [string]$Configuration = "Release",
    [string]$Output = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Output) { $Output = Join-Path $root "dist\BloodrootExplorerHook.dll" }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path -LiteralPath $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vs) {
        $devCmd = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
        if (Test-Path -LiteralPath $devCmd) {
            cmd /c "call `"$devCmd`" -arch=x64 -host_arch=x64 >nul && set" | ForEach-Object {
                if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path ("Env:" + $matches[1]) -Value $matches[2] }
            }
        }
    }
}
# Prefer MSVC cl.exe: VS 2026 ships an STL that rejects Clang 20, and cl.exe
# is already installed with the C++ build tools the hook needs. Keep clang-cl
# as a fallback for smaller build environments.
$compiler = $null
$cl = Get-Command cl.exe -ErrorAction SilentlyContinue
if ($cl) { $compiler = $cl.Source }
if (-not $compiler) {
    $clangCl = "C:\Program Files\LLVM\bin\clang-cl.exe"
    if (-not (Test-Path -LiteralPath $clangCl)) {
        $cmd = Get-Command clang-cl.exe -ErrorAction SilentlyContinue
        if ($cmd) { $clangCl = $cmd.Source }
    }
    if (Test-Path -LiteralPath $clangCl) { $compiler = $clangCl }
}
if (-not $compiler) { throw "No C++ compiler found. Install Visual Studio C++ Build Tools or LLVM clang-cl." }
$hookDir = Join-Path $root "native\explorer_hook"
$minhook = Join-Path $hookDir "minhook"
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Output) | Out-Null
$sources = @(
    (Join-Path $hookDir "hook_dll.cpp"),
    (Join-Path $minhook "src\buffer.c"),
    (Join-Path $minhook "src\hook.c"),
    (Join-Path $minhook "src\trampoline.c"),
    (Join-Path $minhook "src\hde\hde32.c"),
    (Join-Path $minhook "src\hde\hde64.c")
)
$opt = if ($Configuration -eq "Debug") { "/Od" } else { "/O2" }
$args = @(
    "/nologo", "/LD", "/MT", $opt, "/std:c++17", "/EHsc", "/DUNICODE", "/D_UNICODE",
    "/I$hookDir", "/I$minhook\include",
    "/Fe:$Output"
) + $sources + @(
    "/link", "ole32.lib", "oleaut32.lib", "shell32.lib", "shlwapi.lib", "user32.lib", "propsys.lib"
)
& $compiler @args
if ($LASTEXITCODE -ne 0) { throw "$([IO.Path]::GetFileName($compiler)) failed with exit code $LASTEXITCODE" }
if (-not (Test-Path -LiteralPath $Output)) { throw "Hook DLL was not created: $Output" }
Write-Output "explorer hook: $Output"

