# Tells the players' games that a new beta is out: "Beta 92 is available!" in their main menu, with what changed (PulsarEngine/Network/UpdateCheck).
# The announcement is signed with the pack's private key, which only this PC has, and goes to the room server (djserver.py), which the games ask.
#   announce.ps1                     asks for the beta's number and what changed, shows the message, and sends it after a Yes
#   announce.ps1 -Number 92 -Text 'New cups\nFixed the item wheel'   without those questions; -Yes: without the last one too
#   announce.ps1 -Withdraw           no message any more (until the next announcement)
#   announce.ps1 -Status             only says what the games are told now
# The key:
#   announce.ps1 -NewKey             makes it, once. Never replaces one: the games out there only believe the key they know
#   announce.ps1 -ShowKey            its public half, as PulsarEngine/Network/UpdateKey.hpp and djserver.py have it (-ShowKey -As Game, -As Server)
#   announce.ps1 -BackupKey x.key    a copy of it, locked with a password you choose; -RestoreKey x.key puts it back, on a new PC for example
# -Server, -Port, -KeyFolder are for tests
param([int]$Number = -1, [string]$Name = '', [string]$Text = '', [switch]$Withdraw, [switch]$Status, [switch]$Yes, [switch]$NewKey, [switch]$ShowKey, [string]$As = '',
    [string]$BackupKey = '', [string]$RestoreKey = '', [string]$Password = '', [string]$Server = 'server.renverse.xyz', [int]$Port = 47800, [string]$KeyFolder = '')
$ErrorActionPreference = 'Stop'
trap { Write-Host "$($_.Exception.Message)" -ForegroundColor Red; exit 1 } # only what went wrong, without PowerShell's own details
if (-not $KeyFolder) { $KeyFolder = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Luminous Update Key' }
$keyFile = Join-Path $KeyFolder 'update-key.dat'
$betaFolder = (Join-Path $env:USERPROFILE 'Desktop\Dolphin-x64\User\Load\Riivolution') # make-beta-zip.ps1's
# what the game's window has room for (PulsarEngine/Network/UpdateCheck.hpp, djserver.py)
$lineMax = 32; $linesMax = 5; $nameMax = 20; $textMax = 180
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
update-key.dat is the private key that signs the "new beta" messages in the pack's main menu.

- Never share it or upload it: whoever has it can put any message in front of every player.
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
    if (-not $As -or $As -eq 'Game') { if (-not $As) { 'For PulsarEngine/Network/UpdateKey.hpp:' }; Get-PublicKeyText 'Game' }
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
$types = @{ Ask = 1; News = 2; None = 3; Publish = 4; Published = 5; Refused = 6 }
function Send-Question([int]$type, [byte[]]$content = @()) { # the answer's type and content, or nothing if there is none
    $nonce = [uint32](Get-Random -Minimum 1 -Maximum 2147483647)
    $q = New-Object 'Collections.Generic.List[byte]'
    Add-BigEndian $q 0x50554C55 4; $q.Add(1); $q.Add([byte]$type); Add-BigEndian $q $content.Length 2; Add-BigEndian $q $nonce 4; Add-BigEndian $q 0 4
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
                    $length = Get-BigEndian $a 6 2; if ($a.Length -ne 16 + $length) { continue }
                    return @{ Type = [int]$a[5]; Content = $(if ($length -gt 0) { [byte[]]$a[16..(15 + $length)] } else { [byte[]]@() }) }
                }
            } catch [Net.Sockets.SocketException] {} # nothing came in time
        }
    } finally { $udp.Close() }
}
function Read-Announcement([byte[]]$b) { # what it says, if it is signed with this key
    $end = 20 + (Get-BigEndian $b 16 2) + (Get-BigEndian $b 18 2)
    if ((Get-BigEndian $b 0 4) -ne 0x4C555044 -or $b.Length -ne $end + 256) { throw "The server's answer isn't an announcement." }
    $ok = (Get-Key).VerifyData([byte[]]$b[0..($end - 1)], [byte[]]$b[$end..($b.Length - 1)], [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $said = [Text.Encoding]::ASCII.GetString($b, 20, $end - 20); $nameLength = [int](Get-BigEndian $b 16 2)
    return [pscustomobject]@{ Number = Get-BigEndian $b 8 4; Serial = Get-BigEndian $b 12 4; Name = $said.Substring(0, $nameLength); Text = $said.Substring($nameLength); Signed = $ok }
}
function Get-Current { # what the games are told now: an announcement, or nothing. Throws if the server doesn't say
    $a = Send-Question $types.Ask
    if ($null -eq $a) { throw "$Server doesn't answer questions about new betas: it is down, or its djserver.py is an older one." }
    if ($a.Type -eq $types.None) { return $null }
    $now = Read-Announcement $a.Content
    if (-not $now.Signed) { throw "The server has an announcement that isn't signed with this PC's key." }
    return $now
}

# ---- the message
function Get-Clean([string]$said) { # what the game can show: plain letters, digits and signs
    $said = $said.Replace([string][char]0x2019, "'").Replace([string][char]0x2018, "'").Replace([string][char]0x201C, '"').Replace([string][char]0x201D, '"')
    $said = $said.Replace([string][char]0x2013, '-').Replace([string][char]0x2014, '-').Replace([string][char]0x2022, '-').Replace([string][char]0x2026, '...').Replace([string][char]0xA0, ' ').Replace("`t", ' ')
    $bad = @($said.ToCharArray() | Where-Object { ([int]$_ -lt 32 -or [int]$_ -gt 126) -and $_ -ne "`n" } | Select-Object -Unique)
    if ($bad.Count -gt 0) { throw "The game can't show: $($bad -join ' ')" }
    return $said
}
function Get-Lines([string]$said) { # long lines go on in the next one
    $lines = @()
    foreach ($line in $said.Replace("`r", '').Trim("`n", ' ').Split("`n")) {
        $line = $line.Trim()
        while ($line.Length -gt $lineMax) { $cut = $line.LastIndexOf(' ', $lineMax); if ($cut -le 0) { $cut = $lineMax }; $lines += $line.Substring(0, $cut).Trim(); $line = $line.Substring($cut).Trim() }
        $lines += $line
    }
    return , $lines
}
function Show-Message([string]$name, [string[]]$lines) {
    $all = @("$name is available!", 'You have (their beta).', '') + $lines; $width = $lineMax + 4
    '  +' + ('-' * $width) + '+'
    foreach ($line in $all) { $left = [int][math]::Floor(($width - $line.Length) / 2); '  |' + (' ' * $left) + $line + (' ' * ($width - $left - $line.Length)) + '|' }
    '  +' + ('-' * $width) + '+'
}

$now = Get-Current
if ($null -eq $now) { 'The games show no message about a new beta now.' } else { "The games now say (if theirs is older than $($now.Number)):"; Show-Message $now.Name (Get-Lines $now.Text) }
if ($Status) { return }
''
if ($Withdraw) {
    if ($null -eq $now) { return }
    if (-not $Yes -and (Read-Host 'Take this message away? (Y/N)') -notmatch '^\s*y') { 'Nothing changed.'; return }
    $Number = 0; $name = ''; $lines = @('')
}
else {
    if ($Number -lt 0) {
        $newest = @(Get-ChildItem -LiteralPath $betaFolder -File -ErrorAction SilentlyContinue | ForEach-Object { if ($_.Name -match '^Luminous Redux v2 Beta (\d+)\.*\.zip$') { [int]$Matches[1] } } | Sort-Object)[-1]
        $answer = Read-Host $(if ($newest) { "Which beta is out now? Its number (Enter: $newest, the newest zip)" } else { 'Which beta is out now? Its number' })
        if (-not $answer.Trim()) { $answer = "$newest" }
        if ($answer -notmatch '^\s*(\d{1,6})\s*$') { throw 'That is no number.' }
        $Number = [int]$Matches[1]
    }
    if ($Number -lt 1) { throw 'The number must be 1 or more.' }
    $name = Get-Clean $(if ($Name) { $Name.Trim() } else { "Beta $Number" })
    if ($name.Length -gt $nameMax) { throw "The name is too long: at most $nameMax characters." }
    if ($Text) { $lines = Get-Lines (Get-Clean $Text.Replace('\n', "`n")) }
    else {
        for (;;) {
            "What changed? At most $linesMax lines of $lineMax characters (a longer one goes on in the next line). An empty line ends it:"
            $typed = @(); while ($true) { $line = Read-Host '  '; if (-not $line.Trim()) { break }; $typed += $line }
            try { $lines = Get-Lines (Get-Clean ($typed -join "`n")) } catch { "$($_.Exception.Message)"; continue }
            if ($lines.Count -le $linesMax) { break }
            "That makes $($lines.Count) lines, and the window has room for $linesMax. Once more, shorter:"
        }
    }
    if ($lines.Count -gt $linesMax -or ($lines -join "`n").Length -gt $textMax) { throw "Too long: $($lines.Count) lines, and the window has room for $linesMax of $lineMax characters." }
    'The players will see:'; Show-Message $name $lines
    if (-not $Yes -and (Read-Host 'Send it to everybody? (Y/N)') -notmatch '^\s*y') { 'Nothing was sent.'; return }
}

function Get-Announcement([uint32]$serial) { # signed
    $nameBytes = [Text.Encoding]::ASCII.GetBytes($name); $textBytes = [Text.Encoding]::ASCII.GetBytes($lines -join "`n")
    $b = New-Object 'Collections.Generic.List[byte]'
    Add-BigEndian $b 0x4C555044 4; Add-BigEndian $b 1 2; Add-BigEndian $b 0 2; Add-BigEndian $b ([uint32]$Number) 4; Add-BigEndian $b $serial 4
    Add-BigEndian $b $nameBytes.Length 2; Add-BigEndian $b $textBytes.Length 2
    if ($nameBytes.Length -gt 0) { $b.AddRange($nameBytes) }; if ($textBytes.Length -gt 0) { $b.AddRange($textBytes) }
    $b.AddRange((Get-Key).SignData($b.ToArray(), [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1))
    return , $b.ToArray()
}
$serial = [uint32][DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
$a = Send-Question $types.Publish (Get-Announcement $serial)
if ($null -ne $a -and $a.Type -eq $types.Refused -and $a.Content[0] -eq 2 -and $a.Content.Length -eq 5) { # the last one was signed later than now: in the same second, or with a wrong clock
    $serial = [uint32]((Get-BigEndian $a.Content 1 4) + 1); $a = Send-Question $types.Publish (Get-Announcement $serial)
}
if ($null -eq $a) { throw "$Server didn't answer. Ask what it has with: announce.ps1 -Status" }
if ($a.Type -eq $types.Refused) { throw "The server refused it: its djserver.py has another public key than this PC's private one." }
if ($a.Type -ne $types.Published) { throw "The server's answer makes no sense." }
$now = Get-Current
if ($Withdraw) { if ($null -ne $now) { throw 'The server still has a message.' }; 'Done: the games show no message any more.' }
else { if ($null -eq $now -or $now.Serial -ne $serial) { throw "The server doesn't have the new message." }; "Done: games older than Beta $Number show this message from their next start on." }
if ($a.Content[0] -eq 0) { "But the server only keeps it until it is restarted: its djserver.service has no StateDirectory line (README.md, ""New betas"")." }
