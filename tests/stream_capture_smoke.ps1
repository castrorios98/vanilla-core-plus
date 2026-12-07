#requires -Version 5.1
param([string]$OutputRoot = $env:RUNNER_TEMP)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Assert($Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

$tool = Join-Path $PSScriptRoot '..\tools\Collect-Streaming.ps1'
$tool = (Resolve-Path -LiteralPath $tool).Path
$windowsPowerShell = Join-Path $PSHOME 'powershell.exe'
$root = Join-Path $OutputRoot ('stream-smoke-' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $root

function Start-Fixture {
    Start-Process -FilePath $windowsPowerShell -ArgumentList '-NoProfile -Command "Start-Sleep -Seconds 180"' -PassThru -WindowStyle Hidden
}

function Start-Capture([int]$FixturePid, [string]$Folder, [int]$Count) {
    $child = Start-Process -FilePath $windowsPowerShell -ArgumentList (
        "-NoProfile -File ""$tool"" -TargetPid $FixturePid -ProcessName powershell -Samples $Count -OutputRoot ""$Folder"""
    ) -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $Folder 'stdout.log') -RedirectStandardError (Join-Path $Folder 'stderr.log')
    $null = $child.Handle # Retain the native handle so ExitCode is available after exit.
    $child
}

function Wait-Capture($Collector, [string]$Folder) {
    $deadline = [DateTime]::UtcNow.AddSeconds(45)
    do {
        $session = Get-ChildItem -LiteralPath $Folder -Directory | Select-Object -First 1
        if ($session -and (Test-Path -LiteralPath (Join-Path $session.FullName 'markers\.active'))) {
            return $session.FullName
        }
        Start-Sleep -Milliseconds 150
    } while (-not $Collector.HasExited -and [DateTime]::UtcNow -lt $deadline)
    Get-Content -LiteralPath (Join-Path $Folder 'stderr.log')
    throw 'El capturador no inicio.'
}

function Stop-OwnedProcess($Process) {
    if ($null -ne $Process) {
        if (-not $Process.HasExited) { $Process.Kill(); $null = $Process.WaitForExit(5000) }
        $Process.Dispose()
    }
}

$fixture = $collector = $null
try {
    $fixture = Start-Fixture
    $collector = Start-Capture $fixture.Id $root 8
    $session = Wait-Capture $collector $root
    & $tool -Session $session -Mark Start -Label 'Fixture A'
    Start-Sleep -Milliseconds 300
    & $tool -Session $session -Mark End -Label 'Fixture A'
    Assert ($collector.WaitForExit(25000)) 'Timeout de la captura nominal.'
    Get-Content -LiteralPath (Join-Path $session 'summary.txt')
    if ($collector.ExitCode -ne 0) { Get-Content -LiteralPath (Join-Path $root 'stderr.log'); throw 'Captura nominal fallida.' }
    $rows = @(Import-Csv -LiteralPath (Join-Path $session 'samples.csv'))
    $events = @(Import-Csv -LiteralPath (Join-Path $session 'episodes.csv'))
    Assert ($rows.Count -eq 8) 'Cantidad incorrecta de muestras.'
    Assert ($events.Count -eq 2 -and $events[0].Event -eq 'Start' -and $events[1].Event -eq 'End') 'Marcas incorrectas.'
    Assert (@($rows | Where-Object TargetPid -ne $fixture.Id).Count -eq 0) 'PID cambiado en CSV.'
    Assert (@($rows | Where-Object ProcessCounterPid -eq $fixture.Id).Count -gt 0) 'Instancia de proceso no verificada.'
    Assert (@($rows | Where-Object RamAvailableMB).Count -gt 0) 'RAM no capturada.'
    Assert (@($rows | Where-Object CpuTotalPercent).Count -gt 0) 'CPU no capturada.'
    $rootVolume = [IO.Path]::GetPathRoot($fixture.Path).TrimEnd('\')
    $summary = Get-Content -LiteralPath (Join-Path $session 'summary.txt') -Raw
    Assert ($summary.Contains("Volumen: $rootVolume")) 'Volumen incorrecto.'
    Assert ($summary -match '(?m)^Instancia de disco: \d+ ') 'Disco fisico no resuelto.'
    Assert (@($rows | Where-Object DiskReadsPerSec).Count -gt 0) 'Actividad de disco no capturada.'
    if ($summary -match '(?m)^GpuAdapterDedicatedBytes \| 0 \|') {
        Assert (@($rows | Where-Object GpuAdapterDedicatedBytes).Count -eq 0) 'GPU ausente produjo datos.'
        Write-Output 'GPU sin muestra conservada como dato ausente.'
    }

    $rejected = $false
    try { & $tool -TargetPid $fixture.Id -ProcessName 'stream-wrong-name' -OutputRoot $root }
    catch { $rejected = $_.Exception.Message -match 'no corresponde' }
    Assert $rejected 'Se acepto un nombre incompatible con el PID.'
    $rejected = $false
    try { & $tool -Session $session -Mark Note -Label 'Too late' }
    catch { $rejected = $_.Exception.Message -match 'captura activa' }
    Assert $rejected 'Se acepto una marca con la captura cerrada.'

    $collector.Dispose()
    $collector = $null
    $partial = Join-Path $root 'partial'
    $null = New-Item -ItemType Directory -Path $partial
    $collector = Start-Capture $fixture.Id $partial 30
    $partialSession = Wait-Capture $collector $partial
    Start-Sleep -Seconds 3
    Stop-OwnedProcess $fixture
    $fixture = $null
    $replacement = Start-Fixture
    try {
        Assert ($collector.WaitForExit(20000)) 'El capturador no se detuvo al perder el proceso.'
        Assert ($collector.ExitCode -ne 0) 'La salida anticipada se reporto como completa.'
        $partialReport = Get-Content -LiteralPath (Join-Path $partialSession 'summary.txt') -Raw
        Assert ($partialReport -match 'identidad perdida') 'No se registro la perdida de identidad.'
        $partialRows = @(Import-Csv -LiteralPath (Join-Path $partialSession 'samples.csv'))
        Assert ($partialRows.Count -gt 0 -and $partialRows.Count -lt 30) 'No se conservaron muestras parciales.'
        Assert (@($partialRows | Where-Object TargetPid -eq $replacement.Id).Count -eq 0) 'Se mezclaron procesos.'
    } finally { Stop-OwnedProcess $replacement }
    Write-Output 'CORE-STREAM-002: nominal, episodio, PID incompatible, marca tardia y salida/reemplazo verificados.'
} finally {
    Stop-OwnedProcess $collector
    Stop-OwnedProcess $fixture
}
