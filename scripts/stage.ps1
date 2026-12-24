[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$NxBase,
    [string]$Bin,
    [string]$Destination,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$base = (Resolve-Path -LiteralPath $NxBase).Path
$version = (Get-Item -LiteralPath (Join-Path $base 'NXBIN\ugraf.exe')).VersionInfo.FileVersion
if (!$version -or $version -notmatch '^\d+(\.\d+)*$') { throw 'Check NXBIN\ugraf.exe file version.' }
if (!$Bin) {
    $Bin = Join-Path $root "build\$version"
    if (!(Test-Path -LiteralPath $Bin)) { $Bin = Join-Path $root "bin\$version" }
}
$Bin = (Resolve-Path -LiteralPath $Bin).Path
$builtFor = (Get-Content -Raw -LiteralPath (Join-Path $Bin 'nx-version.txt')).Trim()
if ($builtFor -ne $version) { throw "Target $version, DLL set $builtFor. Rebuild for the target SDK." }
if (!$Destination) { $Destination = Join-Path $root "stage\$version" }
if (Test-Path -LiteralPath $Destination) { throw "Choose a new -Destination. Folder exists: $Destination" }
$pythonExe = (Get-Command $Python -CommandType Application | Select-Object -First 1).Source
$server = Join-Path $root '02_MCP_Server'
$serverFiles = @('nx_bridge_client.py','nx_mcp_server.py','nx_process_tools.py')
$schemas = @(Get-ChildItem -LiteralPath "$server\src\native" -Filter 'process_*_tools.json' -File)
if ($schemas.Count -ne 5) { throw 'Expected five tool definition files.' }
$required = @('NxMcpBridge.dll','NxStep.dll','NxAnalyze.dll','NxProcessTools.dll')
foreach ($name in $required) {
    if (!(Test-Path -LiteralPath (Join-Path $Bin $name) -PathType Leaf)) { throw "Missing $name" }
}
$folder = New-Item -ItemType Directory -Path $Destination
$runtime = Join-Path $folder.FullName 'nx-mcp'
$startup = Join-Path $folder.FullName 'startup'
New-Item -ItemType Directory -Path $startup,"$runtime\src\native" -Force | Out-Null
Copy-Item -LiteralPath "$Bin\NxMcpBridge.dll" -Destination $startup
foreach ($dll in $required[1..3]) { Copy-Item -LiteralPath (Join-Path $Bin $dll) -Destination $runtime }
foreach ($file in $serverFiles) { Copy-Item -LiteralPath (Join-Path $server $file) -Destination $runtime }
foreach ($schema in $schemas) { Copy-Item -LiteralPath $schema.FullName -Destination "$runtime\src\native" }
& $pythonExe -B "$PSScriptRoot\check_mcp.py" --nx-base $base --server "$runtime\nx_mcp_server.py"
if ($LASTEXITCODE -ne 0) { throw 'Offline check failed. Use a fresh destination after fixing the issue.' }
$serverPath = Join-Path $env:LOCALAPPDATA 'nx-mcp\nx_mcp_server.py'
$config = @{mcpServers=@{nx=@{command=$pythonExe;args=@('-B',$serverPath);env=@{NX_MCP_NX_BASE=$base}}}}
$json = ConvertTo-Json -InputObject $config -Depth 6
[IO.File]::WriteAllText((Join-Path $folder.FullName 'mcp.local.json'),$json,(New-Object Text.UTF8Encoding($false)))
Write-Host "Staged $version at $($folder.FullName). See README.md for copy destinations."

