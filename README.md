CTGP Revolution Classic and Luminous Redux

## Luminous Redux & CTGP Classic features

| Luminous Redux | CTGP Classic |
| :---: | :---: |
| ![Luminous Redux](docs/images/main-menu-luminous-3.jpg) | ![CTGP Classic](docs/images/classic-license-2.jpg) |

- Some of the features were made with AI.
- (Renverse) = made by Renverse
- (Ported from ...) = brought over from someone else's work, original source credited

### Online

- Direct Connection: friend rooms without Retro WFC. The host shares a 12-digit room code, and no port forwarding is needed. (Ported from Optllizer's Pulsar pack, based on code by patchzy and Alex Chadwick; with its own room server)
- Find a Room: a list of everybody who hosts a friend room on Direct Connection, with the number of players and what they play. The host is asked whether you can come in. A room that is racing lets you watch right away, and the host decides at the next vote. In your Host Settings you can hide your rooms from the list.
- Choose Retro WFC or Direct Connection from a popup, and switch between them without restarting.
- Worldwides on Direct Connection: VS, Battle and Online TT.
- Choose your worldwide room: where you pick a mode, you see how many people are playing it right now. If there is more than one room, a list shows each room's host with their VR, the number of players, and whether the room is racing or voting. In a racing room, you watch the race and play the next one. A voting or full room lets you in as soon as it can. Works on Retro WFC and Direct Connection. (The ideas for the player count and for filtering the server's list of rooms are from Retro Rewind)
- Discord bot: shows Direct Connection worldwides, with each player's name, friend code and VR.
- Protection on Direct Connection: checks against harmful data from other players (Ported from WiiLink's wfc-patcher-wii), and nobody can take over your room.
- Late join: join a friend room in the middle of a Grand Prix, watch, and play from the next race or battle. Works in every mode, on Retro WFC and Direct Connection. In KO you watch until the next knockout starts.
- Less lag in races and battles: the other karts are shown close to where they really are, and items and hits arrive a little sooner. It also helps when a PC can't keep up, and on slow connections. Works on Retro WFC and Direct Connection. On Direct Connection you can still play with people on older betas. (Based on patchzyy's netcode for Retro Rewind, changed for these packs)
- Extended VR: VR goes up to 1,000,000. (Ported from Retro Rewind)
- A small bubble under the item box says who disconnected, and in friend rooms who the new host is. The next voting screen says it again.
- 60 seconds on every voting screen instead of 30.
- All online races are 150cc.
- Settings button on the online voting screen.

| Retro WFC or Direct Connection | Worldwide or a friend room |
| :---: | :---: |
| ![Retro WFC or Direct Connection](docs/images/online-question-2.jpg) | ![Worldwide or a friend room](docs/images/direct-connection-2.jpg) |

| Choosing a worldwide room: Luminous Redux | The same in CTGP Classic |
| :---: | :---: |
| ![Choosing a worldwide room: Luminous Redux](docs/images/worldwide-rooms-luminous.jpg) | ![The same in CTGP Classic](docs/images/worldwide-rooms-classic.jpg) |

| Find a Room on Direct Connection | The host is asked |
| :---: | :---: |
| ![Find a Room on Direct Connection](docs/images/find-a-room.jpg) | ![The host is asked](docs/images/find-a-room-host.jpg) |

| Late join in Luminous Redux: watching until the next battle | Late join in CTGP Classic |
| :---: | :---: |
| ![Late join in Luminous Redux: watching until the next battle](docs/images/late-join-luminous.jpg) | ![Late join in CTGP Classic](docs/images/late-join-classic.jpg) |

| The regular game's netcode, and the one of Luminous Redux Beta 174 and CTGP Classic v5 Beta 62 |
| :---: |
| ![How far from their real place the other racers are shown, by ping: the regular game and the newest betas](docs/images/netcode-pings-2.png) |

### Friend rooms

- The room goes on without its host: when the host disconnects or leaves, the player with the best connection becomes the new host. The race goes on, and points and teams stay. Works in every mode, on Retro WFC and Direct Connection, where the room code stays the same. (When a red or blue battle team has nobody left, the battle ends, and half of the others change to it at the next vote.) Everyone needs Luminous Redux Beta 178 or CTGP Classic v5 Beta 66: players on older betas are disconnected with the host, as before.
- Back into your room: if you lose the connection or the game crashes, go online again the same way within 15 minutes, and the game asks whether to go back. You keep your points and your team, and play from the next race. In KO you watch until the next knockout starts. The old host can come back too, as a normal player.
- Closing the room opens the Host settings, with a Start button.
- Game Mode for hosts: Normal, Online TT, KO, Mogi, Battle or Worldwide, each with its own options. (KO options and room worldwides from Optllizer's OptPack, added by Renverse)
- "MODE: ..." bubble showing the host's game mode.
- PC version (WiiCompiled): friends can join your Direct Connection room from Discord. (With Retro Rewind's Discord calls)
- Combo Change After Vote: pick a new character and vehicle once the track is known, in Online TT. (Pulsar's)
- Event Table: everyone's points for each set of 4 races, plus totals. Open it from Check Members with - (Wii Remote) or L / Z (GameCube). (Inspired by Obliterate MKW)
- Room table: after each Grand Prix, a table of up to 3 GPs opens in the room. It is saved as a picture, and a QR code opens it on a phone. The host can change its names and scores, for everyone in the room. (QR code after Project Nayuki's generator; the link opens hlorenzi's table maker)

| Host settings | The room, with its MODE bubble |
| :---: | :---: |
| ![Host settings](docs/images/host-settings-2.jpg) | ![The room, with its MODE bubble](docs/images/room-2.jpg) |

| The host is gone, and the race goes on: Luminous Redux | The same in CTGP Classic |
| :---: | :---: |
| ![The host is gone, and the race goes on: Luminous Redux](docs/images/host-gone-luminous.jpg) | ![The same in CTGP Classic](docs/images/host-gone-classic.jpg) |

| Event Table | Room table after three Grand Prix, with teams |
| :---: | :---: |
| ![Event Table](docs/images/event-table-2.jpg) | ![Room table after three Grand Prix, with teams](docs/images/room-table-2.jpg) |

| Its QR code | Direct Connection: create a room, join one or find one |
| :---: | :---: |
| ![Its QR code](docs/images/room-table-qr-2.jpg) | ![Direct Connection: create a room, join one or find one](docs/images/direct-connection-room-3.jpg) |

| Room table editor: the host picks a name or a score | A new name | A new score |
| :---: | :---: | :---: |
| ![The host picks a name or a score in the room table](docs/images/room-table-edit-2.jpg) | ![The keyboard for a new name](docs/images/room-table-edit-name-2.jpg) | ![The number pad for a new score](docs/images/room-table-edit-score-2.jpg) |

### Teams

- Extended Teams: up to 15 teams in friend rooms and offline Team VS. (Ported from the CTGP-C Luminous Projects repo, ErSossiega's work; team menus from Retro Rewind; extended to 15 colors for these packs)
- Extended Teams with late join: when someone joins during a race, the host can change everyone's team at the next vote.
- Extended Teams: the host presses A on a player's arrow and picks their color from a list, in the friend room and on the voting screen.
- Extended Teams in battles: Balloon Battle and Coin Runners, online and offline, without team attack, every vehicle in its team's color. (Modeled on Retro Rewind's battles without teams)
- Extended Teams battles: your teammates' bananas and shells have a ring in your team's color, and every team's score is shown under the timer, with the game's dash between teams in their colors.
- Extended Teams battles: fake item boxes, and the explosions of bombs and blue shells, are in their team's color.
- Balloons, battle points and team totals in your team's color.

| Every team's score under the timer (Luminous Redux) | Six teams in CTGP Classic |
| :---: | :---: |
| ![Every team's score under the timer (Luminous Redux)](docs/images/team-battle.jpg) | ![Six teams in CTGP Classic](docs/images/team-battle-classic.jpg) |

| Points by team after a battle | The host changes teams at the vote after a late join |
| :---: | :---: |
| ![Points by team after a battle](docs/images/team-results.jpg) | ![The host changes teams at the vote after a late join](docs/images/vote-teams-3.jpg) |

| The host picks the teams in the friend room | The list of team colors |
| :---: | :---: |
| ![The host picks the teams in the friend room](docs/images/team-select-2.jpg) | ![The list of team colors](docs/images/team-color-list-2.jpg) |

| Fake item boxes in six team colors (Luminous Redux) | A bomb of the lavender team (CTGP Classic) |
| :---: | :---: |
| ![Fake item boxes in six team colors (Luminous Redux)](docs/images/team-boxes.jpg) | ![A bomb of the lavender team (CTGP Classic)](docs/images/team-explosion-classic.jpg) |

### In-game updater

- The main menu tells you when a new version is out and what changed, including every version you missed.
- Download it in the game: it shows the size and time first, continues if it gets cut off, then restarts the game by itself. With a progress bar.
- Check for Updates on the license page, which also shows your version. On a Wii or Wii U, the packs' launcher can look for updates too (see Luminous Launcher).
- Changelog: a list of what changed in every version and track update, opened from the license page or Check for Updates. The Track Updates button lists the track updates alone.
- Track updates: new tracks, cups, battle arenas, music and expert ghosts come without a new version of the pack. The main menu offers them and downloads only what is new, and everyone in a room has the same tracks.
- CTGP Classic has version numbers like v5.0.1.3: the third number counts the versions of the pack, the last one the track updates.
- Track Tool: the Windows program that the packs' project managers publish them with. It checks every file first, updates itself, and the tracks of an earlier update can come back.

| What changed in each beta you missed | The download |
| :---: | :---: |
| ![What changed in each beta you missed](docs/images/update-message-2.jpg) | ![The download](docs/images/update-download-2.jpg) |

| Every track update in one list (Luminous Redux) | The same in CTGP Classic (made-up updates) |
| :---: | :---: |
| ![Every track update in one list (Luminous Redux)](docs/images/track-updates-list.jpg) | ![The same in CTGP Classic (made-up updates)](docs/images/track-updates-list-classic.jpg) |

| A track update in the game (a made-up one) | The Track Tool | One of its tracks |
| :---: | :---: | :---: |
| ![A track update in the game](docs/images/track-update.jpg) | ![The Track Tool](docs/images/track-tool-2.jpg) | ![One of its tracks](docs/images/track-tool-track.jpg) |

| Changelog in Luminous Redux | Changelog in CTGP Classic |
| :---: | :---: |
| ![Changelog in Luminous Redux](docs/images/luminous-changelog-2.jpg) | ![Changelog in CTGP Classic](docs/images/classic-changelog-2.jpg) |

### Luminous Launcher

- Start the pack from the SD card without Riivolution, on PAL, NTSC-U, NTSC-J and Korean discs. Works on a real Wii. (Based on the Retro Rewind Team's launcher, changed for this pack)
- It opens with its menu and waits until you choose: start the pack, check for updates or install its channel. Every connected Wii Remote and GameCube controller works there.
- Check for updates looks for a newer version of the pack and for new tracks, shows what is new and how big it is, and downloads and installs it if you say yes. The game and the launcher can each finish a download that the other one started. (New in launcher 0.17.0, only tried in Dolphin so far)
- Settings, ghosts, trophies, My Stuff and in-game updates work as with Riivolution. (Saving on the SD card ported from Retro Rewind)
- A downloaded version is installed into the pack's folder on the SD card, and the launcher updates itself with it.
- The pack can be on a USB drive (FAT32) instead of the SD card. The channel on the Wii Menu still needs an SD card. (USB drivers from Insane Kart Wii's launcher)
- A GameCube adapter for USB works the launcher's menu. (From Insane Kart Wii's launcher)
- Faster reading from the SD card. (By patchzyy) When the card has come loose, a box says so, and the game goes on once it is back. (The idea is from Insane Kart Wii's launcher)
- A screen in the pack's look.
- A channel for the Wii Menu that starts the launcher, for the Wii and the Wii U, in the pack's zip. The launcher installs it itself from its menu.
- On a Wii or Wii U, the main menu of both packs has a button that opens the pack's launcher. (Based on code by Kazuki, ported by Brawlbox)
- On a Wii U, leaving the launcher opens the Open Homebrew Channel, if it is installed. (New in launcher 0.17.0, only tried in Dolphin so far)

| Luminous Redux | CTGP Classic |
| :---: | :---: |
| ![The launcher's menu, Luminous Redux](docs/images/launcher-luminous-3.jpg) | ![The launcher's menu, CTGP Classic](docs/images/launcher-classic-2.jpg) |
| ![Check for updates, Luminous Redux](docs/images/launcher-updates-luminous.jpg) | ![Check for updates, CTGP Classic](docs/images/launcher-updates-classic.jpg) |

| Its channel on the Wii Menu | Its channel on the Wii Menu |
| :---: | :---: |
| ![Its channel on the Wii Menu](docs/images/channel-luminous.jpg) | ![Its channel on the Wii Menu](docs/images/channel-classic.jpg) |

### Time Trials

- Save states and item wheel, switched on in the pause menu. Runs that use them don't save a ghost or record. (Ported from mkw-sp)
- Rewind: with them on, hold Z on a GameCube controller (ZR on a Classic Controller, - on a Wii Remote) to go back up to 20 seconds. Runs that use it don't save a ghost or record either.
- Hold to Restart: hold the button that hides the names for half a second to start the run again. Turned on in the settings.
- Ghost replays at 0.25x, 0.5x, 1x and 2x, changed with L and R (C and Z on a Nunchuk, the D-Pad on a Wii Wheel). (Modeled on Retro Rewind's)
- Retry after a solo run races your best time's ghost.
- Each beaten expert ghost's trophy is saved in its own file. (Same file format as Retro Rewind)
- 295 expert ghosts, tested so they don't go out of sync. (Ghosts by their players)

| Save states and item wheel in the pause menu | An item from the wheel |
| :---: | :---: |
| ![Save states and item wheel in the pause menu](docs/images/pause-menu-rewind-2.jpg) | ![An item from the wheel](docs/images/item-wheel.jpg) |

| An expert ghost | A ghost replay at half speed |
| :---: | :---: |
| ![An expert ghost](docs/images/expert-ghost-2.jpg) | ![A ghost replay at half speed](docs/images/replay-speed-2.jpg) |

### Offline races

- Restart in the pause menu of VS races and battles, with 1 to 4 players. (Inspired by mkw-sp)

| Restart in the pause menu of a VS race | Restart in the pause menu of a battle |
| :---: | :---: |
| ![Restart in the pause menu of a VS race](docs/images/vs-restart-3.jpg) | ![Restart in the pause menu of a battle](docs/images/battle-restart-2.jpg) |

### Race HUD

- Two new speedometers: Classic Left and MKW-SP, under the timer. (MKW-SP: ported from mkw-sp)
- Kazuki speedometer: at the bottom right, in the game's 3D digits. (Kazuki's design, from another pack)
- Name Tags: 0 to 12 names of other racers at once, where the game shows 3. Time trials keep the game's, and 0 hides them there too. (Ported from mkw-sp)
- Live Gap: the time to the racers ahead of you and behind you, at the top of the screen. In time trials it is the time to the first ghost, at the bottom. For one player, not in battles.
- Drift Meter: how far your mini-turbo is charged.
- HUD Position, only in the PC and Mac version (WiiCompiled), when the picture isn't 16:9: the race display, the menus' bands and corners and the end of a time trial go to the screen's edges, on wider screens and on taller ones such as 16:10 or a MacBook's, or stay in the middle. The title and the menus' backgrounds fill the screen either way.
- HUD Colors: 16 colors for the top and bottom of the HUD (Ported from Retro Rewind by Renverse), or Custom with red / green / blue values from 0 to 255, typed on a number pad (press A on a value). Can be turned off.
- HUD Colors also color the minimap, the menu borders and buttons (including the main menu's), and the cursor, and change right away. In Luminous Redux the glowing lines of the menus take them too, light included.

| Classic Left | MKW-SP | Kazuki |
| :---: | :---: | :---: |
| ![Classic Left](docs/images/speedometer-classic-left.jpg) | ![MKW-SP](docs/images/mkw-sp-speedometer.jpg) | ![Kazuki](docs/images/speedometer-kazuki.jpg) |

| Live Gap and Drift Meter in a race | Live Gap and Drift Meter in a time trial | Name Tags |
| :---: | :---: | :---: |
| ![Live Gap and Drift Meter in a race](docs/images/live-gap-drift-meter.jpg) | ![Live Gap and Drift Meter in a time trial](docs/images/live-gap-time-trial.jpg) | ![Name Tags](docs/images/name-tags.jpg) |

| HUD Colors: the menus take them too | HUD Colors in a race |
| :---: | :---: |
| ![HUD Colors: the menus take them too](docs/images/hud-colors-tab-2.jpg) | ![HUD Colors in a race](docs/images/hud-colors-race.jpg) |

| Custom: a red, green and blue value for each color | The number pad for a value |
| :---: | :---: |
| ![Custom: a red, green and blue value for each color](docs/images/hud-colors-custom-2.jpg) | ![The number pad for a value](docs/images/hud-colors-number-pad-2.jpg) |

### Menus and settings

- Luminous Redux: one look for the menus, the title, the globe and the boot screen, with moonlit mountains and glowing lines, as in the PC launcher and the Wii Menu channel.
- Cup Organizer: make your own cups in the game, with the tracks you want. (Inspired by CTGP Revolution's Cup/Course Organiser)
- CT Layout: Alphabetical, Retros Only, CTs Only, Custom or Random, switched with L+R or - on the cup select.
- Track Finder: every track of your CT Layout by its name, over the cup select and in the online vote. Press X on a GameCube or Classic Controller, or pick Find a Track in CT Layout.
- My Stuff is a setting in the game: Disabled, From Pack, CTGP or CTGP Music Only. Textures, music, sounds, fonts, Mii parts and the HOME Menu change without a restart. Only the boot screen, the save file's banner and texts in your own `RaceAssets.szs` need one. If your own font, sound bank, Mii parts or HOME Menu file is empty, cut off or another kind of file, the game uses its own instead.
- Your own menu files win over the pack's.
- Settings in 4 tabs: Menu & Race, HUD & Sound, Other, HUD Colors, switched with L and R (- and + on the Wii Remote).
- Music Volume and Volume, from 0 to 10. (Inspired by mkw-sp)
- 60 Hz, for PAL consoles that are set to 50 Hz.
- Cup select with 5 columns.
- License page: all four licenses at a glance, each with its friend code (if it has one), VR, BR and your trophies. Beside them are wide buttons for Settings, Changelog, Check for Updates and Track Updates.
- Mii Creator in the License Settings: make a new Mii or change yours, with a picture of every choice. It is saved in the console's own Mii list, so the Mii Channel and other games have it too. The PC version needs the PC launcher 1.13 or newer for it.
- All 130 of the game's own symbols on the keyboard, for the names of Miis and in the room table.
- New round button look: Settings, License Settings, Teams, Kick, VS/Battle Rules, Help.
- Korean discs work, along with PAL, NTSC-U and NTSC-J.

| Track Finder | CT Layout |
| :---: | :---: |
| ![Track Finder](docs/images/track-finder-2.jpg) | ![CT Layout](docs/images/ct-layout-popup-2.jpg) |

| Cup Organizer | License page |
| :---: | :---: |
| ![Cup Organizer](docs/images/cup-organizer-page-2.jpg) | ![License page](docs/images/luminous-license-3.jpg) |

| Mii Creator | The game's symbols on the keyboard |
| :---: | :---: |
| ![Mii Creator](docs/images/mii-creator.jpg) | ![The game's symbols on the keyboard](docs/images/keyboard-symbols-2.jpg) |

| Cup select in Luminous Redux | Cup select in CTGP Classic |
| :---: | :---: |
| ![Cup select in Luminous Redux](docs/images/cups-luminous-2.jpg) | ![Cup select in CTGP Classic](docs/images/cups-classic.jpg) |

| Settings in Luminous Redux | Settings in CTGP Classic |
| :---: | :---: |
| ![Settings in Luminous Redux](docs/images/settings-menu-race-2.jpg) | ![Settings in CTGP Classic](docs/images/settings-menu-race-classic.jpg) |

| The HUD & Sound tab | The Other tab, with My Stuff |
| :---: | :---: |
| ![The HUD & Sound tab](docs/images/settings-hud-sound-2.jpg) | ![The Other tab, with My Stuff](docs/images/settings-other-tab-2.jpg) |

### Tracks and battles

- Cups with fewer than 4 tracks work.
- Up to 16 battle cups, with arenas that track updates can bring.

### Fixes

- Crash after a Time Trial: on the first solo run, when starting a race right after one, and on Call of The Glassheart.
- Times not saving on track variants.
- Crash when the random button picked a track with a variant.
- Crash in the title screen's demo race, depending on the last track chosen.
- Crash in the worldwide battle vote.
- A battle vote holding up the whole room when it went to a player whose time had run out on the arena list.
- Crash of an online room when a player's time ran out on the page with a track's versions.
- Crash of a KO room with Host Always Wins after somebody lost their connection.
- KO rooms breaking up after the host was knocked out.
- Crash of every game in a KO room when 3 or 4 were knocked out per race and nobody was left at the end.
- Force 1v1 Final doing nothing.
- KO with two players on a console: the second one could be lost together with the first, and a crash or a stuck vote once both were out.
- A track's version picked in the last moment of a vote not counting.
- Crash when a crate broke on some tracks.
- Crash as the online menu or a friend room loaded when the game had no memory left for its ghost list.
- The voting screen showing only one player in Extended Teams battles.
- The vote's arena select showing the character without a vehicle in Extended Teams battles.
- The button that hides the names doing nothing on a GameCube controller.
- Most names going away while looking back.
- Ghosts leaving their way where they had hit traffic cones, with two or three of them in a time trial.
- A random crash while a menu showed a character on a vehicle.
- Direct Connection rooms of 3 or more dropping players.
- The whole room breaking up when one player's Dolphin closes.
- The game no longer starting after its settings file was damaged, for example by a power cut while saving.
- Worldwide rooms getting stuck after a race.
- Combo Change After Vote doing nothing outside Online TT, and holding up the whole room when a console had two players.
- No way to change combos in Online TT while Combo Change After Vote is off.
- Crash at the start of online races on real consoles.
- Players who joined a room's races halfway racing at 100cc for the rest of the Grand Prix.
- Korean discs: crash after every worldwide race, crash on the Mario Kart Channel button, and network errors not showing.
- Korean discs: the title screen getting stuck when left alone, instead of going on to the demo race.
- Speedometer Decimals going back to 0.
- Extended Teams battles: a blue shell flying at the player who threw it, red shells going for teammates.
- With the game's own teams: POW Blocks, lightning and, in races, Bloopers hitting teammates.
- Team rings around the items of Extended Teams races and of races without teams.
- PC and Mac version: the Classic Left speedometer standing in the middle of a screen wider than 16:9.
- Nintendo's title in Luminous Redux, or its logo over CTGP Classic's title picture, with some changed disc images.
- Luminous Redux: the cup select's hints running under the left arrow with two to four players.
- The battle score overlapping with the MKW-SP speedometer.
- The room table's QR code putting players with similar names into made-up teams.
- New cups showing gold trophies on older saves.
- Much more free memory, in menus and in races.
- Much shorter loading screens: in Dolphin most take less than half as long, time trials and the online menu about a quarter. On a console small files are read from the disc only once, and what is slow to read, such as karts and voices, stays in memory from one race to the next.
- The original game's 64 staff ghosts are no longer loaded, and its start no longer waits for nothing now and then.

## Credits

Luminous Redux and CTGP Classic are built on other people's work. Thank you to everyone on this list. If somebody is missing, please open an issue.

### Code

- [Pulsar](https://github.com/MelgMKW/Pulsar) by MelgMKW: the engine of both packs.
- [OptPack](https://github.com/Optllizer/OptPack) by Optllizer: this repository started from its version of Pulsar. Direct Connection, the KO options and the room worldwides are ported from Optllizer's work too.
- [Kamek](https://github.com/Treeki/Kamek) by Treeki: brings the code into the game.
- [Retro Rewind](https://github.com/Retro-Rewind-Team/rr-pulsar) by ZPL and the Retro Rewind Team: extended VR, HUD colors, team menus, conditional objects and routes, saving on the SD card, the trophy files' format, ghost replay speeds, the Discord status and invites, and the [launcher](https://github.com/Retro-Rewind-Team/rr-launcher) that the Luminous Launcher is a fork of.
- patchzyy: the [netcode for Retro Rewind](https://github.com/Retro-Rewind-Team/rr-pulsar/commit/536f4016bc7cba3f8591aa963299a04072499486) (GPL v3), which both packs' netcode is based on since Luminous Redux Beta 170 and CTGP Classic v5 Beta 58, and the [faster reading from the SD card](https://github.com/Retro-Rewind-Team/rr-launcher/pull/111) in the Wii launchers.
- [Mario Kart Wii - Service Pack](https://github.com/mkw-sp/mkw-sp) by Pablo Stebler and the MKW-SP team: save states, the item wheel, the MKW-SP speedometer, the input display, name tags, the fix for ghosts and traffic cones, and the ideas for Restart in VS races and battles, the volume settings and two of the memory savings.
- [wfc-patcher-wii](https://github.com/WiiLink24/wfc-patcher-wii) by WiiLink: the checks against harmful data on Direct Connection. Online communications credit to [WiiLink WFC](https://wfc.wiilink.ca).
- patchzy and Alex Chadwick (Chadderz): the code that Direct Connection is based on.
- Gabriela Orzechowska: GameCube adapter support from [Cosmos](https://github.com/Gabriela-Orzechowska/MKW-Cosmos), based on Chadderz's [wup-028-bslug](https://github.com/Chadderz121/wup-028-bslug), and LE-CODE's extended presence flags.
- [Insane Kart Wii's launcher](https://github.com/insanekartwii/IKW-launcher) by ToadetteHackFan (GPL v3): how the game talks to the GameCube adapter under IOS 58. In the Wii launchers, the USB drivers, the adapter in the menu and the idea of waiting for an SD card that has come loose.
- [CTGP-C Luminous Projects](https://github.com/CTGP-C-Luminous-Projects), with ErSossiega's work: Extended Teams.
- Game codes by B_squo, Brawlbox, Bully, Chadderz, CLF78, east_, JoshuaMK, Marioiscool246, MrBean35000vr, riidefi, Ro, Sponge, Star, Stebler, TheGamingBram, Toadette Hack Fan, Vega, XeR, WiiLink and Wiimmfi. Rambo ported the input display and made the switch between names, times and friend codes.
- The room table: QR codes after Project Nayuki's [generator](https://www.nayuki.io/page/qr-code-generator-library), and hlorenzi's [table maker](https://gb.hlorenzi.com/table).

### Knowledge about the game

- The [Mario Kart Wii decompilation](https://github.com/riidefi/mkw) by riidefi and contributors, also in [snailspeed3's repository](https://github.com/snailspeed3/mkw).
- [mkw-structures](https://github.com/SeekyCt/mkw-structures) by SeekyCt (Seeky) and contributors.
- The community's [Ghidra project](https://drive.google.com/drive/folders/1I1VRfeut3NtPeddePutfAaZhduVdKhhc) of the game, which the MKW-SP team points to: names for its functions and structures.
- [Star's symbol map](https://mkwii.com/showthread.php?tid=922).
- For the Mii Creator: the [decompilation of Wii Sports](https://github.com/doldecomp/ogws) (the Wii's Mii library), [WiiBrew](https://wiibrew.org/wiki/Mii_data) (how a Mii is stored) and [MiiJS](https://github.com/Stewared/MiiJS) by Stewared (ISC license; the order in which the Mii Channel shows the parts).
- The [Custom Mario Kart Wiiki](https://wiki.tockdom.com/wiki/Main_Page): the game's file formats and its network protocol.

### Tracks, art, ideas and tools

- Everyone who made the custom tracks, battle arenas and music in the packs, and the players of the expert ghosts.
- Erin: the picture of CTGP Classic's launcher.
- Kazuki: the Kazuki speedometer.
- [Wheel Wizard](https://github.com/TeamWheelWizard/WheelWizard) (GPL v3): the drawings on the Mii Creator's tabs, by WantToBeeMe and patchzyy, and the list that the keyboard's first 93 symbols came from.
- [CTGP Revolution](https://wiki.tockdom.com/wiki/CTGP_Revolution): its Cup/Course Organiser is the model for the Cup Organizer.
- Obliterate MKW: the idea for the Event Table.
- [Dolphin](https://github.com/dolphin-emu/dolphin) and [Wiimms SZS Tools](https://wiki.tockdom.com/wiki/Wiimms_SZS_Tools): the packs and their tracks are tested with them.
- [WiiCompiled](https://github.com/patchzyy/Wiicompiled) by patchzyy: the packs' PC version is built with it.
