param(
    [string]$Version = "0.1.0",
    [string]$BuildDir = "out/build/win-x64-release"
)

$ErrorActionPreference = "Stop"

$RootDir = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$ReleaseDir = Join-Path $RootDir "$BuildDir/apps/lunar_studio/Release"
$ExeSrc = Join-Path $ReleaseDir "lunar_studio.exe"
if (-not (Test-Path $ExeSrc)) {
    throw "Built executable not found at $ExeSrc"
}

$DistDir = Join-Path $RootDir "dist"
$StageDir = Join-Path $DistDir "win64-stage"
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

# Copy LunarEditor.exe + all vcpkg applocal DLLs
Copy-Item $ExeSrc (Join-Path $StageDir "LunarEditor.exe")
Get-ChildItem -Path $ReleaseDir -Filter "*.dll" -ErrorAction SilentlyContinue | ForEach-Object {
    Copy-Item $_.FullName $StageDir
}

# Copy bundled WGSL & FX shaders next to LunarEditor.exe
Copy-Item -Recurse (Join-Path $RootDir "shaders") (Join-Path $StageDir "shaders")

# Deploy Qt6 runtime DLLs & platform plugins
$WinDeployQt = Get-Command windeployqt.exe -ErrorAction SilentlyContinue
if (-not $WinDeployQt -and $env:Qt6_DIR) {
    $Candidate = Join-Path $env:Qt6_DIR "bin/windeployqt.exe"
    if (Test-Path $Candidate) { $WinDeployQt = $Candidate }
}
if (-not $WinDeployQt) {
    throw "windeployqt.exe not found on PATH or Qt6_DIR"
}
$WinDeployQtPath = if ($WinDeployQt -is [string]) { $WinDeployQt } else { $WinDeployQt.Source }
Write-Host "==> Running $WinDeployQtPath ..."
& $WinDeployQtPath --release --no-translations --no-opengl-sw --dir $StageDir (Join-Path $StageDir "LunarEditor.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }

# Create portable zip containing LunarEditor.exe + runtime DLLs + shaders
$ZipPath = Join-Path $DistDir "LunarEditor-$Version-Windows-x64-Portable.zip"
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Write-Host "==> Creating portable archive $ZipPath ..."
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -CompressionLevel Optimal

# Build NSIS installer .exe
$MakeNsis = Get-Command makensis.exe -ErrorAction SilentlyContinue
if (-not $MakeNsis -and (Test-Path "C:\Program Files (x86)\NSIS\makensis.exe")) {
    $MakeNsis = "C:\Program Files (x86)\NSIS\makensis.exe"
}
if (-not $MakeNsis) {
    throw "makensis.exe not found (install NSIS to build Setup .exe)"
}
$MakeNsisPath = if ($MakeNsis -is [string]) { $MakeNsis } else { $MakeNsis.Source }
$InstallerExe = Join-Path $DistDir "LunarEditor-$Version-Windows-x64-Setup.exe"
if (Test-Path $InstallerExe) { Remove-Item -Force $InstallerExe }

Write-Host "==> Building NSIS installer $InstallerExe ..."
& $MakeNsisPath "/DVERSION=$Version" "/DSTAGE_DIR=$StageDir" "/DOUT_FILE=$InstallerExe" (Join-Path $PSScriptRoot "installer.nsi")
if ($LASTEXITCODE -ne 0) { throw "makensis failed with exit code $LASTEXITCODE" }

Write-Host "==> Done! Windows artifacts:"
Get-ChildItem $DistDir -Filter "LunarEditor-$Version-Windows-*" | Format-Table Name, Length
