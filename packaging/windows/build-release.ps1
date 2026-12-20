param(
    [string]$Version = "1.1.0",
    [string]$OutDir  = ""
)

$ErrorActionPreference = "Stop"

$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..")
if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $RepoRoot "dist"
}

$BuildDir = Join-Path $RepoRoot "build"
$StageDir = Join-Path $OutDir "stage_v$Version"
$ZipName  = "kronosfall-v$Version-win64.zip"
$ZipPath  = Join-Path $OutDir $ZipName
$IssPath  = Join-Path $PSScriptRoot "kronosfall.iss"
$SumPath  = Join-Path $OutDir "SHA256SUMS.txt"

Write-Host "=== KRONOSFALL Windows Release Packaging v$Version ==="
Write-Host "Repo:   $RepoRoot"
Write-Host "OutDir: $OutDir"

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# 1. Configure & Build Release targets (darknet + darknet_tests)
if (-not (Test-Path (Join-Path $BuildDir "CMakeCache.txt"))) {
    & cmake -B $BuildDir -S $RepoRoot -A x64
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }
}

& cmake --build $BuildDir --config Release --target darknet darknet_tests --parallel
if ($LASTEXITCODE -ne 0) { throw "CMake build failed ($LASTEXITCODE)" }

# 2. Run C++ unit tests
$TestExe = Join-Path $BuildDir "Release\darknet_tests.exe"
& $TestExe
if ($LASTEXITCODE -ne 0) { throw "Unit tests failed ($LASTEXITCODE)" }

# 3. Stage clean portable distribution
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

Copy-Item (Join-Path $BuildDir "Release\darknet.exe") -Destination $StageDir
Copy-Item (Join-Path $RepoRoot "content")   -Destination (Join-Path $StageDir "content")   -Recurse
Copy-Item (Join-Path $RepoRoot "resources") -Destination (Join-Path $StageDir "resources") -Recurse
Copy-Item (Join-Path $RepoRoot "README.md") -Destination $StageDir
Copy-Item (Join-Path $RepoRoot "LICENSE")   -Destination $StageDir

# 4. Build portable ZIP
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -Force
Write-Host "Created ZIP: $ZipPath"

# 5. Build Inno Setup 6 installer (when ISCC.exe is available)
$Iscc = (Get-Command iscc -ErrorAction SilentlyContinue).Source
if (-not $Iscc) {
    $Candidate = Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"
    if (Test-Path $Candidate) { $Iscc = $Candidate }
}
if ($Iscc) {
    & $Iscc "/DMyAppVersion=$Version" "/DStageDir=$StageDir" "/DOutputDir=$OutDir" $IssPath
    if ($LASTEXITCODE -ne 0) { throw "Inno Setup build failed ($LASTEXITCODE)" }
    Write-Host "Created Installer via: $Iscc"
} else {
    Write-Warning "ISCC.exe not found; skipped installer generation."
}

# 6. Clean stage folder and emit SHA256SUMS.txt
Remove-Item -Recurse -Force $StageDir

$Artifacts = Get-ChildItem -Path $OutDir -File | Where-Object {
    $_.Name -like "kronosfall-v$Version-win64.zip" -or $_.Name -like "Kronosfall-Setup-$Version.exe"
}
$Lines = foreach ($f in $Artifacts) {
    $h = (Get-FileHash -Algorithm SHA256 -Path $f.FullName).Hash.ToLowerInvariant()
    "$h  $($f.Name)"
}
Set-Content -Path $SumPath -Value $Lines -Encoding ASCII
Write-Host "=== SHA256SUMS.txt ==="
Get-Content $SumPath
Write-Host "=== DONE ==="
