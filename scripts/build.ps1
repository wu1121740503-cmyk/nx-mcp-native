[CmdletBinding()]

param(

    [Parameter(Mandatory)][string]$NxBase,

    [string]$ExtraInclude,

    [ValidateSet('NxMcpBridge','NxStep','NxAnalyze','NxUnfoldBtn','NxProcessTools')]

    [string[]]$Modules = @('NxMcpBridge','NxStep','NxAnalyze','NxUnfoldBtn','NxProcessTools')

)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

$source = Join-Path $root '01_Bridge_CppNative_ACTIVE'

$nxPath = (Resolve-Path -LiteralPath $NxBase).Path

$sdk = Join-Path $nxPath 'UGOPEN'

$exe = Get-Item -LiteralPath (Join-Path $nxPath 'NXBIN\ugraf.exe')

$version = $exe.VersionInfo.FileVersion

if ($version -notmatch '^\d+(\.\d+)*$') { throw "Check NX file version: $version" }

if (-not (Test-Path -LiteralPath "$sdk\uf.h")) { throw "NX Open SDK required: $sdk" }

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {

    throw 'Run from the x64 Native Tools Command Prompt for VS or x64 Developer PowerShell.'

}

$include = @("/I$sdk")

if ($ExtraInclude) { $include += "/I$((Resolve-Path -LiteralPath $ExtraInclude).Path)" }

$out = Join-Path $root "build\$version"

$stage = Join-Path $root ("build\stage-" + [guid]::NewGuid().ToString('N'))

New-Item -ItemType Directory -Path $stage | Out-Null

if ($Modules.Count -lt 5) {

    if (!(Test-Path -LiteralPath "$out\nx-version.txt") -or (Get-Content -Raw -LiteralPath "$out\nx-version.txt").Trim() -ne $version) {

        throw 'Incremental build requires a complete existing build for this exact NX version.'

    }

    Copy-Item -Path "$out\*.dll" -Destination $stage

}

$common = @('libufun.lib','libugopenint.lib','user32.lib')

$nxopen = @('libnxopencpp.lib','libnxopencpp_features.lib','libnxopencpp_geometricutilities.lib')

if (Test-Path -LiteralPath "$sdk\libnxopencppcore.lib") {

    $nxopen += 'libnxopencppcore.lib'

}

function Build-NxModule([string]$ModuleName, [string[]]$Files, [string[]]$Libraries) {

    if ($ModuleName -notin $Modules) { return }

    $sources = @($Files | ForEach-Object { Join-Path $source $_ })

    Write-Host "Building $ModuleName for $version"

    & cl.exe /nologo /LD /EHsc /std:c++17 /O2 /MD /utf-8 @include @sources "/Fe:$ModuleName.dll" /link "/LIBPATH:$sdk" @common @Libraries

    if ($LASTEXITCODE -ne 0) { throw "Build failed: $ModuleName ($LASTEXITCODE)" }

}

Push-Location -LiteralPath $stage

try {

    Build-NxModule 'NxMcpBridge' @('NxMcpBridge.cpp') @()

    Build-NxModule 'NxStep' @('NxStep.cpp') ($nxopen + @('libnxopencpp_bodydes.lib','libnxopencpp_drawings.lib'))

    Build-NxModule 'NxAnalyze' @('NxAnalyze.cpp') ($nxopen + @('libnxopencpp_geometricanalysis.lib','libnxopencpp_preferences.lib'))

    if (Test-Path -LiteralPath "$source\NxUnfoldBtn.cpp") { Build-NxModule 'NxUnfoldBtn' @('NxUnfoldBtn.cpp') $nxopen }

    $processFiles = @('ProcessSketch.cpp','ProcessSurface.cpp','ProcessInspect.cpp','ProcessFeature.cpp','ProcessPattern.cpp','ProcessContext.cpp','ProcessJournal.cpp','ProcessControl.cpp')

    if (Test-Path -LiteralPath "$source\ProcessDressup.cpp") { $processFiles += 'ProcessDressup.cpp' }

    Build-NxModule 'NxProcessTools' $processFiles ($nxopen + @('libnxopencpp_preferences.lib'))

    $builtModules = Get-ChildItem -LiteralPath $stage -File -Filter '*.dll'

    if ($builtModules.Count -ne 5) { throw 'Expected five DLLs including NxUnfoldBtn' }

    Set-Content -Path 'nx-version.txt' -Value $version -Encoding ascii

} finally {

    Pop-Location

}

if (Test-Path -LiteralPath $out) {

    $previous = "$out-old-$([guid]::NewGuid().ToString('N'))"

    Move-Item -LiteralPath $out -Destination $previous

}

try {

    Move-Item -LiteralPath $stage -Destination $out

} catch {

    if ($previous -and !(Test-Path -LiteralPath $out)) {

        Move-Item -LiteralPath $previous -Destination $out

    }

    throw

}

Write-Host "DLL output: $out"



