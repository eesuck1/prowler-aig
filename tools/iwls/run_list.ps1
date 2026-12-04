param(
	[Parameter(Mandatory = $true)][string]$list,
	[Parameter(Mandatory = $true)][string]$name,
	[int]$small = 40
)

$root  = (Resolve-Path "$PSScriptRoot\..\..").Path
$build = Join-Path $root "build"
$out   = Join-Path $root "results\$name"
$sum   = Join-Path $out "summary.csv"

foreach ($exe in "evo_iwls_fan.exe", "evo_iwls_small.exe")
{
	if (-not (Test-Path (Join-Path $build $exe))) { throw "$exe is missing, run tools\iwls\build.ps1 first" }
}

New-Item -ItemType Directory -Force $out | Out-Null
Set-Location $root

$record = @{}
Get-Content "$root\external\iwls2022\submissions\nodes.txt" | Where-Object { $_ -match '^ex\d\d\s' } | ForEach-Object { $f = $_ -split '\s+'; $record[$f[0]] = [int]$f[8] }

if (-not (Test-Path $sum)) { "task,contest_best,ours_from_log,rounds,wall_s,exe" | Out-File -Encoding ascii $sum }

$tasks = @(Get-Content $list | ForEach-Object { $_.Trim() } | Where-Object { $_ -match '^ex\d\d$' })

foreach ($task in $tasks)
{
	$dir = Join-Path $out $task

	if (Test-Path (Join-Path $dir "done.txt"))
	{
		"${task}: already done, skipped"
		continue
	}

	New-Item -ItemType Directory -Force $dir | Out-Null

	$stale = @(Get-ChildItem "$root\assets\iwls_${task}_*" -ErrorAction SilentlyContinue)

	if ($stale.Count -gt 0)
	{
		New-Item -ItemType Directory -Force (Join-Path $dir "stale") | Out-Null
		$stale | Move-Item -Destination (Join-Path $dir "stale") -Force
	}

	$env:EE_TRUTH = "$root\external\iwls2022\benchmarks\$task.truth"
	$exe          = if ($record[$task] -le $small) { "evo_iwls_small.exe" } else { "evo_iwls_fan.exe" }
	$log          = Join-Path $dir "$task.txt"
	$start        = Get-Date

	"${task}: record $($record[$task]), $exe, started $($start.ToString('HH:mm'))"

	$p = Start-Process -FilePath (Join-Path $build $exe) -ArgumentList "auto", "best.lib" -Wait -PassThru -RedirectStandardOutput $log
	$wall = [int]((Get-Date) - $start).TotalSeconds

	$costs  = @(Select-String -Path $log -Pattern "^ROUND $task \d+ best (\d+) " | ForEach-Object { [int]$_.Matches[0].Groups[1].Value } | Where-Object { $_ -gt 0 })
	$best   = if ($costs.Count -gt 0) { ($costs | Measure-Object -Minimum).Minimum } else { "" }
	$rounds = @(Select-String -Path $log -Pattern "^ROUND $task ").Count

	Get-ChildItem "$root\assets\iwls_${task}_*" -ErrorAction SilentlyContinue | Move-Item -Destination $dir -Force
	Get-ChildItem "$root\assets\library\experiments\iwls_${task}*" -ErrorAction SilentlyContinue | Move-Item -Destination $dir -Force

	if (Test-Path "$root\assets\fanout_log2.csv") { Copy-Item "$root\assets\fanout_log2.csv" (Join-Path $out "fanout_log2.csv") -Force }

	"$task,$($record[$task]),$best,$rounds,$wall,$exe" | Out-File -Append -Encoding ascii $sum

	if ($rounds -gt 0)
	{
		"exit $($p.ExitCode), rounds $rounds, best $best, $wall s" | Out-File -Encoding ascii (Join-Path $dir "done.txt")
		"${task}: record $($record[$task]), ours $best (from log, not verified), $wall s"
	}
	else
	{
		"exit $($p.ExitCode), no round finished, $wall s" | Out-File -Encoding ascii (Join-Path $dir "failed.txt")
		"${task}: FAILED, no round finished (exit $($p.ExitCode)), see $log"
	}
}
