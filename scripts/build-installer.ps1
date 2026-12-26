param(
    [string]$Iscc = "",
    [string]$Version = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Version) {
    $Version = (Get-Content (Join-Path $root 'package.json') -Raw | ConvertFrom-Json).version
}
if (-not $Iscc) {
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) { $Iscc = $cmd.Source }
    else {
        foreach ($candidate in @(
            (Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'),
            (Join-Path $env:ProgramFiles 'Inno Setup 6\ISCC.exe'),
            (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe')
        )) {
            if ($candidate -and (Test-Path -LiteralPath $candidate)) { $Iscc = $candidate; break }
        }
    }
}
if (-not $Iscc -or -not (Test-Path -LiteralPath $Iscc)) {
    throw 'ISCC.exe (Inno Setup 6) was not found. Install Inno Setup 6 or pass -Iscc PATH.'
}
$app = Join-Path $root 'dist\bloodroot.exe'
if (-not (Test-Path -LiteralPath $app)) { throw 'Build dist\bloodroot.exe before building the installer.' }
& python (Join-Path $root 'scripts\postbuild.py') --check $app
if ($LASTEXITCODE -ne 0) { throw 'dist\bloodroot.exe is not postbuilt (missing GUI subsystem, icon or hook payload). Run python scripts\postbuild.py first.' }
& $Iscc "/DAppVersion=$Version" (Join-Path $root 'packaging\bloodroot.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }
$setup = Join-Path $root "dist\Bloodroot-Setup-$Version.exe"
if (-not (Test-Path -LiteralPath $setup)) { throw "Installer was not created: $setup" }
Write-Output "installer: $setup"
