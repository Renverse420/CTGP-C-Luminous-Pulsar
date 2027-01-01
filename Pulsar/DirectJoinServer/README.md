# Direct Join room server

The room server lets Direct Join players connect without forwarding a port. A host's game registers its room
code with the server. When a guest types that code, the server tells the guest where the host is and tells the
host where the guest is, and both games send packets to each other at the same moment, which opens their routers
for each other ("UDP hole punching"). In rooms of 3 or more, the guests then connect to each other the same way,
without the server; until they have, or if two of them can't, the host passes their data on. Race traffic never
goes through the server: it only introduces players, so it adds no lag and needs almost no bandwidth.

Since 2026-12-13 it also finds **worldwide rooms**: a game that looks for a worldwide race is told which console to join, and that
console is told to expect it. The newest `djserver.py` is needed for that (see "Updating" below); friend rooms work with any version.

Since later that day it also checks **who may speak for a room** (see "Whose room is it" below). Older versions took anybody who sent a
host's profile id for that host, so somebody else could have a room's guests sent to them: replace an older `djserver.py` with this one.
`check_server.py` tells which one a server runs.

Since 2026-12-16 it also tells the games **which beta is the newest**, for the message in the pack's main menu, and gives them **that beta's files**, for the
message's Download button (see "New betas" below).

Since 2026-12-18 it serves **two packs**, Luminous Redux and CTGP Classic. Rooms and worldwides need nothing for that: a pack's games only meet its own (the
room key, the worldwide pool). New betas do: each pack has its own announcements, files and key. A game says which pack it is in its questions (CTGP Classic's
code sends 0x29C); every Luminous Redux game sends 0, as all of them did before, so they need no new code.

Since 2026-12-26 it also keeps each pack's **track updates**: new tracks, cups and battle arenas that the pack's project managers publish without a new beta (see
"Track updates" below). That part is a file of its own, `djtracks.py`; without it everything else works as always.

Files here:

| File | What it is |
| --- | --- |
| `djserver.py` | The server. Python 3.7 or newer (3.9 for the track updates), nothing else to install. |
| `djtracks.py` | Its part for the track updates. Goes next to `djserver.py`. |
| `djserver.service` | Runs it as a service on Linux (systemd), restarting it if it stops. |
| `check_server.py` | Tests a running server from any PC. |
| `Announce Beta.bat` | Tells all players of one pack that a new beta is out, and uploads its files. It asks which pack (1 = Luminous Redux, 2 = CTGP Classic). Double-click it on the PC that has the keys. |
| `announce.ps1` | What it runs, with more options (its first lines list them). |

What this page names under `.claude/` (tests, scripts, `tracktool.exe`) isn't in the public repository, and neither is the Track Tool. For a server of your own, the first
lines of `djtracks.py` have the formats and every question it answers.

## What you need

- A machine that is always on and has a public IPv4 address, such as a free cloud VM (for example Oracle Cloud's
  "Always Free" VMs) or a small rented server. Only this machine needs an open port; players need nothing.
- One UDP port open on it. The default is 47800. Since Beta 112 the same number as a TCP port too, for the in-game downloads of new betas (optional:
  without it the games take the files in UDP parts, several times slower).
- For the track updates also **TCP port 47802** (`--public-api` in `djserver.service`): the Track Tool publishes through it, and the PC launcher asks there. The games don't use it.

## 1. Set up the machine

These steps assume Ubuntu, which comes with Python 3.

1. Create the VM, note its **public IP address**, and log in with SSH.
2. In the cloud provider's firewall, allow incoming **UDP port 47800** from anywhere (`0.0.0.0/0`), **TCP port 47800** for the beta downloads and
   **TCP port 47802** for the track updates.
   On Oracle Cloud that is an "ingress rule" in the VM's network security list.
3. Allow the same port in the VM's own firewall:
   - Oracle Cloud's Ubuntu images block everything but SSH by default:
     ```
     sudo iptables -I INPUT -p udp --dport 47800 -j ACCEPT
     sudo iptables -I INPUT -p tcp --dport 47800 -j ACCEPT
     sudo iptables -I INPUT -p tcp --dport 47802 -j ACCEPT
     sudo netfilter-persistent save
     ```
   - On images that use ufw: `sudo ufw allow 47800/udp`, `sudo ufw allow 47800/tcp` and `sudo ufw allow 47802/tcp`
   - With nftables (the rented server's, `/etc/nftables.conf`): the lines `tcp dport 47800 accept` and `tcp dport 47802 accept` next to `udp dport 47800 accept`, checked with
     `nft -c -f /etc/nftables.conf`, applied with `systemctl reload nftables`

## 2. Install the server

From your PC, copy the four files over (replace `ubuntu@203.0.113.10` with your user and IP):

```
scp djserver.py djrooms.py djtracks.py djserver.service ubuntu@203.0.113.10:/tmp/
```

Then, on the VM:

```
sudo mkdir -p /opt/djserver
sudo mv /tmp/djserver.py /tmp/djrooms.py /tmp/djtracks.py /opt/djserver/
sudo mv /tmp/djserver.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now djserver
sudo systemctl status djserver
```

`status` should say "active (running)". The service starts again by itself after a reboot.

## 3. Check it from your PC

```
python check_server.py 203.0.113.10
```

It should end with "All good: the server works." If the register step gets no answer, the port is still
closed in one of the two firewalls from step 1.

## 4. Point the game at it

The address is built into the code: `traversalServerHost` (a domain name or an IP address) and `traversalServerPort`
near the top of `PulsarEngine/DirectJoin/DirectJoinEntry.cpp`. It is `server.renverse.xyz`, port 47800. To use
another server, change them and rebuild `CodeR.pul`; everybody needs that same `CodeR.pul`. An empty name turns
the room server off.

When a host creates a room, the code screen then shows **Room server: connected**, and in the room a bubble shows
**SERVER: CONNECTED**. Other things they can show:

- **no answer**: the server didn't reply (it's down, or the port is closed).
- **not found**: the server's name couldn't be found.
- **code in use**: the room of this code is somebody else's at that moment. That is another host behind the same public address, or
  the host's own game of a moment ago that was closed without leaving the room: the game keeps asking every 10 seconds, and has its
  room back about 25 seconds after the old game's last message (Beta 37 and older stop asking: open the room again).

## Whose room is it

A guest is sent to whatever address a room is registered at. So the server lets nobody but a room's host register it, move it or close
it:

- **The host's token.** With its first message the host's game sends a random number that only it and the server know. Every later
  message for that room must carry it. A host's profile id is not enough any more: everybody the host plays with can read that.
- **The code's own address.** A room code is made from the host's public address. A game that registers a code from the very address
  the code stands for is that code's host: it gets the room even if somebody else registered the code first, and from then on nobody
  at another address can register that code for 30 days (the server keeps this in memory, so a restart forgets it).
- **Hosts it can't check** (the game couldn't find its public address, sits behind a second router, or reaches the server from another
  address than its code's): their room belongs to whoever registers the code first, and is then kept by the token.
- **Older games** (Beta 37 and older) send no token. Their room is kept by the profile id and the address it was
  registered from.
- The server never passes on a profile id or a token.
- Worldwide: a game on the list is known by its profile id and the address it sends from (and its token while it is there), so nobody
  elsewhere can change its entry or take it off the list.

Two limits. Players behind one public address (one home, or an internet provider that shares one address between customers) can't be
told apart by address. And players the server sees at a home-network address, which are those on its own network, are taken at their
word about their public address: run the server where it sees the internet's players at their real addresses (a plain port forward
does that; a proxy or a container network that hides them doesn't).

**A room that goes on without its first host** (`djrooms.py`, since Luminous Redux Beta 178 and CTGP Classic v5 Beta 66). In a friend room
another console hosts when the host is gone, and the room keeps its code:

- The room itself has a number that only those in it know: the first host's game draws it, and a player gets it when the host lets them
  in. The host tells the server about its room every 3 seconds, with that number.
- Nobody takes a room from a host that has players with it and is heard from. The next console gets it when the host says that it leaves,
  when nothing has come from it for 10 seconds, or when it says that it's alone while the other one isn't: it lost its connection, and
  the others play on without it.
- Once somebody has come in to watch without the host's yes, or was kicked, the room only goes at once to an address that the server knows
  from it: a host's, one that has looked up its code, or one that the host has let in. Any other has to wait 10 seconds longer, and only
  gets it if nobody else hosts it by then.
- The room's code leads to the new host from then on, unless the address the code stands for has opened another room with it.
- A player who lost the connection asks for the room by its number and is sent to its host, whoever that is by now.
- Without `djrooms.py` next to it, the server works as before, and says so in its log when it starts.

**The lists of rooms** (`djrooms.py`): worldwides since Luminous Redux Beta 179 and CTGP Classic v5 Beta 67, friend rooms since Beta 180 and
v5 Beta 68 (Find a Room). A game that asks gets up to 20 rooms with the host's name, the number of players, what they play, and whether the
room is in its lobby, voting, racing or full. There are no addresses, room codes or profile ids in a list. At most 3 rooms of one address are
in it, and the full ones are left out first. A friend room stays out of it when its host has set Find a Room to Hidden in the Host Settings.

**Asking a friend room's host** (Find a Room):

- A room in its lobby: the server passes the question on, and the player waits for the answer. No answer within a minute is a no.
- A room that isn't in its lobby: the player comes in to watch, and the host is asked at the next vote.
- After a no, or when the host has kicked them, a player can't ask that room again for 10 minutes.
- No more than 2 questions of one address are open at a room at a time.

`check_server.py` plays somebody who wants a host's room with the host's profile id ("the host's profile id alone doesn't get somebody
else the room", "nor does it close the room", "worldwide: nobody else can take a game off the list").

## Worldwide rooms

Nothing to set up: the same server, the same port. In the game, "Worldwide" (after picking Direct Connection) asks this server for
players. Without a server that knows worldwide rooms, the game says after a few seconds that the room server didn't answer.

- The server only names who to join. Who hosts a room, the votes and the races are between the consoles, as in friend rooms.
- A game is sent to the fullest room that is open. While a room is only closed for a moment (its race is about to start), the others
  wait for it, so that everybody ends up in the same room. With no room at all, the newer of two games joins the one that has been
  looking longer.
- A game that stops looking, or leaves, is forgotten at once, or after 30 seconds without a message from it.
- `check_server.py` tests this as well (the lines starting with "worldwide:").
- The activity line in the log also counts worldwide rooms and games that are looking.

### Who plays: the Discord bot

Since Beta 113 a room's host also says who plays in its room (Mii names, friend codes, VR or BR, and whether the room votes or races),
and a game that looks alone says who it is. The server keeps that for a program on the same machine: `GET http://127.0.0.1:47801/worldwide`
answers JSON with the rooms and the games that look (the notes at the top of `djserver.py`, "6 ROSTER" and "The worldwide API"). No room
keys or addresses are in it.

- The pack's Discord bot (lumbot, `/opt/lumbot` on the rented server) asks it at each check. It keeps one message per room in its
  channel, next to the Retro WFC rooms, and one message of who is searching. An rwfc.net outage leaves these messages alone.
- It listens on this machine only (`--api 127.0.0.1:47801`, the default; `--api ""` turns it off). Don't open it in the firewall.
- **The public list** (since 2026-12-21): `--public-api 0.0.0.0:47802` (in `djserver.service`) answers the same `GET /worldwide` to anyone, for the
  Luminous & Classic Launcher's Direct Connection tab: a copy at most 2 s old, 2 questions a second per address (4 at once), 8 connections per
  address. TCP 47802 is open in the firewall for it. It shows what the Discord bots already post. Besides it only the track updates are there (`/tracks/...`,
  see "Track updates"), and nothing else of the server (any other path: 404). 200 connections in all.
- A room whose host plays an older beta shows its player count only.
- Tests: `.claude/tools/autotest/test_djserver.py`, and the bot's own in `.claude/tools/lumbot` (its readme.txt).

## New betas

From Beta 91 on, the pack's main menu tells a player once per start of the game that a newer beta is out, and what changed in it. From Beta 92 on, the game
can also download it. From Beta 95 on, the license page has a round **Check for Updates** button, which says which beta the player has and asks again at any time:

```
Beta 93 is available!
You have Beta 92.

- New cup organizer
- Fixed the item wheel

[ Download (688 KB) ]   [ Not Now ]
```

**To announce one**, put the new beta where the players get it, then double-click `Announce Beta.bat`. It asks which pack the beta is for:

| Choice | Pack | Its betas (the zips it compares) | Its names | Its key |
| --- | --- | --- | --- | --- |
| 1 | Luminous Redux | `Desktop\Dolphin-x64\User\Load\Riivolution`, "Luminous Redux v2 Beta N.zip" | Beta N | `Documents\Luminous Update Key` |
| 2 | CTGP Classic | `Desktop\CLASSIC\User\Load\Riivolution`, "CTGP Classic v5 Beta N.zip" | v5 Beta N | `Documents\CTGP Classic Update Key` |

Then it asks for the beta's number (it suggests the newest zip's of that pack) and for what changed (up to 20 lines of 32 characters, 600 characters in all; the game
shows 5 at a time, with arrows to turn the pages, and a line `---` begins the next page; games from before Beta 112 show the first 5 lines), shows the message
and who can download the beta in the game, and sends it all after a Yes. The pack's games show it from their next start on, to everybody whose beta has a
lower number; the other pack's games never see it. Nothing is announced by itself: a beta that was only zipped stays unannounced. The other things it can
do (each with `-Pack Luminous` or `-Pack Classic`, else it asks):

```
powershell -ExecutionPolicy Bypass -File announce.ps1 -Pack Classic -Status       what the games are told now
powershell -ExecutionPolicy Bypass -File announce.ps1 -Pack Classic -Withdraw     no message any more
powershell -ExecutionPolicy Bypass -File announce.ps1 -Pack Classic -NoFiles      the message alone, without a download
powershell -ExecutionPolicy Bypass -File announce.ps1 -Pack Luminous -Link https://...   where the beta's zip is (100 characters at most)
```

**The link** (since Beta 112): for a beta that can't be downloaded in the game, the window has a **QR Code** button next to OK, which shows the link as a QR code
and in letters under it, so that a player can open it on a phone. The script keeps the last link (`link.txt` next to the key) for the next announcements and asks for
one when a beta can't be downloaded and there is none yet; `-Link none` announces without one. It is signed with the message, so nobody can swap it.

CTGP Classic's `RaceAssets_<Color>.szs` (copies with other HUD colors that no XML line puts on the disc) are left out of its downloads. Its `menus` folder can't be
downloaded (the XML puts those archives on the disc): a beta that changes a menu needs the zip, and the script says so.

**What can be downloaded in the game:** the code, the texts and pictures (`RaceAssets.szs`, `UIAssets.szs`, `CommonAssets.szs`), `LumMenus.pul`, `Config.pul`,
the tracks, the expert ghosts and the music (`CTBRSTM`). From Beta 102 on that includes new ones (a new cup's tracks, new ghosts, new songs) and the removing
of files a beta no longer has (a ghost that was taken out): Beta 102's code serves them, so the release of Beta 102 or a later one can have them. The small files
(up to 64 KB, the ghosts) travel in one bundle, so a batch of ghosts counts as one file. An update holds at most 30 files besides the code (each track, song or
archive one, the bundle one) and 60 MB. From Beta 112 on a release can have 1 GB and any number of files: the big ones go by themselves while there is room, the
others in bundles of 64 MB at most, one for the files each beta brought. Each file of a release says from which beta on it is as it is now, so a game whose pack
is that beta or newer doesn't download it: a player one beta behind gets only what that beta changed, even when the release reaches back to old packs. A beta
with another `Loader.pul` or another XML can't be downloaded: players with an older beta see the message without the Download button and need the zip, as before.
`announce.ps1` finds this out by itself. It compares the beta's zip with the zips of the betas before it (in the Riivolution folder they were made in), so keep those zips there.
Since Beta 159 (v5 Beta 47) a beta's download has the tracks, arenas, ghosts and music of that first beta, whatever its own zip has: new ones come as track updates (below).

**On the player's side:** the files don't go into the pack's folder, which the game can't write to in Dolphin, but next to its saved data: `LumRedux/Update` on the SD card with
Riivolution, `Wii/shared2/Pulsar/LumRedux/Update` in Dolphin's user folder (CTGP Classic: `ctgpclassic/Update`, `Wii/shared2/Pulsar/ctgpclassic/Update`). The pack itself stays as it was. At its next start the game uses the new files in place of the pack's.
From Beta 96 on that start comes by itself: after the download the game counts down from 5 and starts again, with the pack in it. The player can also choose Restart Now or Later. (What
counts is the beta that does the download: Beta 95 and older ones ask the player to close the game and start it again.) If a console's screen should stay black then, the player turns it off and
starts the game as usual: the new beta is there. From then on the game no longer restarts itself on that console, and asks the player to do it. It remembers that in the file `Restart.pul` in that folder;
without the file it tries again.
If the new beta fails to start three times, or one of its files is damaged, the pack starts as it is, and says so. When the player puts a newer pack in place by hand, the downloaded
files are no longer used. To get rid of them by hand, delete that folder. From Beta 95 on it also holds a `Log.txt`: a line per start of the game, with which beta ran and what the
start made of the downloaded one, and since Beta 96 "(restarted)" when the game came back by itself, "(restart failed)" when it once didn't. Ask a player for that file when an update doesn't stay.

How it works:

- A game asks this server from its main menu, in the background, or when the player presses Check for Updates: one small message, which says nothing about the player.
  Without an answer the main menu says nothing. The files only come when the player chooses Download.
- Which beta a pack is stands in its `Binaries/Version.txt`: its number, then its name. From Beta 95 on the code itself also has its number, and that is the one the player sees: it
  is right even when somebody replaced only `CodeR.pul`. The script that zips the betas writes both. A pack without either never asks.
- The announcement and the list of files (with the SHA-256 of each) are **signed**. The games and the server only believe what was signed with the pack's private key, which is only on
  the pack's maker's PC (`Documents\Luminous Update Key`, `Documents\CTGP Classic Update Key`). So whoever runs the server, or sits between it and a player, can't make up a message or
  slip a file into anybody's game, and one pack's key can't speak for the other pack. The public half of each key is in that pack's `PulsarEngine/Update/UpdateKey.hpp` and in
  `djserver.py` (`UPDATE_KEY_N` Luminous Redux's, `CLASSIC_KEY_N` CTGP Classic's).
- **Keep the private keys safe.** Whoever has one can send any code to every player of that pack. Don't share them, and make a backup of each: `announce.ps1 -Pack Classic -BackupKey <file>`,
  locked with a password you choose (`-RestoreKey <file>` puts it back on a new PC). If one is lost, that pack's betas already out can't be told about newer ones any more.
- For a third pack: an entry in `announce.ps1`'s `$packs` and in `djserver.py`'s packs (`PACK_NAMES`, `pack_key`, `RoomServer`), `announce.ps1 -Pack <it> -NewKey` makes its key,
  `-ShowKey` writes its public half for both files. Track updates for it need an entry in `djtracks.py` (`SLUGS`, `NAMES`), its key where `djserver.py`'s `serve` makes `djtracks.Tracks`, and
  `FirstWithTracks` in `$packs`; without that value `announce.ps1` takes every beta's own tracks.
- The server keeps the announcements and the files in `/var/lib/djserver` (the `StateDirectory` line in `djserver.service`), CTGP Classic's in `/var/lib/djserver/classic` (`--classic`):
  those of the newest beta and of the one before, for downloads that are still running. Without that line it works too, but forgets them when it restarts; `announce.ps1` says so.
- It also keeps what every beta's announcement said, the last 40 (`news.bin.past`, since the server of Beta 103): a player who missed several betas sees what
  changed in each of them, page by page, with arrows next to the window (from Beta 103's game on). Nothing to do for that: each announcement is kept as it comes.
  A server from before it answers no such question, and the window shows only the newest beta's text, as before.
- A download takes about as many bytes as its files have, 0.7 MB for new code and texts, 20 MB if `LumMenus.pul` changed. The server sends one address at most 2 MB a second
  in UDP parts. Since Beta 112 the games take the files over TCP on the same port number when they can (`djserver.py --tcp-port`, the same as `--port` by default): about 1 to
  3 MB a second in Dolphin, where the console's storage is what limits it, against 0.36 MB a second in UDP parts. Without the TCP port (a firewall, an older server) they take the UDP parts.
- Since Beta 112 the window says before the download how much this pack still needs and about how long it takes ("Download (3.4 MB, about 20 s)"), and the time left while it
  runs. A download that was cut off (Cancel, no connection, the game turned off) goes on where it stopped.
- Since Beta 122 the game also has a list of what changed in every beta (the license page's Changelog button, and the one in Check for Updates). That is the pack's own
  `Binaries/Changelog.txt`, a plain text file, not the announcements: add an entry for each beta before it is zipped.
- **The Luminous & Classic Launcher (PC)** installs and updates both packs from GitHub releases (`Renverse420/Luminous-Classic-Releases`). Once the games have the message,
  `announce.ps1` puts the announced beta there too, with `.claude/tools/releases/publish_pack_release.py --auto`: its full and Mini zips, and a "Beta A to Beta N" zip made
  from the two full zips when betas in between were never put there, so that launcher updates stay small. A full zip takes minutes to upload (it prints how far it is).
  Nothing happens when the beta is on GitHub already or a newer one is, and nothing from a test (another `-Server`, `-Port`, `-KeyFolder` or `-BetaFolder`); `-NoRelease`
  leaves it out. It signs in with GitHub Desktop's git. When the upload fails, the announcement stays out: the script says how to try again and ends with exit code 3.

## Track updates

Since Beta 159 and CTGP Classic v5 Beta 47 new tracks need no new beta. A pack's project managers have a program of their own, the **Track Tool** (one for Luminous Redux, one
for CTGP Classic). With it they add, replace and remove race tracks with their variants, music and expert ghosts, change a track's laps and speed, work on battle arenas, cups and cup icons, and press Publish. That is the
pack's "Track Update 1", then 2, 3 and so on, and it is live right away:

- The game's main menu offers it, downloads what the pack doesn't have yet, and starts the game again with the new tracks. Before a player goes online it makes sure of the newest ones.
- The PC launcher puts it into the pack before it starts the game or copies the pack to an SD card.
- The game's and the launcher's changelogs list it, and the pack's Discord bot writes its owner a message.

There is never code in one, and the games take nothing but track files from it. So `CodeR.pul` stays as it is, and with it the hash that Retro WFC knows.

**Who may publish:** the pack's main key (the one the betas are announced with) signs a certificate for each project manager, who has a key of their own; their updates are signed with that.
The games and this server check both. The server also has the list of the certificates that count: somebody taken off it can't publish any more from that moment on. Nobody but the
owner of the main key can change that list, or publish code. **The names are public:** the server tells anyone who may publish and who published what (`GET /tracks/luminous`), and every
update has its author's name in it. So give people a nickname there, not their real name.

**What the pack's owner does,** in the Track Tool on the PC with the main key (page "People"), or with `tracktool.exe` (`.claude/tools/tracks`):

```
tracktool luminous init <the pack's folder> 159        once: the tracks of Beta 159 are where the updates start from (CTGP Classic: tracktool classic init <folder> 47)
tracktool luminous give "Somebody" <new file>          a project manager's access: the file, and the code that it says, for them alone
tracktool luminous take <number>                       their access ends (tracktool luminous status has the numbers)
tracktool luminous history                             all updates; tracktool luminous back <number> "why" publishes an earlier one's tracks again
tracktool luminous sync <the pack's folder>            the newest tracks into the pack's own folder (the script that zips the betas does that by itself)
```

**The Track Tool updates itself** from this server (since its version 1.1.1): when it starts, it asks for the pack's newest version, and only takes one that is signed with the pack's main key.
`tracktool luminous program "Luminous Track Tool.exe" "what is new"` puts a new version there, and `tracktool classic program ...` CTGP Classic's; the server never takes an older one than it has.

**Betas after that** come with the newest tracks in their zips, and their downloads leave the tracks alone: whoever gets a new beta in the game gets the tracks as a track update, as
always. `announce.ps1` takes them from the zip of the beta that everything started from (Beta 159, v5 Beta 47), so **that zip has to stay** in the betas' folder, and its release on GitHub too, where
the Track Tool takes old files from.

**Rooms:** only games with the same tracks meet, in friend rooms, in worldwides and on Retro WFC: the room key they compare has the track list in it. Somebody with other tracks is told so.

**On the player's side** the files are in `LumRedux/Tracks`, next to the betas' `LumRedux/Update` (CTGP Classic: `ctgpclassic/Tracks`). They go over the pack's own files; when they don't start three
times, or some are missing, the pack's own are played and the game offers them again.

**What the games take:** 1536 files in all (tracks, variants, arenas, songs and ghosts), 64 MB for one, 2 MB of cup icons. The server and the Track Tool check the same limits, and the
Track Tool looks into every track first: what would stop the game (a file missing in it, a minimap without its corners, objects that only work on another slot) isn't published.

**On the server** they are in the folder `tracks` of the service's state directory (`--tracks` for another one), with the files of the last 40 updates, for going back. What travels how is in the first lines
of `djtracks.py`. Its tests: `.claude/tools/autotest/test_djtracks.py`. The scripts that brought it to the rented server, with a rehearsal of everything that can go wrong: `.claude/tools/vps_update/tracks`.

## Good to know

- **Logs:** `journalctl -u djserver` shows a line every 10 minutes with how many rooms are open and how many
  lookups there were. Add `--verbose` to the `ExecStart` line to also log each room opened and closed. It never
  logs IP addresses.
- **Privacy:** the server sees the public IP address of every player who hosts or joins, as any matchmaking
  server does, and from Beta 91 on that of every game whose main menu asks for the newest beta or downloads it. It writes none of them down.
- **What it can't fix:** a few connections are too strict for hole punching (some mobile hotspots, some
  internet providers that share one public address between many customers). Those players may still fail to
  connect. A relay mode could be added later for them.
- **Running it at home:** forward UDP port 47800 on the router to the server machine, and use the home's public
  address (or a domain name pointing at it) as the server's address in the code. Players on that same home network reach
  the server through the router, so the server sees them at a home-network address (such as `192.168.1.1`),
  which is no use to anyone outside. For them it tells the others the public address their game sends instead.
  `check_server.py` run from that network says so in a `note` line and checks it.
- **Updating:** copy the new `djserver.py` and `djtracks.py` to `/opt/djserver/` and run `sudo systemctl restart djserver`. Rooms that are open come
  back by themselves within 10 seconds (each host's next message), games that look for a worldwide room within 2. If `djserver.service`
  changed too (it did on 2026-12-16, and on 2026-12-21 with the `--public-api` that track updates need), copy it to `/etc/systemd/system/` and run `sudo systemctl daemon-reload` before the restart.
- **Another port:** change `--port` in `djserver.service`, run `sudo systemctl daemon-reload` and
  `sudo systemctl restart djserver`, open that port instead, and use it as `traversalServerPort` in the code.
- **Without a server:** with an empty server name in the code, Direct Join works as before, and the host may
  need an open port.
