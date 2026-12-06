$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$target = (New-Item -ItemType Directory -Force -Path "$root/native/control").FullName
$cache = (New-Item -ItemType Directory -Force -Path "$root/.runtime/control-build").FullName
$locale = Join-Path $cache 'management.en.json'
$palette = Join-Path $cache 'management.theme.json'
Push-Location $root
try {
    & node --input-type=module -e "import en from './frontend/src/locales/en.mjs'; import {menuThemes} from './frontend/src/theme.mjs'; import fs from 'node:fs'; fs.writeFileSync(process.argv[1], JSON.stringify(en)); fs.writeFileSync(process.argv[2], JSON.stringify(menuThemes));" $locale $palette
    if ($LASTEXITCODE) { throw 'Management language resource build failed.' }
    $compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
    & $compiler /nologo /optimize+ /target:winexe /platform:x64 /codepage:65001 "/out:$target\ControlHost.exe" `
        "/win32icon:$root\frontend\public\icon.ico" "/resource:$locale,management.en.json" "/resource:$palette,management.theme.json" `
        /reference:System.Windows.Forms.dll /reference:System.Drawing.dll /reference:System.Net.Http.dll `
        /reference:System.Web.Extensions.dll "/reference:$(Split-Path $compiler)/WPF/WindowsBase.dll" "/reference:$(Split-Path $compiler)/WPF/PresentationCore.dll" `
        "$root\native\ControlHost.cs" "$root\native\ControlClient.cs" "$root\native\ControlLayout.cs" "$root\native\TableGlyphs.cs"
    if ($LASTEXITCODE) { throw 'Native management window build failed.' }
} finally { Pop-Location }
