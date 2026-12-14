# Runs a command in an MSYS2 bash, hidden, with its output saved to a log.
#
#   powershell -File tools/msys_run.ps1 -Dir J:\dev\kosmos-scratch\wt\E -Log J:\dev\kosmos-scratch\wt\E.log -Cmd "make test"
#
# MSYS2's bash started straight from PowerShell opens a console window of its own, and the
# MSYS2 tools misbehave when started from Git's bash (two MSYS runtimes in one process tree).
# This script starts it hidden, with stdout and stderr in the log, waits for it, and exits
# with the command's exit code. TEMP and TMP point at J:.
#
# For a Dreamcast build, put the KallistiOS environment in -Cmd, for example
#   -Cmd "source /opt/toolchains/dc/kos/environ.sh && make dc demo"

param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [Parameter(Mandatory = $true)] [string] $Log,
    [Parameter(Mandatory = $true)] [string] $Cmd,
    [string] $Msystem = 'MINGW64'
)

$env:TEMP = 'J:\dev\kosmos-scratch\tmp'
$env:TMP = $env:TEMP
New-Item -ItemType Directory -Force -Path $env:TEMP, (Split-Path $Log) | Out-Null

$unixDir = (& 'C:\msys64\usr\bin\cygpath.exe' -u $Dir)
$script = "export MSYSTEM=$Msystem TMPDIR=/j/dev/kosmos-scratch/tmp; " +
          "cd '$unixDir' && $Cmd"
$argList = @('-lc', '"' + $script.Replace('"', '\"') + '"')

$proc = Start-Process -FilePath 'C:\msys64\usr\bin\bash.exe' -ArgumentList $argList `
    -WindowStyle Hidden -RedirectStandardOutput $Log -RedirectStandardError "$Log.err" `
    -PassThru -Wait

Write-Output "rc=$($proc.ExitCode). Log: $Log (stderr: $Log.err)"
exit $proc.ExitCode
