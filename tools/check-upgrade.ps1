param([Parameter(Mandatory)][string]$Package,[Parameter(Mandatory)][string]$Evidence)
$ErrorActionPreference='Stop'
$msi=(Resolve-Path $Package).Path
$arch=if($msi.EndsWith('-ARM64.msi')){'ARM64'}else{'x64'}
$prior=(Resolve-Path "$PSScriptRoot/../docs/reports/stage07-final/MaxStudio-0.7.4-$arch.msi").Path
$expected=if($arch -eq 'ARM64'){'87424ACDC7BB88F3C5EEA0AB39B3492FEEC77364AC882EE648E233AAF990D568'}else{'CBC469AA981E8F4A30976EC7B62E5F8300BF7E1D91BD26618785C45E948E3440'}
if((Get-FileHash $prior).Hash -ne $expected){throw 'Baseline MSI checksum mismatch'}
$dir=(New-Item -ItemType Directory $Evidence -Force).FullName
$studio=Join-Path $env:LOCALAPPDATA Programs/MaxStudio
if(Test-Path "$studio/MaxStudio.exe"){throw 'Run lifecycle test in an empty profile'}
function InstallAction($op,$file,$log){
    $p=Start-Process msiexec.exe -ArgumentList "$op `"$file`" /qn /norestart /l*v `"$dir/$log.log`"" -WindowStyle Hidden -PassThru -Wait
    if($p.ExitCode){throw "$log failed ($($p.ExitCode))"}
}
function Render($file){
    & "$studio/MaxStudioExchange.exe" render $manifest "$dir/$file.wav"
    if($LASTEXITCODE){throw "Render $file failed"}
    (Get-FileHash "$dir/$file.wav").Hash
}
function Inventory($folder){
    (Get-ChildItem -LiteralPath $folder -File | Sort-Object Name | ForEach-Object { $_.Name+' '+(Get-FileHash -LiteralPath $_.FullName).Hash }) -join "\n"
}
function Products{
    $installer=New-Object -ComObject WindowsInstaller.Installer
    foreach($code in $installer.RelatedProducts('{BAC8CF2A-4D94-465D-8967-0237AF716B45}')){
        $installer.ProductInfo($code,'VersionString')
    }
}
$report=[ordered]@{previousMsi=$expected;candidateMsi=(Get-FileHash $msi).Hash;arch=$arch;os=[Environment]::OSVersion.VersionString}
$original=Join-Path $dir 'Проект 0.5.3'
Expand-Archive "$PSScriptRoot/../docs/reports/stage05a-r2/Evening-idea.zip" $original
$backup=Join-Path $dir backup
Copy-Item $original $backup -Recurse
$manifest=Join-Path $original 'Evening idea.maxstudio'
$initial=Inventory $backup
InstallAction '/i' $prior 'baseline'
$installed=$prior
try {
    if((@(Products) -join ',') -ne '0.7.4'){throw 'Baseline registration missing'}
    $report.before=Render 'before'
    InstallAction '/i' $msi 'upgrade'
    $installed=$msi
    $products=@(Products)
    if($products.Count -ne 1 -or $products[0] -ne '0.7.5'){throw "Unexpected upgrade registrations $products"}
    if((Inventory $original) -ne $initial){throw 'Install touched user project'}
    $report.upgrade='0.7.4 -> 0.7.5'
    $text=Get-Content -LiteralPath $manifest
    if($text[0] -notlike 'MAXSTUDIO 4 *'){throw 'Expected v4'}
    $track=$text[1].Split(' ')[0]
    $clip=$text[3].Split(' ')[0]
    & "$studio/MaxStudioExchange.exe" select $manifest $track $clip 0 44100
    if($LASTEXITCODE){throw 'Save v5 selection failed'}
    if((Get-Content -LiteralPath $manifest -TotalCount 1) -notlike 'MAXSTUDIO 5 *'){throw 'Expected v5'}
    $report.after=Render 'after'
    $dest=Join-Path $dir 'Перенесённая копия'
    Move-Item -LiteralPath $original -Destination $dest
    $manifest=Join-Path $dest 'Evening idea.maxstudio'
    $report.moved=Render 'moved'
    foreach($src in (Get-ChildItem $backup -File | Where-Object Extension -in '.mid','.wav')){
        if((Get-FileHash $src.FullName).Hash -ne (Get-FileHash (Join-Path $dest $src.Name)).Hash){throw 'Migrated media changed'}
    }
    Copy-Item $backup $original -Recurse
    if((Inventory $original) -ne $initial){throw 'Restored backup differs'}
    $manifest=Join-Path $original 'Evening idea.maxstudio'
    $report.restored=Render 'restored'
    if(@(@($report.before,$report.after,$report.moved,$report.restored) | Sort-Object -Unique).Count -ne 1){throw 'Migration/backup render mismatch'}
    $saved=Inventory $dest
} finally {InstallAction '/x' $installed 'uninstall'}
if ((Test-Path "$studio/MaxStudio.exe") -or (Test-Path "$studio/MaxStudioExchange.exe") -or @(Products).Count){throw 'Uninstall incomplete'}
if((Inventory $dest) -ne $saved -or (Inventory $original) -ne $initial){throw 'Uninstall changed project'}
$report.uninstallKeptProjects=$true
$report | ConvertTo-Json | Set-Content "$dir/upgrade.json" -Encoding utf8
