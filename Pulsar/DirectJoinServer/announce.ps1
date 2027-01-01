# Tells the players' games that a new beta is out: "Beta 93 is available!" in their main menu, with what changed (PulsarEngine/Update), and uploads the beta's files, so
# that the window can download it. Both are signed with the pack's private key, which only this PC has, and go to the room server (djserver.py), which the games ask.
# The server serves two packs, each with its own key, betas and files: -Pack says which (asked when it isn't given; Announce Beta.bat asks too)
#   -Pack Luminous                   Luminous Redux: its betas in Desktop\Dolphin-x64\User\Load\Riivolution, key in Documents\Luminous Update Key
#   -Pack Classic                    CTGP Classic: its betas in Desktop\CLASSIC\User\Load\Riivolution, key in Documents\CTGP Classic Update Key
#   announce.ps1                     asks for the beta's number and what changed, shows the message, and sends it after a Yes
#                                    (CTGP Classic is out of beta since v5.0.0.0: the version as the zip's name has it, "v5.0.1.3". Inside, the numbers go on: v5 Beta 68 was 68, v5.0.0 is 69)
#   announce.ps1 -Number 93 -Text 'New cups\nFixed the item wheel'   without those questions; -Yes: without the last one too
#   announce.ps1 -Withdraw           no message any more (until the next announcement)
#   -NoFiles                         only the message: nobody can download the beta in the game
#   -FilesOnly                       only the files of the beta that is announced, again (2026-12-21: when the server lost them, e.g. to its self-test's test
#                                    release): the message stays as it is, nothing goes to GitHub. With -Number N -Yes (and -Text, which nobody sees)
# What changed: up to 20 lines of 32 characters (since Beta 112: the games show 5 at a time, \p or a line --- begins the next 5); games from before Beta 112 (CTGP Classic: v5 Beta 14) get the first 5.
#   -Link https://...                where the beta's zip is: for a beta that can't be downloaded in the game, the games from Beta 112 on show its QR code. Kept for the next
#                                    announcements (link.txt next to the key); asked for when there is none and the beta can't be downloaded; -Link none: without
# The files: what is different in the beta's zip (make-beta-zip.ps1's, in -BetaFolder) from the older betas' zips next to it. A game can take the code, the archives, the
# texts, the tracks, the expert ghosts and the music; from Beta 102 on also new ones of those and the taking away of one that the beta no longer has (its code serves them:
# PulsarEngine/Update/UpdateStorage.cpp). The small files (ghosts) go in one bundle, so that a batch of them doesn't use up a release's 30 files. From Beta 112 on (FirstWithPacks)
# a release can have 1 GB: the big files go by themselves while there is room, all others in bundles of the files each beta brought (Get-Packing), and each file says from which
# beta on it is as it is now, so that a game whose pack is that beta or newer skips it. A beta with another Loader.pul or another XML can't be downloaded by packs from before
# it (unless XmlFine below says that the older XML is as good); they get the message alone, and the script says so
# The tracks, arenas, cups, expert ghosts and songs have updates of their own since Beta 159 (CTGP Classic: v5 Beta 47): PulsarEngine/Tracks, the track tool. The zips have the
# newest ones, but here every beta has them as they were in that first beta (FirstWithTracks): a game that takes a beta gets the rest as track updates, a new beta
# never undoes one, and it stays small. So that beta's zip has to stay in -BetaFolder for good (Get-Contents)
#   announce.ps1 -Status             only says what the games are told now
# The Luminous & Classic Launcher (PC) installs and updates the packs from GitHub releases (Renverse420/Luminous-Classic-Releases): once the games have the
# message, the beta goes there too (..\.claude\tools\releases\publish_pack_release.py --auto: the full and Mini zips, and a "Beta A to Beta N" zip when
# betas in between were never put there; nothing when it is there already). That upload takes minutes for a full zip.
#   -NoRelease                       not on GitHub. Never from a test (another -Server, -Port, -KeyFolder or -BetaFolder). When the upload fails, the
#                                    announcement stays out: the script says how to try again and ends with exit code 3
# The key:
#   announce.ps1 -NewKey             makes it, once. Never replaces one: the games out there only believe the key they know
#   announce.ps1 -ShowKey            its public half, as PulsarEngine/Update/UpdateKey.hpp and djserver.py have it (-ShowKey -As Game, -As Server)
#   announce.ps1 -BackupKey x.key    a copy of it, locked with a password you choose; -RestoreKey x.key puts it back, on a new PC for example
# -Server, -Port, -KeyFolder, -BetaFolder are for tests
param([int]$Number = -1, [string]$Name = '', [string]$Text = '', [switch]$Withdraw, [switch]$Status, [switch]$Yes, [switch]$NoFiles, [switch]$NewKey, [switch]$ShowKey, [string]$As = '',
    [string]$BackupKey = '', [string]$RestoreKey = '', [string]$Password = '', [string]$Server = 'server.renverse.xyz', [int]$Port = 47800, [string]$KeyFolder = '',
    [string]$BetaFolder = '', [string]$Pack = '', [string]$Link = '', [switch]$NoRelease, [switch]$FilesOnly)
$ErrorActionPreference = 'Stop'
trap { Write-Host "$($_.Exception.Message)" -ForegroundColor Red; exit 1 } # only what went wrong, without PowerShell's own details
# a test (rehearse_announce.ps1 and the like): nothing of it goes to GitHub. Read before the defaults below fill these in
$testRun = $PSBoundParameters.ContainsKey('BetaFolder') -or $PSBoundParameters.ContainsKey('KeyFolder') -or $Server -ne 'server.renverse.xyz' -or $Port -ne 47800

# ---- the packs: where each one's betas are, how they are named, its key, and its id on the room server (djserver.py's PACKS)
$packs = @{
    Luminous = @{ Title = 'Luminous Redux'; Id = 0; Folder = 'LumReduxBETA'; Betas = (Join-Path $env:USERPROFILE 'Desktop\Dolphin-x64\User\Load\Riivolution')
        Zip = '^Luminous Redux v2 Beta (\d+)\.*\.zip$'; BetaName = 'Beta {0}'; KeyFolder = 'Luminous Update Key'
        FirstWithDownload = 92 # the oldest beta that can download another one: its Loader.pul starts an update
        FirstWithNewFiles = 102 # the first beta whose code serves new files and the bundle: only a release of it or a later one may have them
        FirstWithPacks = 112 # the first whose code serves any /~update/ bundle, and whose games skip what their pack has (Get-Packing)
        FirstWithTracks = 159 # the beta that the track updates start from (revision 0): its zip stays
        FirstWithInstall = 129 # the first whose games, started by a launcher that installs (0.10.0), take the launcher's files too (PulsarEngine/Update/UpdateInstall.hpp)
        Xml = 'Riivolution/LuminousReduxBETA.xml' # the Riivolution XML in the zips: only an install can bring another one
        # ...but a game goes on with an older one when that does all this one does: an XML (size/CRC-32 as in the zips) = the older ones that are as good. Any other change of it keeps
        # the games on top of their pack from downloading. Beta 175's only lost the save choices On+OptSave, On+CTGPCSave and On+LumSave (2026-12-31); before it: Beta 97 to 174's
        XmlFine = @{ '2749/3208591153' = @('3631/2678194544') }
        # the Luminous Launcher, in the beta zips since Beta 128 (make-beta-zip.ps1), and its channel's WADs, since Beta 134: no game reads them from the disc
        Skip = '^(apps/LuminousLauncher|LuminousLauncher|wad/LuminousLauncher)/'
        # ...but from this beta on the games take it into an install when the launcher that runs may replace itself (0.11.0 on) and is older than the zip's:
        # its files right in those two folders, in a bundle of their own (Get-Own). Never what the launcher writes there itself (names with a dot in front,
        # the accepted terms): it takes no list that names one of those
        FirstWithSelf = 130; Own = '^(apps/LuminousLauncher|LuminousLauncher)/(?!\.|accept\.txt$)[^/]+$'
        # The pictures of the launcher's screen, in the pack's folder since Beta 130: only the launcher reads them, from the card. An install brings them;
        # a game that runs on top of its pack misses nothing without them, so they keep nobody from downloading (Test-Extra)
        Extras = '^LumReduxBETA/Launcher/' }
    Classic = @{ Title = 'CTGP Classic'; Id = 0x29C; Folder = 'ctgpclassic'; Betas = (Join-Path $env:USERPROFILE 'Desktop\CLASSIC\User\Load\Riivolution')
        Zip = '^CTGP Classic v5 Beta (\d+)\.*\.zip$'; BetaName = 'v5 Beta {0}'; KeyFolder = 'CTGP Classic Update Key'
        # out of beta (the user, 2027-01-01): the third number is the pack's updates, the last one the track updates since v5.0.0.0, in a zip's name those of the day it was made
        FirstRelease = 69; ReleaseZip = '^CTGP Classic v5\.0\.(\d+)\.(\d+)\.zip$'; ReleaseName = 'v5.0.{0}'
        # v5.0.0 is where downloads begin anew: the betas were in another folder (ctgpclassicB) with another XML, so they get v5.0.0 as a zip, and every later version can be downloaded
        FirstWithDownload = 69; FirstWithNewFiles = 1 # every v5 beta had the loader and the code for both
        FirstWithPacks = 14 # v5 Beta 14 has Luminous Beta 112's UpdateStorage.cpp (any /~update/ bundle) and UpdateClient.cpp (Since); Betas 1-13 only knew the one bundle
        FirstWithTracks = 69 # the version whose tracks every later one's download has (the track updates themselves start from v5 Beta 47)
        # v4's HUD color copies (none since v5 Beta 5): no XML line put them on the disc. The betas' pack folder was ctgpclassicB since v5 Beta 8. And the CTGP Classic Launcher, in the zips since v5 Beta 30,
        # and its channel's WADs, since v5 Beta 33: no game reads them from the disc
        Skip = '^ctgpclassicB?/Assets/RaceAssets_[^/]+\.szs$|^(apps/CTGPClassicLauncher|CTGPClassicLauncher|wad/CTGPClassicLauncher)/'
        # v5 Beta 31 has Luminous Beta 130's updater and the CTGP Classic Launcher 0.11.0: an install by the launcher, its own files, its screen's pictures (as above)
        FirstWithInstall = 31; Xml = 'Riivolution/ctgpclassic.xml'; FirstWithSelf = 31
        Own = '^(apps/CTGPClassicLauncher|CTGPClassicLauncher)/(?!\.|accept\.txt$)[^/]+$'; Extras = '^ctgpclassic/Launcher/' }
}
if (-not $Pack) {
    ''; 'Which pack?'; '  1 = Luminous Redux'; '  2 = CTGP Classic'
    $answer = (Read-Host 'Press 1 or 2, then Enter').Trim()
    $Pack = @{ '1' = 'Luminous'; '2' = 'Classic' }[$answer]
    if (-not $Pack) { throw 'That is neither 1 nor 2.' }
}
$p = $packs[$Pack]; if (-not $p) { throw "There is no pack called $Pack (Luminous or Classic)." }
$packTitle = $p.Title; $packId = [uint32]$p.Id; $packFolder = $p.Folder
"$packTitle"
if (-not $BetaFolder) { $BetaFolder = $p.Betas }
if (-not $KeyFolder) { $KeyFolder = Join-Path ([Environment]::GetFolderPath('MyDocuments')) $p.KeyFolder }
$keyFile = Join-Path $KeyFolder 'update-key.dat'
$firstWithDownload = $p.FirstWithDownload
$firstWithNewFiles = $p.FirstWithNewFiles
$firstWithPacks = $p.FirstWithPacks
$firstWithInstall = [int]$p.FirstWithInstall # 0: this pack has no launcher that installs
$firstWithSelf = [int]$p.FirstWithSelf # 0: nor one that replaces itself
$firstWithTracks = [int]$p.FirstWithTracks # 0: this pack has no track updates
$trackLine = '^' + [regex]::Escape($packFolder) + '/(Binaries/(Config\.pul|Arenas\.pul|CupIcons\.pul|Tracks\.txt)|Tracks/[^/]+\.szs|Ghosts/Experts/[^/]+\.rkg|CTBRSTM/[^/]+_[nf]\.brstm)$' # djtracks.py's PATHS
$zipTracks = @{} # the last number of the names of a pack's zips that is out of beta (Get-Betas)
function Get-BetaName([int]$number) {
    if (-not $p.FirstRelease -or $number -lt $p.FirstRelease) { return $p.BetaName -f $number }
    if (-not $zipTracks.ContainsKey($number)) { [void](Get-Betas) }
    return ($p.ReleaseName -f ($number - $p.FirstRelease)) + $(if ($zipTracks.ContainsKey($number)) { ".$($zipTracks[$number])" })
}
function Get-Betas { # number = its full zip
    $list = @{}
    foreach ($f in @(Get-ChildItem -LiteralPath $BetaFolder -File -ErrorAction SilentlyContinue)) {
        if ($f.Name -match $p.Zip) { $list[[int]$Matches[1]] = $f.FullName }
        elseif ($p.ReleaseZip -and $f.Name -match $p.ReleaseZip) { $n = $p.FirstRelease + [int]$Matches[1]; $zipTracks[$n] = [int]$Matches[2]; $list[$n] = $f.FullName }
    }
    return $list
}
$newOn = Get-BetaName $firstWithPacks # the first beta with Beta 112's updater (long notes, QR code, Since): Beta 112, CTGP Classic v5 Beta 14
$bundlePath = '/~update/bundle.pul'; $bundleMax = 64KB # the files up to this size go in the bundle (UpdateStorage.cpp's bundlePath)
$storedMax = 30; $placeMax = 64MB; $servedMax = 500; $releaseMax = 1000MB # stored files (UpdateState.hpp), a stored file's place and the files the game serves (UpdateStorage.cpp), djserver.py's 1 GB
# what the game's window has room for (PulsarEngine/Update/UpdateClient.hpp, djserver.py)
$lineMax = 32; $linesMax = 5; $nameMax = 20; $textMax = 180
$longLinesMax = 20; $longTextMax = 600; $linkMax = 100 # format 2's (Beta 112)
$questionSize = 1024
Add-Type -AssemblyName System.Security, System.Numerics

# ---- the key: an RSA key of 2048 bits. On disk it is locked to this Windows account (DPAPI)
$dpapiExtra = [Text.Encoding]::ASCII.GetBytes('Luminous update key')
function Save-Key([string]$xml) {
    if (Test-Path -LiteralPath $keyFile) { throw "There already is a key: $keyFile. It stays: the games out there only believe that one." }
    New-Item -ItemType Directory -Force $KeyFolder | Out-Null
    $locked = [Security.Cryptography.ProtectedData]::Protect([Text.Encoding]::UTF8.GetBytes($xml), $dpapiExtra, 'CurrentUser')
    [IO.File]::WriteAllBytes($keyFile, $locked)
    [IO.File]::WriteAllText((Join-Path $KeyFolder 'READ ME.txt'), @'
update-key.dat is the private key that signs the "new beta" messages in the pack's main menu and the files the Download button gets.

- Never share it or upload it: whoever has it can put any message in front of every player, and any code into their game.
- It only works on this PC, in this Windows account. A new PC or a fresh Windows needs the backup:
    announce.ps1 -BackupKey <file>     makes one, locked with a password you choose
    announce.ps1 -RestoreKey <file>    puts it back
- Without the key and without a backup, the betas already out can never be told about newer ones again.
'@.Replace("`r`n", "`n").Replace("`n", "`r`n"))
}
function Get-Key {
    if (-not (Test-Path -LiteralPath $keyFile)) { throw "The key isn't on this PC ($keyFile). Put a backup of it back with: announce.ps1 -RestoreKey <file>" }
    try { $xml = [Text.Encoding]::UTF8.GetString([Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($keyFile), $dpapiExtra, 'CurrentUser')) }
    catch { throw "The key can't be opened: it belongs to another PC or Windows account. Put a backup of it back with: announce.ps1 -RestoreKey <file>" }
    $rsa = New-Object Security.Cryptography.RSACng
    $rsa.FromXmlString($xml)
    return $rsa
}
function Get-Number([byte[]]$bigEndian) { # as a BigInteger
    $little = [byte[]]$bigEndian.Clone(); [Array]::Reverse($little)
    return New-Object Numerics.BigInteger (, [byte[]]($little + [byte]0))
}
function Get-Words([Numerics.BigInteger]$value) { # 64 words of 32 bits, the lowest first
    $mask = New-Object Numerics.BigInteger ([uint32]::MaxValue); $words = @()
    for ($i = 0; $i -lt 64; $i++) { $words += [uint32]([Numerics.BigInteger]::op_BitwiseAnd($value, $mask)); $value = [Numerics.BigInteger]::op_RightShift($value, 32) }
    return $words
}
function Format-Words([uint32[]]$words) { # 8 a line, for C++
    $lines = @(); for ($i = 0; $i -lt $words.Count; $i += 8) { $lines += '        ' + (($words[$i..($i + 7)] | ForEach-Object { '0x{0:x8}' -f $_ }) -join ', ') }
    return $lines -join ",`n"
}
function Get-PublicKeyText([string]$for) {
    $p = (Get-Key).ExportParameters($false); $n = Get-Number $p.Modulus
    if ($n.IsEven -or $p.Modulus.Length -ne 256 -or (Get-Number $p.Exponent) -ne 65537) { throw 'not a 2048-bit key with the exponent 65537' }
    if ($for -eq 'Server') {
        $hex = ($p.Modulus | ForEach-Object { $_.ToString('x2') }) -join ''
        return ((0..7 | ForEach-Object { $hex.Substring($_ * 64, 64) }) -join "`n")
    }
    $words = Get-Words $n; $two32 = [Numerics.BigInteger]::Pow(2, 32)
    $inverse = [Numerics.BigInteger]::One # of the lowest word, modulo 2^32 (Newton)
    for ($i = 0; $i -lt 6; $i++) { $inverse = [Numerics.BigInteger]::Remainder($inverse * ($two32 + 2 - [Numerics.BigInteger]::Remainder($inverse * $words[0], $two32)), $two32) }
    if ([Numerics.BigInteger]::Remainder($inverse * $words[0], $two32) -ne 1) { throw 'the inverse is wrong' }
    $square = Get-Words ([Numerics.BigInteger]::ModPow(2, 4096, $n))
    return "    0x{0:x8},`n    {{`n{1}`n    }},`n    {{`n{2}`n    }}" -f [uint32]($two32 - $inverse), (Format-Words $words), (Format-Words $square)
}
function Get-BackupCipher([string]$word, [byte[]]$salt) {
    $bytes = (New-Object Security.Cryptography.Rfc2898DeriveBytes $word, $salt, 600000, ([Security.Cryptography.HashAlgorithmName]::SHA256)).GetBytes(64)
    $aes = [Security.Cryptography.Aes]::Create(); $aes.Key = [byte[]]$bytes[0..31]; $aes.IV = [byte[]]$salt[0..15]
    return @{ Aes = $aes; Mac = New-Object Security.Cryptography.HMACSHA256 (, [byte[]]$bytes[32..63]) }
}
function Read-Password([string]$question) {
    if ($Password) { return $Password }
    $secure = Read-Host $question -AsSecureString
    return (New-Object Net.NetworkCredential '', $secure).Password
}

if ($NewKey) {
    $rsa = New-Object Security.Cryptography.RSACng 2048
    Save-Key $rsa.ToXmlString($true)
    "Made the key: $keyFile"
    return
}
if ($ShowKey) {
    if (-not $As -or $As -eq 'Game') { if (-not $As) { 'For PulsarEngine/Update/UpdateKey.hpp:' }; Get-PublicKeyText 'Game' }
    if (-not $As -or $As -eq 'Server') { if (-not $As) { "`nFor djserver.py (UPDATE_KEY_N):" }; Get-PublicKeyText 'Server' }
    return
}
if ($BackupKey) {
    $xml = [Text.Encoding]::UTF8.GetBytes((Get-Key).ToXmlString($true))
    if (Test-Path -LiteralPath $BackupKey) { throw "$BackupKey is already there" }
    $word = Read-Password 'A password for the backup (at least 10 characters)'
    if ($word.Length -lt 10) { throw 'That password is too short.' }
    if (-not $Password -and (Read-Password 'The same password once more') -cne $word) { throw 'Those were two different passwords.' }
    $salt = New-Object byte[] 32; [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($salt)
    $c = Get-BackupCipher $word $salt; $locked = $c.Aes.CreateEncryptor().TransformFinalBlock($xml, 0, $xml.Length)
    $body = [byte[]]($salt + $locked)
    [IO.File]::WriteAllLines($BackupKey, @('Luminous update key, locked with a password (announce.ps1 -RestoreKey)', [Convert]::ToBase64String([byte[]]($body + $c.Mac.ComputeHash($body)))))
    "Made the backup: $BackupKey. Keep it and its password somewhere safe, and not in the same place."
    return
}
if ($RestoreKey) {
    $all = [Convert]::FromBase64String(([IO.File]::ReadAllLines((Resolve-Path -LiteralPath $RestoreKey).ProviderPath))[1]); $body = [byte[]]$all[0..($all.Length - 33)]
    $c = Get-BackupCipher (Read-Password "The backup's password") ([byte[]]$body[0..31])
    if ([Convert]::ToBase64String($c.Mac.ComputeHash($body)) -ne [Convert]::ToBase64String([byte[]]$all[($all.Length - 32)..($all.Length - 1)])) { throw "The password is wrong, or the backup is damaged." }
    $locked = [byte[]]$body[32..($body.Length - 1)]
    Save-Key ([Text.Encoding]::UTF8.GetString($c.Aes.CreateDecryptor().TransformFinalBlock($locked, 0, $locked.Length)))
    "The key is back: $keyFile"
    return
}

# ---- the room server (djserver.py's notes, "News")
function Add-BigEndian([Collections.Generic.List[byte]]$to, [uint32]$value, [int]$bytes) { for ($i = $bytes - 1; $i -ge 0; $i--) { $to.Add([byte](($value -shr (8 * $i)) -band 255)) } }
function Get-BigEndian([byte[]]$from, [int]$at, [int]$bytes) { $v = [uint32]0; for ($i = 0; $i -lt $bytes; $i++) { $v = [uint32]($v * 256 + $from[$at + $i]) }; return $v }
$types = @{ Ask = 1; News = 2; None = 3; Publish = 4; Published = 5; Refused = 6; Root = 7; RootIs = 8; Offer = 12; Wanted = 13 }
function Send-Question([int]$type, [byte[]]$content = @()) { # the answer's type and content, or nothing if there is none
    $nonce = [uint32](Get-Random -Minimum 1 -Maximum 2147483647)
    $q = New-Object 'Collections.Generic.List[byte]'
    Add-BigEndian $q 0x50554C55 4; $q.Add(1); $q.Add([byte]$type); Add-BigEndian $q $content.Length 2; Add-BigEndian $q $nonce 4; Add-BigEndian $q $packId 4 # the pack, as djserver.py's PACKS
    if ($content.Length -gt 0) { $q.AddRange($content) }
    while ($q.Count -lt $questionSize) { $q.Add(0) }
    $udp = New-Object Net.Sockets.UdpClient ([Net.Sockets.AddressFamily]::InterNetwork)
    try {
        $udp.Connect($Server, $Port); $udp.Client.ReceiveTimeout = 2000
        for ($try = 0; $try -lt 4; $try++) {
            [void]$udp.Send($q.ToArray(), $q.Count)
            try {
                for (;;) {
                    $from = New-Object Net.IPEndPoint ([Net.IPAddress]::Any), 0; $a = $udp.Receive([ref]$from)
                    if ($a.Length -lt 16 -or (Get-BigEndian $a 0 4) -ne 0x50554C55 -or $a[4] -ne 1 -or (Get-BigEndian $a 8 4) -ne $nonce) { continue }
                    if ((Get-BigEndian $a 12 4) -ne $packId) { continue } # a server from before the packs answers for Luminous Redux whatever is asked
                    $length = Get-BigEndian $a 6 2; if ($a.Length -ne 16 + $length) { continue }
                    return @{ Type = [int]$a[5]; Content = $(if ($length -gt 0) { [byte[]]$a[16..(15 + $length)] } else { [byte[]]@() }) }
                }
            } catch [Net.Sockets.SocketException] {} # nothing came in time
        }
    } finally { $udp.Close() }
}
function Read-Announcement([byte[]]$b) { # what it says, if it is signed with this key; format 1 or 2 (Link)
    $form = Get-BigEndian $b 4 2; $start = $(if ($form -eq 2) { 24 } else { 20 }); $linkLength = $(if ($form -eq 2) { [int](Get-BigEndian $b 20 2) } else { 0 })
    $nameLength = [int](Get-BigEndian $b 16 2); $textLength = [int](Get-BigEndian $b 18 2); $end = $start + $nameLength + $textLength + $linkLength
    if ((Get-BigEndian $b 0 4) -ne 0x4C555044 -or $b.Length -ne $end + 256) { throw "The server's answer isn't an announcement." }
    $ok = (Get-Key).VerifyData([byte[]]$b[0..($end - 1)], [byte[]]$b[$end..($b.Length - 1)], [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $said = [Text.Encoding]::ASCII.GetString($b, $start, $end - $start)
    return [pscustomobject]@{ Number = Get-BigEndian $b 8 4; Serial = Get-BigEndian $b 12 4; Name = $said.Substring(0, $nameLength); Text = $said.Substring($nameLength, $textLength)
        Link = $said.Substring($nameLength + $textLength); Format = $form; Signed = $ok }
}
function Get-Current([int]$format = 1) { # what the games are told now: an announcement, or nothing. Throws if the server doesn't say. -format 2: what the games from Beta 112 on are told
    $a = Send-Question $types.Ask $(if ($format -ge 2) { [byte[]](0, 0, 0, [byte]$format) } else { [byte[]]@() })
    if ($null -eq $a) { throw "$Server doesn't answer questions about $packTitle's new betas: it is down, or its djserver.py is an older one$(if ($packId -ne 0) { ' (from before the second pack)' })." }
    if ($a.Type -eq $types.None) { return $null }
    $now = Read-Announcement $a.Content
    if (-not $now.Signed) { throw "The server has an announcement that isn't signed with this PC's key." }
    return $now
}
function Get-WhoCanDownload([int]$number) { # the beta the games are told about
    $a = Send-Question $types.Root
    if ($null -eq $a -or $a.Type -ne $types.RootIs) { return "The server can't give the games files: its djserver.py is an older one." }
    if ($a.Content.Length -lt 8 + 96 -or (Get-BigEndian $a.Content 16 4) -ne $number) { return 'Nobody can download it in the game.' }
    return "Packs from $(Get-BetaName (Get-BigEndian $a.Content 24 4)) on can download it in the game ($('{0:n1}' -f ((Get-BigEndian $a.Content 72 4) / 1MB)) MB)."
}

# ---- the beta's files
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (-not ('BetaFiles' -as [type]) -or -not ([BetaFiles].GetMethod('Send').GetParameters().Count -eq 6)) {
    Add-Type -ReferencedAssemblies System, System.Core, System.IO.Compression, System.IO.Compression.FileSystem -TypeDefinition @'
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.IO.Compression; using System.Net.Sockets; using System.Text;
public static class BetaFiles {
    // a zip's files with their sizes and CRC32s, from its table of contents
    public static Dictionary<string, string> Contents(string zip) {
        var list = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        using (var s = new FileStream(zip, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)) {
            int tail = (int)Math.Min(s.Length, 65557); var b = new byte[tail]; s.Position = s.Length - tail; Fill(s, b);
            int e = tail - 22; while (e >= 0 && BitConverter.ToUInt32(b, e) != 0x06054b50) e--; if (e < 0) throw new Exception(zip + " is no zip");
            int count = BitConverter.ToUInt16(b, e + 10); uint size = BitConverter.ToUInt32(b, e + 12), at = BitConverter.ToUInt32(b, e + 16);
            var d = new byte[size]; s.Position = at; Fill(s, d); int o = 0;
            for (int i = 0; i < count; i++) {
                int name = BitConverter.ToUInt16(d, o + 28); bool utf8 = (BitConverter.ToUInt16(d, o + 8) & 0x800) != 0;
                string n = (utf8 ? Encoding.UTF8 : Encoding.GetEncoding(437)).GetString(d, o + 46, name).Replace('\\', '/');
                if (!n.EndsWith("/")) list[n] = BitConverter.ToUInt32(d, o + 24) + "/" + BitConverter.ToUInt32(d, o + 16);
                o += 46 + name + BitConverter.ToUInt16(d, o + 30) + BitConverter.ToUInt16(d, o + 32);
            }
        }
        return list;
    }
    static void Fill(Stream s, byte[] b) { int n = 0, k; while (n < b.Length && (k = s.Read(b, n, b.Length - n)) > 0) n += k; if (n < b.Length) throw new EndOfStreamException(); }
    public static byte[] Read(string zip, string name) {
        using (var z = ZipFile.OpenRead(zip)) using (var s = z.GetEntry(name).Open()) using (var m = new MemoryStream()) { s.CopyTo(m); return m.ToArray(); }
    }
    static uint B32(byte[] b, int o) { return (uint)(b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]); }
    static void P32(byte[] b, int o, uint v) { b[o] = (byte)(v >> 24); b[o + 1] = (byte)(v >> 16); b[o + 2] = (byte)(v >> 8); b[o + 3] = (byte)v; }
    // all parts of a file to the server, up to 64 at a time, each again until it says that it has it. 1: complete and right, 2: complete but wrong, 0: no answer any more
    public static int Send(Socket s, byte[] pass, byte[] id, byte[] data, Action<int> progress, uint pack) {
        int count = (data.Length + 1023) / 1024, done = 0, window = 16; var has = new bool[count]; var asked = new long[count]; var clock = Stopwatch.StartNew(); long last = 0;
        uint nonce = (uint)new Random().Next(1, int.MaxValue); var q = new byte[1072]; var a = new byte[2048]; int first = 0; s.ReceiveTimeout = 0; s.Blocking = true;
        P32(q, 0, 0x50554C55); q[4] = 1; q[5] = 14; P32(q, 8, nonce); P32(q, 12, pack); Array.Copy(pass, 0, q, 16, 8); Array.Copy(id, 0, q, 24, 16);
        while (true) {
            long now = clock.ElapsedMilliseconds; if (now - last > 10000) return 0; int onTheirWay = 0;
            while (first < count && has[first]) first++;
            for (int i = first; i < count && onTheirWay < window; i++) {
                if (has[i]) continue; onTheirWay++;
                if (asked[i] != 0 && now - asked[i] < 500) continue;
                if (asked[i] != 0) window = Math.Max(4, window - 1);
                P32(q, 40, (uint)i); int n = Math.Min(1024, data.Length - i * 1024); Array.Copy(data, i * 1024, q, 48, n); Array.Clear(q, 48 + n, 1024 - n);
                s.Send(q); asked[i] = Math.Max(1, now);
            }
            if (!s.Poll(20000, SelectMode.SelectRead)) continue;
            while (s.Available > 0) {
                int n; try { n = s.Receive(a); } catch (SocketException) { break; }
                if (n != 29 || B32(a, 0) != 0x50554C55 || a[5] != 15 || B32(a, 8) != nonce) continue;
                int i = (int)B32(a, 24); if (i >= count) continue; last = clock.ElapsedMilliseconds;
                if (a[28] != 0) return a[28];
                if (!has[i]) { has[i] = true; done++; if (window < 64) window++; if (progress != null) progress(done * 1024); }
            }
        }
    }
}
'@
}
function Get-Hash([byte[]]$data, [string]$kind) { $h = [Security.Cryptography.HashAlgorithm]::Create($kind); try { return , $h.ComputeHash($data) } finally { $h.Dispose() } }
function Get-DiscPath([string]$name) { # where the pack's XML puts a file on the disc; '' = a game can't take another version of it
    $f = [regex]::Escape($packFolder)
    if ($name -match "^$f/Assets/((Common|Race|UI)Assets\.szs)$") { return '/' + $Matches[1] }
    if ($name -match "^$f/Binaries/([^/]+)$" -and $Matches[1] -notin 'CodeR.pul', 'Loader.pul', 'Version.txt') { return '/Binaries/' + $Matches[1] }
    if ($name -match "^$f/Tracks/([^/]+\.szs)$") { return '/Race/Course/' + $Matches[1] }
    if ($name -match "^$f/Ghosts/Experts/([^/]+\.rkg)$") { return '/Experts/' + $Matches[1] }
    if ($name -match "^$f/CTBRSTM/([^/]+)$") { return '/Sound/strm/' + $Matches[1] }
    return ''
}
# What only an install by the launcher can bring: a file of the pack's folder that has no place on the disc (Loader.pul, a list for people), and the XML. Never the
# player's own files. Such files travel in a bundle of their own, named as they lie on the card, with the region 'L' in the list: no disc has it, so every game
# skips them that isn't started by a launcher that installs
function Test-Installable([string]$name) {
    if (-not $firstWithInstall) { return $false }
    $f = [regex]::Escape($packFolder)
    if ($name -match "^$f/My Stuff/") { return $false }
    return ($name -match "^$f/") -or ($p.Xml -and $name -ieq $p.Xml)
}
function Get-CardPath([string]$name) { if ($p.Xml -and $name -ieq $p.Xml) { return '/riivolution/' + ($name -split '/')[-1] }; return '/' + $name }
# A beta's files as its download has them: the track line's are the ones of the beta that the track updates start from, in every beta after it
$tracksZip = ''
function Get-Contents([int]$number, $betas) {
    $all = [BetaFiles]::Contents($betas[$number])
    if (-not $firstWithTracks -or $number -le $firstWithTracks) { return $all }
    if (-not $betas.ContainsKey($firstWithTracks)) { throw "The zip of $(Get-BetaName $firstWithTracks) isn't in $BetaFolder. It has the tracks that every later beta's download starts from: put it back." }
    $script:tracksZip = $betas[$firstWithTracks]
    foreach ($k in @($all.Keys | Where-Object { $_ -match $trackLine })) { [void]$all.Remove($k) }
    $first = [BetaFiles]::Contents($tracksZip)
    foreach ($k in $first.Keys) { if ($k -match $trackLine) { $all[$k] = $first[$k] } }
    return $all
}
function Read-BetaFile([string]$zip, [string]$name) { return , [BetaFiles]::Read($(if ($tracksZip -and $name -match $trackLine) { $tracksZip } else { $zip }), $name) }
function Test-Skipped([string]$name) { return $p.Skip -and $name -match $p.Skip } # in the zips, but no game reads it: neither downloaded nor in the way
function Test-Extra([string]$name) { return $p.Extras -and $name -match $p.Extras } # only an install brings it, and without it nothing is missing
function Test-OldXmlFine([string]$name, $old, $new) { return $p.Xml -and $name -ieq $p.Xml -and $p.XmlFine -and $old.ContainsKey($name) -and @($p.XmlFine[$new[$name]]) -contains $old[$name] } # nor with the older XML

# What packs can become this beta, from which files: @{ Oldest; Files = disc path -> name in the zip (a file of the release each); Bundled = the same for the small
# files (in the bundle); Gone = the disc paths of the files it no longer has (in the bundle); Why = what keeps the next older beta out }. From FirstWithPacks on
# Files and Bundles come from Get-Packing instead (Packed = $true)
function Get-Release([int]$number) {
    $betas = Get-Betas; $code = "$packFolder/Binaries/CodeR.pul"; $left = "$packFolder/Binaries/Version.txt"; $canNew = $number -ge $firstWithNewFiles
    if (-not $betas.ContainsKey($number)) { return @{ Oldest = 0; Why = "there is no zip of $(Get-BetaName $number) in $BetaFolder" } }
    $script:tracksZip = ''
    $new = Get-Contents $number $betas; $files = [ordered]@{}; $bundled = [ordered]@{}; $gone = [ordered]@{}; $oldest = 0; $why = ''
    if (-not $new.ContainsKey($code)) { return @{ Oldest = 0; Why = "$(Get-BetaName $number)'s zip has no CodeR.pul" } }
    $packed = $number -ge $firstWithPacks; $contents = @{}; $plan = $null
    # From FirstWithInstall on the walk back goes on past a beta that changed something no game can use on top of its pack, as long as an install can bring it:
    # $oldest stays where the others have to stop, $launcherOldest goes on (for the list's spare word, UpdateClient.cpp's launcherOldest)
    $installs = $packed -and $firstWithInstall -and $number -ge $firstWithInstall; $isOpen = $true; $launcherOldest = 0; $launcherFiles = @(); $launcherGone = @()
    for ($m = $number - 1; $m -ge $firstWithDownload; $m--) {
        if (-not $betas.ContainsKey($m)) { if ($isOpen) { $why = "there is no zip of $(Get-BetaName $m) to compare with" }; break }
        $old = Get-Contents $m $betas; $contents[$m] = $old
        $changed = @($new.Keys | Where-Object { $_ -ne $left -and -not (Test-Skipped $_) -and (-not $old.ContainsKey($_) -or $old[$_] -ne $new[$_]) } | Sort-Object)
        $removed = @(if ($canNew) { $old.Keys | Where-Object { -not $new.ContainsKey($_) -and (Get-DiscPath $_) -ne '' } | Sort-Object })
        $cant = @($changed | Where-Object { $_ -ne $code -and ((Get-DiscPath $_) -eq '' -or (-not $canNew -and -not $old.ContainsKey($_))) })
        $only = @(); $onlyGone = @()
        if ($installs) {
            $only = @($cant | Where-Object { Test-Installable $_ }); $cant = @($cant | Where-Object { -not (Test-Installable $_) })
            $onlyGone = @($old.Keys | Where-Object { -not $new.ContainsKey($_) -and -not (Test-Skipped $_) -and (Get-DiscPath $_) -eq '' -and (Test-Installable $_) } | Sort-Object)
        }
        $names = { param($list) "$((($list | Select-Object -First 3) -replace ('^' + [regex]::Escape($packFolder) + '/'), '') -join ', ')$(if ($list.Count -gt 3) { " and $($list.Count - 3) more" })" }
        if ($cant.Count -gt 0) { if ($isOpen) { $why = "since $(Get-BetaName $m), $(if ($old.ContainsKey($cant[0])) { 'changed' } else { 'new' }): $(& $names $cant)" }; break }
        $needed = @($only | Where-Object { -not (Test-Extra $_) -and -not (Test-OldXmlFine $_ $old $new) }); $neededGone = @($onlyGone | Where-Object { -not (Test-Extra $_) }) # what a game on top of its pack can't do without
        if ($isOpen -and ($needed.Count + $neededGone.Count) -gt 0) { $isOpen = $false; $why = "since $(Get-BetaName $m), $(if ($needed.Count) { "changed: $(& $names $needed)" } else { "gone: $(& $names $neededGone)" })" }
        if ($packed) {
            $try = Get-Packing @($changed | Where-Object { $_ -ne $code -and $only -notcontains $_ }) $removed $number $m $contents $new
            if ($try.Why) { if ($isOpen) { $why = "since $(Get-BetaName $m), $($try.Why)" }; break }
            $bytes = [long]($new[$code] -split '/')[0] + $try.Bytes
            if ($installs) { foreach ($n in @($code, $left) + $only) { $bytes += [long]($new[$n] -split '/')[0] } } # the launcher's bundle: the whole CodeR.pul once more
            if ($bytes -gt $releaseMax) { if ($isOpen) { $why = "too much changed since $(Get-BetaName $m) ({0:n0} MB)" -f ($bytes / 1MB) }; break } # djserver.py's RELEASE_BYTES_MAX is a little more
            $plan = $try
            if ($isOpen) { $oldest = $m }
            if ($installs) { $launcherOldest = $m; $launcherFiles = @($code, $left) + $only; $launcherGone = $onlyGone }
            continue
        }
        $f2 = [ordered]@{}; foreach ($k in $files.Keys) { $f2[$k] = $files[$k] }
        $b2 = [ordered]@{}; foreach ($k in $bundled.Keys) { $b2[$k] = $bundled[$k] }
        $g2 = [ordered]@{}; foreach ($k in $gone.Keys) { $g2[$k] = $true }
        foreach ($c in $changed) {
            if ($c -eq $code) { continue }
            $d = Get-DiscPath $c
            if ($canNew -and [long]($new[$c] -split '/')[0] -le $bundleMax) { $b2[$d] = $c } else { $f2[$d] = $c }
        }
        foreach ($r in $removed) { $g2[(Get-DiscPath $r)] = $true }
        if ($f2.Count + [int](($b2.Count + $g2.Count) -gt 0) -gt 30) { $why = "more than 30 files changed since $(Get-BetaName $m)"; break }
        $bytes = (@($code) + @($f2.Values) + @($b2.Values) | ForEach-Object { [long]($new[$_] -split '/')[0] } | Measure-Object -Sum).Sum
        if ($bytes -gt 60MB) { $why = "too much changed since $(Get-BetaName $m) ({0:n0} MB)" -f ($bytes / 1MB); break } # djserver.py's RELEASE_BYTES_MAX is a little more
        $files = $f2; $bundled = $b2; $gone = $g2; $oldest = $m
    }
    if ($oldest -eq 0 -and -not $why) { $why = $(if ($number -le $firstWithDownload) { "$(Get-BetaName $number) is the first that can download one" } else { "the first beta that can download another one is $(Get-BetaName $firstWithDownload)" }) }
    if ($packed) { return @{ Oldest = $oldest; Packed = $true; Alone = $(if ($plan) { $plan.Alone } else { @() }); Bundles = $(if ($plan) { $plan.Bundles } else { @() }); Why = $why; Zip = $betas[$number]; Code = $code
            LauncherOldest = $launcherOldest; LauncherFiles = $launcherFiles; LauncherGone = $launcherGone } }
    return @{ Oldest = $oldest; Files = $files; Bundled = $bundled; Gone = @($gone.Keys); Why = $why; Zip = $betas[$number]; Code = $code }
}

# From FirstWithPacks on: the release's files for packs from beta m on, in at most 30 stored files. Each file a game takes has its Since: the first beta after m from which
# on it is as in the new one (or gone): a pack of that beta or newer has it already, and its game skips it (UpdateClient.cpp). The big files go by themselves, the largest
# first, while there is room; all others in bundles, one for each Since (the files that beta brought), so that the bundle of a beta is the same bytes in every release
# after it, and a player who has the update before has it already. A bundle has 64 MB at most (the place the game gives a stored file); without room, the bundles of the
# oldest betas go together. @{ Alone = list of @{ Disc; Name; Size; Since }; Bundles = list of @{ Path; Since; Files = list as Alone; Gone = disc paths }; Bytes; Why }
function Get-Since([string]$name, [int]$number, [int]$m, $contents, $new) {
    $since = $number
    for ($k = $number - 1; $k -gt $m; $k--) {
        $c = $contents[$k]
        $same = $(if ($new.ContainsKey($name)) { $c.ContainsKey($name) -and $c[$name] -eq $new[$name] } else { -not $c.ContainsKey($name) })
        if (-not $same) { break }
        $since = $k
    }
    return $since
}
function Get-BundleSize($files, [int]$gone) { $size = [long](0x20 + 0x60 * ($files.Count + $gone)); foreach ($f in $files) { $size += ($f.Size + 31) -band -32 }; return $size }
function Split-Group($group) { # into bundles of 64 MB at most, the paths in order: a list of @{ Files; Gone }
    $parts = New-Object Collections.ArrayList; $files = New-Object Collections.ArrayList; $gone = @($group.Gone | Sort-Object)
    foreach ($f in @($group.Files | Sort-Object Disc)) {
        $files.Add($f) | Out-Null
        if ((Get-BundleSize $files $(if ($parts.Count -eq 0) { $gone.Count } else { 0 })) -gt $placeMax -and $files.Count -gt 1) {
            $files.RemoveAt($files.Count - 1); $parts.Add(@{ Files = @($files); Gone = $(if ($parts.Count -eq 0) { $gone } else { @() }) }) | Out-Null
            $files = New-Object Collections.ArrayList; $files.Add($f) | Out-Null
        }
    }
    if ($files.Count -gt 0 -or $parts.Count -eq 0) { $parts.Add(@{ Files = @($files); Gone = $(if ($parts.Count -eq 0) { $gone } else { @() }) }) | Out-Null }
    return , $parts
}
function Get-Packing($changed, $removed, [int]$number, [int]$m, $contents, $new) {
    $groups = @{}; $alone = New-Object Collections.ArrayList
    $group = { param([int]$since) if (-not $groups.ContainsKey($since)) { $groups[$since] = @{ Low = $since; Since = $since; Files = New-Object Collections.ArrayList; Gone = New-Object Collections.ArrayList } }; return $groups[$since] }
    foreach ($c in $changed) {
        $size = [long]($new[$c] -split '/')[0]
        if ($size -gt $placeMax - 64KB) { return @{ Why = "$($c -replace ('^' + [regex]::Escape($packFolder) + '/'), '') is larger than 64 MB" } } # (with room for a bundle's header)
        $f = [pscustomobject]@{ Disc = (Get-DiscPath $c); Name = $c; Size = $size; Since = (Get-Since $c $number $m $contents $new) }
        if ($size -gt $bundleMax) { $alone.Add($f) | Out-Null } else { (& $group $f.Since).Files.Add($f) | Out-Null }
    }
    foreach ($r in $removed) { (& $group (Get-Since $r $number $m $contents $new)).Gone.Add((Get-DiscPath $r)) | Out-Null }
    $alone = New-Object Collections.ArrayList (, @($alone | Sort-Object Size -Descending))
    $count = { $n = $alone.Count; foreach ($g in $groups.Values) { $n += (Split-Group $g).Count }; return $n }
    while ((& $count) -gt $storedMax -and $alone.Count -gt 0) { # the smallest big file into the bundle of its beta
        $f = $alone[$alone.Count - 1]; $alone.RemoveAt($alone.Count - 1); (& $group $f.Since).Files.Add($f) | Out-Null
    }
    while ((& $count) -gt $storedMax -and $groups.Count -gt 1) { # the two oldest betas' bundles together
        $keys = @($groups.Keys | Sort-Object); $a = $groups[$keys[0]]; $b = $groups[$keys[1]]
        $b.Low = $a.Low; $b.Files.AddRange($a.Files); $b.Gone.AddRange($a.Gone); $groups.Remove($keys[0])
    }
    if ((& $count) -gt $storedMax) { return @{ Why = "more than $storedMax files that are over 64 MB together" } }
    $bundles = New-Object Collections.ArrayList; $bytes = [long]0; $served = $alone.Count
    foreach ($g in @($groups.Values | Sort-Object Since)) {
        $parts = Split-Group $g
        for ($i = 0; $i -lt $parts.Count; $i++) {
            $path = '/~update/b{0}{1}{2}.pul' -f $g.Low, $(if ($g.Low -ne $g.Since) { "to$($g.Since)" } else { '' }), $(if ($i -gt 0) { "-$($i + 1)" } else { '' })
            $bundles.Add(@{ Path = $path; Since = $g.Since; Files = $parts[$i].Files; Gone = $parts[$i].Gone }) | Out-Null
            $bytes += Get-BundleSize $parts[$i].Files $parts[$i].Gone.Count; $served += $parts[$i].Files.Count + $parts[$i].Gone.Count
        }
    }
    foreach ($f in $alone) { $bytes += $f.Size }
    if ($served -gt $servedMax) { return @{ Why = "more than $servedMax files" } }
    return @{ Alone = @($alone); Bundles = @($bundles); Bytes = $bytes; Why = '' }
}
# The bundle (PulsarEngine/Update/UpdateStorage.cpp reads it): a header (magic LUPB, version 1, count), an entry each (path 0x50, offset, size, flags: 1 = gone, 0),
# then the files, 0x20-aligned with zeros between them. Big-endian
function Get-Bundle([string]$zip, $files, $gone) { # $files: their Disc paths and Names in the zip
    $files = @($files | Where-Object { $null -ne $_ }); $gone = @($gone | Where-Object { $_ }) # (an empty list can come as $null, and @($null) has one)
    $count = $files.Count + $gone.Count; $start = 0x20 + 0x60 * $count
    $head = New-Object 'Collections.Generic.List[byte]'; $body = New-Object 'Collections.Generic.List[byte]'
    Add-BigEndian $head 0x4C555042 4; Add-BigEndian $head 1 4; Add-BigEndian $head $count 4; $head.AddRange((New-Object byte[] 20))
    $entry = { param([string]$path, [uint32]$offset, [uint32]$size, [uint32]$flags)
        $p = [Text.Encoding]::ASCII.GetBytes($path); if ($p.Length -gt 0x4F) { throw "a path is too long for the bundle: $path" }
        $head.AddRange($p); $head.AddRange((New-Object byte[] (0x50 - $p.Length))); Add-BigEndian $head $offset 4; Add-BigEndian $head $size 4; Add-BigEndian $head $flags 4; Add-BigEndian $head 0 4 }
    foreach ($f in $files) {
        $data = Read-BetaFile $zip $f.Name
        & $entry $f.Disc ([uint32]($start + $body.Count)) ([uint32]$data.Length) 0
        $body.AddRange([byte[]]$data); $body.AddRange((New-Object byte[] ((0x20 - $data.Length % 0x20) % 0x20)))
    }
    foreach ($path in $gone) { & $entry $path 0 0 1 }
    $head.AddRange($body)
    return , $head.ToArray()
}
# The launcher's own files in a beta's zip: @{ Files = their names; Gone = the card paths of those that older betas' zips had and this one hasn't;
# Version = the launcher's, as a number (major, minor, patch a byte each); Name = "0.11.0" }, from the meta.xml that the Homebrew Channel reads. $null: none
function Get-Own([int]$number, [string]$zip) {
    if (-not $p.Own -or -not $firstWithSelf -or $number -lt $firstWithSelf) { return $null }
    $names = @([BetaFiles]::Contents($zip).Keys | Where-Object { $_ -match $p.Own } | Sort-Object)
    $meta = @($names | Where-Object { $_ -match '^apps/[^/]+/meta\.xml$' })
    if ($meta.Count -ne 1) { return $null }
    if ([Text.Encoding]::UTF8.GetString([BetaFiles]::Read($zip, $meta[0])) -notmatch '<version>\s*(\d+)\.(\d+)\.(\d+)\s*</version>') { return $null }
    $version = ([int]$Matches[1] -shl 16) -bor ([int]$Matches[2] -shl 8) -bor [int]$Matches[3]; $name = "$($Matches[1]).$($Matches[2]).$($Matches[3])"
    $before = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase); $betas = Get-Betas
    foreach ($m in @($betas.Keys | Where-Object { $_ -lt $number })) { foreach ($k in [BetaFiles]::Contents($betas[$m]).Keys) { if ($k -match $p.Own) { [void]$before.Add($k) } } }
    $gone = @($before | Where-Object { $names -notcontains $_ } | Sort-Object | ForEach-Object { '/' + $_ })
    return @{ Files = $names; Gone = $gone; Version = $version; Name = $name }
}
# its list and root, and everything the server needs: SHA-256 (hex) -> bytes
function Get-Upload([int]$number, [string]$name, [uint32]$serial, $release) {
    $blobs = @{}; $bytes = [uint32[]](0, 0, 0, 0); $codeBytes = [uint32[]](0, 0, 0, 0); $entries = New-Object 'Collections.Generic.List[byte]'; $count = 0; $sinces = New-Object Collections.ArrayList
    $add = { param([int]$region, [int]$kind, [byte[]]$data, [string]$path, [int]$since = 0) # since: Get-Packing's, in the list's u16 that was zero before Beta 112 (0: every game takes it)
        $sha = Get-Hash $data 'SHA256'; $blobs[[BitConverter]::ToString($sha)] = $data; $entries.Add([byte]$region); $entries.Add([byte]$kind); Add-BigEndian $entries ([uint32]$since) 2
        Add-BigEndian $entries $data.Length 4; $entries.AddRange([byte[]]$sha); $entries.AddRange([byte[]]$(if ($kind -eq 1) { Get-Hash $data 'SHA1' } else { New-Object byte[] 20 }))
        $p = [Text.Encoding]::ASCII.GetBytes($path); if ($p.Length -gt 35) { throw "a path is too long: $path" }; $entries.AddRange($p); $entries.AddRange((New-Object byte[] (36 - $p.Length))) }
    $pul = [BetaFiles]::Read($release.Zip, $release.Code); $at = 16
    for ($r = 0; $r -lt 4; $r++) { # CodeR.pul has the code for the discs of all regions, one after the other
        $size = [int](Get-BigEndian $pul (4 * $r) 4); $part = New-Object byte[] $size; [Array]::Copy($pul, $at, $part, 0, $size); $at += $size
        if ([Text.Encoding]::ASCII.GetString($part, 0, 5) -ne 'Kamek') { throw "that zip's CodeR.pul isn't as expected" }
        & $add ([int][char]('PEJK'[$r])) 1 $part ''; $count++; $bytes[$r] += $size; $codeBytes[$r] = $size
    }
    if ($release.Packed) {
        foreach ($f in $release.Alone) { $data = Read-BetaFile $release.Zip $f.Name; & $add 0 2 $data $f.Disc $f.Since; $count++; for ($r = 0; $r -lt 4; $r++) { $bytes[$r] += $data.Length }; [void]$sinces.Add([pscustomobject]@{ Since = $f.Since; Size = $data.Length }) }
        foreach ($b in $release.Bundles) { $data = Get-Bundle $release.Zip $b.Files $b.Gone; & $add 0 2 $data $b.Path $b.Since; $count++; for ($r = 0; $r -lt 4; $r++) { $bytes[$r] += $data.Length }; [void]$sinces.Add([pscustomobject]@{ Since = $b.Since; Size = $data.Length }) }
    }
    else {
        foreach ($path in $release.Files.Keys) { $data = [BetaFiles]::Read($release.Zip, $release.Files[$path]); & $add 0 2 $data $path; $count++; for ($r = 0; $r -lt 4; $r++) { $bytes[$r] += $data.Length } }
        if ($release.Bundled.Count + $release.Gone.Count -gt 0) {
            $data = Get-Bundle $release.Zip @($release.Bundled.Keys | ForEach-Object { [pscustomobject]@{ Disc = $_; Name = $release.Bundled[$_] } }) $release.Gone
            & $add 0 2 $data $bundlePath; $count++; for ($r = 0; $r -lt 4; $r++) { $bytes[$r] += $data.Length }
        }
    }
    # The launcher's files (Test-Installable), in one bundle that every install takes; the list's word that was zero says from which beta on an install can start
    $launcherOldest = 0; $launcherBytes = 0
    if ($release.Packed -and $release.LauncherOldest -gt 0) {
        $data = Get-Bundle $release.Zip @($release.LauncherFiles | ForEach-Object { [pscustomobject]@{ Disc = (Get-CardPath $_); Name = $_ } }) @($release.LauncherGone | ForEach-Object { Get-CardPath $_ })
        & $add ([int][char]'L') 2 $data ('/~update/L{0}.pul' -f $number) 0; $count++; $launcherBytes = $data.Length; $launcherOldest = $release.LauncherOldest
    }
    # The launcher's own files, in a bundle named after its version ("M000B00.pul" is 0.11.0's): part of an install when the launcher that runs may replace
    # itself and is older (UpdateClient.cpp's IsNewerLauncher). Its letter is one more that no disc has
    $ownBytes = 0; $ownName = ''
    $own = if ($launcherOldest -gt 0) { Get-Own $number $release.Zip } else { $null }
    if ($own) {
        $data = Get-Bundle $release.Zip @($own.Files | ForEach-Object { [pscustomobject]@{ Disc = '/' + $_; Name = $_ } }) $own.Gone
        & $add ([int][char]'M') 2 $data ('/~update/M{0:X6}.pul' -f $own.Version) 0; $count++; $ownBytes = $data.Length; $ownName = $own.Name
    }
    $list = New-Object 'Collections.Generic.List[byte]'; Add-BigEndian $list 0x4C55504C 4; Add-BigEndian $list 1 2; Add-BigEndian $list $count 2; Add-BigEndian $list ([uint32]$number) 4; Add-BigEndian $list ([uint32]$launcherOldest) 4; $list.AddRange($entries)
    $listHash = Get-Hash $list.ToArray() 'SHA256'; $blobs[[BitConverter]::ToString($listHash)] = $list.ToArray()
    $root = New-Object 'Collections.Generic.List[byte]'; Add-BigEndian $root 0x4C555052 4; Add-BigEndian $root 1 2; Add-BigEndian $root 0 2; Add-BigEndian $root ([uint32]$number) 4; Add-BigEndian $root $serial 4
    # (without a beta that can use it on top of its pack, the root names the new beta itself: no game qualifies, as with no release at all)
    Add-BigEndian $root ([uint32]$(if ($release.Oldest -gt 0) { $release.Oldest } else { $number })) 4; Add-BigEndian $root $list.Count 4; $root.AddRange([byte[]]$listHash); foreach ($b in $bytes) { Add-BigEndian $root $b 4 }
    $n = [Text.Encoding]::ASCII.GetBytes($name); $root.AddRange($n); $root.AddRange((New-Object byte[] (24 - $n.Length)))
    $root.AddRange((Get-Key).SignData($root.ToArray(), [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1))
    return @{ Root = $root.ToArray(); Blobs = $blobs; Bytes = $bytes; Code = $codeBytes; Since = @($sinces); Launcher = $launcherBytes; Own = $ownBytes; OwnName = $ownName }
}
function Send-Release([int]$number, [string]$name, $release) { # $true: the games get these files from now on
    $serial = [uint32][DateTimeOffset]::UtcNow.ToUnixTimeSeconds(); $up = Get-Upload $number $name $serial $release; $sent = 0; $damaged = 0
    $total = ($up.Blobs.Values | ForEach-Object { $_.Length } | Measure-Object -Sum).Sum
    $udp = New-Object Net.Sockets.UdpClient ([Net.Sockets.AddressFamily]::InterNetwork); $udp.Connect($Server, $Port); $udp.Client.SendBufferSize = 1 -shl 20; $udp.Client.ReceiveBufferSize = 1 -shl 20
    try {
        for (;;) {
            $a = Send-Question $types.Offer $up.Root
            if ($null -eq $a) { throw "$Server doesn't take files: its djserver.py is an older one. (-NoFiles announces the beta without them.)" }
            if ($a.Type -eq $types.Refused -and $a.Content[0] -eq 2 -and $a.Content.Length -eq 5) { $up = Get-Upload $number $name ([uint32]((Get-BigEndian $a.Content 1 4) + 1)) $release; continue }
            if ($a.Type -eq $types.Refused) { throw "The server refused the files: its djserver.py has another public key than this PC's private one." }
            if ($a.Type -eq $types.Published) { Write-Progress -Activity 'Uploading' -Completed; return $true }
            if ($a.Type -ne $types.Wanted -or $a.Content.Length -lt 24) { throw "The server's answer makes no sense." }
            $pass = [byte[]]$a.Content[0..7]
            for ($i = 8; $i -lt $a.Content.Length; $i += 16) {
                $id = [byte[]]$a.Content[$i..($i + 15)]; $start = [BitConverter]::ToString($id); $key = @($up.Blobs.Keys | Where-Object { $_.StartsWith($start) })[0]; if (-not $key) { throw 'The server asks for a file this beta does not have.' }
                $data = [byte[]]$up.Blobs[$key]; $shown = [Diagnostics.Stopwatch]::StartNew()
                $show = [Action[int]] { param($n) if ($shown.ElapsedMilliseconds -gt 200) { $shown.Restart(); Write-Progress -Activity 'Uploading' -Status ('{0:n1} of {1:n1} MB' -f (($sent + $n) / 1MB), ($total / 1MB)) -PercentComplete ([math]::Min(100, 100 * ($sent + $n) / $total)) } }
                $how = [BetaFiles]::Send($udp.Client, $pass, $id, $data, $show, $packId)
                if ($how -eq 0) { throw 'The server stopped answering in the middle of the upload. Nothing has changed for the players: try again.' }
                if ($how -eq 2) { if (++$damaged -gt 3) { throw 'The files keep arriving damaged.' } } else { $sent += $data.Length }
            }
        }
    } finally { $udp.Close() }
}

# ---- the message
function Get-Clean([string]$said) { # what the game can show: plain letters, digits and signs
    $said = $said.Replace([string][char]0x2019, "'").Replace([string][char]0x2018, "'").Replace([string][char]0x201C, '"').Replace([string][char]0x201D, '"')
    $said = $said.Replace([string][char]0x2013, '-').Replace([string][char]0x2014, '-').Replace([string][char]0x2022, '-').Replace([string][char]0x2026, '...').Replace([string][char]0xA0, ' ').Replace("`t", ' ')
    $bad = @($said.ToCharArray() | Where-Object { ([int]$_ -lt 32 -or [int]$_ -gt 126) -and $_ -ne "`n" } | Select-Object -Unique)
    if ($bad.Count -gt 0) { throw "The game can't show: $($bad -join ' ')" }
    return $said
}
function Get-Lines([string]$said) { # long lines go on in the next one; a line --- begins the next page (of 5 lines: the window's)
    $lines = New-Object Collections.ArrayList
    foreach ($line in $said.Replace("`r", '').Trim("`n", ' ').Split("`n")) {
        $line = $line.Trim()
        if ($line -eq '---') { while ($lines.Count % $linesMax -ne 0) { [void]$lines.Add('') }; continue }
        while ($line.Length -gt $lineMax) { $cut = $line.LastIndexOf(' ', $lineMax); if ($cut -le 0) { $cut = $lineMax }; [void]$lines.Add($line.Substring(0, $cut).Trim()); $line = $line.Substring($cut).Trim() }
        [void]$lines.Add($line)
    }
    while ($lines.Count -gt 1 -and $lines[$lines.Count - 1] -eq '') { $lines.RemoveAt($lines.Count - 1) }
    return , [string[]]@($lines)
}
function Get-FirstPage([string[]]$lines) { # what the games from before Beta 112 show: the first 5 lines
    $first = @($lines | Select-Object -First $linesMax); while ($first.Count -gt 1 -and $first[-1] -eq '') { $first = @($first[0..($first.Count - 2)]) }
    return , [string[]]$first
}
function Show-Message([string]$name, [string[]]$lines, [string]$link = '') {
    $width = $lineMax + 4; $pages = [math]::Max(1, [math]::Ceiling($lines.Count / $linesMax))
    for ($page = 0; $page -lt $pages; $page++) {
        $all = @("$name is available!", 'You have (their beta).') + $(if ($pages -gt 1) { @("$name ($($page + 1) of $pages):") } else { @('') }) + @($lines | Select-Object -Skip ($page * $linesMax) -First $linesMax)
        '  +' + ('-' * $width) + '+'
        foreach ($line in $all) { $left = [int][math]::Floor(($width - $line.Length) / 2); '  |' + (' ' * $left) + $line + (' ' * ($width - $left - $line.Length)) + '|' }
        '  +' + ('-' * $width) + '+'
    }
    if ($link) { "  The link (a QR code where the beta can't be downloaded in the game): $link" }
}
function Show-Current([string]$what) { # shows what the games are told now, the old ones and those from $newOn on; the announcement in $script:current
    $now = Get-Current; $long = $null; $script:current = $now
    if ($null -ne $now) { try { $long = Get-Current 2 } catch { $long = $null } }
    if ($null -eq $now) { "$packTitle's games show no message about a new beta $what."; return }
    "$packTitle's games $what say (if theirs is older than $($now.Number)):"; Show-Message $now.Name (Get-Lines $now.Text)
    if ($null -ne $long -and $long.Format -eq 2 -and $long.Serial -eq $now.Serial) { "From $newOn on they show all of it:"; Show-Message $long.Name (Get-Lines $long.Text) $long.Link }
}

Show-Current 'now'; $now = $script:current # (its lines went into $now before, so -Status showed no message)
if ($Status -and $null -ne $now) { Get-WhoCanDownload $now.Number }
if ($Status) { return }
''
$linkFile = Join-Path $KeyFolder 'link.txt'
if ($Link -eq 'none') { $Link = '' }
elseif ($Link) { $Link = $Link.Trim() }
elseif (Test-Path -LiteralPath $linkFile) { $Link = ([IO.File]::ReadAllText($linkFile)).Trim() }
function Test-Link([string]$link) {
    if ($link.Length -gt $linkMax) { throw "The link is too long: at most $linkMax characters." }
    if (@($link.ToCharArray() | Where-Object { [int]$_ -le 32 -or [int]$_ -gt 126 }).Count -gt 0) { throw 'The link has a space or a letter the game can''t show.' }
}
if ($Withdraw) {
    if ($null -eq $now) { return }
    if (-not $Yes -and (Read-Host 'Take this message away? (Y/N)') -notmatch '^\s*y') { 'Nothing changed.'; return }
    $Number = 0; $name = ''; $lines = @(''); $Link = ''
}
else {
    if ($Number -lt 0) {
        $newest = @((Get-Betas).Keys | Sort-Object)[-1]
        $what = if ($p.FirstRelease) { 'Which version is out now?' } else { 'Which beta is out now? Its number' }
        $answer = Read-Host $(if ($newest) { "$what (Enter: $(if ($p.FirstRelease) { Get-BetaName $newest } else { $newest }), the newest zip)" } else { $what })
        if (-not $answer.Trim()) { $answer = "$newest" }
        if ($p.FirstRelease -and $answer -match '^\s*v?5\.0\.(\d{1,5})(\.\d{1,4})?\s*$') { $Number = $p.FirstRelease + [int]$Matches[1] }
        elseif ($answer -match '^\s*(\d{1,6})\s*$') { $Number = [int]$Matches[1] }
        else { throw 'That is no number.' }
    }
    if ($Number -lt 1) { throw 'The number must be 1 or more.' }
    $name = Get-Clean $(if ($Name) { $Name.Trim() } else { Get-BetaName $Number })
    if ($name.Length -gt $nameMax) { throw "The name is too long: at most $nameMax characters." }
    $fits = { param($l) $l.Count -le $longLinesMax -and ($l -join "`n").Length -le $longTextMax }
    if ($Text) { $lines = Get-Lines (Get-Clean $Text.Replace('\n', "`n").Replace('\p', "`n---`n")) }
    else {
        for (;;) {
            "What changed? At most $longLinesMax lines of $lineMax characters (a longer one goes on in the next line). The game shows $linesMax at a time, a line --- begins the next $linesMax;"
            "betas from before $newOn show the first $linesMax. An empty line ends it:"
            $typed = @(); while ($true) { $line = Read-Host '  '; if (-not $line.Trim()) { break }; $typed += $line }
            try { $lines = Get-Lines (Get-Clean ($typed -join "`n")) } catch { "$($_.Exception.Message)"; continue }
            if (& $fits $lines) { break }
            "That makes $($lines.Count) lines ($(($lines -join "`n").Length) characters), and the window has room for $longLinesMax ($longTextMax characters). Once more, shorter:"
        }
    }
    if (-not (& $fits $lines)) { throw "Too long: $($lines.Count) lines ($(($lines -join "`n").Length) characters), and the window has room for $longLinesMax of $lineMax characters ($longTextMax in all)." }
    $release = if ($NoFiles) { @{ Oldest = 0; Why = '-NoFiles' } } else { Get-Release $Number }
    if ($release.Oldest -eq 0 -and -not $Link -and -not $Yes) {
        $Link = (Read-Host "Where can the players get it? A web address for the QR code that the games from $newOn on show (Enter: none)").Trim()
        if ($Link) { Test-Link $Link; [IO.File]::WriteAllText($linkFile, $Link) }
    }
    if ($Link) { Test-Link $Link; if ($PSBoundParameters.ContainsKey('Link') -and $Link -ne 'none') { [IO.File]::WriteAllText($linkFile, $Link) } }
    'The players will see:'; Show-Message $name $lines $Link
    if ($lines.Count -gt $linesMax) { "Betas from before $newOn show the first $linesMax lines." }
    if ($release.Oldest -gt 0) {
        $up = Get-Upload $Number $name 1 $release; $size = $up.Bytes[2]
        if ($release.Packed) {
            $files = @($release.Alone) + @($release.Bundles | ForEach-Object { $_.Files }); $gone = @($release.Bundles | ForEach-Object { $_.Gone }).Count
            $what = @('the code') + @($release.Alone | ForEach-Object { ($_.Disc -split '/')[-1] })
            $inBundles = @($release.Bundles | ForEach-Object { $_.Files } | ForEach-Object { $_.Disc })
            if ($inBundles.Count) { $what += "$($inBundles.Count) more file$(if ($inBundles.Count -ne 1) { 's' }) in $(@($release.Bundles).Count) bundle$(if (@($release.Bundles).Count -ne 1) { 's' }) ($((@($inBundles | ForEach-Object { ($_ -split '/')[1] }) | Sort-Object -Unique) -join ', '))" }
            if ($gone) { $what += "$gone taken away" }
            "Packs from $(Get-BetaName $release.Oldest) on can download it in the game ($('{0:n1}' -f ($size / 1MB)) MB): $($what -join ', ')."
            $mine = $up.Code[2]; foreach ($e in $up.Since) { if ($e.Since -eq 0 -or $e.Since -gt $Number - 1) { $mine += $e.Size } }
            if ($release.Oldest -lt $Number - 1) { "A pack of $(Get-BetaName ($Number - 1)) takes $('{0:n1}' -f ($mine / 1MB)) MB of it, as the games from $newOn on skip what their pack has (older ones take all)." }
        }
        else {
            $what = @('the code') + @($release.Files.Keys | ForEach-Object { ($_ -split '/')[-1] })
            if ($release.Bundled.Count) { $what += "$($release.Bundled.Count) small file$(if ($release.Bundled.Count -ne 1) { 's' }) ($((@($release.Bundled.Keys | ForEach-Object { ($_ -split '/')[1] }) | Sort-Object -Unique) -join ', '))" }
            if ($release.Gone.Count) { $what += "$($release.Gone.Count) taken away" }
            "Packs from $(Get-BetaName $release.Oldest) on can download it in the game ($('{0:n1}' -f ($size / 1MB)) MB): $($what -join ', ')."
        }
        if ($release.Why) { "Older ones only see the message ($($release.Why))." }
    }
    else { "Nobody can download it in the game$(if ($release.LauncherOldest -gt 0) { ' without the launcher' }): $($release.Why). Everybody sees the message$(if ($Link) { ", the games from $newOn on with the QR code of the link" })." }
    if ($release.LauncherOldest -gt 0) {
        if ($release.Oldest -eq 0) { $up = Get-Upload $Number $name 1 $release }
        $all = [long]$up.Launcher; foreach ($e in $up.Since) { $all += $e.Size }
        $extra = @($release.LauncherFiles | Where-Object { $_ -ne $release.Code -and $_ -notmatch '/Version\.txt$' } | ForEach-Object { ($_ -split '/')[-1] })
        "Started by the launcher (games from $(Get-BetaName $firstWithInstall) on, launcher 0.10.0 or newer): packs from $(Get-BetaName $release.LauncherOldest) on download it and the launcher installs it into the pack's folder ($('{0:n1}' -f ($all / 1MB)) MB at most$(if ($extra.Count) { ", with $($extra -join ', ')" }))."
        if ($up.OwnName) { "With it comes launcher $($up.OwnName) ($('{0:n1}' -f ($up.Own / 1MB)) MB), for a launcher from 0.11.0 on that is older: it replaces itself and starts anew (games from $(Get-BetaName $firstWithSelf) on)." }
    }
    if (-not $Yes -and (Read-Host "Send it to all $packTitle players? (Y/N)") -notmatch '^\s*y') { 'Nothing was sent.'; return }
}

function Get-Announcement([uint32]$serial, [int]$format = 1) { # signed. Format 1: the first page, for the games from before Beta 112; 2: all of it and the link
    $text = $(if ($format -eq 2) { $lines -join "`n" } else { (Get-FirstPage $lines) -join "`n" })
    $nameBytes = [Text.Encoding]::ASCII.GetBytes($name); $textBytes = [Text.Encoding]::ASCII.GetBytes($text); $linkBytes = [Text.Encoding]::ASCII.GetBytes($(if ($format -eq 2) { $Link } else { '' }))
    $b = New-Object 'Collections.Generic.List[byte]'
    Add-BigEndian $b 0x4C555044 4; Add-BigEndian $b $format 2; Add-BigEndian $b 0 2; Add-BigEndian $b ([uint32]$Number) 4; Add-BigEndian $b $serial 4
    Add-BigEndian $b $nameBytes.Length 2; Add-BigEndian $b $textBytes.Length 2
    if ($format -eq 2) { Add-BigEndian $b $linkBytes.Length 2; Add-BigEndian $b 0 2 }
    if ($nameBytes.Length -gt 0) { $b.AddRange($nameBytes) }; if ($textBytes.Length -gt 0) { $b.AddRange($textBytes) }; if ($linkBytes.Length -gt 0) { $b.AddRange($linkBytes) }
    $b.AddRange((Get-Key).SignData($b.ToArray(), [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1))
    return , $b.ToArray()
}
if (-not $Withdraw -and ($release.Oldest -gt 0 -or $release.LauncherOldest -gt 0)) { [void](Send-Release $Number $name $release); 'The files are on the server.' }
if ($FilesOnly) { "Only the files: what $packTitle's games are told is unchanged."; exit 0 }
# The long one first (the games get it once the short one with its serial is there), then the short one. A refused serial (the last one was signed later than now: in the
# same second, or with a wrong clock) gives the next try a later one
$long = -not $Withdraw -and ($lines.Count -gt (Get-FirstPage $lines).Count -or $Link); $longTaken = $false
$serial = [uint32][DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
for ($try = 0; ; $try++) {
    if ($try -ge 4) { throw "The server keeps refusing it as not newer. Ask what it has with: announce.ps1 -Status" }
    if ($long) {
        $a = Send-Question $types.Publish (Get-Announcement $serial 2)
        if ($null -eq $a) { throw "$Server didn't answer. Ask what it has with: announce.ps1 -Status" }
        if ($a.Type -eq $types.Refused -and $a.Content[0] -eq 2 -and $a.Content.Length -eq 5) { $serial = [uint32]([math]::Max($serial, (Get-BigEndian $a.Content 1 4) + 1)); continue }
        if ($a.Type -eq $types.Refused) { $long = $false; 'The server is from before Beta 112 (no long notes): only the first page goes out.' }
        elseif ($a.Type -ne $types.Published) { throw "The server's answer makes no sense." }
        else { $longTaken = $true }
    }
    $a = Send-Question $types.Publish (Get-Announcement $serial 1)
    if ($null -ne $a -and $a.Type -eq $types.Refused -and $a.Content[0] -eq 2 -and $a.Content.Length -eq 5) { $serial = [uint32]([math]::Max($serial, (Get-BigEndian $a.Content 1 4) + 1)); continue }
    break
}
if ($null -eq $a) { throw "$Server didn't answer. Ask what it has with: announce.ps1 -Status" }
if ($a.Type -eq $types.Refused) { throw "The server refused it: its djserver.py has another public key than this PC's private one." }
if ($a.Type -ne $types.Published) { throw "The server's answer makes no sense." }
$now = Get-Current
if ($Withdraw) { if ($null -ne $now) { throw 'The server still has a message.' }; "Done: $packTitle's games show no message any more." }
else {
    if ($null -eq $now -or $now.Serial -ne $serial) { throw "The server doesn't have the new message." }
    if ($longTaken) { $now2 = Get-Current 2; if ($null -eq $now2 -or $now2.Format -ne 2 -or $now2.Serial -ne $serial) { throw "The server doesn't give the games from Beta 112 on the long notes." } }
    "Done: $packTitle's games older than $name show this message from their next start on."
}
if ($a.Content[0] -eq 0) { "But the server only keeps it until it is restarted: its djserver.service has no StateDirectory line (README.md, ""New betas"")." }

# ---- the Luminous & Classic Launcher (PC): the announced beta goes to its GitHub releases too (see the top)
function Find-Python { # a Python 3 to run the upload with
    foreach ($candidate in @((Join-Path $env:LOCALAPPDATA 'Programs\Triforce\tools\python\python.exe'), 'py', 'python')) {
        $command = Get-Command $candidate -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $command) { continue }
        $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        try { $version = & $command.Source -c 'import sys; print(sys.version_info[0])' 2>$null } catch { $version = '' } finally { $ErrorActionPreference = $old }
        if ("$version".Trim() -eq '3') { return $command.Source }
    }
    return $null
}
function Publish-LauncherRelease { # $true when it is on GitHub (or was already). Everything it says goes to the screen, so that only that is returned
    if ($NoRelease) { Write-Host 'Not put on GitHub for the Luminous & Classic Launcher (-NoRelease).'; return $true }
    $tool = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\.claude\tools\releases\publish_pack_release.py'))
    $again = "python -I ""$tool"" --pack $($Pack.ToLowerInvariant()) --number $Number --auto"
    if (-not (Test-Path -LiteralPath $tool)) { Write-Host "Not put on GitHub for the Luminous & Classic Launcher: $tool isn't there." -ForegroundColor Red; return $false }
    $py = Find-Python
    if (-not $py) { Write-Host "Not put on GitHub for the Luminous & Classic Launcher: no Python 3 here. With one: $again" -ForegroundColor Red; return $false }
    $notes = [IO.Path]::GetTempFileName()
    try {
        [IO.File]::WriteAllText($notes, (@($lines | Where-Object { $_ -ne '---' }) -join "`n"), (New-Object Text.UTF8Encoding $false))
        Write-Host ''; Write-Host 'For the Luminous & Classic Launcher (GitHub, Renverse420/Luminous-Classic-Releases):'
        $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        try { & $py -I -u $tool --pack $Pack.ToLowerInvariant() --number $Number --auto --notes-file $notes | Out-Host; $code = $LASTEXITCODE } finally { $ErrorActionPreference = $old }
        if ($code -ne 0) { Write-Host "The games have the message, but putting the beta on GitHub failed (above). To try again: $again" -ForegroundColor Red; return $false }
        return $true
    }
    finally { Remove-Item -LiteralPath $notes -ErrorAction SilentlyContinue }
}
if (-not $Withdraw -and -not $testRun) { if (-not (Publish-LauncherRelease)) { exit 3 } }
