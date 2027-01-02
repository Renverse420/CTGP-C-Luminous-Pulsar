# Changelog

## 2027-01-01: Luminous Redux Beta 182, CTGP Classic v5.0.1.0

### Launcher for Wii and Wii U 0.17.0
- Both packs bring version 0.17.0 of their launcher:
  - **New: Check for updates** in its menu. It looks for a newer version of the pack and for new tracks, shows what is new and how big the download is, and installs it if you say yes. The game can still do the same from its own menu: each can finish a download that the other one started.
  - On a Wii U, leaving the launcher opens the Open Homebrew Channel, if it is installed.
  - Fixed: if you updated the pack and then downloaded yet another version before you had closed the game once, the launcher mixed up the two. That could damage the pack and the launcher, and both had to be copied from the zip again. The launcher that installs this update is still your old one. So if you have only just updated to Beta 181, close the game once before you download Beta 182. If you have already downloaded it and the game still says Beta 181, don't start the old launcher again: copy [launcher 0.17.0](https://github.com/Renverse420/Luminous-and-Classic-Wii-Launcher/releases/tag/luminous-v0.17.0) to the card first. It then installs Beta 182.
  - Fixed: with the pack on a USB drive, the corner of the launcher's screen said "No pack found".
- Its own repository has the details: [Luminous-and-Classic-Wii-Launcher](https://github.com/Renverse420/Luminous-and-Classic-Wii-Launcher).

### Consoles
- After a crash, the game goes to the Open Homebrew Channel first, if it is installed. Before, the game only knew the other Homebrew Channels, and without one of them (and without Riivolution's channel) it ended in the Wii Menu. The launcher button in the main menu takes the same way when it finds neither the launcher's channel nor the launcher on the SD card (`Debug/ExceptionHandler.cpp`).

### Luminous Redux
- The pointer's hand aims with its fingertip. Before, the spot that counted was a little to the right of the finger, and the hand turned around that spot (`UI/UIColor.cpp`).
- In a race's pause menu, no yellow arrow stands behind the hand any more.
- The game's own arrow, for example from somebody's My Stuff, is left as it is (not tried). CTGP Classic has that arrow.
- Fixed in Luminous Redux before it could happen to anybody: if a track update had taken a cup away, and a later beta had brought a new settings page, that beta's first start would have crashed. CTGP Classic has had the same fix since v5.0.0.0. There it did crash, for players who came from v4.0.x (`Settings/Settings.cpp`).

### Tests
- Unless it says otherwise, everything ran in Dolphin on one PC. We have not tested these versions on a real Wii or Wii U. Two things can only be seen there: whether the game can go online after **Check for updates** in the launcher, and whether leaving the launcher opens the Open Homebrew Channel. If the game can't go online after a check, start the launcher again and start the pack without checking first.
- After the announcement, with the finished files and the real update server:
  - Launcher 0.17.0 updated Beta 181 to Beta 182 and v5.0.0.0 to v5.0.1.0 with **Check for updates** (European disc). The cards had only part of the packs (50 and 43 files). All of these were the new version's afterwards, and the new game started.
  - Updates in the game, both packs, with a scripted player in the older version: started by launcher 0.16.0, which replaced itself with 0.17.0 (European and Korean disc), and started the way Riivolution does it (American and Japanese disc).
- The PC launcher's code updated both packs from GitHub, outside Dolphin.
- Both packs logged in to Retro WFC once, before the announcement, with the finished files.
- The launcher as test builds, with made-up versions and a server on the same PC:
  - Check, download and installation with both packs on all four discs, until the new game started.
  - A server that can't be reached over TCP, is silent, is busy or is not there; connections that break again and again or stand still for ten seconds; damaged data; a card that is too full; B and the power button in the middle of a download. The message about a missing internet connection was only called up. Over a line without TCP that loses one packet in ten, a download of 8 MB was not finished after four minutes.
  - A download that the game began and the launcher finished, and the other way round.
  - A test build ended itself after each step of the installation and in the middle of each renaming, 148 times in all: in 146 cases the next start finished the installation. In the other two, the launcher's own program was just being replaced. Then the launcher is gone from the Homebrew Channel: copy its folders from the newest zip to the card again, and it finishes the update.
  - Only with Luminous Redux and the European disc: two updates in one session, with launcher 0.16.0 (pack and launcher were damaged) and with 0.17.0 (both were installed); an older version and another one copied over it by hand (the copied one stays); a version that never starts (the old one comes back); a damaged and a missing track file (repaired).
  - Some of these runs came before the last small corrections. The cases that these concern were repeated.
  - The Wii U and the USB drive were only acted out on the PC.
- The finished packs start on all four discs (60 seconds each).
- The way out after a crash: a test build took it by itself, without a crash and without asking whether it runs in Dolphin. Both packs with the Open Homebrew Channel, Luminous Redux also without it.
- The settings file: with a made-up older file, Beta 181's code crashed (European disc), and the new code started on all four discs.
- The hand: in the PC version with a mouse, and in Dolphin with an emulated Wii Remote, straight and turned. Not with a real Wii Remote.

### Builds of your own
- The hand is only moved if the pointer's picture is 64 pixels wide, and by a fixed part of its width that fits Luminous Redux's picture. For a picture of your own, change `shift` in `LoadPointer` (`UI/UIColor.cpp`), or take the function and its `kmCall` out: then the yellow arrow is back in races, too. The game's own arrow is 80 pixels wide and isn't touched.

## 2027-01-01: Luminous Redux Beta 181, CTGP Classic v5.0.0.0

### CTGP Classic is out of beta
- **Version numbers instead of "v5 Beta".** The third number goes up with every new version of the pack, and the last one with every track update. v5.0.1.3, for example, is the version after v5.0.0, with the third track update. The list of track updates in the game has these numbers too, with the day each one came out. Luminous Redux stays in beta and keeps its numbers.
- The changelog in the game starts at v5.0.0 now and has everything that is new since v4.0.2, sorted by topic. The betas are gone from it. Those from v5 Beta 39 on are in this file.
- **Everybody needs the full download once.** The pack is in the folder `ctgpclassic` again (the betas were in `ctgpclassicB`), and its parts have new names in the XML file. A running game can't change that, so the betas only tell you that v5.0.0.0 is out. Later versions come as downloads in the game again.
  - **PC launcher:** you need version 1.14.0. Its Update button does everything on the computer and brings your mods along. On an SD card you have to move mods by hand, see below.
  - **By hand:** unzip the pack to the same place as the old one. Replace files that are there already, but merge the folders. On a Mac, never choose "Replace" for a folder: that deletes what is in it.
  - **From a v5 beta:** if you have files of your own in `ctgpclassicB/My Stuff`, move them to `ctgpclassic/My Stuff`. After that you can delete `ctgpclassicB`.
  - **From v4.0.2:** pick On once in Riivolution or Dolphin, because the choice has a new name there.
  - **Your own data on an SD card:** settings, times, ghosts and trophies are in `ctgpclassic`, the licenses in `riivolution/save`, VR and BR in `LumRedux`. Don't delete any of these folders.
- Your licenses, settings, times, ghosts and trophies stay. From v4.0.2, Thwomp Factory and the 104 tracks that are a version of another track now start without times. If you used On+OptSave, On+CTGPCSave or On+LumSave, see "Save choices" under Beta 175.
- Fixed: for people who came from v4.0.x, the first start of v5 crashed, and some of their trophies were gone.

### Online
- **Players who do nothing are disconnected again**, as in the original game: after about 30 seconds in a race without pressing anything new, and in worldwides also after about a minute without moving forward on the track. Luminous Redux and the betas of CTGP Classic v5 had this turned off. It doesn't count while you wait for the others after your finish, or while you watch. In a friend room you can come back within 15 minutes, as after any other disconnect.
- Fixed: with Races Per GP on 32, a Grand Prix had 34 races (`Network/PulROOM.cpp`).

### Launcher for Wii and Wii U 0.16.0
- Both packs bring version 0.16.0 of their launcher:
  - The pack can be on a USB drive (FAT32). Start the launcher from the Homebrew Channel then: its channel on the Wii Menu still needs an SD card. (USB drivers from Insane Kart Wii's launcher)
  - A GameCube controller at an adapter for USB works in the launcher's menu. (From Insane Kart Wii's launcher)
  - The SD card is read faster. (patchzyy's change for Retro Rewind's launcher)
  - When the SD card has come loose, a box says so, and the game goes on once it is back. (The idea is from Insane Kart Wii's launcher)
  - About 290 KB more free memory for the game.
- Its own repository has the details: [Luminous-and-Classic-Wii-Launcher](https://github.com/Renverse420/Luminous-and-Classic-Wii-Launcher).

### PC version
- Ready for a later PC version: you will be able to type on your computer's keyboard, whatever controller you use, when the game asks for a name or for a number in the settings and the room table. The PC version that is out now doesn't send these keys yet (`Dolphin/DolphinIOS.cpp`).

### Tests
- Everything ran in Dolphin on one PC, with scripted players. We have not tested this version on a real Wii or Wii U.
- The finished packs start on all four discs (150 seconds each, up to the title screen's demo races).
- Rooms with 3 consoles on Direct Connection, with European, Japanese and American discs, as test builds:
  - A guest (Luminous Redux) and a host (CTGP Classic) who press nothing are disconnected and come back, and the room goes on, with a new host in CTGP Classic. In these rooms only the idle console had the new code.
  - A knocked-out player (Luminous Redux) and a latecomer (CTGP Classic) who watch for more than a minute without pressing anything stay in the room.
  - So does somebody who has finished and lets go of the controller while the others race on for almost a minute (both packs).
- CTGP Classic with a settings file from v4.0.2 on all four discs, trophies included, and with files from v5 Beta 1 and v5 Beta 68 on one disc each. And v5.0.0.0 unzipped over v4.0.2 on an SD card, started by the new launcher.
- Updates of CTGP Classic, against a room server on the same PC: v5 Beta 68 says that v5.0.0.0 is out, and made-up later versions (v5.0.0.1, v5.0.1 and v5.0.1.1) are downloaded and installed, in the game and with the launcher on an SD card. In the PC launcher: from v5 Beta 68 to v5.0.0.0, with a mod and a save file that have to stay.
- Updates of Luminous Redux: the download of Beta 181 for every older beta that can take one.
- The launcher: 0.15.0 replaces itself with 0.16.0 through a download in the game. The USB drive, the GameCube adapter and the loose SD card were only acted out on the PC.

### Builds of your own
- CTGP Classic's version numbers, its folder and the headings in its changelog are in code of its own, which isn't in this repository.
- **Your own room server:** `DirectJoinServer/djtracks.py` gives the Track Tool's history and the Discord bots all of what a track update changed, not only what the game's window has room for. For a pack that is out of beta it also names the version (`RELEASED` at the top of the file).
- `DirectJoinServer/announce.ps1` has CTGP Classic's new names. For a pack of your own, add an entry to `$packs` at the top of that file.

## 2027-01-01: Luminous Redux Beta 180, CTGP Classic v5 Beta 68

### Direct Connection
- **New: Find a Room.** The third button under Friend Room, next to Create a Room and Join with a Code. The list shows everybody who hosts a friend room right now: the host's name, the number of players, what they play, and whether they are in the lobby, racing or full. It never shows a room code.
  - A room in its lobby: the host is asked at once whether you can come in, and picks Allow or Deny. B goes back to the list, and the host isn't asked any more.
  - A room that is racing: you come in at once and watch, and the host is asked at the next vote. If the room is voting, you wait until its race starts. After a yes you play from that vote on (in a knockout you watch until the next one starts). After a no you leave the room, and the game says that the host didn't let you in. It goes the same way when the races begin while you still wait for the answer.
  - No answer within a minute, or by the end of the vote, counts as no. The minute stands still while the host has another menu open, but after 5 minutes in all it is a no, too. After a no, or when the host has kicked you, the room isn't in your list for 10 minutes. Then you can ask again.
  - **Host Settings has a new row, Find a Room: Shown or Hidden. It is on Shown until you change it.** Hidden keeps a room out of the list as long as you are its host, and your friends join with the code as before. When another player takes over as the host, their own setting counts. Rooms whose host has an older beta are never in the list.
- Create a Room, Join with a Code and Find a Room have a page of their own, with big buttons like those of the worldwide modes.
- Deny only ever puts out the player who asked, nobody else in the room (`DirectJoin/FindRoom.cpp`).
- Fixed: if you had looked for a room or typed in a code before you opened a room of your own, its code didn't fit your connection. Friends could then only join with the room server's help (`DirectJoin/DirectLogin.cpp`).
- Fixed: while you waited for a host or a connection, the title at the top said "Retro WFC (1P)". It says "Direct Connection" now.

### Worldwides
- In the list of rooms, the full ones are at the end.

### CTGP Classic
- New players start with HUD Colors off. If you have played before, your settings stay as they are.

### GameCube adapter
- Nothing to notice yet: the game can also look for Nintendo's GameCube adapter under IOS 58, the system version that a later launcher needs for USB drives. This was only tested against a made-up IOS on the PC, not with a real adapter. The steps are those of Insane Kart Wii's launcher (GPL v3; `Extensions/Cosmos/WUP028.cpp`).

### Tests
- Unless it says otherwise, the rooms ran in Dolphin on one PC, with test builds, with European, American and Japanese discs (in one room a Korean one too), and with the consoles' clocks set to 10 January 2027 (see Beta 179).
- With the finished code, 31 rooms with 3 or 4 consoles:
  - 11 with Find a Room, 6 with Luminous Redux and 5 with CTGP Classic. In both packs: a yes and a no in the lobby, and a yes at the vote. In one pack or the other: a no at the vote, a no that the player closes with B, two players on each console, somebody who is let in and then kicked, and a host who had looked for a room first.
  - 20 of the last two betas' kinds, 15 with Luminous Redux and 5 with CTGP Classic. In both packs: the host or a guest disconnects and comes back, knockout and Balloon Battle. In Luminous Redux also Extended Teams, Online TT, two players on one console, and rooms with a Beta 178 console.
- Also with the finished code, and with Luminous Redux: the PC version as a guest who comes in through the list, and as a host who had looked for a room first, three races each. On a copy of Retro WFC's public server code, a friend room whose host closes the game and comes back, and a worldwide room picked from the list.
- Before the last changes, 37 more rooms with Find a Room, 24 with Luminous Redux and 13 with CTGP Classic. There, also in both packs: a player who gives up while the host is asked, a host who disconnects while it is asked, and made-up questions about players who are in the room: all of them stay in it. In Luminous Redux also: no answer at the vote, a hidden room, and a host who picks a character or has its settings open when somebody asks.
- The finished files start with both packs on all four discs.
- Not tested on a real Wii or Wii U, and not between different homes: every console was on the same PC.

### Builds of your own
- **New texts for the setting** in RaceAssets.szs (`message/Config.bmg`): 0x5008, 0x50b0, 0x50b1, 0x50c0 and 0x50c1. They aren't in this repository.
- The list has the rows of Beta 179 (`PULRoomRow`), and the three choices have the online main menu's buttons (`button/ctrl/PULiMenuSingleTop.brctr`). Without the rows, or without a room server, the popup with two choices comes up as before.
- **Your own room server** needs the `djserver.py` and `djrooms.py` from Beta 179's entry. With older ones, the host isn't asked about players who come in while the room is racing.
- New source files: `FindRoom` in `DirectJoin`. `GameSource/symbols.txt` has two new names.

## 2027-01-01: Luminous Redux Beta 179, CTGP Classic v5 Beta 67

These two weren't released by themselves. Everything here came out with Beta 180 and v5 Beta 68.

### Worldwides
- **New: how many people are playing.** Where you pick VS Race, Battle or Online TT, the line at the bottom says how many people are playing the mode under your cursor, and in how many rooms. It counts the one you are on, Retro WFC or Direct Connection. (The idea is from Retro Rewind.)
- **New: choose a room.** If there is more than one room in that mode, a list comes up once you have picked it. Each row has the host's name, the number of players, the host's VR (BR in battles), and whether the room is waiting for players, voting, racing or full. The room with the most players comes first, and the list renews itself every 4 seconds. "Any Room" at the top works as before. With one room or none the search begins at once, without the list. (The idea to filter the server's list of rooms is from Retro Rewind, too.)
  - A room that is racing: you get in at once, watch the race and play the next one.
  - A room that is voting: you get in once its race has started, watch it and play the next one. A full room: you get in when somebody has left. To stop waiting, press B until you are back where you picked the mode.
  - If the room is gone for 15 seconds, or you can't get in after a few tries, the game looks for any other room.
  - On Retro WFC, rooms whose host has an older beta are in the list too, with "?" instead of a name and without VR. What such a room is doing can be up to a minute out of date, and it can take as long until you get in.
  - Rooms with other tracks than yours aren't in the list, because you couldn't play together. (On Retro WFC, an older beta doesn't say which tracks it has.)
- **Retro WFC: after a vote, a room is found again within seconds.** Nobody can join while a room votes. Until now it could take up to a minute more, because the host's game told the server only once a minute that the room is open again. The host needs this beta for it (`Network/WorldwideRooms.cpp`).

### Memory
- More free memory in the smaller and busier one of the console's two memories (24 MB, which also holds the game's own code). Measured with Luminous Redux on the European disc, free memory there before and after: single player menu 6.2 and 8.3 MB, online menu 5.6 and 6.3 MB, voting screen 7.8 and 9.2 MB, a race with 12 karts 5.4 and 6.5 MB. In return, 0.2 to 0.9 MB less is free in the larger memory.
- On a console the gain is smaller, because the larger memory keeps about 6 MB of files from the disc there (since Beta 162 / v5 Beta 50): from 6.2 to 7.7 MB in the single player menu, from 3.2 to 3.8 MB in the online menu, from 5.5 to 5.9 MB in a race. These figures are from Dolphin with that part switched on.
- Where it comes from: a text box for a button or a name has room for 64 characters instead of 147 (`UI/MiscUI.cpp`), and the karts' files no longer leave a gap behind them. Except on a console, the Miis' pictures and what the menus copy from the screen are in the larger memory now (this and the gap: `IO/SpareMemory.cpp`).
- The game's start has more room, too: some of the pack's buffers are in the larger memory (`Permanent.hpp`), and only the tenth of the pack's list of code changes that is still needed waits for the game's second code file (`IO/StartMemory.cpp`).

### Fixed
- In a 50cc or 100cc Grand Prix, Start on the character page (a random combination) crashed the race whenever the character was medium or large: the game always took the small Standard Kart, which they can't drive. Now it takes one of the vehicles on the page (`UI/ChangeCombo/ChangeCombo.cpp`).
- Long messages were cut off after 147 characters, for example the help for the drift types and Retro WFC's message about the data it gets when you play. They are complete now.

### Tests
- The rooms ran in Dolphin on one PC, with test builds. The consoles' clocks were set to 10 January 2027, because a time counter in the online code is negative from 6 to 31 January.
- 32 friend rooms, the same kinds as for the last beta: 24 with Luminous Redux (3 to 5 consoles with European, American and Japanese discs, in one room a Korean one too) and 8 with CTGP Classic (3 consoles with European, American and Japanese discs). In both packs: the host gone at different moments, coming back with points and team, knockout and battles. In Luminous Redux also Online TT, two players on one console, and rooms with a Beta 178 console.
- 8 worldwide rooms picked from the list on Direct Connection, in both packs while they raced, while they voted, and with two players on one console. In Luminous Redux also in battle and Online TT, and with hosts on Beta 178. With made-up rooms: a full one, one that is gone while somebody waits, and one that can't be reached.
- On a copy of Retro WFC's public server code on the same PC: a racing room picked from the list, watched, raced, left through the pause menu, and picked again (Luminous Redux).
- 243 screenshots, each compared with the same one from the beta before: menus, races with one to four players, battles and the award ceremony (Luminous Redux on the European disc, CTGP Classic on the Japanese one).
- Four players on one console with the memory as a real console has it (Luminous Redux, European disc).
- The PC version: a race with 12 karts in both packs, and a worldwide room picked from the list (Luminous Redux).
- The finished files start with both packs on all four discs.
- Two things changed after the friend rooms and most of the screenshots: on a console, the Miis' pictures and what the menus copy from the screen stay in the smaller memory, and the line under the room table's QR code that says where the picture was saved is no longer cut off.
- Not tested on a real Wii or Wii U, and the list not with the real Retro WFC.

### Builds of your own
- **New assets for the list:** `button/ctrl/PULRoomRow.brctr` and `PULRoomRow43.brctr` with their layouts, animations and pictures in UIAssets.szs. They aren't in this repository. Without them the list stays away and the search begins at once, as before.
- **Your own room server** should get the new `djserver.py` and `djrooms.py`; they also protect the rooms better. With the ones from Beta 178 the list works, but while you wait for a full room the game says that it waits for their race to start, and two players on one console can be sent to a room with one free place.
- A host tells Retro WFC a few more things about its room, in a key of its own ("lum"): the players, whether the room votes or races, a short number for its tracks, the host's VR and Mii name.
- `Network/PacketExpansion.hpp` no longer has to be the last header of a file (see Beta 178): the `#pragma pack(pop)` in `RACEDATA.hpp` is outside the comment now.
- A text box that its layout made for 40 characters or fewer now holds 64 instead of 147. If a text of your own in one is longer, load it with `UI::TextBoxChars` (`UI/UI.hpp`).
- New source files: `WorldwideRooms` in `Network`, `RoomList` in `UI`, `StartMemory` in `IO`, and `Permanent.hpp`. `GameSource/symbols.txt` has four new names.

## 2026-12-31: Luminous Redux Beta 178, CTGP Classic v5 Beta 66

### Online rooms
- **New: a friend room goes on without its host.** When the host disconnects or leaves, another player becomes the host and the race goes on, in every mode, on Retro WFC and Direct Connection. Points and teams stay. Until the Grand Prix is over, the old host's settings count; after it, the new host has the buttons in the room and starts the next one with their own settings. The game always had code that replaces a lost host, but its friend room pages ended the room before that (`Network/HostSwitch.cpp`).
  - The host's game chooses who is next: somebody with a direct connection to everybody, of those the one with the shortest delay, then who has been in the room the longest. It tells all others all the time, so they agree when it is needed.
  - A host that leaves through the menu is replaced at once. One that vanishes (power cut, closed Dolphin, no internet) is missed after about 8 seconds; nobody has to stop driving meanwhile.
  - On Direct Connection the room code stays the same, until the old host opens another room with it: then the new host has a code of their own. On Retro WFC, friends join through the new host.
  - The lobby's Back button asks the host "Leave the room?" instead of "Close the room?" when somebody can take over. The others keep the room then.
  - In battles with the game's own red and blue teams, the battle still ends when nobody is left in one of them. At the next vote, half of the other players go to the empty team; before, the room broke up there.
- **New: a small bubble says who disconnected**, and in a friend room who the new host is. In a race it sits under the item box, a little see-through (while you watch a race, under the text there). The next voting screen says it again, and the lobby does when it was the last race. In worldwides it only says who is gone.
- **New: back into your room.** After a lost connection or a crash, go online again the same way (Retro WFC or Direct Connection), and the game asks "Go back to the room you were in?" It does so for 15 minutes, after a crash for at least 10. If the connection is only gone for a moment, you can find yourself alone in the room; the game asks there then. You get your points and your team back, watch the running race and play the next one. In a knockout you watch until the next knockout starts. The old host can come back too, as a normal player. If the room is voting or full, the game waits for a place; B cancels. You aren't asked after leaving on purpose or being kicked. On Retro WFC this also works when the new host isn't your friend.
- **Every voting screen lasts 60 seconds** instead of 30. Retro WFC removes a console that hasn't voted 90 seconds after the host's vote began. So when a room there has to wait more than 20 seconds for its last console, everybody's clock starts lower, at 20 seconds at least.
- Players on older betas can be in a Direct Connection room too, but they are disconnected when its host is gone, as before, and they can't join a room after its host has changed.

### Fixed
- The game no longer fails to start when its settings file was cut off while saving, for example by a power cut. The settings are kept if they are still readable. The trophies and ranks of the pack's own Grand Prix cups start anew (`Settings/Settings.cpp`).
- A very large track update, about 1,000 files, could keep the game from starting. Its lists took room from the part of the memory that the game needs in one piece right after it. They are in the larger second memory now (`Update/UpdateStorage.cpp`). The largest track update so far had 19 files.
- Two players on one console in a knockout: the blinking place number overwrote a byte of the second player's statistics (`Gamemodes/KO/KOMisc.cpp`).

### Tests
- About 50 friend rooms of 3 or 4 consoles in Dolphin on one PC, with test builds. Luminous Redux on the European, American, Japanese and Korean discs: the host closed or cut off at ten different moments between the start of a race and the lobby after the Grand Prix, two consoles gone at once, three hosts one after another, a newcomer on the way while the host goes; VS, Extended Teams, both battles, knockout, and two players on one console. CTGP Classic in 12 of them, on all but the Korean disc: VS, Extended Teams, Balloon Battle and knockout. Most rooms were over Direct Connection, ten (Luminous Redux, VS) on a local copy of Retro WFC's public server code. Online TT, and rooms of 2, 5 and 6 consoles, only ran with earlier builds of this beta.
- Coming back as a guest and as the old host, after closing the game and after 14 seconds without a connection, with the points and the team from before; a kicked player; "No".
- Six damaged settings files and an intact one (Luminous Redux, Japanese disc): the game started with each.
- Rooms with a Beta 177 console as the host or as a guest (Direct Connection).
- The PC version as a guest in three rooms: Luminous Redux twice, CTGP Classic once.
- A simulator with the game's own matching code: rooms of up to 12 consoles, up to 3 % packet loss, hosts going one after another.
- Four small changes came after most of these rooms: the knockout's byte, the track update's lists, the bubble's left edge in CTGP Classic, and two shorter waiting texts. After them, one room of each pack ran again, one more in which the old host came back with points (Luminous Redux), and starts with made-up track updates of 900 files (Luminous Redux) and 1,000 (CTGP Classic). 1,500 files had started right after the change of the lists. The knockout's fix didn't run with two players on one console.
- The finished files: starts with both packs, and one login to Retro WFC with each.
- Not tested on a real Wii or Wii U, and no room with a host change on the real Retro WFC.

### Builds of your own
- **New assets for the race's bubble:** `game_image/ctrl/PULRoomMessage.brctr`, its layout and three textures in RaceAssets.szs. They are copies of the room's bubble (`PULModeBubble`) in UIAssets.szs, with one change: in the layout's list of textures, `tt_fukidashi_window_center_02.tpl` is replaced by `tt_fukidashi_window_normal_00.tpl`, so that the big one isn't needed. Without them, a race shows no bubble; everything else works.
- `UI::itemFrameLeft` in `UI/UI.hpp` is where the frame of the pack's item pictures begins. CTGP Classic has 20.45 there.
- **Your own room server** needs the new `DirectJoinServer/djrooms.py` next to the new `djserver.py`. With an older server, a room's code stops working for newcomers once its host has changed, and nobody can go back into a room. Older betas work with the new server as before.
- `Network/PacketExpansion.hpp` should be the last header of a file: everything after it is packed on single bytes. The reason is `GameSource/MarioKartWii/RKNet/RACEDATA.hpp`, which it includes: its `#pragma pack(pop)` is inside a comment. That was the cause of the knockout's overwritten byte.
- New source files: `HostSwitch`, `RoomTrailer` and `ServerList` in `Network`, `LastRoom` and `LiveRoom` in `DirectJoin`, `RoomMessages` in `UI`. `GameSource/symbols.txt` has nine new names.

## 2026-12-31: Luminous Redux Beta 177, CTGP Classic v5 Beta 65

### Keyboard
- **New: all 130 of the game's own symbols**, 37 more than before: the green A buttons, a white "?" on a black square, a red "???", a small "re" next to "er" and "e", and the players' lights in blue, pink, green and white. The lights have a page of their own, with a row for each player and two columns for each color: a Wii Remote's lights and the GameCube ports. On the keys they have their real shape. In a name they are narrower, because the game squeezes them to the width of a letter. As before, the Mii Channel and other games may not show the symbols.
- **Fixed: some symbols stayed invisible while you typed, until you pressed OK**, since Luminous Redux Beta 175 and CTGP Classic v5 Beta 63, which brought the first symbols. The cause is a mistake in the game that the keyboard's blinking cursor set off. The game keeps a color for each place in a text, but writes it only for letters of its plain fonts. A symbol from the colored fonts kept the color of what had stood at its place before. Where the cursor had just blinked out, that color was "invisible". Now every letter gets its color: the branch that skipped it in `Text::GlobalHandler::SetCharacter` is a nop (`UI/EventTable/KeyboardPage.cpp`).
- In the room table's link the new symbols become plain signs, like the others. In its picture they do too, except "re", which the picture's font has.

### Tests
- In Dolphin, both finished betas on the European, American, Japanese and Korean discs in 16:9: the pages with the symbols, and a name of ten symbols. In 4:3 with test builds: Luminous Redux on the Korean disc, CTGP Classic on the Japanese one.
- Ten symbols typed at random moments, again and again: 7 of 100 stayed invisible in Luminous Redux Beta 176, none of 220 in test builds with the new code (110 in each pack).
- In the PC version, a test build of Luminous Redux: ten symbols from the two pages with the new ones, all visible while typing.
- Not tested on a real Wii or Wii U. The new symbols in the room table's link and picture weren't tried in a room.

### Builds of your own
- No new assets. `GameSource/versions.txt` has one new line for the Korean disc, where the game's code has one more instruction just before the place of the fix.

## 2026-12-31: Luminous Redux Beta 176, CTGP Classic v5 Beta 64

### Time trials
- **Fixed: with the American disc, a time trial against a ghost on a track with traffic cones could crash the game while the track was loading.** That can also be your own ghost, which comes along when you start again after saving it. Dolphin showed "Invalid read from ..." on a black screen. The European, Japanese and Korean discs never had it. It had been there since Luminous Redux Beta 162 and CTGP Classic v5 Beta 50.
- The tracks with such cones: Class Fair Chaos, Evening Harbor, Hazy Lazy Desert, Hillside Circuit, Pauline Circuit, Sarasa Kingdom and Suzuka Circuit in Luminous Redux; Dry Coast, GBA Peach Circuit, GCN Daisy Cruiser, Hillside Circuit and Toad Raceway in CTGP Classic.
- The cause: every ghost has its own cones, and before the game makes them, the pack checks whether the game's list of objects has room for more (`NeedsOwnPylon` in `Gamemodes/OnlineTT/OnlineTT.cpp`). `GameSource/versions.txt`, which turns the European addresses into those of the other discs, had no line for that list on the American one. So the pack read the European address there, where something else is stored: in the tests with a ghost, the player's own kart. In the time trials without a ghost that place was empty, and nothing happened.

### Tests
- In Dolphin, set so that a wrong memory address stops the game as on a console, with the American disc. Before: Luminous Redux Beta 175 crashed at Race This Ghost on Class Fair Chaos. Test builds of the old code crashed in four of four automatic runs there, and in CTGP Classic on Hillside Circuit and GCN Daisy Cruiser. Now: Luminous Redux Beta 176 on Class Fair Chaos and CTGP Classic v5 Beta 64 on Hillside Circuit race the ghost, also after three restarts each. Test builds of the new code ran to the end on the same tracks and on Evening Harbor.
- European, Japanese and Korean discs: test builds of the new code, time trials with a ghost on Class Fair Chaos, no crash.
- Not tested on a real Wii or Wii U.

### Builds of your own
- It is one new line in section `[E]` of `GameSource/versions.txt`: `809c4330-809c4333: -0x4840`. No other file is needed, and the code of the other three discs stays the same.

## 2026-12-31: Luminous Redux Beta 175, CTGP Classic v5 Beta 63

### Mii Creator
- **New: a Mii Creator in the License Settings.** It asks whether you want a new Mii or to change the one on your license, and then has ten tabs: face, hair, eyebrows, eyes, nose, mouth, mustache and beard, glasses, mole, body. You see each part on your own Mii. Next to the pictures are the colors and what moves, sizes or turns a part. Random picks another face, and the body tab says in which weight class the Mii races. When the Mii is saved, the game asks whether your license should take it.
- **It is saved in the console's own Mii list**, so the Mii Channel and other games have it too. The game's own Mii library writes the list: into a copy, which takes the old one's place at the very end. Before the first save after a start, the list also goes into the pack's own folder on the console as `Miis.bak`. A list that is damaged or can't be written stays as it is, and the game says so. **It has not been tried on a real Wii or Wii U yet.**
- The list has room for 100 Miis. When it is full, no new one fits, but a Mii that was made on this console can still be changed.
- The Mii Creator changes the Mii on your license. For another one, use Change Mii first. On a console, only Miis that were made on it can be changed, as in the Mii Channel: another one is copied as a new Mii. In Dolphin and in the PC version every Mii can be changed.
- **The PC version needs version 1.13 or newer of the PC launcher for it.** Older ones put Dolphin's Miis over the PC version's at every start, so a Mii made there would be lost. With one of those the game doesn't save Miis and says why.
- With an older `RaceAssets.szs` of your own in My Stuff, the button isn't there: the Mii Creator's texts are in that file.
- The page shows only the head: the game's menus have no picture of a Mii's body. The HOME Menu can't be opened while a Mii is being saved.
- The code is in `UI/MiiCreator`: the page (`MiiCreatorPage`), pictures of any size and part of a Mii with the game's own renderer (`MiiView`), what can be changed (`MiiParts`), the saving (`MiiList`), and the button (`ExpLicenseSettings`).

### Keyboard
- **New: 93 of the game's own symbols on the keyboard**, for the names of Miis and in the room table: the controllers' buttons, faces, arrows, stars, steering wheels, trophies and more. The key left of the space bar goes from one set to the next. In the room table's QR link, and some in its picture, they become plain signs, because only the game's fonts have them. The Mii Channel and other games may not show them either.

### Save choices in Riivolution
- **On is the only choice left in both packs' XML.** On+OptSave, On+CTGPCSave and On+LumSave are gone.
- If you used one of them: in Riivolution and Dolphin, pick On once, or the game starts without the pack. The Luminous Launcher, the CTGP Classic Launcher and the PC launcher (1.13) use On by themselves.
- **Your old save is still there.** It is the `rksys.dat` in `riivolution/save`, in the folder `optpack/RMCP` (On+OptSave), `ctgprcP` (On+CTGPCSave) or `luminousP` (On+LumSave). To go on with it:
  1. Start the game once with On and close it.
  2. Make a copy of the `rksys.dat` in `riivolution/save/RetroWFC_NoVR/RMCP` and keep it somewhere else. It is the save of On, on an SD card for both packs.
  3. Put your old `rksys.dat` in its place.

  The last letter of these folders is the region of your disc: P for Europe, E for America, J for Japan, K for Korea.
- After an update inside the game, Riivolution and Dolphin keep the old XML with all four choices, and it works with the new betas. When the Luminous Launcher or the CTGP Classic Launcher started the game, they install the new one.
- `announce.ps1` has a list of older XMLs that are as good as the new one (`XmlFine`). Any other change of the XML still means that games started with Riivolution or Dolphin can't download the beta: only the Luminous Launcher and the CTGP Classic Launcher can put another XML on the card.

### README
- The Mii Creator and the symbols, with pictures. Credits for what the Mii Creator is built on. The save choices are no longer in the lists.

### Builds of your own
- New source files: the ten in `UI/MiiCreator` and `RFL/Internal/RFLDatabase.hpp`. `symbols.txt` has 28 new entries, `versions.txt` has 3.
- The Mii Creator needs two pack assets that aren't in this repository: `Binaries/MiiCreator.pul` (31 small pictures) and the texts 0x2b24 to 0x2b78 in `RaceAssets.szs`. Without them its button isn't there, and everything else works as before.

### Tests
- In Dolphin, test builds of both packs, set so that a wrong memory address stops the game as on a console, on discs of all four regions:
  - Making, changing, copying and saving Miis, with symbols in their names. After each save the list was compared byte by byte: only the Mii's own place and the checksum had changed.
  - Lists without a Mii, with one, with 100, damaged, or not there yet, and one that can't be opened, written or closed: no Mii was lost.
  - 157 random changes in a row: no memory was used up, and the game's Mii library took every Mii.
  - The HOME Menu and its Reset while the page is open.
- In Dolphin, a Direct Connection room of two: each saw the other's new Mii and its name with symbols, in the room, in the vote and in the race. This room ran before the last changes to the saving.
- PC version (WiiCompiled), test builds of both packs, European disc: the same kinds of lists, new and changed Miis, the license takes the Mii.
- The finished betas in Dolphin: each started on discs of all four regions and left alone for 150 seconds, with the title's demo race. Luminous Redux was also played with a controller, up to a saved Mii on the license.
- Updates inside the game from the real Beta 174 (all four regions) and v5 Beta 62 (European and Japanese disc), from a test server on the same PC. The Mii Creator worked right after them.
- Both packs' new XML in Dolphin and in the PC version, European disc.
- Both finished betas logged in to Retro WFC once (Japanese and American disc).
- Not tested: a real Wii or Wii U, and the Mii Creator of the PC version on a Mac.

## 2026-12-30: Luminous Redux Beta 174, CTGP Classic v5 Beta 62

### My Stuff
- **Fixed: with My Stuff on, a broken file of your own could stop the game at its start.** This is about the files that the game loads only then: the fonts (`Font.szs`, on the Korean disc `Font_K.szs`), the sound bank (`revo_kart.brsar`), the Mii parts (`RFLRes01.arc`) and the HOME Menu's files (`homeBtn_ENG.szs` or your language's, `HomeButtonSe.arc`, `SpeakerSe.arc`, `home.csv`, `config.txt`, `homeBtnIcon.tpl`). Until now they were only checked when the setting was changed in the game. Now each is also checked at the start, right before the game opens it. A broken one is left out, and the game uses its own (`NoteLookup` in `IO/StartFiles.cpp`, the checks in the new `IO/FileCheck.cpp`).
- Broken means: empty, another kind of file, cut off, or without something that the game needs from it. That is one of the six fonts, a layout or animation of the HOME Menu, a picture that a layout names, or the right number of texts in `home.csv`. A song missing from `HomeButtonSe.arc` is fine: the menu is silent there. A change of the setting in the game uses the same checks now.
- Damage inside a font, a layout, a picture or a sound isn't noticed, and can still stop the game. Of the sound bank only the start is read: its version, and whether its lists and sounds are all there (up to 64 KB missing at its end isn't noticed).
- The game doesn't tell the player that a file was left out. At the start, Dolphin's log does (`Pulsar: My Stuff: ... is broken: the game's own instead`).
- A broken boot screen of your own still stops the game at its start.

### README
- The picture of the netcode now shows the regular game and the newest betas, at twelve pings. Before, it showed the Betas 169 and 170 at seven. The numbers are how far from their real place the others were typically shown (half of the time it was less), while they were within about 2.5 seconds of driving. For each ping there were two rooms of 12 in Dolphin on one PC, with the same simulated ping between all, a little jitter and 1 % of the packets lost. In one room everybody had the regular game's netcode, in the other everybody had the newest one, and everybody followed an expert ghost's run, at about three quarters of its pace. The regular game's netcode was a build of Luminous Redux without `RaceLink.cpp`, `RacePacing.cpp`, `RaceSocket.cpp` and `RemoteKarts.cpp`: then the game's own code sends and shows the racers.

  | Ping | Regular game | Newest betas |
  |---|---|---|
  | 20 ms | 0.83 kart lengths | 0.11 |
  | 40 ms | 0.99 | 0.11 |
  | 70 ms | 1.08 | 0.12 |
  | 100 ms | 1.31 | 0.14 |
  | 130 ms | 1.51 | 0.15 |
  | 160 ms | 1.71 | 0.16 |
  | 200 ms | 2.00 | 0.18 |
  | 250 ms | 2.43 | 0.22 |
  | 300 ms | 2.70 | 0.29 |
  | 350 ms | 3.12 | 0.36 |
  | 400 ms | 3.43 | 0.40 |
  | 500 ms | 4.19 | 0.56 |

### Builds of your own
- Two new source files, `IO/FileCheck.cpp` and `IO/FileCheck.hpp`. No new symbols or pack assets.

### Tests
- In Dolphin, test builds of both packs, set so that a wrong memory address stops the game as on a console:
  - 41 broken files, one at a time, with My Stuff on since the start: all of them on the European disc with both packs, 27 of them on the other three discs (Luminous Redux). The game started every time. In Luminous Redux Beta 173, 32 of the 41 stopped it.
  - The same kinds of files with the setting switched on and off in the menus (40 broken and 5 good ones, both packs, European disc).
  - The game sets itself up in one of eight orders at its start, picked by the clock. Each order was started with a good set of files and with nine broken ones (Luminous Redux).
  - Good files that must not be left out: 16 starts with random sizes on all four discs, and walks through the menus, a race and the HOME Menu with files larger than the game's.
- In Dolphin, a friend room of three with three battles, in which every console switched My Stuff at every menu and battle (Luminous Redux: American, Korean and European disc). This room ran before the last changes to the checks.
- PC version (WiiCompiled), Luminous Redux: a start with good files and three with several broken ones.
- In Dolphin, the finished files of both packs on all four discs: the plain start, and the start with a good set of files, with songs taken out of the HOME Menu's sounds, and with six broken files. One login to Retro WFC each (Luminous Redux on the Japanese disc, CTGP Classic on the American one).
- An in-game update from Luminous Redux Beta 173 on all four discs.
- Not tested on a real Wii or Wii U.

## 2026-12-30: Luminous Redux Beta 173, CTGP Classic v5 Beta 61

### My Stuff
- **Fixed: the game could crash at its start when a My Stuff folder had a HOME Menu file larger (unpacked) than the one the game started with**, for example with My Stuff off (since Luminous Redux Beta 172 and CTGP Classic v5 Beta 60). We only saw it together with other files of your own; it depends on the files' sizes. To make room for the larger file, the game's copy was freed with its pictures still in it, and the network's controller was sometimes made in that memory. Now the larger place is made before the game loads its copy, and that copy is cleared before it is freed (`LoadHomeFile` in `IO/StartFiles.cpp`).
- `ResetTrackBlocking_OnGroupIdChange` in `Network/MiscNetwork.cpp` now does nothing while the network controller's `currentSub` is neither 0 nor 1, the only valid values. The game sets that field only when it goes online; until then it is whatever the memory held.
- Packed HOME Menu files now count with their exact unpacked size. Before, a change of the setting could write up to 31 bytes past the game's copy.
- A sound bank that is cut off (more than 64 KB missing at its end) is now left out when the setting is changed, and the game's own is used. Before, it was taken, and sounds could be missing. At the game's start nothing is checked, as before.

### Builds of your own
- No new files, symbols or pack assets.

### Tests
- In Dolphin, the finished files of both packs on all four discs: the plain start, and the start with the mix of files of your own that crashed Luminous Redux Beta 172 every time. One login to Retro WFC each (Luminous Redux on the Japanese disc, CTGP Classic on the American one).
- In Dolphin, test builds of both packs: 34 starts with files of your own in random sizes, switching the setting back and forth with files larger than the game's (Luminous Redux on all four discs, CTGP Classic on the European one), broken files, and a friend room of three with three battles (Luminous Redux). The room and 24 of the 34 starts ran before the check of the sound bank was added.
- An in-game update from Luminous Redux Beta 172 on all four discs.
- Not tested on a real Wii or Wii U.

## 2026-12-30: Luminous Redux Beta 172, CTGP Classic v5 Beta 60

### My Stuff
- **No restart any more for the fonts, the sound bank, the Mii parts and the HOME Menu** (`Font.szs`, on the Korean disc `Font_K.szs`; `revo_kart.brsar`; `RFLRes01.arc`; `homeBtn_ENG.szs` or your language's, and the HOME Menu's other files). The game loads these only once, at its start, so a change of the setting used to ask for a new start. Now the game checks the setting at the start of every menu, race and battle, and swaps these files when it asks for others (`IO/StartFiles.cpp`). In the settings of the offline menus a change is there as soon as they are saved, in an online menu or a room with the next menu or race.
- The memory for the fonts, the Mii parts and the HOME Menu's files is set aside once, at the game's start, as large as the largest one that the setting can bring, whether My Stuff is on or not. A file can be at most 4 MB larger (unpacked) than the one the game started with; larger ones only work when the game starts with them. The sound bank uses the game's own sound memory.
- When the setting is changed, these files are checked first. One that is clearly broken is left out and the game's own is used: another kind of file, or a font, Mii or HOME Menu file that is cut off. A sound bank that is cut off is usually not noticed. Nothing is checked when the game starts: with My Stuff on, such a file still stops the game, as before. Then take it out of the My Stuff folder.
- The restart window that the settings had for this is gone.
- Still only at a start: the boot screen, the save file's banner, and texts in a `RaceAssets.szs` of your own.

### Direct Connection
- **Fixed: if the host crashed or went offline just as somebody joined, that player could wait forever.** The host had already connected to the player, but the room's first packets never came. The player now gives up after 20 seconds: in a worldwide room the game looks for another one, in a friend room the game's error message comes up, and the player can try again. Only the player who joins needs the new beta. (`DirectJoin/DirectWorldwide.cpp`, `DirectJoin/DirectMatch.cpp`)

### Known
- Rare: the game can crash at its start when a My Stuff folder has a HOME Menu file that is larger than the game's own, even with My Stuff off. We saw it when the folder also had larger Mii parts, or a font and a sound bank; it depends on the files' sizes. Until it is fixed, take the HOME Menu file out of the folder. The game's own copy of that file is given back with its pictures still in it (`LoadHomeFile` in `IO/StartFiles.cpp`), and `ResetTrackBlocking_OnGroupIdChange` in `Network/MiscNetwork.cpp` reads a field of the network's controller there that the game sets only when it goes online.

### Builds of your own
- New files: `IO/StartFiles.cpp` and `IO/StartFiles.hpp`. 29 new names in `symbols.txt`; `versions.txt` has the HOME Menu's code on the Korean disc.
- No new pack assets. The texts of the old restart window (0x2e1a, 0x2e1b) are not used any more.

### Tests
- In Dolphin, test builds of both packs with files that are easy to notice (striped letters, a sound bank with silent menu sounds, black eyes on all Miis, a blue HOME Menu): the change to them and back in the menus, before and after races, on the globe, twelve times in a row without losing memory, through the settings as a player does it, with all four choices of the setting, and with My Stuff on since the start. Luminous Redux on all four discs, CTGP Classic on the European one.
- Broken files in six mixes: fonts (empty, only text, cut off, a wrong size or version), Mii parts and HOME Menus (only text, cut off), sound banks (only text, a wrong header). The game's own stay in use.
- In Dolphin: friend rooms of three (VS, Extended Teams, battle) in which every console changed My Stuff with every menu and race, and the third player joined a race under way; a room of six, two of them with Luminous Redux Beta 171. The battle and the room of six ran before the last corrections.
- The PC version: the change through the settings.
- The host that goes offline: a simulator that runs the game's own matchmaking code, and in Dolphin a friend room of two (Luminous Redux) and a worldwide room of three (CTGP Classic).
- The finished files of both packs: the start on all four discs, and one login to Retro WFC each (Luminous Redux on the Japanese disc, CTGP Classic on the American one). An in-game update to the finished Luminous Redux on all four discs.
- Not tested on a real Wii or Wii U.

## 2026-12-30: Luminous Redux Beta 171, CTGP Classic v5 Beta 59

### Direct Connection
- **Fixed: joining a worldwide room could hang on a bad connection.** A guest who joins tells the room's host its address, and the host then connects to it. In a worldwide room the host waits 6 seconds for that message, but the game repeats it only every 6 seconds: once the first one was lost, all the others came too late. It now goes out again after 0.4, 0.9, 1.5, 2.3, 3.3 and 4.5 seconds (`RepeatTellAddress` in `DirectJoin/DirectTransport.cpp`).
- After such a failed join the game goes back to looking for a room by itself. Our code only noticed that when the join had failed at its first step. After a later one, the guest waited for the same host for ever (`WorldwideTick` in `DirectJoin/DirectWorldwide.cpp`; since Luminous Redux Beta 35 and CTGP Classic v5 Beta 1).
- If the host never connects, the game now gives up after 12 seconds, not 36, and the guest looks for a room again.
- Only the player who joins needs the new beta for this.

### Netcode
- **Players on older betas are shown closer to where they really are.** Luminous Redux Beta 170 and CTGP Classic v5 Beta 58 could only guess how long the packets of older betas take, and with a ping of 40 ms showed those players almost a kart length too far ahead. Older betas (Luminous Redux 116 to 169, CTGP Classic v5 23 to 57) say it in their packets, and the netcode now reads that (`ReadPacketAge` in `Network/RemoteKarts.cpp`). This only matters on Direct Connection: Retro WFC doesn't let older betas in.
- How far from their real place players with Luminous Redux Beta 169 were typically shown on the others' screens, in kart lengths (half of the time it was less). Rooms of 12 in Dolphin on one PC, the same simulated ping between all and 1 % of the packets lost, everybody driving like an expert ghost, four consoles with each version, one race for each ping:

  | Ping | Seen on Beta 169 | Seen on Beta 170 | Seen on Beta 171 |
  |---|---|---|---|
  | 40 ms | 0.42 | 0.96 | 0.18 |
  | 100 ms | 0.40 | 0.52 | 0.19 |
  | 160 ms | 0.45 | 0.27 | 0.17 |
  | 250 ms | 0.57 | 0.52 | 0.22 |
  | 300 ms | 0.57 | 0.43 | 0.31 |
  | 350 ms | 0.65 | 0.50 | 0.37 |
  | 500 ms | 0.74 | 0.66 | 0.58 |

### Known
- Very rare, and not new: when the host's game or connection ends at the very moment a guest gets connected, the guest still waits for ever.

### Builds of your own
- No new files, symbols or pack assets.

### Tests
- A simulator that runs the game's own matchmaking code: 160 random worldwide rooms of 2 to 8 players with 6 or 12 % of all packets lost. In 8 of them a guest waited for ever with the old code, in none with the new one. Also without a problem: 440 worldwide and 390 friend rooms with up to 3 % loss, and 360 more with race starts, leaving players and late joins.
- In Dolphin, test builds of both packs: rooms of four in which one guest's address messages were all lost for 20 seconds, and another guest's first two (both copies of the first message). Both get in now. With Luminous Redux Beta 170 neither did.
- In Dolphin, test builds of Luminous Redux: the rooms of the table; two rooms of 12 with 12 % of all packets lost (everybody got in, with Beta 170 as well); and with Beta 169 in the same room, players whose PC can't keep up, a battle, and joining during a race. The battle and the joining ran just before a last correction in `ReadPacketAge`. The PC version in rooms of two and three.
- The finished files of both packs: the start on all four discs, and one login to Retro WFC each (Luminous Redux on the Japanese disc, CTGP Classic on the American one).
- Not tested on a real Wii or Wii U.

## 2026-12-30: Luminous Redux Beta 170, CTGP Classic v5 Beta 58

### Netcode
- **Races and battles have a new netcode**, in every room and worldwide, on Retro WFC and Direct Connection. It is [patchzyy's netcode for Retro Rewind](https://github.com/Retro-Rewind-Team/rr-pulsar/commit/536f4016bc7cba3f8591aa963299a04072499486) (GPL v3) with changes of our own. It replaces the one that the packs have had since Luminous Redux Beta 116.
- **From patchzyy:** the network loop has one pass for every frame of the game, and a packet takes one call to the network chip instead of two. Each race packet carries 12 more bytes. From these, every console learns during the whole race how long packets take to each of the others, and how many get lost. Who is near gets the most packets, and nobody gets more than their connection can take. The other karts are led to where their players are by now, and take over speed and direction at once (`Network/RaceSocket.cpp`, `RaceLink.cpp`, `RacePacer.hpp`, `RacePacing.cpp`, `RemoteKarts.cpp`).
- **Our changes:**
  - The karts are led in battles too, and who is near gets more packets there as well. Those who only watch see the karts a little late, but as they really drove.
  - It makes up for delays of up to 370 ms from one player to the other, which is a ping of about 740 ms (patchzyy's: 230 ms, a ping of about 460 ms).
  - Thrown items and hits go to everybody early, not only to those who are near.
  - A kart is moved on with the game's own function, which follows the road and stays out of walls. Karts that were hit or are in a Bullet Bill are led too.
  - A PC that can't keep up: its Dolphin's clock runs slow as well, so the pack asks Dolphin for the real time (`Dolphin/DolphinLag.cpp`). The others see such a player close to the right place, and that player sees them close to theirs.
  - A slow connection is found by what even the quickest packets had to wait. The console then sends a little less than the connection can take.
  - Older betas get no more packets than before, with the numbers that their netcode needs.
- How far from their real place the others were typically shown (half of the time it was less), in rooms of 12 in Dolphin on one PC with the same simulated ping between all. Everybody drove like an expert ghost. Three consoles had Luminous Redux Beta 169's netcode, three patchzyy's and six the new one. The numbers are how each saw those six:

  | Ping | Beta 169 | Beta 170 |
  |---|---|---|
  | 40 ms | 0.44 kart lengths | 0.11 |
  | 100 ms | 0.50 | 0.14 |
  | 160 ms | 0.49 | 0.16 |
  | 250 ms | 0.54 | 0.24 |
  | 300 ms | 0.54 | 0.27 |
  | 350 ms | 0.68 | 0.32 |
  | 500 ms | 0.92 | 0.55 |

  Up to 350 ms, most of this gain is patchzyy's work.
- It works best when everybody has the new beta. In a Direct Connection room with older ones, those see everybody about as before. The new beta can only guess how long an older one's packets take. With pings of 100 to 350 ms it showed the older ones as close as before or closer, at 500 ms a little further off, and at 40 ms about one kart length too far ahead (before: 0.4 kart lengths off).

### Builds of your own
- Delete `Network/RaceSendRate.cpp`, `Network/RaceSendRate.hpp` and `Network/ClosedPorts.cpp`: the new files do their work. They also need `Dolphin/DolphinIOS.hpp` and `Dolphin/DolphinLag.cpp`.
- `GameSource/symbols.txt` has ten more lines at its end, and `TrySendNextRACEPacket2nd` is gone. `OS.hpp` and `VI.hpp` each have one more function.
- The netcode's files are under the GPL v3 (`LICENSE-GPL3.txt`), like some others here: whoever gives out a build has to offer its source as well.
- No pack assets are needed.

### Tests
- Rooms of 2 to 12 test consoles in Dolphin on one PC, on all four discs, with simulated pings: races and battles. Races also with many lost packets, slow connections and slow PCs. Most of these rooms ran three times, on the same track with the same pings: with the old netcode, patchzyy's and the new one.
- Test builds of both packs: joining during a race. Of Luminous Redux also: Extended Teams, Knockout with two players on a console, and the PC version in rooms of two and three.
- The finished files of both packs: the start on all four discs, the login to Retro WFC, and a private room of two there. A race ran for two to three minutes without an error, with hardly any driving (Luminous Redux: Japanese and Korean disc, CTGP Classic: European and American).
- Not tested on a real Wii or Wii U.

## 2026-12-29: Luminous Redux Beta 169, CTGP Classic v5 Beta 57

### License page
- **All four licenses are on the left**, one above the other and of the same size (`Update/LicensePage.cpp`). Each shows its Mii, name, friend code (if it has one), VR, BR and your trophies against the expert ghosts, as "won/all". The pack counts trophies for all licenses together, so this number is the same on each. The cups of 50cc to Mirror are still on the big license behind License Settings.
- **Settings, Changelog, Check for Updates and Track Updates are wide buttons on the right.** Check for Updates also shows your beta, Track Updates the newest track update that you have.
- **Track Updates** opens a list of only the track updates (`Update/Changelog.cpp`). Changelog still has betas and track updates together.
- A license whose Mii is no longer on the console shows the name that the save remembers.
- PC and Mac version, HUD Position on Edges: on screens wider than 16:9 the licenses go to the left edge and the buttons to the right one (`UI/MenuEdges.cpp`).
- With a `Title.szs` of your own in My Stuff, the page is as it was in Beta 168. In Luminous Redux, a `Title_E.szs` (or another language's) of your own is enough for that.

### Builds of your own
- The page needs pack assets, which this repo doesn't have: in `Title.szs`, `button/ctrl/PULLicense.brctr`, `PULLicense43.brctr`, `PULLicenseBtn.brctr` and `PULLicenseBtn43.brctr`, with the layouts, animations and pictures that they name. Without `PULLicense.brctr` the page is as it was.
- `GameSource/symbols.txt` has one more line, `LoadStoreMii__8MiiGroupFUcPQ23RFL8CreateID`.

### Tests
- In Dolphin, test builds of both packs that press the buttons by themselves. With four made-up licenses, up to a million VR: the European disc in 16:9 and 4:3, the Japanese and the Korean one in 16:9, the American one in 4:3. On the European disc also the D-pad in every row and diagonally, the Wii Remote's pointer, all four buttons, a new license, an erased one, and `Title.szs` and `Title_E.szs` of a player's own.
- The finished files of both packs: the start on all four discs. Luminous Redux's title, license page and main menu have about 200 KB more memory free than in Beta 167.
- The finished files as PC versions, one pack on each disc and both on the European one: a new license made on the new page, then a race.
- The finished files as PC versions, on the European disc: one login to Retro WFC with each pack.
- Not tested on a console.

## 2026-12-29: Luminous Redux Beta 168, CTGP Classic v5 Beta 56

### Menus
- Luminous Redux, **HUD Colors**: the borders in the menus have both HUD colors again, as in Beta 166 (`UI/UIColor.cpp`). In Beta 167 they had HUD Color (Top) alone. Everything else of Beta 167 stays.
- CTGP Classic: on a Wii or Wii U, the main menu's last button opens the **CTGP Classic Launcher**, in place of the Homebrew Channel, the way Luminous Redux's has opened the Luminous Launcher since Beta 167 (`UI/LauncherButton.cpp`). With neither its channel nor a usable launcher on the SD card, it still opens the Homebrew Channel.

### Builds of your own
- What CTGP Classic has different for its button isn't in this repo: `/apps/CTGPClassicLauncher/boot.dol` in `Update/Restart.cpp`, the channel UCTC (0x55435443) in `Debug/ExceptionHandler.cpp`, and the texts 0x7de, 0x7ea and 0x2e2f in its `RaceAssets.szs`.

### Tests
- Luminous Redux, in Dolphin on the Japanese disc: a walk through the menus with two HUD colors, in test builds with Beta 166's and Beta 168's code. The borders look the same in all 41 pairs of pictures.
- CTGP Classic's button, in test builds that show it in Dolphin: three rounds on each of the four discs. On the Japanese disc also with the launcher's channel installed and with it deleted, from a pack that was started without the launcher (there a test build read the launcher from the console's memory, as Dolphin has no Riivolution), and while the game looked for a newer beta. Without the channel's ticket, or with an unusable launcher on the card, the button goes to the Homebrew Channel; that is untested, as the game ends there in Dolphin.
- The finished files of both packs: the start on all four discs into the title demo's races.
- Both packs logged in to Retro WFC before the announcement. After it, eight emulated consoles took the new betas from the real server.
- Not tested on a console.

## 2026-12-29: Luminous Redux Beta 167, CTGP Classic v5 Beta 55

### Battles and team races
- Extended Teams battles: a **blue shell** goes after the opponent with the most points. Until now it flew at the player who had thrown it. Red shells no longer go for teammates, and bombs no longer go off near them.
- The game's own teams: in races, Bloopers, POW Blocks and lightning no longer hit teammates, in battles POW Blocks and lightning. Bananas and shells have their team rings again. The hits were broken since Beta 137, the rings since Beta 145 (CTGP Classic: both since v5 Beta 37).
- No team rings around items in Extended Teams races or in races without teams. They could show up now and then on the American, Japanese and Korean discs. In Extended Teams races items hit teammates, as before.

### Menus (Luminous Redux)
- **Main menu**: Retro WFC's box is wide enough for its two buttons.
- **HUD Colors**: the borders of buttons, options and value boxes take HUD Color (Top) alone. The outlines of boxes and windows go between it and the mix of both colors (`UI/UIColor.cpp`).
- On a Wii or Wii U, the main menu's last button opens the **Luminous Launcher**, in place of the Homebrew Channel: its channel if it is installed, otherwise the launcher from the SD card, and with neither the Homebrew Channel as before (`UI/LauncherButton.cpp`).

### Fixes
- PC and Mac version, HUD Position on Edges: the time to a ghost at each lap stayed at its 16:9 place, the input display wasn't centered over the Pulsar Left speedometer, and in battles of red against blue the third digit of blue's points was partly off the screen.
- With some changed disc images, Luminous Redux showed Nintendo's title, license page and main menu, and CTGP Classic had Nintendo's logo over its title picture.

### Known
- In a room, somebody with an older beta sees an Extended Teams battle's blue shell go another way than the others, and in the game's own team races is still hit by teammates' Bloopers, POW Blocks and lightning.
- CTGP Classic: with a `Title_<language>.szs` of your own (My Stuff), its logo is drawn over the pack's title picture.
- CTGP Classic: with two to four players, the cup select's hint lines still run under the left arrow.

### Builds of your own
- Pack assets, not in this repo: `LumMenus.pul` (the wider box) and `RaceAssets.szs` (the button's texts 0x7de, 0x7ea and 0x2e2f). Without them the box still says Homebrew Channel and its button is empty; it works all the same.

### Tests
- In Dolphin, test builds of both packs on all four discs, with made-up points: Team VS with and without Extended Teams, VS and an Extended Teams battle. Every blue shell's target, every pair of players and the rings were right. In the same test, Beta 166 had every blue shell of an Extended Teams battle go for its thrower, and no rings in the game's own Team VS.
- A blue shell really thrown in an Extended Teams battle, both packs on the Japanese disc, and Luminous Redux in a room of two on a local server.
- A Blooper, a POW Block and lightning in a Team VS, both packs on the European disc: no teammate was hit. In Beta 166 all five were. Not tried in battles.
- With HUD Position on Edges and a 21:9 screen or a MacBook's shape made up, both packs on the European disc: the time to a ghost, the input display over Pulsar Left, and 120 points for both teams.
- Disc images with a title language archive made longer: both packs on the Japanese disc, Luminous Redux on the Korean one. On the European disc, a `Title_E.szs` in My Stuff is still taken in both packs, a `Title.szs` in Luminous Redux.
- Luminous Redux: a walk through the menus on the Japanese disc with two HUD colors. The main menu and the HUD Colors page also with both on White, the main menu also with HUD Colors off.
- The Luminous Launcher button, in test builds that show it in Dolphin: three rounds on each of the four discs. On the Japanese disc also with the launcher's channel installed, deleted and broken, with an unusable launcher on the card, and from a pack that was started without the launcher (there a test build read the launcher from the console's memory, as Dolphin has no Riivolution). The way to the Homebrew Channel is untested: in Dolphin the game ends there.
- The finished files of both packs: the start on all four discs into the title demo's races, and the PC version on the European disc into a race.
- Both packs logged in to Retro WFC before the announcement. After it, eight emulated consoles took the new betas from the real server.
- Not tested on a console or a Mac.

## 2026-12-29: Luminous Redux Beta 166, CTGP Classic v5 Beta 54

### Menus (Luminous Redux)
- **A new look** for the menus, the title, the globe and the boot screen: moonlit mountains, dark glass and glowing lines, as in the PC launcher and the Wii Menu channel. The multiplayer menus, which were the game's own until now, have it too. CTGP Classic keeps its look.
- **HUD Colors**: the glowing lines along the bands and around windows, boxes and buttons take your colors, light included, and slowly change between them (`UI/UIColor.cpp`). With HUD Colors off, or both on White, they are blue.
- With a `Title.szs` or `Title_<language>.szs` of your own (My Stuff), the title and the main menu show your file and Nintendo's other one, no longer the pack's.
- The Wii launcher has the new look (0.15.0, in [its own repo](https://github.com/Renverse420/Luminous-and-Classic-Wii-Launcher)).

### PC and Mac version (WiiCompiled)
- **HUD Position** on Edges now also goes for the menus' bands and corners and for the end of a time trial (`UI/MenuEdges.cpp`). The title, the menus' backgrounds and the sky behind the globe fill the screen with either setting.
- The race HUD goes closer to the edges than before with one and two players (`UI/CtrlRaceBase/WideHUD.cpp`).

### Fixes
- PC and Mac version, on a screen wider than 16:9: the Classic Left speedometer stood in the middle.
- Luminous Redux, cup select with two to four players: the two hint lines ran under the left arrow. In 4:3 they are left out there.

### Known
- PC and Mac version, on Edges: in a time trial against a ghost, the time to the ghost at each lap stays at its 16:9 place. In a battle of red against blue, the third digit of blue's points is partly off the screen.
- With a disc image whose `Title_<language>.szs` isn't Nintendo's: in Luminous Redux the title and the main menu have Nintendo's look, in CTGP Classic Nintendo's logo is drawn over the pack's title picture.
- CTGP Classic: with two to four players, the cup select's hint lines still run under the left arrow.

### Builds of your own
- The look is pack assets, not in this repo: `LumMenus.pul`, which has a new archive in it (MenuMulti), and `UIAssets.szs`. With other menu files the code leaves the lines alone and colors the bands as before.

### Tests
- In Dolphin, a walk through the menus with pictures: Luminous Redux on all four discs, not every page on each. With a 21:9 screen and a MacBook's shape made up, both packs on the Japanese disc.
- In those two shapes, the race HUD of both packs with every speedometer, with one to four players and in battles, though not in every combination.
- Luminous Redux with Nintendo's title, single player and multiplayer files made a little longer, so that the pack takes them for a player's own: on the European disc, the title files on the Japanese and the American one too.
- The finished files of both packs: the start on all four discs into the title demo's races. Test builds of the same source: a room of two on a local server, with votes and two whole races in Luminous Redux, three in CTGP Classic.
- The PC version of both packs on the European disc, in windows of both shapes, into a race. After that the distances from the top and of the map with two players were changed once more; those were only looked at in Dolphin.
- Both packs logged in to Retro WFC before the announcement. After it, eight emulated consoles took the new betas from the real server.
- Not tested on a console or a Mac.

## 2026-12-29: Luminous Redux Beta 165, CTGP Classic v5 Beta 53

### PC and Mac version (WiiCompiled)
- **HUD Position**, until now Wide Screen HUD: the race HUD also goes to the edges of screens taller than 16:9, such as 16:10 and a MacBook's. The setting is there wherever the picture is wider or taller than the game's own (`UI/CtrlRaceBase/WideHUD.cpp`).
- The black curtain of a respawn covers the whole height of such a screen.

### Fixes
- PC and Mac version, on a screen wider than 16:9: the team scores of Extended Teams battles were torn apart, and the whole row went back to its 16:9 place once a score had another digit (`UI/ExtendedTeamSelect/ExtendedTeamTotals.cpp`).

### Builds of your own
- The setting's new texts are pack assets, not in this repo: messages 0x7002, 0x7300 and 0x7301 in `message/Config.bmg` of `RaceAssets.szs`.

### Tests
- In Dolphin, Luminous Redux, with a MacBook's screen shape made up: the start of races with 1, 2 and 4 players and of a time trial on the American and the Japanese disc, a replay and the settings on the American one, Extended Teams battles on the European one (those at 21:9 too).
- At 16:9 (races, a time trial, a battle) and at 21:9 (races with 1 and 4 players, a time trial), every part of the race HUD is where it was, apart from those team scores.
- The PC version in a window with a MacBook's shape, the start of a race: Luminous Redux on the Japanese disc (before the fix of the team scores), CTGP Classic on the Korean one.
- Both packs logged in to Retro WFC before the announcement. After it, eight emulated consoles took the new betas from the real server.
- Not tested on a console or a Mac.

## 2026-12-29: Luminous Redux Beta 164, CTGP Classic v5 Beta 52

### Menus
- Cup select on 16:9: the right arrow no longer overlaps the selected cup's button in the last column. That is a pack asset (`CupsArrowR.brctr` in `UIAssets.szs`: x is 250 now, it was 248), nothing in this repo changed. In CTGP Classic the arrow still covers the last letter of Golden Mushroom.

### Tests
- In Dolphin, the cup select: Luminous Redux on all four discs, CTGP Classic on the American, Japanese and Korean one.
- Both packs logged in to Retro WFC before the announcement. After it, eight emulated consoles took the new betas from the real server.
- Not tested on a console.

## 2026-12-29: Luminous Redux Beta 163, CTGP Classic v5 Beta 51

### Race HUD
- **Live Gap** is at the bottom in time trials, under your kart (`UI/CtrlRaceBase/LiveGap.cpp`). While the game shows "Unable to create a ghost." there, it is at the top, as before. In races it stays at the top.
- **The speed of a ghost replay** is at the bottom too (`Ghost/ReplaySpeed.cpp`). In a replay with more than one ghost it is to the right of Live Gap, if that is on.

### Removed
- **Photo Mode**, which came with Beta 162 and v5 Beta 50, and its line in the pause menus.

### Builds of your own
- The new places and the line in a replay's pause menu are pack assets (`PULLiveGap.brctr` and `PULReplayHint.brctr` in `RaceAssets.szs`), not in this repo.

### Tests
- In Dolphin, both packs on all four discs: the start of a time trial against a ghost, a replay with two ghosts at every speed, and a replay's pause menu. On the American disc also the title demo in both packs, and in Luminous Redux the start of a race of a Grand Prix, and the time trial and the replays in 4:3.
- The PC version of Luminous Redux: the start of a time trial, and a replay at every speed, on the Korean disc.
- After the announcement, eight emulated consoles took the new betas from the real server. Both packs logged in to Retro WFC.
- Not tested on a console.

## 2026-12-28: Luminous Redux Beta 162, CTGP Classic v5 Beta 50

### Settings: a new tab, HUD & Sound
- **Music Volume** and **Volume**, 0 to 10 each, heard at once (`Sound/Volume.cpp`, the idea is from mkw-sp). Music Volume takes the place of Disable Music: whoever had the music off has it at 0.
- **Name Tags:** 0 to 12 names at once in a race; the game has 3. Time trials keep the game's, but 0 hides the names there too (`UI/CtrlRaceBase/NameTags.cpp`, after mkw-sp).
- **Live Gap:** the time to the racers ahead and behind you, in time trials to the first ghost. It shows with one player on the console, and not in battles. It is measured at 256 places of a lap (`UI/CtrlRaceBase/LiveGap.cpp`). Against the game's own lap times it was 3 ms off at most, for 66 pairs of racers.
- **Drift Meter:** how far your mini-turbo is charged (`UI/CtrlRaceBase/DriftMeter.cpp`).
- **Hold to Restart:** in time trials, hold the names button for half a second (`Race/HoldRestart.cpp`).
- **60 Hz**, only there on a PAL console set to 50 Hz (`IO/PAL60.cpp`). It counts from the next start. If no race was started with it, for example because the TV can't show it, the start after that is at 50 Hz again and the setting is off.
- The settings are in 4 tabs now, and the KO page's place in the settings file is this tab's.

### Menus
- **Track Finder:** every track that your CT Layout shows, by its name, over the cup select and in the online vote. X on a GameCube or Classic Controller, or Find a Track in CT Layout (`SlotExpansion/UI/TrackFinder.cpp`).
- **Restart** in the pause menu of offline VS races and battles, with 1 to 4 players (`Race/VSRestart.cpp`, the idea is from mkw-sp).

### Time trials, replays, photos
- **Rewind:** with Save States & Item Wheel on, hold Z (Classic ZR, Wii Remote -) to go back up to 20 seconds. Such a run saves no ghost and no record (`Extensions/SP/Rewind.cpp`).
- Save states end what began after them, such as a star or a Bullet Bill, and going back over the finish line doesn't lose the lap (`Extensions/SP/KartSaveState.cpp`).
- **Ghost replays** at 0.25x, 0.5x, 1x and 2x (`Ghost/ReplaySpeed.cpp`, after Retro Rewind's).
- **Photo Mode:** nothing but the race on the screen, and a camera you fly with the sticks. From the pause menu of an offline race with one player, and in ghost replays (`Race/PhotoMode.cpp`).

### PC version (WiiCompiled)
- The race display uses the whole width of a screen wider than 16:9 (`UI/CtrlRaceBase/WideHUD.cpp`).
- Friends join a Direct Connection room from Discord (`DirectJoin/DiscordJoin.cpp`, with Retro Rewind's calls to WiiCompiled).

### Memory and loading
- Much more memory is free. In Dolphin (PAL), MEM1 / MEM2, Beta 161 and now: main menu 9.7 / 6.7 and 11.0 / 12.2 MB, online menu 2.0 / 4.4 and 5.8 / 7.0 MB, the start of a race of 12 on the largest track 4.0 / 3.0 and 5.4 / 10.2 MB, later in the race up to 1 MB less (`IO/SpareMemory.cpp`, `IO/FastLoads.cpp`; two of the savings as in mkw-sp).
- A console keeps about 6 MB of the files that its disc drive reads slowly, such as karts and voices, from one race to the next. Before it was 640 KB, too little for 12 karts. So less of the memory above is free on a console.

### Fixes
- The button that hides and shows the names did nothing on a GameCube controller.
- Most names went away while you looked back.
- With two or three ghosts in a time trial, those that had hit traffic cones left their way. Every ghost has its own cones now (`Gamemodes/OnlineTT/OnlineTT.cpp`, as in mkw-sp).

### Room server
- The packs' Track Tool gets its new versions from the room server (`DirectJoinServer/djtracks.py`).

### Tests
- In Dolphin, every feature on all four discs; with 2 to 4 players and in the online vote on the PAL one. The PC version ran most of these tests on the Korean disc, with a made-up Discord for the invitations, and was played into a race on the others.
- Rooms of new and older betas together.
- After the announcement, eight emulated consoles took the new betas from the real server, and both packs logged in to Retro WFC.
- Not tested on a console.

## 2026-12-26: Luminous Redux Beta 161, CTGP Classic v5 Beta 49

### Knockout
- **A room could break up at a vote after its host was knocked out.** The draw goes by the consoles that are still in, and for a moment the vote's page went by the same list: it took the host for gone. Now the list is only changed while the draw and the players' places are worked out, and is as before right after (`Gamemodes/KO/KOMgr.cpp`, `Gamemodes/KO/KOMisc.cpp`, `Network/PulSELECT.cpp`).
- **Two players on a console:** when the first one was knocked out, the second one could be lost as well and only watch. Now the second one plays on.
- With both of them out, the console came back to the room as one player, and the next Grand Prix's vote got stuck, waiting for the other one. Both are back in the room now.
- With both of them out in the same race, that console's game could crash, at the vote after the next race or on the way back to the room.
- A host whose two players are out in the same race watches, as a host with one player does, and isn't asked whether to quit.
- After a lost room, two players on a console are in the online menu as two, also when one of them was knocked out.
- **Force 1v1 Final works.** The setting was never sent to the room (`Network/PulSELECT.cpp`).
- With 3 or 4 knocked out per race, the last race could take out everybody. Then there was no winner, and all games in the room crashed. Now one always stays, or two with Force 1v1 Final, as the message at the race's start says.
- The winner is the player who is still in. When the last race took out two or more, it was the one with the most points up to now, who could have been knocked out in that very race.

### Votes
- A vote is only taken when the pack has its track. Any other one is a random vote, a version the track doesn't have is its main one, and a race doesn't start on a track that isn't there (`Network/PulSELECT.cpp`). The same goes for the track of a race that somebody joins halfway (`Network/PulRH1.cpp`).
- A version of a track that was picked in the last moment of a vote counts (`UI/SelectStage/VariantSelect.cpp`).
- When the host of a worldwide leaves right after the draw, the others don't get stuck any more, and don't end up on two different tracks. A guest could give up the draw it had for the next host's packet, which had none yet (`Network/PulSELECT.cpp`).

### Tests
- In Dolphin, in rooms on one PC, first with the code from before and then with the new one (Luminous Redux): the room that breaks up once its host is out, two players on a console lost together, the crash once both are out, the crash with three out per race, Force 1v1 Final, wrong votes, and the version picked in the last moment. The new code was also tried with two Grand Prix in a row, a host that leaves at a vote or during a race, somebody who joins halfway, worldwides, and a room with a console on Beta 160. CTGP Classic has the same code; two knockouts and the wrong votes were tried there.
- The host that leaves right after the draw was only tried in a simulation, which runs the game's and the pack's own vote code for 4 to 10 consoles with lost packets: before, 5 of 220 rooms went wrong, now none.
- With the released files both packs start on all four discs, and rooms over Direct Connection get through the vote into the race, also with one player still on v5 Beta 48.
- Only checked in the code: 4 out per race, the number in the message at the race's start, and the wrong winner of before. Not tested on a console.

## 2026-12-26: Luminous Redux Beta 160, CTGP Classic v5 Beta 48

### Fixes
- **An online room could crash when the vote's time ran out.** A player who was still on the page with a track's versions when the time was up had no valid vote. Now it is a random vote (`SlotExpansion/UI/ExpansionUIMisc.cpp`). A host on these betas also takes that vote from an older beta as random, and a guest waits when an older host has drawn it (`Network/PulSELECT.cpp`).
- **A knockout with Host Always Wins on could crash after somebody lost their connection.** From the second race on, the players got new places at each race's start, which the vote had already given them. With a console gone that wasn't the last in the list of players, one Mii was in it twice, and at the end of one of the next votes the games that were left crashed together. That step is gone (`PulsarSystem.cpp`; `Gamemodes/KO/KOHost.cpp` had nothing else in it).
- With two players on a console, Start on the character page picks at random. With the time nearly up it could stop on an empty place in the list of vehicles (a battle has 2 to choose from, a race 12), and both players were missing from the battle (`UI/ChangeCombo/ChangeCombo.cpp`).
- When the host of a worldwide leaves right after the vote, the console that goes on in its place now knows the version of the track that won. Until now the players could end up on different versions (`Network/PulSELECT.cpp`).

### Tests
- In Dolphin, both crashes were brought about in rooms with the code from before (the vote in CTGP Classic; the knockout in Luminous Redux, with two players on each of three consoles, one of which goes away), and the same rooms play on with the new one. The vote was also tried in Luminous Redux, and in CTGP Classic with the host or the guest still on v5 Beta 47. Only checked in the code: the other two fixes, and what a guest does when an older host has drawn that vote. With the released files both packs start on all four discs and log in to Retro WFC. Not tested on a console.

## 2026-12-26: Luminous Redux Beta 159, CTGP Classic v5 Beta 47

### Track updates
- **New tracks no longer need a new beta.** The packs' project managers add, change and remove tracks, track versions, cups, cup icons, battle arenas, songs and expert ghosts in a program of their own, the Track Tool, and publish them as "Track Update 1", 2 and so on. An update is live at once.
- The main menu offers it, downloads only what the pack doesn't have yet and starts the game again with the new tracks (`Update/UpdateClient.cpp`, `Tracks/TrackUpdate.hpp`). When there is a new beta as well, both come in one download. The license page and the changelog show track updates too.
- The files go over the pack's own, and nothing in the pack's folder changes (`Update/UpdateStorage.cpp`). When new tracks don't start three times in a row, or one of their files is lost or cut short, the pack's own tracks are played and the game offers the update again.
- Each update is signed with its author's key, and that key by the pack's own. The games take nothing but track files from one, never code. `CodeR.pul` stays as it is, and with it the hash that Retro WFC knows.
- **Everybody in a room has the same tracks.** The room key has the track list in it, in friend rooms, in worldwides and on Retro WFC. Before a player goes online from the main menu, the game asks for the newest tracks. On Direct Connection somebody with other tracks is told why they can't join.
- The Luminous & Classic Launcher (PC) brings a pack the newest tracks before it starts the game or copies the pack to an SD card (since its version 1.8.0).

### Battle arenas and cups
- **Up to 16 battle cups.** The arenas and their songs can come from a file, `Binaries/Arenas.pul`, with their names and authors in `Config.pul`; without it the packs have the arenas they had (`SlotExpansion/BattleArenas.cpp`). The battle cup select shows four cups between arrows when there are more, and empty places are hidden. CTGP Classic has this page now too, with the game's own ten arenas until an update brings others.
- Cups can have icons from a file, `Binaries/CupIcons.pul` (`SlotExpansion/UI/CupIcons.cpp`). A cup without any track isn't shown, and the cups after it keep their own name, icon and trophies.
- A track's versions keep the players' times and ghosts when they get another number.

### Fixes
- Crash when a crate broke on a track without the crates' effect files, and on tracks that have DS Desert Hills' sun or the pylons on a slot that isn't made for them (`SlotExpansion/TrackGuards.cpp`). GBA Shy Guy Beach's ships still need their own slot.
- A track with more than 9 laps, and an expert ghost that is too long, no longer stop the game.
- In the vote for a battle arena, a player who was still on the list of arenas when the time ran out had no valid vote. When it won, the room waited until the page's time was up.

### Builds of your own
- `Network/MatchCommand.cpp` isn't in this repo. A build's own one has to send and compare `Tracks::GetRoomKey()` where it had the plain room key, and do the same in battle worldwides (`ROOMTYPE_BT_REGIONAL`), which had no room key until now: the arenas are part of the track list.
- The new texts are pack assets (`RaceAssets.szs`), not in this repo.

### Room server
- `djtracks.py` goes next to `djserver.py` and keeps the packs' track updates; without it the server works as before. `DirectJoinServer/README.md` says how to set it up. It needs Python 3.9 or newer and one more open port (TCP 47802). The Track Tool isn't published; the first lines of `djtracks.py` describe what it sends.

### Tests
- In Dolphin, Luminous Redux on all four discs and CTGP Classic on the PAL disc: new, changed and removed tracks, versions, ghosts, songs, icons and arenas; downloads that were stopped, cut off or damaged, a server that is silent or goes away in the middle; Direct Connection rooms with the same and with other tracks, and joining a battle on the 21st arena. Also through both Wii launchers and in the native PC version (WiiCompiled), which gets new tracks from the PC launcher. The released files themselves: races over the public room server, and both packs log in to Retro WFC. Not tested on a console.

## 2026-12-25: Luminous Redux Beta 158, CTGP Classic v5 Beta 46

Beta 157 and v5 Beta 45 were never announced; they had the fix without the new message.

### Retro WFC
- **"Connecting to Retro WFC..." no longer stays for ever when the server does not answer** (`Network/WiiLink.cpp`). After 30 seconds, or after three broken connections, there is error 20100 and the way back to the menu. Until now the game had to be closed.
- The message of error 20100 says what is wrong: "Retro WFC is not answering, or there is no Internet connection. Try again later." The game's own text blamed the console's Internet settings. (The text is in the packs' `RaceAssets.szs`.)

### Tests
- A local server that stays silent, stops halfway, hangs up, sends nonsense or says it is busy, and a closed port: both packs, going online again afterwards and Direct Connection after it, Luminous on all four discs, Classic on the PAL and US discs. On Retro WFC itself: both packs log in, and two Luminous consoles raced in a private friend room. Not tested on a console.

## 2026-12-25: Luminous Redux Beta 156, CTGP Classic v5 Beta 44

### Loading times
- **Loading screens are much shorter.** The same files are loaded as before; the game waits less for them, reads them meanwhile, or finds them sooner (`IO/FastLoads.cpp`). Seconds, measured on the console's own clock in Dolphin:

| Luminous Redux (PAL) | Beta 155 | Beta 156 | Beta 155, Wii launcher | Beta 156, Wii launcher |
| :--- | ---: | ---: | ---: | ---: |
| Single Player | 2.15 | 0.45 | 3.57 | 1.86 |
| Starting a time trial | 2.15 | 0.50 | 3.64 | 2.20 |
| Restarting a time trial | 1.95 | 0.46 | 3.70 | 1.40 |
| VS race with 12 karts, intro | 1.35 | 0.62 | 3.70 | 3.01 |
| VS race with 12 karts, race | 0.57 | 0.24 | 2.74 | 1.90 |
| Online menu | 1.94 | 0.34 | | |
| Voting screen | 0.77 | 0.33 | | |

- With the Wii launcher the disc is read at its real speed, so those two columns are closer to a Wii. There, small files that the disc drive has to search for are read once and then kept in memory (not in Dolphin, where it would gain nothing).
- **The original game's 64 staff ghosts are no longer loaded.** Every menu with ghosts and every time trial used to read them one by one.
- Fixed: a bug of the original game could make its start wait up to 1.7 seconds, about one time in 40.
- The save file isn't written again when nothing in it has changed.

### Memory
- **296 KB instead of 90 KB are free in the game's smallest heap**, the one that holds this code. What is made once for the whole game (tables, buffers, Retro WFC's login code) now comes out of the much larger memory the scenes get.

### Tests
- Every new function was compared with the original's: 592 files unpacked, 200,000 file names, 64 staff ghosts, save files: no difference. Both packs in Dolphin on all four discs: menus, Grand Prix, VS, time trials and ghosts, battles, split screen with 2 to 4 players, My Stuff, friend rooms with a late join, Online TT, KO and Extended Teams battles; both Wii launchers; the native PC version (WiiCompiled). Not tested on a console.

## 2026-12-25: Luminous Redux Beta 155, CTGP Classic v5 Beta 43

### Extended Teams
- **The host can pick a player's color from a list.** Press A (or click) on a player's arrow, in the friend room or on the voting screen after a late join: 15 keys come up, each in its color (`UI/ExtendedTeamSelect/TeamColorList.cpp`). Left and right still go through the colors one by one.
- Both screens say so: "Press A to bring up the color selector".
- These two betas were not announced; the next ones include this.

## 2026-12-25: Luminous Redux Beta 154, CTGP Classic v5 Beta 42

### Friend rooms
- **More free memory while the room table is saved as a picture.** After a Grand Prix the picture took 56 KB of the game's system heap, at the moment that heap has the least left. It now has a heap of its own in the Wii's larger memory (MEM2), set aside once at the game's start (`UI/EventTable/RoomTable.cpp`). In a full room the system heap keeps 109 KB free instead of 52 KB.
- The picture itself is unchanged: old and new builds write the same file, byte for byte.
- Tested in Dolphin in both packs: all four discs, rooms with two consoles (also a slowed picture that was still being drawn all through the next race), the start through both Wii launchers, and the native PC version (WiiCompiled). Not tested on a console.

## 2026-12-25: Luminous Redux Beta 153, CTGP Classic v5 Beta 41

### Extended Teams battles
- **Fake item boxes are in their team's color**, and so are **the explosions of bombs and blue shells**: the glowing ball, the smoke, the fire and the sparks. A blue shell's dark smoke stays dark. Until now they all looked like nobody's.
- Every console shows an item in its owner's color, online too. A blue shell dropped by a player who was hit is nobody's, as in the game itself, and keeps the game's look.
- The game's own red and blue battles and VS races look as before.
- No new assets: the colors are made from the game's red look while a battle loads, 16 KB of the race's memory per team, and the smoke and sparks are tinted as they are drawn (`UI/ExtendedTeamSelect/ExtendedTeamItemColors.cpp`).
- Tested in Dolphin in both packs: all fifteen team colors, all four discs, two and four players on one console, Coin Runners and a room with two consoles. In the native PC version (WiiCompiled) too. Not tested on a console.

## 2026-12-24: Luminous Redux Beta 152, CTGP Classic v5 Beta 40

### Fixes
- **The title screen's demo race no longer crashes.** Left alone, the title screen goes on to a demo race on the last track chosen, but the game gave that race the slot of one of its own 32 courses at random. Tracks with objects that only work on certain slots crashed there, for example SNES Koopa Beach 2 with its ships. The demo race now has the track's own slot (`SlotExpansion/SlotExpansion.cpp`). With a Nintendo track as the last one nothing changes.
- Tested in Dolphin: without the fix both packs crashed at the first demo race. With it, every track and variant that needs a certain slot (27 in Luminous Redux, 23 in CTGP Classic) ran its demo race, and on all four discs the title screen went through six demos in a row, the battle included. Not tested on a console.

### CTGP Classic
- v5 Beta 40 also has Luminous Redux's changes of Betas 147, 149 and 150, listed below: the host's team changes at the vote after someone joined during a race, the settings page with tabs, and the host's changes to the room table with the QR code fix.

## 2026-12-24: Luminous Redux Beta 151, CTGP Classic v5 Beta 39

### Fixes
- **Korean disc: the title screen no longer gets stuck.** Left alone, the title screen plays its video and then the demo race. The Korean disc tested has no video files, and the video's page waited for its video until A was pressed. The game now looks for `/thp/title/title.thp` first and goes straight to the demo race without it (`UI/MiscUI.cpp`).
- Tested in Dolphin and in the native PC version (WiiCompiled): the Korean disc reaches the demo race in both packs, and PAL, NTSC-U and NTSC-J discs play the video as before. Not tested on a console.

## 2026-12-23: Luminous Redux Beta 150

### Friend rooms
- **The host can change the room table's names and scores** (Beta 150): after a Grand Prix, Up from Back goes into the table on the host's console. A on a name opens a keyboard (QWERTY, small and capital letters, signs, accented letters; up to 16 letters), A on a score the number pad (0 to 999). Totals, places and teams follow by themselves (`UI/EventTable/EventTable.cpp`, `UI/EventTable/KeyboardPage.cpp`).
- **Everyone in the room gets the changes**, in their table, its QR code and the saved picture, which is written again over the same file. The host's room packets carry them one player at a time, over and over, so a lost packet or a player who comes later doesn't matter (`Network/PulROOM.cpp`, `UI/EventTable/RoomTable.cpp`). Someone on an older beta keeps the unchanged table.
- A changed name stays with its player until the room is left, also in the next table; a changed score stays with its Grand Prix. Miis, VR and the Event Table during the votes are not touched.
- Fixed: without Extended Teams, the QR code's table put players whose names start alike into made-up teams (since Beta 70).
- The texts are pack assets (RaceAssets.szs), not in this repo.
- Tested in Dolphin on all four discs, in 16:9 and 4:3, with a GameCube controller, a Wii Remote (also its pointer), a Nunchuk and a Classic Controller; friend rooms with up to four consoles, with 13 players, Extended Teams, lost packets, a late joiner and a Beta 149 guest: every console on Beta 150 had the same table after each Grand Prix. Not tested on a console or on Retro WFC.

## 2026-12-23: Luminous Redux Beta 149

### Menus
- **The settings page has tabs** (Beta 149): Menu & Race, Other and HUD Colors are at its top, and L and R (- and + on a Wii Remote) go from one to the next from anywhere on the page. The rows change in place; "Page 1" to "Page 3" and their arrows at the bottom are gone (`Settings/UI/SettingsPanel.cpp`, `SwitchSheet`).
- **A setting's name has more than twice the room**: the options moved to the right, and the arrows stand next to their value. Until now a name had 108 of the screen's 608 units, which squeezed "Speedometer Decimals" to 41% of its width.
- **Save is in the bottom left corner**, where other pages have Back. B still saves too.
- The host settings that open with the room's Close (with Start as before, and Back in the corner) and the voting screen's settings have the new look too. No setting was added, removed or renamed.
- The tabs' layout and the texts are pack assets (UIAssets.szs, RaceAssets.szs), not in this repo. With an older UIAssets.szs in My Stuff, the tabs use the rows' own buttons.
- Tested in Dolphin on all four discs, in 16:9 and 4:3, with a GameCube controller, a Wii Remote (also its pointer), a Nunchuk and a Classic Controller: every row of every tab, what is saved, the host settings in every Game Mode, a voting screen whose time runs out, and a friend room with two consoles. Not tested on a console.

## 2026-12-22: Luminous Redux Beta 148

### Luminous Launcher
- **Launcher 0.14.0 opens with its menu and waits** (Beta 148): Start, Save folder, Wii Menu channel, Exit. It no longer starts the game by itself after 5 seconds. Only the game's own restart, after a download or a change of My Stuff, still goes straight on. Every connected Wii Remote works in the menu, and so does a GameCube controller in any port. Launchers from 0.11.0 on update themselves to 0.14.0 with this beta. Its source and release: [Renverse420/rr-launcher](https://github.com/Renverse420/rr-launcher), branch `pulsar-packs`, [luminous-v0.14.0](https://github.com/Renverse420/rr-launcher/releases/tag/luminous-v0.14.0). Beta 148 changes no code here: the beta is the launcher's.
- Tested in Dolphin: all four discs started through it into a race, with a new or an existing save; the menu left alone; each kind of controller; updates from launchers 0.11.0 and 0.13.0. Not tested on a console yet.

## 2026-12-22: Luminous Redux Betas 146 and 147

### Friend rooms
- **The host can change the teams after someone joined during a race** in Extended Teams rooms (Beta 147). At the vote after that race, the list of players has the team select's arrows for the host, with the cursor on the newcomer's; everyone sees each change live, and that vote lasts 60 seconds instead of 30. The vote after it is as before. In races and in battles, not in knockouts, where a newcomer only watches (`UI/ExtendedTeamSelect/VoteTeams.cpp`, `UI/ChangeCombo/ChangeCombo.cpp`).
- Teams can be changed while that list is up: OK, Settings and Change Combo all lead on from it. A player who changes teams takes their points along. The teams travel in the packets the host's vote sends anyway (`Network/PulSELECT.cpp`): a player on an older beta keeps the 30 seconds and gets the new teams with the race.
- Tested in Dolphin: Direct Connection rooms with three and four consoles, each of the four discs as the host, races and Balloon Battle, two players on a console, an older beta in the room, a player who quit and came back, a newcomer that dropped out; offline with 12 made-up players in 16:9 and 4:3. Not tested on a Wii, on Retro WFC, with the Wii Remote's pointer, or in Coin Runners.

### Native PC version
- The deflicker setting writes the game's instruction only when it changes (Beta 146): WiiCompiled, which compiles the game for PC, stops the game at any write into its code (`Race/MiscRace.cpp`).

## 2026-12-21: Room server and announcements (`DirectJoinServer/`)

- **A public list of the Direct Connection worldwides** for the PC launcher's Direct Connection tab: `djserver.py --public-api address:port` answers `GET /worldwide` to anyone with the list the Discord bot already gets, at most 2 seconds old, with a limit per address (2 questions a second, 4 connections). Nothing else of the server can be reached there. The pack's server has it on TCP 47802.
- **An announced beta goes to GitHub too**: once the games have the message, `announce.ps1` puts the beta's zips into the [releases](https://github.com/Renverse420/Luminous-Classic-Releases) that the Luminous & Classic Launcher (PC) installs and updates both packs from. `-NoRelease` leaves that out. The upload script itself isn't in this repo.
- `announce.ps1 -FilesOnly` sends the announced beta's files to the room server again, for when it has lost them. The message the games show stays as it is.

## 2026-12-21: Luminous Redux Betas 139 to 145

### Battles
- **Team rings around items in Extended Teams battles** (Beta 145): a teammate's banana, green shell or red shell has a ring in the team's color, as in the game's own team battles, and only the owner's teammates see it (`UI/ExtendedTeamSelect/ExtendedTeamBattle.cpp`). The red and blue teams have the game's own rings, every other color a copy of the red ring's shimmer recolored for it.
- **Every team's score under the timer** in Extended Teams battles (Beta 145): each team's total in its color, with the game's dash between two teams, its colors fading from the left team's into the right team's. Smaller with more teams; from 6 teams on the row goes on to the left of the timer. Under the MKW-SP speedometer it sits under SPEED (`UI/ExtendedTeamSelect/ExtendedTeamTotals.cpp`).
- Tested in Dolphin: offline battles with 2 to 12 teams in 16:9 and 4:3, with the MKW-SP speedometer, and a friend room battle with two consoles (PAL and JPN); all four discs started. Not tested on a Wii, nor with 2 to 4 players on one console. Betas 143 and 144 were zipped from the same code before the beta's changelog line was written, and were never announced.

### Friend rooms
- **Combo Change After Vote is for Online TT only again** (Beta 142): its host setting shows only under that Game Mode (`Gamemodes/OnlineTT/OnlineTT.cpp`).
- **Smooth Netcode is always on again** (Beta 142), in every room and in worldwides; the host setting of Betas 131 to 141 is gone (`Network/RaceSendRate.cpp`, `Network/RemoteKarts.cpp`).

### Race HUD
- **New Speedometer option: Kazuki** (Beta 140), at the bottom right in the game's 3D digits; its number stays centered over KM/H (Beta 141). Its layout, KM/H texture and texts are pack assets (RaceAssets.szs), not in this repo (`UI/CtrlRaceBase/Speedometer.cpp`).

### Fixes
- Fixed: a rare crash as the online menu or a friend room loaded, when the game had no memory left for its staff ghost list (Beta 139, `Ghost/GhostManager.cpp`).

## 2026-12-21: Luminous Redux Betas 137 and 138

### Battles
- **No team attack in Extended Teams battles** (Beta 137): teammates' items, bumps, POWs, lightning and Bloopers no longer hit each other, and a player's own items leave that player alone, as in the game's own team battles: the game's teammate checks now see the Extended Teams (`UI/ExtendedTeamSelect/ExtendedTeamBattle.cpp`). Beta 39 had turned team attack on. Each console decides the hits on its own kart, so everyone in the room needs Beta 137: a player on an older beta still gets hit by teammates. The CPUs still aim at teammates; their items don't hurt.
- **Every vehicle in its team's color** in Extended Teams battles (Beta 137): the red battle vehicles are repainted in the team's color as they load, the vote's preview too.
- Fixed: the vote's arena select showed the character standing, without a vehicle, in Extended Teams battles (Beta 137).
- Fixed: **a random crash while a menu showed a character on a vehicle** (Beta 138), reported from an Extended Teams battle room: a new vehicle archive freed the driver's on-vehicle animations while the driver still used them (`UI/FastMenus.cpp`).
- Tested in Dolphin: offline battles with every team size, friend room battles with Change Combo and Combo Change After Vote, all four discs started. Not tested on a Wii, nor with older betas in the room.

## 2026-12-21: Luminous Redux Beta 136

### Luminous Launcher
- **Launcher 0.13.0 installs its own Wii Menu channel** (Beta 136): its settings (B during the countdown) have an entry **Wii Menu channel** that installs the channel for a Wii or a Wii U from the SD card's `wad/LuminousLauncher`, when the launcher was started from the Homebrew Channel. Launchers from 0.11.0 on update themselves to 0.13.0 with this beta. Its source and release: [Renverse420/rr-launcher](https://github.com/Renverse420/rr-launcher), branch `pulsar-packs`, [luminous-v0.13.0](https://github.com/Renverse420/rr-launcher/releases/tag/luminous-v0.13.0). Beta 136 changes no code here: the beta is the launcher's.
- Tested in Dolphin, which can't install a homebrew channel this way: the install itself is still to be proven on a console.

## 2026-12-21: Luminous Redux Beta 135

### Friend rooms
- **A player who joins a room's races halfway races at 150cc** like everyone else (Beta 135). Since late join came in (Beta 109), such a player raced at 100cc to the end of that Grand Prix: a friend room's later races take the engine class kept from the GP's first vote, which a late console never saw, and its race kept the 100cc of the live view's set-up. The late console now takes the vote's engine class, the host's (`Network/PulSELECT.cpp`, `KeepGPEngineClass`), and the live view reads it from the race headers of custom tracks too (`Network/PulRH1.cpp`). Tested in Dolphin with three consoles in a Direct Connection room.

### Luminous Launcher
- The beta zips carry the **Luminous Launcher Channel**, a Wii Menu channel that starts the launcher from the SD card: `wad/LuminousLauncher`, one WAD for the Wii and one for the Wii U, since Beta 134's zip. `DirectJoinServer/announce.ps1` leaves them out of what games download. The Wii U one has been tried on a Wii U. Its source: [Renverse420/rr-launcher](https://github.com/Renverse420/rr-launcher), branch `pulsar-packs` (`forwarder/`).

## 2026-12-20: Luminous Redux Betas 128 to 134

### Friend rooms
- **Smooth Netcode (Beta)** (Beta 131): a host setting in every Game Mode. Enabled, the default, is the netcode of Betas 116 to 120; Disabled plays the room with the original game's (`Network/RaceSendRate.cpp`, `Network/RemoteKarts.cpp`). Checked with four Dolphins in one room: Disabled sends as often and shows the karts as far from their real place as the old code. Players on older betas keep the netcode their beta has.
- **Combo Change After Vote works in every friend room mode** (Beta 132). It only ran in Online TT, although the host settings offered it everywhere. Everyone in the room needs Beta 132; with an older beta in the room it works in Online TT only, as before (`Gamemodes/OnlineTT/OnlineTT.cpp`).
- **Two players on one console no longer hold up the room** when combos change after the vote (Beta 132), and neither does a player who leaves meanwhile.
- **The Change Combo button is back in Online TT** while Combo Change After Vote is off (Beta 134).

### Luminous Launcher and in-game updater
- **Downloads are installed into the pack's folder** on the SD card (Beta 129, launcher 0.10.0), so every beta can be downloaded, also one with a new XML. If the new beta doesn't start, the launcher puts the old one back (`Update/UpdateInstall.hpp`).
- **The launcher updates itself** with a beta's download (Beta 130, launcher 0.11.0).
- The download window has a progress bar, and says before the download when the SD card is too full (Beta 129).
- The restart after a download ended in the Wii Menu on a console; the launcher's way of restarting was changed for that (Beta 128).
- The beta zips carry the launcher (Beta 128), which now has a screen in the pack's look (Beta 133, launcher 0.12.0). Its source: [Renverse420/rr-launcher](https://github.com/Renverse420/rr-launcher), branch `pulsar-packs`.
- Betas 128 to 134 and launchers 0.10.0 to 0.12.0 were tested in Dolphin on all four discs, not on a real Wii yet.

## 2026-12-20: Luminous Redux Betas 121 to 127

### Starting without Riivolution
- **Luminous Launcher** (Betas 125 and 126): the pack can be started by a launcher of its own, a fork of the Retro Rewind Team's ([Renverse420/rr-launcher](https://github.com/Renverse420/rr-launcher), branch `pulsar-packs`). Settings, ghosts, trophies and the save file are on the SD card, My Stuff works, and PAL, NTSC-U, NTSC-J and Korean discs do too (`Launcher.cpp`, `IO/SDIO.cpp`, `IO/SaveOnSD.cpp`). Riivolution and Dolphin work as before.
- **Updates under the launcher**: new betas are downloaded in the game as with Riivolution (Beta 125), and the game restarts by itself afterwards (Beta 127, with launcher 0.9.1). One download serves both ways of starting.
- Tested in Dolphin on all four discs, and it works on a real Wii.

### In-game updater
- **Changelog** (Beta 122): a list of what changed in every beta, newest first, from the license page or Check for Updates (`Update/Changelog.cpp`). Its text is the pack's `Binaries/Changelog.txt`.
- **Use Beta N is gone** (Beta 121): a downloaded beta can no longer be swapped for the one the pack came with.

### Online play
- **No more crash at the start of online races on real consoles** (Beta 123). Betas 120 to 122 have it; Dolphin never showed it.

### Memory and loading
- **Less memory in menus and races** (Beta 124): the main menu has 6.9 MB of the Wii's second memory free instead of 0.4, and every race has 1.5 MB more. Measured on the PAL disc.
- **The main menu loads about a quarter faster** (Beta 124), measured in Dolphin.
- **Korean disc**: the Mario Kart Channel button no longer crashes (Beta 124).

### Fixes
- Beta 125 did not load or save settings, ghosts and trophies with Riivolution or in Dolphin. Fixed in Beta 126; 125 was never announced.

## 2026-12-19: Luminous Redux Betas 114 to 120

### Online play
- **Less lag in online races** (Betas 116 and 117), on Retro WFC and Direct Connection, for karts and bikes:
  - Every opponent gets this console's position and items 30 times a second in a room of up to 4, 20 times with 5 to 7 players, 15 with 8 or 9, and 12 with 10 to 12. The game sent about 3 a second in a full room. A console that can't keep up asks the others for fewer (`Network/RaceSendRate.cpp`).
  - The other players are shown where they should be now, from the measured way between the two consoles, instead of where they were (`Network/RemoteKarts.cpp`). Players on older betas can still race in the same room.
  - Measured with 12 Dolphins in one Direct Connection room (160 ms ping, 2% of the packets lost), Beta 115 against Beta 117: 159 units from the real place instead of 677 (a kart is about 280 long), 5 ms late instead of 147, items after 0.16 s instead of 0.32 s.
- **High pings** (Beta 120): the others are moved on by up to 300 ms instead of 130, and keep turning meanwhile. In rooms of 12 with random pings, with 150 ms or more between two players: 146 to 290 units from the real place, depending on the ping, instead of 751 to 1115.
- **Joining players no longer slow the host** (Beta 118). Until a newcomer is connected to everyone, the others' packets for it go by way of the host: it gets fewer of them until then.
- **A closed game no longer breaks up the room** (Beta 118): when a player's Dolphin was closed, the others could close the connections to each other (`Network/ClosedPorts.cpp`). Only the player who left drops out now.
- **Worldwide rooms no longer hang after a race** (Beta 120): the room could wait forever for one console's answer. Friend rooms had this fix already.
- **Korean disc**: no more crash after every worldwide race (Beta 117), and network errors are shown instead of the game waiting on (Beta 119).

### Race HUD
- In battles, the teams' score is right under the **MKW-SP speedometer** (Beta 114). They overlapped before.

### Menus and settings
- **HUD Colors** also color the borders of the main menu's buttons (Beta 115).

## 2026-12-16 to 2026-12-18: Luminous Redux Betas 90 to 113

### In-game updater
- **New betas in the game** (Beta 91): the main menu says once per start of the game that a newer beta is out, and what changed in it. The room server keeps the newest beta's announcement, signed with the pack maker's key (`DirectJoinServer/announce.ps1`, `Announce Beta.bat`).
- **Download** (Beta 92): the message's Download button gets the code, texts, archives, `Config.pul`, tracks and music from the room server, checked against the signed list, and keeps them on the SD card or NAND. The loader (`loader/update.cpp`) starts the downloaded code. The game's side is in `PulsarEngine/Update/`.
- The license page's **Check for Updates** button shows which beta is in use and checks again (Beta 95); the code knows its own beta number.
- After a download the game **restarts itself** (Beta 96), after a 5-second countdown (Beta 104).
- Downloads can bring **new files and remove files** (new tracks, ghosts); small ones travel in one bundle (Beta 102).
- A player who missed several betas sees **each missed beta's notes**, page by page (Beta 103).
- Beta 112: files come over **TCP** (UDP parts when that fails) and a download that was cut off **goes on** where it stopped; the size and time are shown before Download; releases of up to 1 GB, bundled per beta, and a pack skips what it already has; **Use Beta N** goes back to the pack's own beta; notes of up to 20 lines; a **QR code** with a link for a beta that only comes as a zip.

### Online play
- **Late join** (Betas 109 and 110): join a friend room in the middle of a GP, watch, and play from the next race. Works in every mode: battles, Online TT and team races; KO as a spectator (`DirectJoin/LateJoin.cpp`).
- Friend room battles have no Host Always Wins (Beta 111).
- **Direct Connection worldwides for the Discord bot** (Beta 113): a worldwide room's host tells the room server who plays (Mii names, friend codes, VR or BR, voting or racing), and a console that looks alone tells it who it is. The server offers the rooms and the searching players as JSON on its own machine only (`GET /worldwide` on 127.0.0.1:47801). No room keys or addresses are in it.

### Menus and settings
- **Cup organizer** (Beta 90): the CT Layout popup's Custom and Edit Custom (offline), a CTGP-style page that orders the cups, saved in `LUMLayout.pul`. Its list scrolls with arrows in the tracks' button style (Beta 99).
- The **speedometer** choices are one scroller (Beta 94).
- **My Stuff as a setting** (Beta 97). Since Beta 108 textures and music change without a restart; a window offers one when the sound bank or the font would change.
- BRSAR patching is always on, and skipped for the player's own sound archive; Battle Glitch is back on Menu & Race (Beta 98). Pack Music is always on (Beta 99).
- **Trophies** for beaten expert ghosts are kept in `Trophy.pul` files in each track's ghost folder (Retro Rewind's format), moved from `Settings.pul` once (Beta 100).
- **HUD Colors** has a Disabled/Enabled switch (Beta 105).
- Korean disc: the boot screen is full width in 16:9 (Beta 93).

### Room server (`DirectJoinServer/`)
- New betas' announcements and files (signed with the pack maker's key), past announcements for players who missed betas, files over TCP on the same port (Beta 112), and the worldwide API for the Discord bot (Beta 113).
- **Two packs**: Luminous Redux and CTGP Classic, each with its own announcements, files and key. `check_server.py` checks both.

## 2026-12-16: Luminous Redux update

### Time trials
- **Save states and item wheel** (ported from mkw-sp): the time trial pause menu has a "Save States & Item Wheel: Off/On" switch. It is off whenever a time trial starts, restarts or is left for another. When on, Save State and Load State slide out under it. A Classic Controller's − also saves (tap) or loads (hold 1 s). Each press of GameCube Y, Classic ZL, Nunchuk D-Pad Down or Wii Wheel − gives the next item. A run in which a state was loaded or the wheel was used saves no ghost, record or trophy, and the HUD says so.
- Fixed a crash on the first solo run of a track. Retry races the best ghost, and ghosts save correctly on track variants.

### Race HUD
- **Speedometer: MKW-SP**, a 6th option on the Speedometer row: "SPEED 123.45" on mkw-sp's line under the timer, ending under the timer's end at mkw-sp's size, with mkw-sp's own SPEED label (github.com/mkw-sp/mkw-sp, MIT). The lap counter moves down a line for it, as in mkw-sp. Its layout (PULSpeedoSP) and the label texture are in the pack's RaceAssets.szs. A settings row can now have 6 buttons, spread over the width of 5.

### Online play
- **Direct Join**:
  - Packets from other players are checked the way Retro WFC's server payload checks them (`DirectJoin/DirectSecurity.cpp`, re-implemented from WiiLink's wfc-patcher-wii, GPL v2 or later). The host disconnects a player who sends a harmful one.
  - Switching between Retro WFC and Direct Connection works without restarting the game.
  - Rooms of 3 or more players fixed: control packets are no longer sent to players who are already connected.
  - **Worldwides on Direct Connection**: the game's own matchmaking, with the room server choosing the room, one pool per mode.
  - Room ownership: a room code belongs to the console that made it (a per-boot token), so another console can't take it over.
  - Room server (`DirectJoinServer/`): worldwide pools and room ownership; `check_server.py` and the README updated.
- **Extended VR** (after Retro Rewind): VR goes up to 1,000,000 and is kept in the pack's own rating file (`PulsarEngine/Network/Rating/`). This replaces the old VR codes (scale, caps, 30000 limit). `Network/VRSaveToSD.cpp` is removed.

### Friend rooms and battles
- Game Mode on the host page gains **Battle** (with Battle Type) and **Worldwide** (Retro WFC only). The host page now opens only from the room's Close button (the start check), so the settings pages are 1 Menu & Race, 2 Other, 3 HUD Colors.
- **Extended Teams in battles**: friend room and offline battles with up to 15 teams (a team is its color) and team-colored balloons.
- **Room table**: after each GP, a table of everyone's points (GP 1-3 columns) opens in the room. It is saved as a PNG in `Tables/` on the SD card or NAND, with a QR code that opens the table on gb.hlorenzi.com.
- The Event Table also opens with L on a GameCube controller.
- Host Always Wins also picks the host's arena in friend room battles.

### Tracks and arenas
- **Battle cups**: 4 battle cups with the pack's own arenas in place of the game's 10, each with its own music (`SlotExpansion/BattleArenas.cpp`).
- **Conditional objects and routes** (`enable.cobj` / `enable.rgrp`, ported from Retro Rewind), which some tracks need.

### Menus and system
- The menu archives (the 7 menu archives, Earth, the background model, the globe and the boot screen) are read from one file, `Binaries/LumMenus.pul`. Each is used only when the player's own file is the original.
- Korean disc support: region map fixes, Korean menu archives, a font fallback, and Direct Join.
- Less memory used at startup. The WiiLink payload's buffers are reserved after boot, which fixes a boot crash.
- The loader (`Pulsar/loader/`, which builds Loader.pul; after Retro Rewind's) reads the code file into MEM2 and gives that memory back right away, so startup takes about half the system heap it did.
## 2026-12-11: Luminous Redux update

### Online play
- **Direct Join (shown as "Direct Connection")**: friend rooms without Retro WFC. Going online from the main menu asks first: Retro WFC or Direct Connection (B cancels). Direct Connection gives "Create a Room / Join a Room". The host gets a 12-digit room code to share, and guests type it on a number pad. Players connect straight to each other, and the game's own friend rooms, races and battles run on top.
  - Based on the Direct-Join code from the "Pulsar with DJ" pack (Optllizer, patchzy, after Alex Chadwick; MIT license, headers kept). Fixed for NTSC-U and NTSC-J discs and for the menu layer stack (a guest crash on entering the room).
  - Switching between Retro WFC and Direct Join clears the network state. The Retro WFC payload is taken back out for Direct Join and downloaded again at the next Retro WFC login. A Direct Join session no longer leaves a fatal DWC error that broke the next Retro WFC login.
  - The host's room code shows in the room's top bar, above the Mii heads.
  - Leaving a room, quitting a race from the online pause, or a disconnection goes back to "Create a Room / Join a Room" instead of the main menu.
  - GP reports and worldwide starts are skipped in Direct Join (they need Retro WFC's server). Race results go to a table bot only in Direct Join rooms.
- **Room server (no port forwarding)**: `Pulsar/DirectJoinServer/` has a small UDP server (`djserver.py`, Python 3.7+, no dependencies) that introduces Direct Join hosts and guests so they can punch through their routers. In rooms of 3 or more, the host has the other guests punch toward each newcomer.
  - The server's address is built into the code: `traversalServerHost` / `traversalServerPort` in `PulsarEngine/DirectJoin/DirectJoinEntry.cpp`. An empty name turns it off, and the direct route is always tried as well.
  - It handles a server on the host's own home network (hairpin): players there send their public address.
  - `check_server.py` tests a running server from any PC. `README.md` covers setup (cloud VM or home), the systemd service and updates.
  - In the room, a "SERVER: CONNECTED / NO ANSWER / NOT FOUND / CODE IN USE / OFF" bubble shows its status. For hosts it is live: the room is re-registered every 10 s.
- Idle disconnects are turned off.
- Every race in the pack's rooms (regionals and friend rooms) is 150cc. The host page's CC setting is gone.

### Friend rooms
- **Game Mode** on the host page (Normal / Online TT / KO / Mogi), with its own options under it. Mogi turns Host Always Wins and Mii Heads off.
- A red flashing "MODE: …" bubble shows the host's mode all the time (live for guests), and one shows under the start message.
- **Start check**: when the host starts a race or battle, the host settings page opens first. Its Start button sends the start, and B goes back.
- **Event Table**: on Check Members, Z / − shows everyone's GP points per 4 races and the total.
- **Variants and Extended Teams** (from this repo's commits by ErSossiega / VanzaKart Wii Team; their UI assets come from Retro Rewind), merged with changes:
  - The team assignment calls the game through a region-safe address (the raw PAL one crashed on NTSC-J).
  - Offline Team VS only uses extended teams when Offline Team Size is set. The offline "Mirror is 100cc" change and the WiiLink test build were not taken.
  - Extended Teams on/off is on the host page. Name Line and Offline Team Size are on the Other page.
  - Team colors are brighter on Check Members, the vote and the team select.

### Menus and settings
- Settings pages reorganized: 1 Menu & Race, 2 Host, 3 Other, 4 HUD Colors. Settings that moved take their old values once, in the existing save file (still settings binary v4). Pages with more than 8 rows draw them smaller.
- **HUD Colors** page: a preset or Custom for the HUD's top and bottom colors. Red/Green/Blue rows slide open on Custom. The colors reach the race HUD, the minimap included.
- **CT Layout** (was CT Order): All / Retros Only / CTs Only, from a popup on the cup select (L+R or −), with a hint under the character.
- Cup select shows 5 columns (10 cup buttons).
- Speedometer and input display are lined up to what their textures really draw, and the classic left speedometer clears the race position.
- On Dolphin, the main menu hides the Homebrew Channel button (it only restarts the game there).
- The Battle Glitch setting was removed.
- Pack texts are read from `message/Config.bmg` inside `RaceAssets.szs` first (then `Config.pul`, then the game), so they can be edited with a BMG tool. A broken file falls back to `Config.pul`.

### Fixes
- Crash when a time trial ended while a kart preview was still loading (Fast Menus): the previews are reset only once their loading is done.
- Black screen right after the strap screen: no file is read into a misaligned buffer at boot anymore.
- The room server's name lookup read the system's answer wrong, so every name lookup failed.
- Many region fixes: addresses that only worked on PAL now map for NTSC-U and NTSC-J (`GameSource/versions.txt`, `symbols.txt`).

### Notes for builders
- Everyone in an online room needs the same build: the ROOM and SELECT packets changed.
- `AntiCheat.cpp/.hpp`, `Network/MatchCommand.cpp` and `Network/RoomKey.cpp` are private and not in the repository (see `.gitignore`). A build needs its own copies.
