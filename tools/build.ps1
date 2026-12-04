param([ValidateSet('x64','ARM64')][string]$Architecture = 'x64')
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
function Run([string]$program, [string[]]$arguments) {
    & $program @arguments
    if ($LASTEXITCODE) { throw "$program exited $LASTEXITCODE" }
}
$tree = "build/$Architecture"
$dist = "dist/$Architecture"
New-Item -ItemType Directory -Force $tree,$dist | Out-Null
Run cmake @('-S','.','-B',$tree,'-G','Visual Studio 17 2022','-A',$Architecture)
Run cmake @('--build',$tree,'--config','Release','--parallel','1')
$zip = 'build/wix.zip'
if (!(Test-Path $zip)) {
    Invoke-WebRequest 'https://github.com/wixtoolset/wix3/releases/download/wix3141rtm/wix314-binaries.zip' -OutFile $zip -UseBasicParsing
}
if ((Get-FileHash $zip).Hash -ne '6AC824E1642D6F7277D0ED7EA09411A508F6116BA6FAE0AA5F2C7DAA2FF43D31') { throw 'WiX checksum mismatch' }
if (!(Test-Path 'build/wix/light.exe')) { Expand-Archive $zip build/wix -Force }
$payload = (Resolve-Path "$tree/Release").Path
Run build/wix/candle.exe @('-nologo','-arch',$Architecture.ToLowerInvariant(),"-dPayload=$payload",'-out',"$tree/MaxStudio.wixobj",'installer/MaxStudio.wxs')
$msi = "$dist/MaxStudio-0.4.0-$Architecture.msi"
Run build/wix/light.exe @('-nologo','-ext','WixUIExtension','-cultures:en-us','-sval','-spdb','-out',$msi,"$tree/MaxStudio.wixobj")
$hash = (Get-FileHash $msi).Hash.ToLowerInvariant()
"$hash  $(Split-Path $msi -Leaf)" | Set-Content "$msi.sha256" -Encoding Ascii
Get-Item $msi | Select-Object Name,Length
Write-Host "SHA-256 $hash"
