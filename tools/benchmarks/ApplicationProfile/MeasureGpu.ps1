# Collect WDDM counters for the foreground fixture and separate system-wide GPU samples.
param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$Directory
)
$ErrorActionPreference = 'Stop'
$env:QT_QPA_PLATFORM = 'windows'
$env:QT_SCALE_FACTOR = '1'
$profilePath = Join-Path $Directory 'GpuWorkload.json'
$samplePath = Join-Path $Directory 'Gpu.json'
$monitor = Start-Job -ArgumentList $PID, (Split-Path $Executable -Leaf) -ScriptBlock {
    param($ParentId, $ImageName)
    $ErrorActionPreference = 'Stop'
    $nvidia = Get-Command nvidia-smi.exe -ErrorAction SilentlyContinue
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        $child = Get-CimInstance Win32_Process -Filter "ParentProcessId=$ParentId" |
            Where-Object Name -EQ $ImageName | Select-Object -First 1
        if (!$child) { Start-Sleep -Milliseconds 100 }
    } until ($child -or [DateTime]::UtcNow -gt $deadline)
    if (!$child) { throw 'No foreground fixture observed' }
    $probe = Get-Process -Id $child.ProcessId
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $filter = "Name LIKE 'pid[_]$($probe.Id)[_]%'"
    while (!$probe.HasExited) {
        $engines = Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter $filter
        $memory = Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory -Filter $filter
        if ($probe.HasExited) { break }
        $used = @{}
        foreach ($engine in $engines) {
            $type = ($engine.Name -split '_engtype_')[-1]
            $used[$type] = [long]$used[$type] + $engine.UtilizationPercentage
        }
        $adapter = @()
        if ($nvidia) {
            $adapter = @(& $nvidia.Source --query-gpu=utilization.gpu,utilization.memory,memory.used --format=csv,noheader,nounits |
                ConvertFrom-Csv -Header 'gpuPercent','memoryControllerPercent','usedMiB')
        }
        [ordered]@{
            elapsedMs = $timer.ElapsedMilliseconds
            engineInstances = @($engines | Where-Object { $_ }).Count
            enginePercentSum = $used
            memoryInstances = @($memory | Where-Object { $_ }).Count
            dedicatedBytes = ($memory | Measure-Object DedicatedUsage -Sum).Sum
            sharedBytes = ($memory | Measure-Object SharedUsage -Sum).Sum
            systemAdapters = $adapter
        } | ConvertTo-Json -Depth 4 -Compress
        Start-Sleep -Milliseconds 750
    }
}
try {
    & $Executable > $profilePath 2> (Join-Path $Directory 'Gpu.log')
    if ($LASTEXITCODE) { throw "Probe exited with $LASTEXITCODE" }
    $samples = @(Receive-Job $monitor -Wait)
    $workload = Get-Content $profilePath -Raw | ConvertFrom-Json
    if (!$samples.Count -or !$workload.stream[-1].paints) { throw 'Missing GPU samples or paints' }
    ('[' + ($samples -join ",`n") + ']') | Set-Content $samplePath -Encoding utf8
} finally {
    Remove-Job $monitor -Force
}
