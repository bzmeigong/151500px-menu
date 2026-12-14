param([Parameter(Mandatory)][string]$SdkPluginDirectory)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$env:LAB_SDK=(Resolve-Path -LiteralPath $SdkPluginDirectory).Path
$env:LAB_OUT=(New-Item -ItemType Directory -Force -Path "$root/.runtime/gradient-native-build").FullName
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'Missing MSVC x64'}
$env:LAB_VARS=Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
$probe="$root/tools/photoshop-filter-probe"
$info=Get-Content "$probe/PiPLs.json" -Raw | ConvertFrom-Json
$info.PiPLs[1].HasTerminology=@{ClassID='MxGV';EventID='MxGV'}
$info.PiPLs[1].Name='151500px Gradient Lab'
$info.PiPLs[1].ComponentName='151500pxGradientLab'
[IO.File]::WriteAllText("$env:LAB_OUT/PiPLs.json",($info | ConvertTo-Json -Depth 8),[Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath "$probe/make-pipl.py" -Destination $env:LAB_OUT
& "$root/Scripts/python.exe" "$env:LAB_OUT/make-pipl.py" $env:LAB_OUT
if($LASTEXITCODE){throw 'PiPL failed'}
$env:LAB_RC="$env:LAB_OUT/Lab.rc"
@('16000 PIPL "FilterReply.pipl"','129 AETE "FilterReply.aete"') | Set-Content $env:LAB_RC -Encoding ascii
Push-Location -LiteralPath $PSScriptRoot
try {
    $rc='rc /nologo /i "%LAB_OUT%" /fo "%LAB_OUT%\lab.res" "%LAB_RC%"'
    $cl='cl /nologo /LD /EHsc /W4 /std:c++17 /DWIN32=1 /I "%LAB_SDK%\photoshopapi\photoshop" /I "%LAB_SDK%\photoshopapi\pica_sp" /Fo"%LAB_OUT%\lab.obj" GradientProbe.cpp "%LAB_OUT%\lab.res" /link /OUT:"%LAB_OUT%\151500px-GradientLab.8li" /IMPLIB:"%LAB_OUT%\lab.lib"'
    & cmd.exe /d /c ('call "%LAB_VARS%" && '+$rc+' && '+$cl)
    if($LASTEXITCODE){throw 'Lab build failed'}
    $sender='cl /nologo /EHsc /O2 /W4 /WX /std:c++17 /Fo"%LAB_OUT%\sender.obj" /Fe"%LAB_OUT%\AnglePublisher.exe" AnglePublisher.cpp'
    & cmd.exe /d /c ('call "%LAB_VARS%" && '+$sender)
    if($LASTEXITCODE){throw 'Angle publisher build failed'}
    & "$env:LAB_OUT/AnglePublisher.exe" --self-test
    if($LASTEXITCODE){throw 'Angle transport self-test failed'}
    Get-FileHash "$env:LAB_OUT/151500px-GradientLab.8li"
} finally {Pop-Location}
