param([string]$OutputDirectory)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!$OutputDirectory) { $OutputDirectory = Join-Path $projectRoot '.runtime\desktop-stall-recorder\package' }
$output = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (!(Test-Path -LiteralPath $compiler)) {
    $compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe'
}
$executable = Join-Path $output 'DesktopStallRecorder.exe'
& $compiler /nologo /optimize+ /target:exe /platform:anycpu /r:System.Web.Extensions.dll /r:System.Xml.Linq.dll /r:System.IO.Compression.dll `
    "/out:$executable" (Join-Path $PSScriptRoot 'DesktopStallRecorder.cs')
if ($LASTEXITCODE -ne 0) { throw 'DesktopStallRecorder build failed' }

$launchers = @{
    '01-start.cmd' = @'
@echo off
"%~dp0DesktopStallRecorder.exe" start
pause
'@
    '02-export-report.cmd' = @'
@echo off
"%~dp0DesktopStallRecorder.exe" report
if not errorlevel 1 start "" "%LOCALAPPDATA%\151500px-DesktopStallRecorder"
pause
'@
    '03-stop.cmd' = @'
@echo off
"%~dp0DesktopStallRecorder.exe" stop
pause
'@
}
foreach ($name in $launchers.Keys) {
    Set-Content -LiteralPath (Join-Path $output $name) -Value $launchers[$name] -Encoding ascii
}

$readme = Join-Path $output 'README-zh.txt'
$instructions = @'
Windows 桌面卡顿记录器

适用于 Windows 10／11。将 ZIP 解压到故障电脑上的本地文件夹。

1. 双击 01-start.cmd。看到 Recording started 后可以关闭命令窗口，记录会在后台继续，最长运行 72 小时。重复启动会提示已在记录。
2. 按钮点不到、桌面闪烁或恢复后，尽快双击 02-export-report.cmd。它会打开报告所在的应用数据目录。把对应 session 文件夹中最新的 DesktopStall-*.zip 留作排查，并记下大致发生时间及当时是鼠标、键盘还是画面失效。
3. 要结束时双击 03-stop.cmd。停止后仍可用 02-export-report.cmd 导出最近两小时内留下的记录。电脑整机重启后，如需继续记录，重新双击启动。

记录每两秒采集一次桌面、任务栏和前台窗口响应，记录鼠标下窗口的身份；每六秒采集进程标识、CPU、内存和桌面尺寸。导出时读取最近两小时的选定 Windows 事件。原始时间线最多保留四段，每段不超过 8 MiB。旧记录随轮转清理。记录只保存在本机，报告需要手动分享。

运行无需管理员权限，使用较低的进程优先级。记录不安装键鼠钩子、不记录键鼠事件或坐标、不读取标题和正文、不截图。Windows 事件只导出筛选后的时间、来源、事件号与已知进程名称等字段。

鼠标下的窗口身份来自定时采样，用来与卡顿时刻和系统事件对照。它不能单独证明一次点击被哪一层拦截。
'@
[IO.File]::WriteAllText($readme, $instructions + [Environment]::NewLine, [Text.UTF8Encoding]::new($true))

$zip = Join-Path (Split-Path -Parent $output) 'DesktopStallRecorder-Windows.zip'
$paths = @($executable, $readme) + @($launchers.Keys | Sort-Object | ForEach-Object { Join-Path $output $_ })
Compress-Archive -LiteralPath $paths -DestinationPath $zip -CompressionLevel Optimal -Force
Get-Item -LiteralPath $zip
