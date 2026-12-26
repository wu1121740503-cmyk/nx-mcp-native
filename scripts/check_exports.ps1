[CmdletBinding()]

param([Parameter(Mandatory)][string]$Bin)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

$server = Join-Path $root '02_MCP_Server'

function Get-NxExports([string]$FileName) {

    $table = & dumpbin.exe /nologo /exports (Join-Path $Bin $FileName)

    if ($LASTEXITCODE) { throw "dumpbin failed: $FileName" }

    foreach ($line in $table) {

        if ($line -match '^\s*\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(\w+)') { $Matches[1] }

    }

}

$bridge = Get-NxExports 'NxMcpBridge.dll'

if ($bridge -cnotcontains 'ufsta') { throw 'Missing startup entry ufsta' }

$analysis = Get-NxExports 'NxAnalyze.dll'

if ($analysis -cnotcontains 'ProcessTools') { throw 'Missing ProcessTools' }

$step = Get-NxExports 'NxStep.dll'

foreach ($fn in 'RunOnestep','ImportStep','ExtrudeSheet','LargestFaceNormal') {

    if ($step -cnotcontains $fn) { throw "Missing NxStep export $fn" }

}

$exports = Get-NxExports 'NxProcessTools.dll'

if ($exports -cnotcontains 'ProcessJournal') { throw 'Missing ProcessJournal' }

$definitions = Get-ChildItem -LiteralPath "$server\src\native" -Filter 'process_*_tools.json'

$handlers = foreach ($file in $definitions) {

    $objects = Get-Content -Raw -LiteralPath $file.FullName -Encoding UTF8 | ConvertFrom-Json

    foreach ($tool in $objects) {

        if ($exports -cnotcontains $tool.handler) { throw "Missing $($tool.handler)" }

        $tool.handler

    }

}

if ($definitions.Count -lt 5 -or $handlers.Count -lt 34) { throw 'Incomplete schema set' }

if ($exports -cnotcontains 'ProcessControl') { throw 'Missing ProcessControl' }

$unfold = Get-NxExports 'NxUnfoldBtn.dll'

if ($unfold -cnotcontains 'RunUnfoldFacesWithEdges') { throw 'Missing field unfold module export' }

Write-Host "OK: ufsta, ProcessTools, 4 NxStep entry points and $($handlers.Count)/$($handlers.Count) process handlers."



