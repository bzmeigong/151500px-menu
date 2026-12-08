param(
    [switch]$SkipFrontend,
    [string]$OutputDirectory = 'dist',
    # Reuse a verified build of the current frontend for native-only changes.
    [string]$FrontendFallbackDirectory
)
$ErrorActionPreference = 'Stop'
$menuPython = Join-Path $PSScriptRoot '.venv\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $menuPython)) {
    $menuPython = Join-Path $PSScriptRoot 'Scripts\python.exe'
}
if (-not (Test-Path -LiteralPath $menuPython)) {
    throw 'Create .venv and install requirements-build.txt before building.'
}
$specArgs = @()
if ($FrontendFallbackDirectory) {
    $prebuiltFrontend = (Resolve-Path -LiteralPath $FrontendFallbackDirectory).ProviderPath
    & $menuPython (Join-Path $PSScriptRoot 'tools\frontend_build.py') $prebuiltFrontend
    if ($LASTEXITCODE -ne 0) { throw 'Invalid prebuilt frontend fallback.' }
    $specArgs = @('--', '--frontend-fallback', $prebuiltFrontend)
}
Push-Location $PSScriptRoot
try {
    & (Join-Path $PSScriptRoot 'tools\build-hotkey-host.ps1')
    & (Join-Path $PSScriptRoot 'tools\build-menu-host.ps1')
    & (Join-Path $PSScriptRoot 'tools\build-glyph-outlines.ps1')
    & (Join-Path $PSScriptRoot 'tools\build-input-context.ps1')
    & (Join-Path $PSScriptRoot 'tools\build-control-host.ps1') -Python $menuPython
    if (-not $SkipFrontend -and -not $FrontendFallbackDirectory) {
        Push-Location (Join-Path $PSScriptRoot 'frontend')
        try {
            & npm.cmd ci
            if ($LASTEXITCODE -ne 0) { throw 'npm ci failed.' }
            & npm.cmd run build
            if ($LASTEXITCODE -ne 0) { throw 'Frontend build failed.' }
        } finally { Pop-Location }
    }
    if (-not $FrontendFallbackDirectory -and -not (Test-Path -LiteralPath 'frontend/dist/index.html' -PathType Leaf)) {
        throw 'Missing frontend build.'
    }
    & $menuPython -m PyInstaller --noconfirm --distpath $OutputDirectory 151500px-menu.spec @specArgs
    if ($LASTEXITCODE -ne 0) { throw 'EXE build failed.' }
    $menuExe = Join-Path $OutputDirectory '151500px-menu.exe'
    $menuDigest = (Get-FileHash -LiteralPath $menuExe -Algorithm SHA256).Hash.ToLowerInvariant()
    "$menuDigest  151500px-menu.exe" | Set-Content -LiteralPath (Join-Path $OutputDirectory '151500px-menu.exe.sha256') -Encoding ascii
    Write-Host "Built: $menuExe"
} finally { Pop-Location }
