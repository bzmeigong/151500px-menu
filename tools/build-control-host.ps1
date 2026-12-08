param([string]$Python)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Python) {
    $Python = Join-Path $root '.venv\Scripts\python.exe'
    if (!(Test-Path -LiteralPath $Python -PathType Leaf)) {
        $Python = Join-Path $root 'Scripts\python.exe'
    }
}
if (!(Test-Path -LiteralPath $Python -PathType Leaf)) {
    throw 'Create .venv or pass the project Python executable with -Python.'
}
$Python = (Resolve-Path -LiteralPath $Python).ProviderPath
$target = (New-Item -ItemType Directory -Force -Path "$root/native/control").FullName
$cache = (New-Item -ItemType Directory -Force -Path "$root/.runtime/control-build").FullName
$locale = Join-Path $cache 'management.en.json'
$palette = Join-Path $cache 'management.theme.json'
Push-Location $root
try {
    & $Python (Join-Path $PSScriptRoot 'control_resources.py') $locale $palette
    if ($LASTEXITCODE) { throw 'Management resource build failed.' }
    $compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
    & $compiler /nologo /optimize+ /target:winexe /platform:x64 /codepage:65001 "/out:$target\ControlHost.exe" `
        "/win32icon:$root\frontend\public\icon.ico" "/resource:$locale,management.en.json" "/resource:$palette,management.theme.json" `
        /reference:System.Windows.Forms.dll /reference:System.Drawing.dll /reference:System.Net.Http.dll `
        /reference:System.Web.Extensions.dll "/reference:$(Split-Path $compiler)/WPF/WindowsBase.dll" "/reference:$(Split-Path $compiler)/WPF/PresentationCore.dll" `
        "$root\native\ControlHost.cs" "$root\native\ControlClient.cs" "$root\native\ControlLayout.cs" "$root\native\TableGlyphs.cs"
    if ($LASTEXITCODE) { throw 'Native management window build failed.' }
} finally { Pop-Location }
