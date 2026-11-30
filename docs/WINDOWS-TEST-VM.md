# Windows 测试虚拟机

`151500px-Windows-Test` 是本项目的 Hyper‑V 测试机。虚拟机里的 Photoshop、项目后台和测试脚本使用同一个登录桌面。Caps、IME、鼠标点击和拖拽由虚拟机里的脚本执行。

## 启动与关闭

打开项目的 `.local/windows-test-vm`，双击「启动测试机」「连接测试机」或「关闭测试机」。快捷方式会请求 Windows 管理员权限。

在允许执行项目脚本的环境中，也可以从项目根目录的管理员 PowerShell 运行：

```powershell
.\tools\test-vm.ps1 Status
.\tools\test-vm.ps1 Start
.\tools\test-vm.ps1 Connect
.\tools\test-vm.ps1 Stop
```

启动默认在后台进行。连接会打开虚拟机控制台，关闭则向虚拟机的 Windows 发出正常关机请求。测试机随需启动，配置和动态磁盘保存在 `.local/windows-test-vm`。

## 首次配置

启用 Hyper‑V 并重启宿主机，使用微软官方 Windows 11 x64 ISO 创建测试机。如果测试机已创建，可在关机状态下用 `InstallMedia -IsoPath` 挂载 ISO。

```powershell
.\tools\test-vm.ps1 Create -IsoPath 'G:\path\Win11.iso'
.\tools\test-vm.ps1 Start
.\tools\test-vm.ps1 Connect
```

在虚拟机里完成 Windows 安装和测试账户登录，再安装所需版本的 Photoshop、字体和项目。其他软件可以安装在同一测试机，并用独立脚本和测试文件验收。从宿主机复制候选包和取回报告可以使用 PowerShell Direct。GUI 测试须由虚拟机内已登录的测试账户运行。
