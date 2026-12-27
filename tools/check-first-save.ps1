# Run only in the disposable CI profile with check-install.ps1's installed process.
$projects = Join-Path ([Environment]::GetFolderPath('UserProfile')) 'MaxStudio Projects'
$prefs = 'HKCU:\Software\MaxStudio\Recorder'
$blocked = (New-Item -ItemType Directory (Join-Path $ev 'readable-parent')).FullName
$testName = 'Проверка ' + [guid]::NewGuid().ToString('N')
$file = Join-Path $projects "$testName\$testName.maxstudio"

function Open-SaveDialog {
    [void][RecorderUi]::PostMessage($window,273,116,0)
    for($i=0;$i -lt 100;$i++){
        Start-Sleep -Milliseconds 50
        $dialog=[RecorderUi]::GetLastActivePopup($window)
        if($dialog -ne $window -and [RecorderUi]::GetDlgItem($dialog,363) -ne [IntPtr]::Zero){return $dialog}
    }
    throw 'First-save dialog missing'
}
function Field($id){[RecorderUi]::GetDlgItem($dialog,$id)}
function Value($id){[RecorderUi]::Text((Field $id))}
function Command($id){[void][RecorderUi]::Send($dialog,273,$id,(Field $id))}
if((Get-ItemProperty $prefs -Name ProjectParent -ErrorAction SilentlyContinue)){throw 'Clean project preference required'}
$dialog=Open-SaveDialog
try {
    if((Value 364) -ne $projects){throw "Unexpected first-save parent: $(Value 364)"}
    [void][RecorderUi]::Str((Field 363),12,0,$testName)
    if((Value 365) -ne $file){throw 'Default preview mismatch'}
    Command 1
    for($i=0;$i -lt 100 -and (Get-ItemProperty $prefs -ErrorAction SilentlyContinue).ProjectParent -ne $projects;$i++){Start-Sleep -Milliseconds 50}
    if(!(Test-Path -LiteralPath $file -PathType Leaf)){throw 'Default first save failed'}
} finally {if([RecorderUi]::GetLastActivePopup($window) -eq $dialog){Command 2}}

# A readable directory that denies creating children reproduces the application-visible refusal.
$acl=Get-Acl $blocked
$denyAcl=Get-Acl $blocked
$denyAcl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
    [Security.Principal.WindowsIdentity]::GetCurrent().User,'CreateDirectories','Deny'))
Set-Acl -LiteralPath $blocked -AclObject $denyAcl
try {
    [void][RecorderUi]::Send($window,273,119,0)
    $draft=(Get-ItemProperty $prefs).Draft
    $draftHash=(Get-FileHash -LiteralPath $draft).Hash
    Set-ItemProperty $prefs ProjectParent $blocked
    $dialog=Open-SaveDialog
    try {
        if((Value 364) -ne $blocked){throw 'Last chosen parent ignored'}
        $retryName="$testName повтор"
        [void][RecorderUi]::Str((Field 363),12,0,$retryName)
        Command 1
        $message=Value 366
        if($message -notlike '*Windows запретила запись*Локальная папка*'){throw "Wrong refusal: $message"}
        if((Get-ChildItem -LiteralPath $blocked -Force) -or (Get-FileHash -LiteralPath $draft).Hash -ne $draftHash){throw 'Failed save changed the draft or left a bundle'}
        Command 368
        $retryFile=Join-Path $projects "$retryName\$retryName.maxstudio"
        if((Value 363) -ne $retryName -or (Value 365) -ne $retryFile){throw 'Retry lost name or preview'}
        Command 1
        if(!(Test-Path -LiteralPath $retryFile -PathType Leaf)){throw 'Retry did not publish project'}
        if(((Get-Content -LiteralPath $draft -TotalCount 1) -split ' ')[2] -ne ((Get-Content -LiteralPath $retryFile -TotalCount 1) -split ' ')[2]){throw 'Retry changed project ID'}
    } finally {if([RecorderUi]::GetLastActivePopup($window) -eq $dialog){Command 2}}
} finally {Set-Acl -LiteralPath $blocked -AclObject $acl}
$result.firstSave='PASS: local default, remembered parent, denied write, unchanged draft, same-dialog local retry'
