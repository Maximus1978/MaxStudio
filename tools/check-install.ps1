param(
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Evidence,
    [string]$InputName, [string]$OutputName, [switch]$OpenWav, [switch]$CheckFirstSave
)
$ErrorActionPreference = 'Stop'
$msi = (Resolve-Path $Package).Path
New-Item -ItemType Directory -Path $Evidence -Force | Out-Null
$ev = (Resolve-Path $Evidence).Path
$program = Join-Path $env:LOCALAPPDATA 'Programs/MaxStudio/MaxStudio.exe'
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'MaxStudio.lnk'
if ((Test-Path $program) -or (Test-Path $link)) { throw 'Use a profile without an existing MaxStudio installation.' }
if ([bool]$InputName -ne [bool]$OutputName) { throw 'Specify both hardware endpoint names.' }

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class RecorderUi {
    public delegate bool EnumCallback(IntPtr hwnd, IntPtr param);
    [DllImport("user32")] static extern bool EnumWindows(EnumCallback callback, IntPtr param);
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out int pid);
    [DllImport("user32", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int capacity);
    [DllImport("user32")] public static extern IntPtr GetDlgItem(IntPtr parent, int id);
    [DllImport("user32")] public static extern bool IsWindowEnabled(IntPtr hwnd);
    [DllImport("user32", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr Send(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr Str(IntPtr hwnd, uint msg, IntPtr w, string l);
    [DllImport("user32", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    static extern IntPtr ReadText(IntPtr hwnd, uint msg, IntPtr w, StringBuilder l);
    public static IntPtr Window(int pid) {
        IntPtr found=IntPtr.Zero;
        EnumWindows(delegate(IntPtr h, IntPtr p) {
            int owner; GetWindowThreadProcessId(h,out owner);
            var s=new StringBuilder(128); GetWindowText(h,s,128);
            if(owner==pid && s.ToString().StartsWith("MaxStudio")) { found=h; return false; }
            return true;
        },IntPtr.Zero);
        return found;
    }
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr GetLastActivePopup(IntPtr h);
    public static string Text(IntPtr hwnd) {
        var s=new StringBuilder(4096); ReadText(hwnd,13,(IntPtr)s.Capacity,s); return s.ToString();
    }
}
"@
function Msi([string]$action,[string]$log) {
    $p = Start-Process msiexec.exe -ArgumentList "$action `"$msi`" /qn /norestart /l*v `"$ev/$log`"" -WindowStyle Hidden -PassThru -Wait
    if ($p.ExitCode -ne 0) { throw "msiexec $action failed: $($p.ExitCode); see $log" }
}
function Item([int]$id) { [RecorderUi]::GetDlgItem($window,$id) }
function Enabled([int]$id) { [RecorderUi]::IsWindowEnabled((Item $id)) }
function Click([int]$id) {
    if (!(Enabled $id)) { throw "Control $id disabled. $([RecorderUi]::Text((Item 112)))" }
    [void][RecorderUi]::Send((Item $id),245,0,0)
}
function Select-Endpoint([int]$id,[string]$name) {
    $combo = Item $id
    $idx = [RecorderUi]::Str($combo,344,-1,$name).ToInt32() # CB_FINDSTRINGEXACT
    if ($idx -lt 0) { throw "Endpoint not found: $name" }
    [void][RecorderUi]::Send($combo,334,$idx,0)
    [void][RecorderUi]::Send($window,273,(65536+$id),$combo)
}
$admin = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$result = [ordered]@{msiSha256=(Get-FileHash $msi).Hash; os=[Environment]::OSVersion.VersionString; architecture=$env:PROCESSOR_ARCHITECTURE; elevated=$admin}
Msi '/i' 'install.log'
try {
    if (!(Test-Path $program) -or !(Test-Path $link)) { throw 'Installed executable or Start shortcut missing' }
    $result.install = 'PASS'
    $exchange = Join-Path (Split-Path $program) 'MaxStudioExchange.exe'
    python "$PSScriptRoot/check-mia-exchange.py" $exchange "$ev/mia"
    if ($LASTEXITCODE) { throw 'Installed local exchange test failed' }
    $result.localExchange = 'PASS'
    $app = Start-Process $program -WindowStyle Hidden -PassThru
    try {
        $window = [IntPtr]::Zero
        $deadline = [DateTime]::UtcNow.AddSeconds(60)
        do {
            if ($app.HasExited) { throw "Studio exited during startup ($($app.ExitCode))" }
            Start-Sleep -Milliseconds 100
            $window = [RecorderUi]::Window($app.Id)
            if ($window -ne [IntPtr]::Zero -and (Item 108) -ne [IntPtr]::Zero) { break }
        } while ([DateTime]::UtcNow -lt $deadline)
        if ($window -eq [IntPtr]::Zero -or (Item 108) -eq [IntPtr]::Zero) { throw 'Recorder dialog missing' }
        # DialogBox creates controls before WM_INITDIALOG enumerates WASAPI devices.
        # Wait for the status set at the end of initialization before checking transport.
        for ($i=0; $i -lt 100 -and ![RecorderUi]::Text((Item 112)); $i++) {
            Start-Sleep -Milliseconds 100
        }
        if (![RecorderUi]::Text((Item 112))) { throw 'Recorder initialization timed out' }
        [void][RecorderUi]::Send($window,0,0,0)
        $result.windowTitle = [RecorderUi]::Text($window)
        $packageName = [IO.Path]::GetFileName($Package)
        if ($packageName -notmatch '^MaxStudio-(?<version>\d+\.\d+\.\d+)-(x64|ARM64)\.msi$') { throw "Unrecognized package filename: $packageName" }
        if (!$result.windowTitle.StartsWith("MaxStudio $($Matches.version) ") -or (Item 122) -eq [IntPtr]::Zero) { throw 'Installed version or timeline missing' }
        if ((Enabled 108) -or (Enabled 109)) { throw 'Record/Stop enabled before preparing a track' }
        $result.launch = 'PASS: native dialog, Record/Stop initially disabled'
        if ($CheckFirstSave) { . "$PSScriptRoot/check-first-save.ps1" }
        if ($InputName) {
            Click 233
            Select-Endpoint 103 $OutputName
            # Complete the same pre-creation source picker used by a musician.
            [void][RecorderUi]::PostMessage($window,273,115,(Item 115))
            $parent=$window
            for($i=0;$i -lt 80;$i++){
                Start-Sleep -Milliseconds 100
                $window=[RecorderUi]::GetLastActivePopup($parent)
                if($window -ne $parent -and (Item 353) -ne [IntPtr]::Zero){break}
            }
            if($window -eq $parent){throw 'New track dialog missing'}
            Select-Endpoint 353 $InputName
            [void][RecorderUi]::PostMessage($window,273,1,(Item 1))
            $window=$parent
            for($i=0;$i -lt 60 -and !(Enabled 108);$i++){Start-Sleep -Milliseconds 100}
            $result.captureFormat = [RecorderUi]::Text((Item 112))
            Click 108
            Start-Sleep -Milliseconds 4000 # three count-in clicks, followed by a performance
            $result.meter = [RecorderUi]::Text((Item 107))
            Click 109
            $wav = [RecorderUi]::Text((Item 113))
            if (!(Test-Path -LiteralPath $wav -PathType Leaf)) { throw 'Stop did not create WAV' }
            $result.wavBytes = (Get-Item -LiteralPath $wav).Length
            $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($wav))
            try {
                $reader.BaseStream.Position = 40
                $dataBytes = $reader.ReadUInt32()
                if ($dataBytes + 44 -ne $result.wavBytes -or $dataBytes -eq 0) { throw 'Incomplete PCM WAV' }
                $result.frames = $dataBytes / 4
                $peak = 0
                while ($reader.BaseStream.Position -lt $reader.BaseStream.Length) {
                    $peak = [Math]::Max($peak, [Math]::Abs([int]$reader.ReadInt16()))
                }
                $result.peakPCM16 = $peak
            } finally { $reader.Dispose() }
            Click 110
            $result.playbackFormat = [RecorderUi]::Text((Item 112))
            if (!(Enabled 109)) { throw 'Playback did not start' }
            for ($i=0; $i -lt 80 -and (Enabled 109); $i++) { Start-Sleep -Milliseconds 100 }
            if ((Enabled 109) -or !(Enabled 111)) { throw 'Playback did not finish' }
            $result.wavButton = 'enabled'
            if ($OpenWav) {
                Click 111
                $result.shellOpen = [RecorderUi]::Text((Item 112))
                if ($result.shellOpen -notlike 'Windows *') { throw 'WAV shell association failed' }
            }
            $result.physicalPlayback = 'WASAPI completed; listening check pending'
            if ([RecorderUi]::Text((Item 410)) -like '*несохран*') {
                [void][RecorderUi]::PostMessage($window,16,0,0)
                for($i=0;$i -lt 80;$i++){
                    Start-Sleep -Milliseconds 75
                    $prompt=[RecorderUi]::GetLastActivePopup($window)
                    $discard=[RecorderUi]::GetDlgItem($prompt,416)
                    if($discard -ne [IntPtr]::Zero){
                        [void][RecorderUi]::PostMessage($prompt,273,416,$discard)
                        break
                    }
                }
                if(!$app.WaitForExit(5000)){throw 'Test recording guard did not close'}
                $window=[IntPtr]::Zero
            }
        }
    } finally {
        if ($window -ne [IntPtr]::Zero) { [void][RecorderUi]::Send($window,16,0,0) }
        if (!$app.WaitForExit(10000)) { throw 'App did not exit after closing its window' }
    }
} finally {
    Msi '/x' 'uninstall.log'
    if ((Test-Path $program) -or (Test-Path $link) -or (Test-Path $exchange)) { throw 'Executable or shortcut remains after uninstall' }
    $result.uninstall = 'PASS'
    $result | ConvertTo-Json | Set-Content "$ev/install-check.json" -Encoding utf8
    $result | ConvertTo-Json
}
