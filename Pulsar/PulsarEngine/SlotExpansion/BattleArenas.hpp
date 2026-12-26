#ifndef _PUL_BATTLEARENAS_
#define _PUL_BATTLEARENAS_
#include <kamek.hpp>
#include <MarioKartWii/System/Identifiers.hpp>
#include <MarioKartWii/System/Random.hpp>

/*
Custom battle arenas, in battle cups of 5: up to 16 cups (UI/ExpBattleCupSelect.cpp). Since Beta 159 they are in the pack's Binaries/Arenas.pul, which a track
update can bring (Tracks/TrackUpdate.hpp); without that file it is the pack's arenas from before, the list in BattleArenas.cpp.

A custom arena runs on a slot: the game's arena whose course-specific code it was made for. Several of them share a slot, so a
slot can't say which arena is meant. Each arena has a place instead, its own course id, which is what the battle menus, the
next-battle list, the votes, the packets and CupsConfig's winning course hold: the game's arena ids 0x20 to 0x29 for the first 10 places,
0x2A to 0x33 for the next 10, 0x44 to 0x7F for the rest (between them are ids the game uses: Galaxy Colosseum, its demos, "no course").
The game has no arena past 0x29, so those ids never reach the game's course loading: only the race gets the slot. Racedata::InitRace copies the
menus' scenario to the race's, and the course is swapped in that copy (SetRaceCourse). For the race set up that way:
    - the course file is Race/Course/<name>.szs (SlotExpansion.cpp's FormatRaceTrackPath);
    - the music is sound/strm/<music>_n.brstm, also when the last minute's fast music is asked for, as the arenas have no fast
      file (BRSTMExpansion.cpp); with the Music Speedup setting it speeds up without that change (Sound/BRSTMSpeedUp.cpp);
    - a console that joins to watch is told the place, not the slot (Network/PulRH1.cpp).
A place can also have one of the game's own arenas, or none. An arena whose file the pack doesn't have plays its slot's own arena.
The menus leave out the places without an arena, and the cups without any.

Their names and authors are texts of Config.pul (BMG_ARENA_TEXTS + place number, BMG_ARENA_TEXT_AUTHORS +, BMG_BATTLE_CUP_TEXTS + cup), as the race tracks'. Without them the
names are the texts BMG_BATTLE + place of the assets' Config.bmg or the game's, and the authors BMG_ARENA_AUTHORS + (place - 0x20).
Every console in a room needs the same list: the room key has it in it.
*/
namespace Pulsar {
namespace BattleArenas {

struct Arena { //as in Arenas.pul
    char name[40]; //of its track file: Race/Course/<name>.szs. "": no arena, or the game's own
    char music[40]; //sound/strm/<music>_n.brstm; "": the slot's
    u8 slot; //the game's arena it runs as (CourseId)
    u8 isGames; //1: it is the game's own arena itself
    u8 zero[14];
};
size_assert(Arena, 0x60);

static const u32 arenasPerCup = 5;
static const u32 maxCups = 16;
static const u32 maxArenas = maxCups * arenasPerCup;
static const u32 emptyPlace = 0x43; //what the menus' lists have for a place without an arena: the game's "no course"

void Load(); //once, at the game's start

//The arenas by their number in the list: cup * 5 + row
u32 GetIndex(u32 place); //of a place (a course id), maxArenas or more: it is none
bool IsArena(u32 course); //a place with an arena

//The battle cups as the menus show them: only those with an arena, each one's arenas before its empty places
u32 GetShownCupCount();
u32 GetCupOfShown(u32 shownCup); //its number in the list, for its name and icon
s32 GetCupOfPlace(u32 place); //the shown cup a place is in, -1 for anything else
u32 GetPlace(u32 shownCup, u32 row); //emptyPlace: no arena there

CourseId GetSlot(u32 place); //the course the race loads for a place
u32 PickRandomPlace(Random& random); //any place with an arena

u32 GetNameBmgId(u32 place); //its name's text; for the game's own courses past the race tracks as well
u32 GetAuthorBmgId(u32 place);
u32 GetCupNameBmgId(u32 cup); //of a cup in the list

const Arena* GetCurrent(); //the custom arena of the race set up last, nullptr if that race isn't on one
CourseId GetCurrentPlace(); //the place of that race's arena, the game's own too; COURSEID_NONE if it isn't a battle of the list

}//namespace BattleArenas
}//namespace Pulsar

#endif
