# Builds Loader.pul from this folder's sources. Installs nothing: copy Loader.pul to the pack's Binaries yourself, with the game closed.
#   -Out        where the result goes (default: next to this script)
#   -Launcher   the launcher's own loader instead (LoaderLauncher.pul; PulsarEngine\Launcher.hpp): the same sources with PUL_LAUNCHER_LOADER, which
#               reads the update's folder from the SD card through the launcher's functions. It goes into the launcher's folder on the card as Loader.pul
# Every build of the same sources gives the same bytes: compare the sha1 with the one in README.txt.
param([string]$Out, [switch]$Launcher, [string]$Tools)
if (-not $Out) { $Out = if ($Launcher) { "$PSScriptRoot\LoaderLauncher.pul" } else { "$PSScriptRoot\Loader.pul" } }
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
if (-not $Tools) { $Tools = $repo }  # where mwcceppc.exe and Kamek.exe are, for a copy of the sources elsewhere
$objects = Join-Path $env:TEMP ('loader-build-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)); New-Item -ItemType Directory $objects | Out-Null
$flags = @('-I-', '-i', $PSScriptRoot, '-i', "$repo\KamekInclude", '-i', "$repo\GameSource", '-i', "$repo\GameSource\MarioKartWii", '-i', 'PulsarEngine',
    '-opt', 'all', '-inline', 'auto', '-enum', 'int', '-proc', 'gekko', '-fp', 'hard', '-sdata', '0', '-sdata2', '0', '-maxerrors', '1', '-func_align', '4')
if ($Launcher) { $flags += '-DPUL_LAUNCHER_LOADER' }
Push-Location $repo
try {
    foreach ($name in 'mkw', 'kamekLoader', 'update') { & "$Tools\mwcceppc.exe" @flags -c -o "$objects\$name.o" "$PSScriptRoot\$name.cpp"; if ($LASTEXITCODE -ne 0) { throw "$name.cpp does not compile" } }
    # mkw first: the game's code jumps to the start of the file (0x80004000), where LoadIntoMKW has to be
    & "$Tools\Kamek.exe" "$objects\mkw.o" "$objects\kamekLoader.o" "$objects\update.o" '-static=0x80004000' "-output-code=$Out" | Out-Null; if ($LASTEXITCODE -ne 0) { throw 'the linker failed' }
}
finally { Pop-Location; Remove-Item -LiteralPath $objects -Recurse -Force -Confirm:$false }
'{0}: {1} bytes, sha1 {2}' -f $Out, (Get-Item -LiteralPath $Out).Length, (Get-FileHash -LiteralPath $Out -Algorithm SHA1).Hash.ToLower()
if ((Get-Item -LiteralPath $Out).Length -gt 0x1F34) { 'TOO LONG: at 0x80005F34 the code of the game itself starts (memcpy)' }