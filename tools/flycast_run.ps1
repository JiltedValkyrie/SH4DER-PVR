# Runs a Dreamcast test program in Flycast, hidden, with its printf lines saved to a log.
#
#   powershell -File tools/flycast_run.ps1 -Elf build/upload_dc_test.elf -Log J:\dev\kosmos-scratch\flycast\upload.log
#
# Flycast opens no window. The program's output (KallistiOS sends printf to the serial port
# when no dcload is present) is written to the log. The run ends when a line contains the
# end text (-Done, "done" by default), when Flycast exits, or after -Seconds; Flycast is then
# stopped. The exit code is 0 when the end text was seen, 1 otherwise.
#
# Needs a console-subsystem copy of flycast.exe (flycast-serial-*.exe beside it): the stock
# exe swaps its output for a new console window, so its output cannot be redirected.
# Screenshots through dcload (sh4der_netshot_files) do not work here: there is no /pc.

param(
    [Parameter(Mandatory = $true)] [string] $Elf,
    [Parameter(Mandatory = $true)] [string] $Log,
    [string] $Flycast = 'D:\Workspace-Claude\dc-homebrew\flycast',
    [string] $Done = 'done',
    [int] $Seconds = 120
)

$env:TEMP = 'J:\dev\kosmos-scratch\tmp'
$env:TMP = $env:TEMP

$exe = Get-ChildItem -Path $Flycast -Filter 'flycast-serial-*.exe' |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($null -eq $exe) {
    Write-Output "no flycast-serial-*.exe in $Flycast"
    exit 1
}

$elfPath = (Resolve-Path $Elf).Path
New-Item -ItemType Directory -Force -Path (Split-Path $Log) | Out-Null

$argList = @('-config', 'config:Debug.SerialConsoleEnabled=yes', $elfPath)
$proc = Start-Process -FilePath $exe.FullName -ArgumentList $argList `
    -WorkingDirectory $Flycast -WindowStyle Hidden `
    -RedirectStandardOutput $Log -RedirectStandardError "$Log.err" -PassThru

$seen = $false
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and -not $proc.HasExited) {
    Start-Sleep -Milliseconds 500
    if ((Test-Path $Log) -and (Select-String -Path $Log -SimpleMatch $Done -Quiet)) {
        $seen = $true
        break
    }
}

if (-not $proc.HasExited) {
    Start-Sleep -Milliseconds 500
    Stop-Process -Id $proc.Id -Force
}

if ($seen) {
    Write-Output "ended: '$Done' seen. Log: $Log"
    exit 0
}
Write-Output "ended without '$Done' (timeout $Seconds s or Flycast exited). Log: $Log"
exit 1
