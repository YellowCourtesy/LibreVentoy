# Try the Windows package on a virtual disk, on a Windows computer.
# Usage: windows-installer.ps1 PACKAGE.zip ISO OUTPUT_FOLDER
# Run as administrator. Installs from the command line, copies the ISO, runs an
# update, and opens the three programs to take pictures of the screen. The disk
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
    foreach ($program in 'LibreVentoy2Disk', 'LibreVentoyPlugson', 'LibreVentoyVlnk') {
        $p = Start-Process ".\$program.exe" -PassThru
        Start-Sleep 8
        if ($p.HasExited) { throw "$program.exe closed at once, exit code $($p.ExitCode)" }
        Write-Output "$program.exe window: $($p.MainWindowTitle)"
        Save-Screen $program
        Stop-Process $p
    }
} finally {
    Get-ChildItem $dir -Filter *.txt | Where-Object Name -Match '^(log|cli_)' | Copy-Item -Destination $Out
    Get-ChildItem $dir -Filter *.log | Copy-Item -Destination $Out
    Pop-Location
    Invoke-Diskpart "select vdisk file=`"$vhd`"", 'detach vdisk'
}
