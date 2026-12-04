$ErrorActionPreference = "Stop"

$root  = (Resolve-Path "$PSScriptRoot\..\..").Path
$build = Join-Path $root "build"
New-Item -ItemType Directory -Force $build | Out-Null

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "vswhere.exe not found: install Visual Studio or Build Tools with the C++ workload" }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio with C++ tools not found" }
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"

& py -3 "$PSScriptRoot\make_iwls.py"
if ($LASTEXITCODE -ne 0) { throw "make_iwls.py failed" }
& py -3 "$PSScriptRoot\make_iwls_small.py"
if ($LASTEXITCODE -ne 0) { throw "make_iwls_small.py failed" }

$flags = "/nologo /sdl /W4 /std:c17 /O2 /DNDEBUG /arch:AVX2 /MD /I `"$root\external\raylib\include`""
$link  = "/link /LIBPATH:`"$root\external\raylib\lib`""

foreach ($pair in @(@("main.c", "prowler"), @("main_iwls.c", "evo_iwls_fan"), @("main_iwls_small.c", "evo_iwls_small"), @("tools\iwls\iwls_export.c", "iwls_export"), @("tools\templates\make_templates.c", "make_templates"), @("tools\library\lib_remove.c", "lib_remove"), @("tools\library\lib_take.c", "lib_take")))
{
	$src = Join-Path $root $pair[0]
	$exe = Join-Path $build ($pair[1] + ".exe")
	$obj = Join-Path $build ($pair[1] + ".obj")
	cmd.exe /c "`"$vcvars`" >nul 2>nul && cl $flags /Fe:`"$exe`" /Fo:`"$obj`" `"$src`" $link"
	if ($LASTEXITCODE -ne 0) { throw "compile failed: $($pair[0])" }
}

Write-Output "built: $build\prowler.exe, $build\evo_iwls_fan.exe, $build\evo_iwls_small.exe, $build\iwls_export.exe, $build\make_templates.exe, $build\lib_remove.exe, $build\lib_take.exe"
