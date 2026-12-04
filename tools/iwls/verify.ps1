param(
	[Parameter(Mandatory = $true)][string]$name,
	[string]$abc = "yosys-abc"
)

$root  = (Resolve-Path "$PSScriptRoot\..\..").Path
$out   = Join-Path $root "results\$name"
$check = Join-Path $out "verified.csv"
$export = Join-Path $root "build\iwls_export.exe"

if (-not (Test-Path $export)) { throw "iwls_export.exe is missing, run tools\iwls\build.ps1 first" }

$record = @{}
Get-Content "$root\external\iwls2022\submissions\nodes.txt" | Where-Object { $_ -match '^ex\d\d\s' } | ForEach-Object { $f = $_ -split '\s+'; $record[$f[0]] = [int]$f[8] }

"task,contest_best,ours,verdict,aig" | Out-File -Encoding ascii $check

foreach ($dir in Get-ChildItem $out -Directory | Where-Object { $_.Name -match '^ex\d\d$' } | Sort-Object Name)
{
	$task  = $dir.Name
	$truth = "$root\external\iwls2022\benchmarks\$task.truth"
	$best  = $null
	$cost  = [int]::MaxValue

	foreach ($f in Get-ChildItem "$($dir.FullName)\iwls_${task}_round_*_flat.bin")
	{
		$line = & $export $truth "$root\assets\library\wires.lib" $f.FullName

		if ($line -match "correct 1, cost (\d+), flat 1" -and [int]$Matches[1] -lt $cost)
		{
			$cost = [int]$Matches[1]
			$best = $f.FullName
		}
	}

	if ($best -eq $null)
	{
		"$task,$($record[$task]),,no correct circuit," | Out-File -Append -Encoding ascii $check
		continue
	}

	$aig = Join-Path $dir.FullName "${task}_$cost.aig"

	& $export $truth "$root\assets\library\wires.lib" $best $aig | Out-Null

	$text    = & $abc -c "read_truth -xf $truth; cec -n $aig" 2>&1 | Out-String
	$verdict = if ($text -match "Networks are equivalent") { "equivalent" } else { "NOT_EQUIVALENT" }

	"$task,$($record[$task]),$cost,$verdict,$aig" | Out-File -Append -Encoding ascii $check
	"${task}: record $($record[$task]), ours $cost, $verdict"
}
