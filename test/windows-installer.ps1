# Try the Windows package on a virtual disk, on a Windows computer.
# Usage: windows-installer.ps1 PACKAGE.zip ISO OUTPUT_FOLDER
# Run as administrator. Installs from the command line, copies the ISO, runs an
# update, checks the boot files, and opens the three programs to take pictures of the screen. The disk
# ends up as OUTPUT_FOLDER\stick.vhd: a plain disk image with 512 bytes at the end.
param([string]$Package, [string]$Iso, [string]$Out)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$Iso = (Resolve-Path $Iso).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid())
Expand-Archive $Package $work
$dir = (Get-ChildItem $work -Directory)[0].FullName
$vhd = Join-Path $Out 'stick.vhd'

function Invoke-Diskpart([string[]]$Lines) {
    $file = Join-Path $work 'diskpart.txt'
    $Lines | Set-Content -Encoding ascii $file
    diskpart /s $file
    if ($LASTEXITCODE) { throw "diskpart failed: $LASTEXITCODE" }
}

# Runs the check from the command line. The answer is 0 or 1 in cli_done.txt.
function Test-BootFiles([string]$Expected, [string]$Text) {
    $p = Start-Process .\LibreVentoy2Disk.exe -ArgumentList 'VTOYCLI', '/C', "/PhyDrive:$disk" -PassThru
    if (-not $p.WaitForExit(120000)) { $p.Kill(); throw 'LibreVentoy2Disk.exe /C did not finish' }
    $lines = Get-Content .\cli_log.txt | Where-Object { $_ -match 'check: |check result' }
    $lines | Write-Output
    if ((Get-Content -Raw .\cli_done.txt).Trim() -ne $Expected) { throw "the check of the boot files did not answer $Expected" }
    if ($Text -and -not ($lines -match $Text)) { throw "the check of the boot files did not say: $Text" }
}

# Changes byte 100, which is code in the boot sector, and changes it back the next time.
function Switch-BootByte {
    $f = [IO.File]::Open("\\.\PhysicalDrive$disk", 'Open', 'ReadWrite', 'ReadWrite')
    $sector = New-Object byte[] 512
    [void]$f.Read($sector, 0, 512)
    $sector[100] = $sector[100] -bxor 1
    [void]$f.Seek(0, 'Begin')
    $f.Write($sector, 0, 512)
    $f.Close()
}

function Save-Screen([string]$Name) {
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $bitmap = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    [System.Drawing.Graphics]::FromImage($bitmap).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bitmap.Save((Join-Path $Out "$Name.png"))
}

$before = (Get-Disk).Number
Invoke-Diskpart "create vdisk file=`"$vhd`" maximum=2048 type=fixed", 'attach vdisk'
Start-Sleep 5
$disk = (Get-Disk | Where-Object Number -NotIn $before).Number
if (@($disk).Count -ne 1) { throw 'the virtual disk was not found' }

Push-Location $dir
try {
    foreach ($action in '/I', '/U') {
        # Command line from the comment above VentoyCLIMain() in ventoy_cli.c.
        $p = Start-Process .\LibreVentoy2Disk.exe -ArgumentList 'VTOYCLI', $action, "/PhyDrive:$disk", '/NoUSBCheck' -PassThru
        if (-not $p.WaitForExit(300000)) { $p.Kill(); throw "LibreVentoy2Disk.exe $action did not finish" }
        # cli_done.txt has 0 for success.
        $done = (Get-Content -Raw .\cli_done.txt).Trim()
        Write-Output "LibreVentoy2Disk.exe ${action}: $done"
        if ($done -ne '0') { throw "LibreVentoy2Disk.exe $action failed" }
        if ($action -eq '/I') {
            Start-Sleep 5
            $letter = (Get-Partition -DiskNumber $disk -PartitionNumber 1).DriveLetter
            if (-not [char]::IsLetter($letter)) {
                Add-PartitionAccessPath -DiskNumber $disk -PartitionNumber 1 -AssignDriveLetter
                $letter = (Get-Partition -DiskNumber $disk -PartitionNumber 1).DriveLetter
            }
            Copy-Item $Iso "${letter}:\"
            $hash = (Get-FileHash $Iso).Hash
        }
    }
    $letter = (Get-Partition -DiskNumber $disk -PartitionNumber 1).DriveLetter
    if ((Get-FileHash "${letter}:\$(Split-Path -Leaf $Iso)").Hash -ne $hash) { throw 'the ISO changed during the update' }
    Get-Partition -DiskNumber $disk | Format-Table
    Test-BootFiles 0
    Switch-BootByte
    Test-BootFiles 1 'CHANGED: boot sector'
    Switch-BootByte
    Test-BootFiles 0
    foreach ($program in 'LibreVentoy2Disk', 'LibreVentoyPlugson', 'LibreVentoyVlnk') {
        $p = Start-Process ".\$program.exe" -PassThru
        Start-Sleep 8
        if ($p.HasExited) { throw "$program.exe closed at once, exit code $($p.ExitCode)" }
        Write-Output "$program.exe window: $($p.MainWindowTitle)"
        Save-Screen $program
        if ($program -eq 'LibreVentoy2Disk') {
            # Show all devices (the disk is not a USB one), then check the first
            # one. Numbers from Language.h. It only reads.
            Add-Type -Namespace Win -Name Api -MemberDefinition '[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);'
            [void][Win.Api]::PostMessage($p.MainWindowHandle, 0x111, [IntPtr]0xA006, [IntPtr]0)
            Start-Sleep 5
            [void][Win.Api]::PostMessage($p.MainWindowHandle, 0x111, [IntPtr]0xA009, [IntPtr]0)
            Start-Sleep 8
            Save-Screen 'CheckBootFiles'
        }
        Stop-Process $p
    }
    # The same window in other languages, with the disk from above.
    $names = (Get-Content -Raw -Encoding utf8 'ventoy\languages.json' | ConvertFrom-Json).name
    foreach ($language in 'Arabic', 'Hindi', 'Russian') {
        $name = $names | Where-Object { $_ -like "$language (*" }
        Set-Content 'LibreVentoy2Disk.ini' -Encoding unicode "[Ventoy]`r`nLanguage=$name`r`nPartStyle=0`r`nShowAllDevice=1"
        $p = Start-Process '.\LibreVentoy2Disk.exe' -PassThru
        Start-Sleep 8
        [void][Win.Api]::PostMessage($p.MainWindowHandle, 0x111, [IntPtr]0xA009, [IntPtr]0)
        Start-Sleep 6
        Save-Screen "CheckBootFiles-$language"
        Stop-Process $p
    }
} finally {
    Get-ChildItem $dir -Filter *.txt | Where-Object Name -Match '^(log|cli_)' | Copy-Item -Destination $Out
    Get-ChildItem $dir -Filter *.log | Copy-Item -Destination $Out
    Pop-Location
    Invoke-Diskpart "select vdisk file=`"$vhd`"", 'detach vdisk'
}
