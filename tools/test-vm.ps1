[CmdletBinding()]
param(
    [ValidateSet('Status','Create','Start','Stop','Connect','InstallMedia')]
    [string]$Action = 'Status',
    [string]$IsoPath
)

$ErrorActionPreference = 'Stop'
$vmName = '151500px-Windows-Test'
$vmRoot = Join-Path (Split-Path -Parent $PSScriptRoot) '.local\windows-test-vm'
$diskPath = Join-Path $vmRoot "$vmName.vhdx"
$owner = '151500px-menu Windows test VM'
$iso = $null

if (-not (Get-Command Get-VM -ErrorAction SilentlyContinue)) {
    throw 'Hyper-V PowerShell tools are unavailable. Enable Hyper-V and restart Windows.'
}

$vm = Get-VM | Where-Object Name -eq $vmName
if ($vm -and $vm.Notes -ne $owner) {
    throw "The existing VM named $vmName was not created for this project."
}
if ($IsoPath) {
    $iso = Get-Item -LiteralPath $IsoPath
    if ($iso.PSIsContainer -or $iso.Extension -ne '.iso') {
        throw 'Select a Windows installer ISO file.'
    }
}

if ($Action -eq 'Create') {
    if ($vm -or (Test-Path -LiteralPath $diskPath)) {
        throw "A test VM or disk already exists. Use Status to inspect it."
    }
    $switch = Get-VMSwitch | Where-Object Name -eq 'Default Switch'
    if (-not $switch) {
        throw 'The built-in Hyper-V Default Switch is unavailable.'
    }
    New-Item -Path $vmRoot -ItemType Directory -Force | Out-Null
    $vm = New-VM -Name $vmName -Generation 2 -Path $vmRoot -MemoryStartupBytes 16GB `
        -NewVHDPath $diskPath -NewVHDSizeBytes 120GB -SwitchName $switch.Name
    Set-VM -VM $vm -Notes $owner -ProcessorCount 4 -AutomaticStartAction Nothing -AutomaticStopAction ShutDown
    Set-VMFirmware -VM $vm -EnableSecureBoot On -SecureBootTemplate MicrosoftWindows
    Set-VMKeyProtector -VM $vm -NewLocalKeyProtector
    Enable-VMTPM -VM $vm
    if ($iso) {
        Add-VMDvdDrive -VM $vm -Path $iso.FullName
        Set-VMFirmware -VM $vm -FirstBootDevice (Get-VMDvdDrive -VM $vm)
    }
}

if (-not $vm) {
    if ($Action -eq 'Status') {
        [pscustomobject]@{ Name = $vmName; State = 'Not created' }
        return
    }
    throw "Create $vmName first."
}

switch ($Action) {
    'Start' {
        if ($vm.State -eq 'Off' -or $vm.State -eq 'Saved') { Start-VM -VM $vm | Out-Null }
        elseif ($vm.State -ne 'Running') { throw "Cannot start from state $($vm.State)." }
    }
    'Stop' {
        if ($vm.State -eq 'Running') { Stop-VM -VM $vm }
        elseif ($vm.State -ne 'Off') { throw "Cannot shut down from state $($vm.State)." }
    }
    'Connect' {
        Start-Process -FilePath (Join-Path $env:SystemRoot 'System32\vmconnect.exe') `
            -ArgumentList 'localhost', $vmName
    }
    'InstallMedia' {
        if (-not $iso) { throw 'Pass -IsoPath with the Windows installer ISO.' }
        if ($vm.State -ne 'Off') { throw 'Shut down the test VM first.' }
        $drive = Get-VMDvdDrive -VM $vm | Select-Object -First 1
        if ($drive) { Set-VMDvdDrive -VMDvdDrive $drive -Path $iso.FullName }
        else { Add-VMDvdDrive -VM $vm -Path $iso.FullName }
        Set-VMFirmware -VM $vm -FirstBootDevice (Get-VMDvdDrive -VM $vm | Select-Object -First 1)
    }
}

Get-VM -Id $vm.Id | Select-Object Name, State, ProcessorCount, MemoryStartup, AutomaticStartAction
