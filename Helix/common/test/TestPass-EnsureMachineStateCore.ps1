[CmdletBinding()]
param(
    # When set, runs targeted bounded recovery for a failing AppX package: kills TAEF host processes, fails if any
    # zombie host process survives Stop-Process -Force, stops orphaned TAEF ETW traces, and removes stale package
    # registration / orphaned ApplicationData folders for the package.
    [string]$RecoverAppxPackage = ""
)

function Stop-ProcessAndVerifyExit
{
    param(
        [Parameter(Mandatory = $true)]
        [object]$Process,

        [int]$WaitTimeoutMilliseconds = 5000,

        [int]$PollIntervalMilliseconds = 100
    )

    $procName = $Process.Name
    $procId = $Process.Id
    Write-Host "Found running proc: $procName - $procId"
    Write-Host "Killing Process"

    try
    {
        Stop-Process -Id $procId -Force -ErrorAction SilentlyContinue

        $deadline = [DateTime]::UtcNow.AddMilliseconds($WaitTimeoutMilliseconds)
        while ($true)
        {
            # Keep the Process handle open while polling so Windows cannot recycle $procId before we verify exit.
            $stillPresent = Get-Process -Id $procId -ErrorAction SilentlyContinue
            if (-not $stillPresent)
            {
                return $true
            }

            if ([DateTime]::UtcNow -ge $deadline)
            {
                Write-Host "Warning: Process $procName ($procId) is still present after Stop-Process -Force; it may be stuck terminating in the kernel and holding AppX package handles open."
                return $false
            }

            Start-Sleep -Milliseconds $PollIntervalMilliseconds
        }
    }
    finally
    {
        if ($Process -is [IDisposable])
        {
            try { $Process.Dispose() } catch { }
        }
    }
}

function Stop-OrphanedTaefEtwTraces
{
    # When te.exe is forcibly killed (for example by TaefHangWatchdog), its kernel ETW session stays active and causes
    # subsequent te.exe /enableEtwLogging launches to stall for ~6 minutes (0x800700B7 / 0x800705B4).
    param(
        [string[]]$TraceNames = @("TaefEnableEtwLoggingTrace_Kernel"),
        [string]$LogmanPath = "logman.exe"
    )

    $logman = Get-Command -Name $LogmanPath -ErrorAction SilentlyContinue
    if (-not $logman)
    {
        return
    }

    $prevErrorActionPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try
    {
        foreach ($traceName in $TraceNames)
        {
            $null = & $LogmanPath query $traceName -ets 2>&1
            if ($LASTEXITCODE -eq 0)
            {
                Write-Host "Found orphaned TAEF ETW trace '$traceName'; stopping it."
                $stopOutput = & $LogmanPath stop $traceName -ets 2>&1
                if ($LASTEXITCODE -ne 0)
                {
                    Write-Host "Warning: Failed to stop orphaned TAEF ETW trace '$traceName' (exit code $LASTEXITCODE): $($stopOutput -join ' ')"
                }
            }
        }
    }
    catch
    {
        Write-Host "Warning: Failed while checking orphaned TAEF ETW traces: $($_.Exception.Message)"
    }
    finally
    {
        $ErrorActionPreference = $prevErrorActionPreference
    }
}

function Remove-StaleAppxPackage
{
    param(
        [Parameter(Mandatory = $true)]
        [string]$PackageName,

        [string]$PackagesRoot = $(if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA "Packages" } else { "" })
    )

    if ($PackageName -notmatch '^[A-Za-z0-9._-]+$')
    {
        throw "Invalid AppX package name '$PackageName'."
    }

    $installed = @(Get-AppxPackage -Name $PackageName -ErrorAction Stop | Where-Object { $null -ne $_ })
    foreach ($pkg in $installed)
    {
        Write-Host "Removing stale AppX package '$($pkg.PackageFullName)'..."
        try
        {
            Remove-AppxPackage -Package $pkg.PackageFullName -ErrorAction Stop
            Write-Host "Removed stale AppX package '$($pkg.PackageFullName)'."
        }
        catch
        {
            $message = $_.Exception.Message
            $packageIsAbsent =
                ($message -match '0x80073CF1') -or
                (($message -match '0x80073D19') -and
                 ($message -match 'current user.*does not have.*installed'))
            if ($packageIsAbsent)
            {
                Write-Host "AppX package '$($pkg.PackageFullName)' is already absent for the current user."
            }
            else
            {
                throw
            }
        }
    }

    # Only clean leftover ApplicationData folders when no package with this name is registered.
    $remaining = @(Get-AppxPackage -Name $PackageName -ErrorAction Stop | Where-Object { $null -ne $_ })
    if (($remaining.Count -eq 0) -and $PackagesRoot -and (Test-Path -LiteralPath $PackagesRoot -PathType Container))
    {
        $leftoverDirs = @(Get-ChildItem -LiteralPath $PackagesRoot -Directory -Filter "${PackageName}_*" -ErrorAction SilentlyContinue | Where-Object { $null -ne $_ })
        foreach ($dir in $leftoverDirs)
        {
            Write-Host "Removing orphaned AppX ApplicationData folder '$($dir.FullName)'..."
            Remove-Item -LiteralPath $dir.FullName -Recurse -Force -ErrorAction Stop
        }
    }
}

if ($RecoverAppxPackage)
{
    Write-Host "TestPass-EnsureMachineStateCore.ps1 (AppX recovery for '$RecoverAppxPackage')"

    $recoveryHostProcesses = @(
        "te",
        "te.processhost",
        "taefhostapp",
        "TaefHostAppManaged")
    $stuckProcesses = @()
    foreach ($procName in $recoveryHostProcesses)
    {
        $procs = @(Get-Process -Name $procName -ErrorAction SilentlyContinue)
        foreach ($proc in $procs)
        {
            $procLabel = "$($proc.Name) ($($proc.Id))"
            if (-not (Stop-ProcessAndVerifyExit -Process $proc))
            {
                $stuckProcesses += $procLabel
            }
        }
    }

    Stop-OrphanedTaefEtwTraces

    if ($stuckProcesses.Count -gt 0)
    {
        throw "Zombie TAEF host process(es) remained present after Stop-Process -Force: $($stuckProcesses -join ', '). The process is likely stuck terminating in the kernel and holding AppX package handles open."
    }

    Remove-StaleAppxPackage -PackageName $RecoverAppxPackage
    return
}

﻿Write-Host "TestPass-EnsureMachineStateCore.ps1"

# List all processes to aid debugging:
Write-Host "(Skipping process listing to save time)"
#Write-Host "All processes running:"
#Get-Process | Format-Table -AutoSize

# Kill any instances of Windows Security Alert:
$windowTitleToMatch = "*Windows Security Alert*"
$procs = Get-Process | Where-Object {$_.MainWindowTitle -like $windowTitleToMatch}
foreach ($proc in $procs)
{
    Write-Host "Found process with '$windowTitleToMatch' title: $proc"
    $proc.Kill();
}

$windowTitleToMatch = "*Install a new build*"
$procs = Get-Process | Where-Object {$_.MainWindowTitle -like $windowTitleToMatch}
foreach ($proc in $procs)
{
    Write-Host "Found process with '$windowTitleToMatch' title: $proc"
    $proc.Kill();
}

# Minimize all windows:
$shell = New-Object -ComObject "Shell.Application"
$shell.minimizeall()

# Kill any running test processes
$testProcessNames = @(
    "te",
    "te.processhost",
    "dhandler", 
    "StartMenuExperienceHost",
    "TextInputHost",
    "ShellExperienceHost")
foreach($testProcessName in $testProcessNames)
{
    $procs = Get-Process -Name $testProcessName -ErrorAction SilentlyContinue
    foreach($proc in $procs) 
    { 
        [void](Stop-ProcessAndVerifyExit -Process $proc)
    }
}

Stop-OrphanedTaefEtwTraces

if(Test-Path TestPass-EnsureMachineState.ps1)
{
    & ./TestPass-EnsureMachineState.ps1
}
