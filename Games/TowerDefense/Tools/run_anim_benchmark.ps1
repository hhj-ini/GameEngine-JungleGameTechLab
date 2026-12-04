#Requires -Version 5.1
# Runs one animation benchmark map in the game runtime (Release build). Close the game window to finish.
param(
    [ValidateSet(50, 100, 200, 400)]
    [int]$Count = 100
)

$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
$repositoryRoot = Split-Path -Parent (Split-Path -Parent $projectRoot)
$game = Join-Path $repositoryRoot 'Binaries\Release\GameRuntime\MacawGame.exe'
$map = 'Maps/Benchmark/AnimBench_{0:000}.masset' -f $Count

if (-not (Test-Path -LiteralPath $game)) { throw "Build the Release configuration first: $game" }
if (-not (Test-Path -LiteralPath (Join-Path $projectRoot "Content\$map"))) { throw "Missing map: $map" }

# The game takes its start map from a project file next to Content, so write a temporary one.
# It keeps the TowerDefense rendering settings, but not its game mode, which could change what the map does.
$project = Join-Path $projectRoot ('_AnimBench_{0}.mproject' -f $PID)
$settings = Get-Content -LiteralPath (Join-Path $projectRoot 'TowerDefense.mproject') -Raw -Encoding UTF8 | ConvertFrom-Json
$settings.Name = "AnimBench $Count"
$settings.StartupScene = $map
$settings.PSObject.Properties.Remove('DefaultGameMode')
$json = $settings | ConvertTo-Json

try {
    [IO.File]::WriteAllText($project, $json)
    Start-Process -FilePath $game -ArgumentList '--project', "`"$project`"" -WorkingDirectory $repositoryRoot -Wait
}
finally {
    if (Test-Path -LiteralPath $project) { Remove-Item -LiteralPath $project -Confirm:$false }
}
