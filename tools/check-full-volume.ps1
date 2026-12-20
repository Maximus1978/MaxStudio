param([Parameter(Mandatory)][string]$Executable,[Parameter(Mandatory)][string]$Evidence)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true'){throw 'This test creates a disposable virtual disk on a hosted runner'}
$cli=(Resolve-Path $Executable).Path
$dir=(New-Item -ItemType Directory $Evidence -Force).FullName
$image=Join-Path $dir 'MaxStudio-test.vhd'
if(Test-Path $image){throw 'Use a new evidence directory'}
$drive=90..82 | ForEach-Object {[char]$_} | Where-Object {!(Test-Path ("{0}:\" -f $_))} | Select-Object -First 1
if(!$drive){throw 'No free drive letter'}
function Diskpart($lines){
    $lines | Set-Content "$dir/diskpart.txt" -Encoding ascii
    diskpart.exe /s "$dir/diskpart.txt"
    if($LASTEXITCODE){throw 'Diskpart failed'}
}
try {
    Diskpart @("create vdisk file=`"$image`" maximum=64 type=expandable","select vdisk file=`"$image`"",'attach vdisk','create partition primary','format fs=ntfs label=MAXSTUDIO07 quick',"assign letter=$drive")
    $disk=Get-DiskImage -ImagePath $image | Get-Disk
    $volume=$disk | Get-Partition | Get-Volume | Where-Object DriveLetter -eq $drive
    if(!$volume -or $volume.FileSystemLabel -ne 'MAXSTUDIO07' -or $volume.Size -gt 64MB){throw 'Unexpected scratch volume'}
    $root="$($drive):\"
    Expand-Archive "$PSScriptRoot/../docs/reports/stage06/Fragment-exchange.zip" (Join-Path $root sample)
    $project=Join-Path $root 'sample/Demo/Fragment.maxstudio'
    $folder=Split-Path $project
    $bytes=(Get-FileHash $project).Hash
    $source=Get-ChildItem $folder -Filter '*.wav'
    $dry=(Get-FileHash $source.FullName).Hash
    $filler=Join-Path $root space.bin
    $stream=[IO.File]::Open($filler,'CreateNew','Write','None')
    try {
        $buffer=New-Object byte[] 65536
        for($i=0;$i -lt 1100;$i++){try{$stream.Write($buffer,0,$buffer.Length)}catch [IO.IOException]{break}}
        $stream.Flush()
    } finally {$stream.Dispose()}
    $free=[IO.DriveInfo]::new($root).AvailableFreeSpace
    if($free -gt 65536){throw "Volume still has $free bytes"}
    $result=& $cli apply $project (Join-Path $root 'sample/response') 2>&1
    $exit=$LASTEXITCODE
    if(!$exit -or (Get-FileHash $project).Hash -ne $bytes -or (Get-FileHash $source.FullName).Hash -ne $dry -or @(Get-ChildItem $folder -Filter '*.wav').Count -ne 1){throw 'Failed transaction changed project'}
    Remove-Item -LiteralPath $filler
    & $cli apply $project (Join-Path $root 'sample/response')
    if($LASTEXITCODE){throw 'Retry failed'}
    & $cli render $project "$dir/recovered.wav"
    if($LASTEXITCODE -or (Get-FileHash "$dir/recovered.wav").Hash -ne 'b70b710e968881578c00c4c5ff9d2affd92c1623b9676af338a8170694c18699'){throw 'Recovery render mismatch'}
    [ordered]@{virtualVolumeBytes=$volume.Size;availableBytes=$free;exitCode=$exit;error=("$result");unchangedManifest=$bytes;unchangedSource=$dry;retryRender=(Get-FileHash "$dir/recovered.wav").Hash} | ConvertTo-Json | Set-Content "$dir/full-volume.json"
} finally {
    if(Test-Path $image){Diskpart @("select vdisk file=`"$image`"",'detach vdisk')}
}
