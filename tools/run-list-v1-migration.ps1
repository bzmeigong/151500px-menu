param(
    [string]$Fixture72,
    [string]$Fixture300,
    [Parameter(Mandatory)][string]$Python,
    [Parameter(Mandatory)][string]$Version,
    [Parameter(Mandatory)][string]$Uxp,
    [Parameter(Mandatory)][string]$Output,
    [Parameter(Mandatory)][string]$Backup,
    [ValidateSet(72,300)][int]$Dpi,
    [ValidateSet('undo','appearance')][string]$Sample,
    [switch]$PublishedControl,
    [switch]$PublishedPrerender,
    [switch]$MixedEdit,
    [switch]$NativeRoute,
    [switch]$NativeEditorEdit
)
$ErrorActionPreference='Stop'
if($PSVersionTable.PSEdition -ne 'Desktop' -or [Threading.Thread]::CurrentThread.ApartmentState -ne 'STA'){throw 'Use system Windows PowerShell -STA'}
$driver=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'verify-list-v1-migration.py')).Path
$Python=(Resolve-Path -LiteralPath $Python).Path
$fixtureArgs=@()
if($MixedEdit -or $NativeEditorEdit){
    if($Fixture72 -or $Fixture300 -or $PublishedControl -or $PublishedPrerender){throw 'This profile uses only its pinned fixtures'}
}else{
    if(!$Fixture72 -or !$Fixture300){throw 'Both historical PSD sources are required'}
    $fixtureArgs=@('--fixture-72',(Resolve-Path -LiteralPath $Fixture72).Path,'--fixture-300',(Resolve-Path -LiteralPath $Fixture300).Path)
}
$Output=[IO.Path]::GetFullPath($Output)
$Backup=(Resolve-Path -LiteralPath $Backup).Path
if($PublishedPrerender -and $PublishedControl){throw 'Choose a single control profile'}
if($NativeRoute -and ($MixedEdit -or $PublishedControl -or $PublishedPrerender)){throw 'Choose a single legacy rendering profile'}
$evidencePath=if($NativeEditorEdit){$Output.TrimEnd('\','/')+'-native-editor-edit'}elseif($NativeRoute){$Output.TrimEnd('\','/')+'-native-route'}elseif($MixedEdit){$Output.TrimEnd('\','/')+'-mixed-edit'}elseif($PublishedPrerender){$Output.TrimEnd('\','/')+'-published-prerender'}elseif($PublishedControl){$Output.TrimEnd('\','/')+'-published-control'}else{$Output}
if(Test-Path -LiteralPath $evidencePath){throw "Use a fresh evidence directory: $evidencePath"}
if($Version -notmatch '^\d+\.\d+\.\d+$' -or $Uxp -notmatch '^\d+\.\d+\.\d+$'){throw 'Invalid candidate versions'}
# Verify both snapshots before looking up Photoshop or taking resource leases.
$modeArgs=@()
if($Dpi){$modeArgs+=@('--dpi',[string]$Dpi)}
if($MixedEdit){$modeArgs+='--mixed-edit'}
if($NativeRoute){$modeArgs+='--native-route'}
if($NativeEditorEdit){$modeArgs+='--native-editor-edit'}
if($Sample){$modeArgs+=@('--sample',$Sample.ToLowerInvariant())}
if($PublishedPrerender){$modeArgs+='--published-prerender'}elseif($PublishedControl){$modeArgs+='--published-control'}
& $Python -B -X utf8 $driver @fixtureArgs @modeArgs
if($LASTEXITCODE -ne 0){throw 'Pinned fixture preflight failed'}
$owned=@(Get-Process -Name Photoshop)
if($owned.Count -ne 1){throw 'Require a single Photoshop process'}
$hostProcess=$owned[0]
$startTime=$hostProcess.StartTime.ToUniversalTime().Ticks
$hostId=$hostProcess.Id
$lease=$null
$watch=$null
$deadline=$null
$seen=New-Object 'System.Collections.Generic.HashSet[string]'
$token=[Guid]::NewGuid().ToString('N')
function Assert-Host {
    $hostProcess.Refresh()
    if($hostProcess.HasExited -or $hostProcess.StartTime.ToUniversalTime().Ticks -ne $startTime -or
        [IO.Path]::GetFileName($hostProcess.Path) -ine 'Photoshop.exe'){throw 'Photoshop process changed'}
}
function Resources {
    Assert-Host
    return @($hostProcess.ProcessorAffinity.ToInt64(),[int]$hostProcess.PriorityClass)
}
function End-Lease {
    if($script:lease){
        Assert-Host
        $current=Resources
        if($current[0] -eq $script:lease.low){$hostProcess.ProcessorAffinity=[IntPtr]$script:lease.mask}
        if($current[1] -eq 0x4000){$hostProcess.PriorityClass=$script:lease.priority}
        $check=Resources
        if($check[0] -ne $script:lease.mask -or $check[1] -ne $script:lease.priority){throw 'Resource settings changed outside this run; evidence retained'}
        $script:lease=$null
        if($script:watch){Stop-Job $script:watch;Remove-Job $script:watch;$script:watch=$null}
    }
}
# All COM and resource access stays in this STA. The child can request
# only a read-only document snapshot or the bounded resource operations.
$app=[Runtime.InteropServices.Marshal]::GetActiveObject('Photoshop.Application.170')
if($app.Version -ne '24.0.1'){throw 'Photoshop version mismatch'}
$arglist=@('-B','-X','utf8',$driver,'--live',
           '--version',$Version,'--uxp',$Uxp,'--backup-receipt',$Backup,'--output',$Output)
$arglist+=$fixtureArgs
$arglist+=$modeArgs
$quoted=foreach($value in $arglist){
    if($value.Contains('"') -or $value.EndsWith('\')){throw 'Unexpected command-line path'}
    '"'+$value+'"'
}
$info=New-Object Diagnostics.ProcessStartInfo
$info.FileName=$Python;$info.Arguments=$quoted -join ' ';$info.UseShellExecute=$false
$info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true;$info.CreateNoWindow=$true
$info.EnvironmentVariables['LIST_V1_OUTER_TOKEN']=$token
$info.EnvironmentVariables['LIST_V1_OUTER_PID']=[string]$hostId
$info.EnvironmentVariables['PYTHONIOENCODING']='utf-8'
$child=[Diagnostics.Process]::Start($info)
try{
    while($null -ne ($line=$child.StandardOutput.ReadLine())){
        $req=$line|ConvertFrom-Json
        if($req.token -cne $token -or $req.id -notmatch '^[a-f0-9]{32}$' -or !$seen.Add([string]$req.id) -or
            $req.pid -ne $hostId){throw 'Invalid or duplicate request from child'}
        $reply=@{id=$req.id;token=$token;ok=$false}
        try{
            Assert-Host
            switch($req.action){
                'resources' {
                    if($deadline -and [DateTime]::UtcNow -ge $deadline){throw 'Resource lease expired'}
                    $reply.data=@(Resources)
                }
                'snapshot' {
                    if($deadline -and [DateTime]::UtcNow -ge $deadline){throw 'Resource lease expired'}
                    $stamp=$app.DoJavaScript(@'
(function(){
    var d=app.activeDocument,s=stringIDToTypeID,r=new ActionReference();
    r.putEnumerated(s('historyState'),s('ordinal'),s('targetEnum'));
    return [d.id,d.activeLayer.id,d.saved,executeActionGet(r).getInteger(s('ID')),d.layers.length].join('|');
})()
'@)
                    $reply.data=@{documents=$app.Documents.Count;name=$app.ActiveDocument.Name;stamp=[string]$stamp;version=[string]$app.Version}
                }
                'low' {
                    if($lease){throw 'Low-resource lease already active'}
                    $prior=Resources
                    $bits=@(0..62|Where-Object {($prior[0] -band ([long]1 -shl $_)) -ne 0})
                    if($bits.Count -lt 2 -or $prior[1] -ne 32){throw 'Expected at least two processors with normal initial priority'}
                    $mask=([long]1 -shl $bits[-1]) -bor ([long]1 -shl $bits[-2])
                    $lease=@{mask=$prior[0];priority=$prior[1];low=$mask}
                    $deadline=[DateTime]::UtcNow.AddSeconds(600)
                    $watch=Start-Job -ArgumentList $hostId,$startTime,$mask,$prior[0],$prior[1],$PID -ScriptBlock {
                        param($processId,$ticks,$low,$oldMask,$oldPriority,$parentId)
                        $until=[DateTime]::UtcNow.AddSeconds(600)
                        while([DateTime]::UtcNow -lt $until -and (Get-Process -Id $parentId -ErrorAction SilentlyContinue)){Start-Sleep -Seconds 2}
                        $proc=Get-Process -Id $processId -ErrorAction SilentlyContinue
                        if($proc -and $proc.StartTime.ToUniversalTime().Ticks -eq $ticks -and $proc.ProcessName -ieq 'Photoshop'){
                            if($proc.ProcessorAffinity.ToInt64() -eq $low){$proc.ProcessorAffinity=[IntPtr]$oldMask}
                            if([int]$proc.PriorityClass -eq 0x4000){$proc.PriorityClass=$oldPriority}
                        }
                    }
                    $hostProcess.ProcessorAffinity=[IntPtr]$mask
                    $hostProcess.PriorityClass='BelowNormal'
                    $reply.data=@(Resources)
                }
                'restore' {End-Lease;$deadline=$null;$reply.data=@(Resources)}
                default {throw 'Unexpected outer operation'}
            }
            $reply.ok=$true
        }catch{$reply.error=$_.Exception.Message}
        # ASCII JSON avoids the Windows PowerShell 5.1 redirected pipe's ANSI encoding.
        $payload=$reply|ConvertTo-Json -Depth 5 -Compress
        $ascii=[regex]::Replace($payload,'[^\x00-\x7f]',{param($m)'\u'+([int][char]$m.Value).ToString('x4')})
        $child.StandardInput.WriteLine($ascii);$child.StandardInput.Flush()
    }
    $child.WaitForExit()
    $exitCode=$child.ExitCode
}finally{
    $child.StandardInput.Close()
    End-Lease
    $child.Dispose()
}
exit $exitCode
