# Builds both configurations, runs the whole-application benchmark, and plots it. The CSV and PDF land in
# results/ under the current working directory. Usage (from the project root):
#   powershell -ExecutionPolicy Bypass -File Benchmarks/SystemBenchmark/run_benchmark.ps1
$ErrorActionPreference = "Stop"
$msbuild = "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/MSBuild/Current/Bin/amd64/MSBuild.exe"
$sln = Join-Path $PSScriptRoot "Builds/VisualStudio2026/SystemBenchmark.sln"
$csv = "results/benchmark_results.csv"
New-Item -ItemType Directory -Force results | Out-Null

foreach ($config in "Release", "Debug") {
    # Projucer targets VS 2026 (v145); only VS 2022 Build Tools (v143) are installed
    & $msbuild $sln -p:Configuration=$config -p:Platform=x64 -p:PlatformToolset=v143 -m -nologo -v:minimal
    if ($LASTEXITCODE -ne 0) { Write-Host "Build failed"; exit $LASTEXITCODE }
}

# Release runs every test. Debug adds its latency rows, the only test the build changes.
& (Join-Path $PSScriptRoot "Builds/VisualStudio2026/x64/Release/ConsoleApp/SystemBenchmark.exe") "--out=$csv"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& (Join-Path $PSScriptRoot "Builds/VisualStudio2026/x64/Debug/ConsoleApp/SystemBenchmark.exe") --tests=latency --append "--out=$csv"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

python (Join-Path $PSScriptRoot "plot_results.py") --csv $csv --pdf results/benchmark_results.pdf
exit $LASTEXITCODE
