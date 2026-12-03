#requires -Version 5.1
[CmdletBinding(DefaultParameterSetName='Capture')]
param(
    [Parameter(ParameterSetName='Capture')][string]$ProcessName = 'gta_sa',
    [Parameter(ParameterSetName='Capture')][ValidateRange(1,2147483647)][int]$TargetPid,
    [Parameter(ParameterSetName='Capture')][string]$OutputRoot = (Get-Location).Path,
    [Parameter(ParameterSetName='Capture')][ValidateRange(2,900)][int]$Samples = 90,
    [Parameter(ParameterSetName='Capture')][ValidateRange(1,10)][int]$IntervalSeconds = 1,
    [Parameter(Mandatory,ParameterSetName='Mark')][ValidateSet('Start','End','Note')][string]$Mark,
    [Parameter(Mandatory,ParameterSetName='Mark')][string]$Session,
    [Parameter(Mandatory,ParameterSetName='Mark')]
    [ValidateLength(1,80)][ValidatePattern('^[\p{L}\p{N}][\p{L}\p{N} ._/-]*$')][string]$Label
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ($PSCmdlet.ParameterSetName -eq 'Mark') {
    $utc = [DateTime]::UtcNow.ToString('o')
    $markers = Join-Path (Get-Item -LiteralPath $Session).FullName 'markers'
    if (-not (Test-Path -LiteralPath (Join-Path $markers '.active') -PathType Leaf)) {
        throw 'No hay una captura activa en ese directorio.'
    }
    $file = Join-Path $markers ([guid]::NewGuid().ToString())
    [pscustomobject]@{Utc=$utc; Event=$Mark; Label=$Label} |
        Export-Csv -LiteralPath "$file.tmp" -Encoding UTF8 -NoTypeInformation
    Move-Item -LiteralPath "$file.tmp" -Destination "$file.csv"
    return
}

function Get-TitleTable([string]$Language) {
    $result = @{}
    $data = [Microsoft.Win32.Registry]::PerformanceData.GetValue("Counter $Language")
    for ($i = 2; $null -ne $data -and $i + 1 -lt $data.Length; $i += 2) {
        $result[$data[$i]] = $data[$i + 1]
    }
    $result
}

function Get-PlainPath([string]$Path) {
    # A junction or folder mount may change the actual disk behind the drive letter.
    $item = Get-Item -LiteralPath $Path
    $fullName = $item.FullName
    while ($null -ne $item) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { return }
        if ($item -is [IO.DirectoryInfo]) { $item = $item.Parent }
        else { $item = $item.Directory }
    }
    $fullName
}

function Test-Identity {
    try {
        $target.Refresh()
        -not $target.HasExited -and $target.StartTime.ToUniversalTime().Ticks -eq $started.Ticks
    } catch { $false }
}

function Get-Value($Sample) {
    $number = $Sample.CookedValue
    if ($Sample.Status -in 0,1 -and $number -ge 0 -and -not [double]::IsInfinity($number)) {
        [double]$number
    }
}

if ($TargetPid) {
    $target = Get-Process -Id $TargetPid
    if ($PSBoundParameters.ContainsKey('ProcessName') -and $target.ProcessName -ne $ProcessName) {
        $target.Dispose()
        throw 'El PID no corresponde al nombre indicado.'
    }
} else {
    $found = @(Get-Process -Name $ProcessName -ErrorAction SilentlyContinue | Where-Object ProcessName -eq $ProcessName)
    if ($found.Count -ne 1) { throw 'Se requiere un proceso existente y unico. Use -TargetPid si hay varios.' }
    $target = $found[0]
}

try {
    $started = $target.StartTime.ToUniversalTime()
    $image = $target.Path
    if (-not $image -or -not (Test-Identity)) { throw 'No se pudo verificar el proceso y su ruta.' }
    $root = Get-PlainPath $OutputRoot
    if (-not $root -or -not [IO.Directory]::Exists($root)) { throw 'OutputRoot debe ser una carpeta existente sin enlaces.' }
    $imageDir = [IO.Path]::GetDirectoryName($image).TrimEnd('\') + '\'
    if (($root.TrimEnd('\') + '\').StartsWith($imageDir, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Use una carpeta de salida fuera del directorio del ejecutable.'
    }
    $plainImage = Get-PlainPath $image
    $volume = if ($plainImage -match '^([A-Za-z]:)\\') { $Matches[1] }
    $metrics = [ordered]@{
        DiskReadMs='PhysicalDisk|Avg. Disk sec/Read'
        DiskReadQueue='PhysicalDisk|Avg. Disk Read Queue Length'
        DiskReadsPerSec='PhysicalDisk|Disk Reads/sec'
        DiskReadBytesPerSec='PhysicalDisk|Disk Read Bytes/sec'
        CpuTotalPercent='Processor|% Processor Time'
        RamAvailableMB='Memory|Available MBytes'
        CommitBytes='Memory|Committed Bytes'
        CommitLimitBytes='Memory|Commit Limit'
        PageReadsPerSec='Memory|Page Reads/sec'
        ProcessCounterPid='Process V2|ID Process'
        ProcessCpuPercent='Process V2|% Processor Time'
        ProcessPrivateBytes='Process V2|Private Bytes'
        ProcessReadBytesPerSec='Process V2|IO Read Bytes/sec'
        GpuAdapterDedicatedBytes='GPU Adapter Memory|Dedicated Usage'
        GpuAdapterSharedBytes='GPU Adapter Memory|Shared Usage'
    }

    $english = @{}
    try { $english = Get-TitleTable '009' } catch { }
    $languages = foreach ($culture in @((Get-UICulture), [Globalization.CultureInfo]::InstalledUICulture, (Get-Culture))) {
        '{0:x3}' -f $culture.LCID
        '{0:x3}' -f ($culture.LCID -band 0x3ff)
    }
    $tables = @(foreach ($language in ($languages | Sort-Object -Unique)) {
        try { Get-TitleTable $language } catch { }
    })
    $names = @{}
    $wanted = @('Process') + @($metrics.Values | ForEach-Object { $_ -split '\|' })
    foreach ($name in ($wanted | Sort-Object -Unique)) { $names[$name] = @($name) }
    foreach ($index in $english.Keys) {
        $name = $english[$index]
        if (-not $names.ContainsKey($name)) { continue }
        foreach ($table in $tables) {
            if ($table.ContainsKey($index) -and $names[$name] -notcontains $table[$index]) {
                $names[$name] += $table[$index]
            }
        }
    }

    $setNames = @('Process') + @($metrics.Values | ForEach-Object { ($_ -split '\|')[0] })
    $lookup = @($setNames | Sort-Object -Unique | ForEach-Object { $names[$_] } | Sort-Object -Unique)
    $sets = @{}
    Get-Counter -ListSet $lookup -ErrorAction SilentlyContinue |
        ForEach-Object { $sets[$_.CounterSetName] = $_ }

    function Find-Paths([string]$Set, [string]$Counter) {
        foreach ($setName in $names[$Set]) {
            if (-not $sets.ContainsKey($setName)) { continue }
            $info = $sets[$setName]
            $paths = if ($Set -in 'Process', 'Process V2', 'Memory') { $info.Paths } else { $info.PathsWithInstances }
            foreach ($path in $paths) {
                if (-not $path) { continue }
                $lastSlash = $path.LastIndexOf('\')
                if ($names[$Counter] -contains $path.Substring($lastSlash + 1)) {
                    $instance = if ($path.Substring(0, $lastSlash) -match '\((.*)\)$') { $Matches[1] } else { '' }
                    [pscustomobject]@{ Path=$path; Instance=$instance }
                }
            }
        }
    }

    $disk = $null
    if ($volume) {
        $disks = @(Find-Paths 'PhysicalDisk' 'Disk Reads/sec' |
            Where-Object { $_.Instance -match '^\d+(?:\s|$)' -and ($_.Instance -split '\s+') -contains $volume } |
            Select-Object -ExpandProperty Instance -Unique)
        if ($disks.Count -eq 1) { $disk = $disks[0] }
    }

    $processSet = $null
    $processInstance = $null
    $processPrefix = $null
    foreach ($candidateSet in 'Process V2', 'Process') {
        $pidPaths = @(Find-Paths $candidateSet 'ID Process' |
            ForEach-Object { $_.Path.Replace('(*)', "($($target.ProcessName)*)") })
        if (-not $pidPaths.Count) { continue }
        $hits = @(Get-Counter -Counter $pidPaths -ErrorAction SilentlyContinue | ForEach-Object CounterSamples |
            Where-Object { (Get-Value $_) -eq $target.Id })
        if ($hits.Count -eq 1) {
            $processSet = $candidateSet
            $pidPath = $hits[0].Path -replace '^\\\\[^\\]+', ''
            $processPrefix = $pidPath.Substring(0, $pidPath.LastIndexOf('\'))
            $processInstance = $processPrefix.Substring($processPrefix.IndexOf('(') + 1).TrimEnd(')')
            break
        }
    }

    $selected = @{}
    foreach ($key in $metrics.Keys) {
        $set, $counter = $metrics[$key] -split '\|'
        if ($set -eq 'Process V2') {
            if (-not $processPrefix) { continue }
            $set = $processSet
        }
        $paths = @(Find-Paths $set $counter)
        switch ($set) {
            'PhysicalDisk' { $paths = @($paths | Where-Object Instance -eq $disk) }
            'Processor' { $paths = @($paths | Where-Object Instance -eq '_Total') }
            'GPU Adapter Memory' { $paths = @($paths | Where-Object { $_.Instance -and $_.Instance -ne '_Total' }) }
            { $_ -in 'Process', 'Process V2' } {
                $paths = @(foreach ($path in $paths) {
                    $lastSlash = $path.Path.LastIndexOf('\')
                    if ($path.Path.Substring(0, $lastSlash) -ieq ($processPrefix -replace '\(.*\)$', '(*)')) {
                        [pscustomobject]@{ Path=$processPrefix + $path.Path.Substring($lastSlash) }
                    }
                })
            }
        }
        $unique = @($paths | Select-Object -ExpandProperty Path -Unique)
        if ($unique.Count -eq 1 -or ($set -eq 'GPU Adapter Memory' -and $unique.Count -gt 1 -and $unique.Count -le 8)) {
            $selected[$key] = $unique
        }
    }
    if (-not (Test-Identity)) { throw 'Se perdio el proceso durante el descubrimiento.' }

    $capture = Join-Path $root ('core-stream-{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), [guid]::NewGuid().ToString('N').Substring(0,8))
    $markers = Join-Path $capture 'markers'
    $null = New-Item -ItemType Directory -Path $capture
    $null = New-Item -ItemType Directory -Path $markers
    $active = Join-Path $markers '.active'
    $null = New-Item -ItemType File -Path $active
    Write-Host "Sesion: $capture"
    Write-Host 'Use -Mark Start/End/Note desde otra consola.'
    $columns = [ordered]@{Utc=''; TargetPid=''; TargetStartUtc=''}
    foreach ($key in $metrics.Keys) { $columns[$key] = $null }
    $paths = @($selected.Values | ForEach-Object { $_ } | Sort-Object -Unique)
    $rows = [Collections.Generic.List[object]]::new()
    $result = 'interrumpida'
    $failure = $null
    $counterErrors = @()
    $observer = Get-Process -Id $PID
    $cpuStart = $observer.TotalProcessorTime
    $captureStart = [DateTime]::UtcNow

    try {
        if ($paths.Count -eq 0) { throw 'No se encontraron contadores utilizables.' }
        $query = @{Counter=$paths; SampleInterval=$IntervalSeconds; MaxSamples=$Samples}
        Get-Counter @query -ErrorAction SilentlyContinue -ErrorVariable +counterErrors | ForEach-Object {
            if (-not (Test-Identity)) {
                $result = 'identidad perdida; iniciar otra sesion para el nuevo PID'
                throw [OperationCanceledException]::new($result)
            }
            $values = @{}
            foreach ($sample in $_.CounterSamples) {
                $key = $sample.Path -replace '^\\\\[^\\]+', ''
                $value = Get-Value $sample
                if ($null -ne $value) { $values[$key] = $value }
            }
            $row = [ordered]@{Utc=$_.Timestamp.ToUniversalTime().ToString('o'); TargetPid=$target.Id; TargetStartUtc=$started.ToString('o')}
            foreach ($key in $metrics.Keys) {
                $row[$key] = $null
                if (-not $selected.ContainsKey($key)) { continue }
                $sum = 0.0
                foreach ($path in $selected[$key]) {
                    if (-not $values.ContainsKey($path)) { $sum = $null; break }
                    $sum += $values[$path]
                }
                $row[$key] = $sum
            }
            if ($row.ProcessCounterPid -ne $target.Id) {
                foreach ($key in $metrics.Keys -like 'Process*') { $row[$key] = $null }
            }
            $row.DiskReadMs = if ($row.DiskReadsPerSec -gt 0 -and $null -ne $row.DiskReadMs) { $row.DiskReadMs * 1000 }
            $rows.Add([pscustomobject]$row)
        }
        $result = if ($rows.Count -eq $Samples) { 'completa' } else { 'parcial' }
    } catch {
        $failure = $_.Exception.Message
        if ($result -eq 'interrumpida') { $result = 'error de captura' }
    } finally {
        $ended = [DateTime]::UtcNow
        $observer.Refresh()
        $cpuMs = [math]::Round(($observer.TotalProcessorTime - $cpuStart).TotalMilliseconds)
        $observer.Dispose()
        Remove-Item -LiteralPath $active
        $file = Join-Path $capture 'samples.csv'
        if ($rows.Count) { $rows | Export-Csv -LiteralPath $file -NoTypeInformation -Encoding UTF8 }
        else { ([pscustomobject]$columns | ConvertTo-Csv -NoTypeInformation)[0] | Set-Content -LiteralPath $file -Encoding UTF8 }
        $events = @(Get-ChildItem -LiteralPath $markers -Filter '*.csv' |
            ForEach-Object { Import-Csv -LiteralPath $_.FullName } | Sort-Object Utc)
        $file = Join-Path $capture 'episodes.csv'
        if ($events.Count) { $events | Export-Csv -LiteralPath $file -NoTypeInformation -Encoding UTF8 }
        else { '"Utc","Event","Label"' | Set-Content -LiteralPath $file -Encoding UTF8 }
        $report = @(
            'CORE-STREAM-002', "Estado: $result", "PID: $($target.Id)", "Inicio del proceso UTC: $($started.ToString('o'))",
            "Volumen: $volume", "Instancia de disco: $disk", "Instancia de proceso: $processInstance",
            "Captura UTC: $($captureStart.ToString('o')) / $($ended.ToString('o'))",
            "Muestras: $($rows.Count)/$Samples (intervalo nominal: $IntervalSeconds s)", "Marcas: $($events.Count)",
            "CPU del observador durante captura: $cpuMs ms (excluye preparacion y exportacion)",
            "Incidencias PDH: $($counterErrors.Count)", "Detalle: $failure",
            '', 'Metrica | muestras validas | promedio | maximo | rutas PDH'
        )
        foreach ($key in $metrics.Keys) {
            $valid = @($rows | ForEach-Object { $_.$key } | Where-Object { $null -ne $_ })
            $average = $max = ''
            if ($valid.Count) {
                $stats = $valid | Measure-Object -Average -Maximum
                $average = $stats.Average
                $max = $stats.Maximum
            }
            $pathsUsed = if ($selected.ContainsKey($key)) { $selected[$key] -join '; ' } else { 'no disponible' }
            $report += "$key | $($valid.Count) | $average | $max | $pathsUsed"
        }
        $report += '', 'GPU: suma de adaptadores seleccionados, sistema completo. Celda vacia: dato ausente.',
            'PDH no mide tiempos de fotograma, lectura por archivo ni el estado interno del streaming.'
        $report | Set-Content -LiteralPath (Join-Path $capture 'summary.txt') -Encoding UTF8
    }
    if ($result -ne 'completa') { throw "Captura $result. Consulte summary.txt." }
} finally { $target.Dispose() }
