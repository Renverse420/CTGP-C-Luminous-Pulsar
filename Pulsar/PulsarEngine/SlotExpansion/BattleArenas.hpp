#ifndef _PUL_BATTLEARENAS_
#define _PUL_BATTLEARENAS_
#include <kamek.hpp>
#include <MarioKartWii/System/Identifiers.hpp>

/*
Custom battle arenas, in 4 battle cups of 5: the game's 2 cups, each of its 10 arenas with a custom one in its place, then 2 more cups
(UI/ExpBattleCupSelect.cpp) of 10 more custom arenas. The table is in BattleArenas.cpp.

A custom arena runs on a slot: the game's arena whose course-specific code it was made for. Several of them share a slot, so a
slot can't say which arena is meant. Each arena has a place instead, its own course id, which is what the battle menus, the
next-battle list, the votes, the packets and CupsConfig's winning course hold: the game's arena ids 0x20 to 0x29 for the first 2 cups,
0x2A to 0x33 for the other 2. The game has no arena with those ids (its course names stop at 0x29 and go on at 0x36, Galaxy Colosseum,
with nothing between), so they never reach the game's course loading: only the race gets the slot. Racedata::InitRace copies the
menus' scenario to the race's, and the course is swapped in that copy (SetRaceCourse). For the race set up that way:
    - the course file is Race/Course/<name>.szs (SlotExpansion.cpp's FormatRaceTrackPath);
    - the music is sound/strm/<name>_n.brstm, also when the last minute's fast music is asked for, as the arenas have no fast
      file (BRSTMExpansion.cpp); with the Music Speedup setting it speeds up without that change (Sound/BRSTMSpeedUp.cpp);
    - a console that joins to watch is told the place, not the slot (Network/PulRH1.cpp).
An arena whose file the pack doesn't have is left out: its place plays its slot's own arena.

Their names are the texts BMG_BATTLE + place (0x24b8 to 0x24cb) of the assets' Config.bmg, which go over the game's; the first 10 also
0x24cc + (place - 0x20). Their authors are BMG_ARENA_AUTHORS + (place - 0x20).
Every console in a room needs this table: an older one can't load a place past 0x29.
*/
namespace Pulsar {
namespace BattleArenas {

struct Arena {
    const char* name; //of its files: Race/Course/<name>.szs and sound/strm/<name>_n.brstm
    CourseId slot; //the game's arena it runs as
};

static const u32 cupCount = 4; //the battle cup select's: the game's 2, then 2 more (ExpBattleCupSelect)
static const u32 arenasPerCup = 5;
static const u32 placeCount = cupCount * arenasPerCup;
static const u32 lastPlace = DELFINO_PIER + placeCount - 1; //0x33

inline bool IsArena(u32 course) { return course >= DELFINO_PIER && course <= lastPlace; } //a place, 0x20 to 0x33
inline bool IsNewPlace(u32 course) { return course > N64_SKYSCRAPER && course <= lastPlace; } //past the game's arena ids: no arena of its own

extern const u32 cupPlaces[cupCount][arenasPerCup]; //each cup's places in menu order; the first 2 cups as the game has them
s32 GetCupOfPlace(u32 place); //0 to 3 (the place's 5 in a row), -1 for anything else
CourseId GetSlot(u32 place); //the course the race loads for a place: its arena's slot, or the place itself for an id the game has and no file

const Arena* GetCurrent(); //the custom arena of the race set up last, nullptr if that race isn't on one
CourseId GetCurrentPlace(); //the place of that arena, COURSEID_NONE if that race isn't on one

}//namespace BattleArenas
}//namespace Pulsar

#endif
