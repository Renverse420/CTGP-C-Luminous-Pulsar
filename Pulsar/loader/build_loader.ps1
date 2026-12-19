# Builds Loader.pul from this folder's sources. Installs nothing: copy Loader.pul to the pack's Binaries yourself, with the game closed.
#   -Out   where the result goes (default: next to this script)
# Every build of the same sources gives the same bytes: compare the sha1 with the one in README.txt.
param([string]$Out = "$PSScriptRoot\Loader.pul")
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$objects = Join-Path $env:TEMP ('loader-build-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)); New-Item -ItemType Directory $objects | Out-Null
$flags = @('-I-', '-i', $PSScriptRoot, '-i', "$repo\KamekInclude", '-i', "$repo\GameSource", '-i', "$repo\GameSource\MarioKartWii", '-i', 'PulsarEngine',
    '-opt', 'all', '-inline', 'auto', '-enum', 'int', '-proc', 'gekko', '-fp', 'hard', '-sdata', '0', '-sdata2', '0', '-maxerrors', '1', '-func_align', '4')
Push-Location $repo
try {
    foreach ($name in 'mkw', 'kamekLoader', 'update') { & "$repo\mwcceppc.exe" @flags -c -o "$objects\$name.o" "$PSScriptRoot\$name.cpp"; if ($LASTEXITCODE -ne 0) { throw "$name.cpp does not compile" } }
    # mkw first: the game's code jumps to the start of the file (0x80004000), where LoadIntoMKW has to be
    & "$repo\Kamek.exe" "$objects\mkw.o" "$objects\kamekLoader.o" "$objects\update.o" '-static=0x80004000' "-output-code=$Out" | Out-Null; if ($LASTEXITCODE -ne 0) { throw 'the linker failed' }
}
finally { Pop-Location; Remove-Item -LiteralPath $objects -Recurse -Force -Confirm:$false }
'{0}: {1} bytes, sha1 {2}' -f $Out, (Get-Item -LiteralPath $Out).Length, (Get-FileHash -LiteralPath $Out -Algorithm SHA1).Hash.ToLower()
if ((Get-Item -LiteralPath $Out).Length -gt 0x1F34) { 'TOO LONG: at 0x80005F34 the code of the game itself starts (memcpy)' }