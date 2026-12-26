#include <kamek.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/System/Random.hpp>
#include <MarioKartWii/UI/Section/SectionParams.hpp>
#include <MarioKartWii/UI/Page/Other/Votes.hpp>
#include <PulsarSystem.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace BattleArenas {

//The arenas of a pack without an Arenas.pul, in the order of the menus: the first cup, the second...
struct DefaultArena {
    const char* name; //of its files; nullptr: the game's own arena
    u8 slot;
};
static const DefaultArena defaultArenas[] = {
    { "CNK Velo's Citadel", THWOMP_DESERT },
    { "DS MR_stage1", DS_TWILIGHT_HOUSE },
    { "DS MR_stage3", DS_TWILIGHT_HOUSE },
    { "DS Palm Shore", DELFINO_PIER },
    { "GCN Tilt-a-Kart", GCN_COOKIE_LAND },
    { "KH Traverse Town", DS_TWILIGHT_HOUSE },            //second cup
    { "Natural Disaster Survival", DELFINO_PIER },
    { "Nintendo DS", DS_TWILIGHT_HOUSE },
    { "SK2DC Hebijo Academy", N64_SKYSCRAPER },
    { "The Divine Arena", GBA_BATTLE_COURSE_3 },
    //"lum battle" (2026-12-11), in its !slots.txt order: the third cup, then the fourth
    { "3DS Sherbet Rank", DELFINO_PIER },
    { "N64 Block Fort", FUNKY_STADIUM },
    { "N64 Double Deck", THWOMP_DESERT },
    { "3DS Wuhu Town", N64_SKYSCRAPER },
    { "GCN Luigi's Mansion", DS_TWILIGHT_HOUSE },
    { "Musee Champignon", GCN_COOKIE_LAND },              //its files renamed from "Musée": a path is safer in ASCII; the name it shows keeps the é
    { "Nintendo Gamecube", SNES_BATTLE_COURSE_4 },
    { "GCN Pipe Plaza", GBA_BATTLE_COURSE_3 },
    { "Battlerock Galaxy", CHAIN_CHOMP_WHEEL },
    { "3DS Honeybee Hive", BLOCK_PLAZA },
};

//The places' course ids: the game's arenas in the order of its menus, then ids nothing else uses (BattleArenas.hpp)
static const u8 gamePlaces[10] = { BLOCK_PLAZA, DELFINO_PIER, FUNKY_STADIUM, CHAIN_CHOMP_WHEEL, THWOMP_DESERT, SNES_BATTLE_COURSE_4, GBA_BATTLE_COURSE_3, N64_SKYSCRAPER, GCN_COOKIE_LAND, DS_TWILIGHT_HOUSE };
static const u32 firstNewPlace = 0x2A; //the 11th to the 20th
static const u32 firstFarPlace = 0x44; //all after them

static u32 GetPlaceOfIndex(u32 idx) {
    if(idx < 10) return gamePlaces[idx];
    return idx < 20 ? firstNewPlace + idx - 10 : firstFarPlace + idx - 20;
}

u32 GetIndex(u32 place) {
    if(place >= firstFarPlace && place < firstFarPlace + maxArenas - 20) return place - firstFarPlace + 20;
    if(place >= firstNewPlace && place < firstNewPlace + 10) return place - firstNewPlace + 10;
    for(u32 i = 0; i < 10; ++i) if(gamePlaces[i] == place) return i;
    return maxArenas;
}

static Arena* arenas = nullptr;
static u32 arenaCount = 0;
//The shown cups' places, which the game's own code reads too: in place of its tables of 2 cups (CtrlMenuBattleCupSelectStage 808a77d8, CtrlMenuBattleStageSelectStage
//808a7a60, BattleCupSelect 808acbc0, SectionParams 808952b8), by the stubs below
u32 shownPlaces[maxCups][arenasPerCup];
static u8 shownCups[maxCups]; //their numbers in the list
static u32 shownCupCount = 0;
static u32 shownArenaCount = 0;

static bool HasArena(const Arena& arena) { return arena.name[0] != '\0' || arena.isGames != 0; }
static bool HasGoodSlot(const Arena& arena) { return arena.slot >= DELFINO_PIER && arena.slot <= N64_SKYSCRAPER; }

//Binaries/Arenas.pul: 'LUPA', u16 version 1, u16 how many cups, zeros up to 0x10, then 5 arenas a cup
static bool ReadFile() {
    static const u32 headerSize = 0x10;
    const s32 entry = DVD::ConvertPathToEntryNum("/Binaries/Arenas.pul");
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return false;
    const u32 size = info.length;
    bool isRight = false;
    if(size > headerSize && size <= headerSize + maxArenas * sizeof(Arena)) {
        const u32 blockSize = (size + 31) & ~31;
        u8* file = static_cast<u8*>(System::AllocPermanent(blockSize, 0x20));
        if(file != nullptr && DVD::ReadPrio(&info, file, blockSize, 0, 2) >= static_cast<s32>(size)) {
            const u32 cups = *reinterpret_cast<const u16*>(file + 6);
            isRight = *reinterpret_cast<const u32*>(file) == 'LUPA' && *reinterpret_cast<const u16*>(file + 4) == 1 && cups != 0 && size == headerSize + cups * arenasPerCup * sizeof(Arena);
            if(isRight) {
                arenas = reinterpret_cast<Arena*>(file + headerSize);
                arenaCount = cups * arenasPerCup;
                u32 i = 0;
                while(i < arenaCount && !(HasArena(arenas[i]) && HasGoodSlot(arenas[i]))) ++i;
                isRight = i != arenaCount; //the menus and the next battles need one
            }
        }
    }
    DVD::Close(&info);
    if(!isRight) OS::Report("Pulsar: Arenas.pul can't be used, the pack's own arenas are\n");
    return isRight;
}

void Load() {
    if(!ReadFile()) {
        arenaCount = sizeof(defaultArenas) / sizeof(defaultArenas[0]);
        arenas = static_cast<Arena*>(System::AllocPermanent(arenaCount * sizeof(Arena), 4)); //all zeros
        for(u32 i = 0; i < arenaCount; ++i) {
            const DefaultArena& from = defaultArenas[i];
            arenas[i].slot = from.slot;
            arenas[i].isGames = from.name == nullptr;
            if(from.name == nullptr) continue;
            strncpy(arenas[i].name, from.name, sizeof(arenas[i].name) - 1);
            strncpy(arenas[i].music, from.name, sizeof(arenas[i].music) - 1);
        }
    }
    for(u32 cup = 0; cup < arenaCount / arenasPerCup; ++cup) {
        u32* const places = shownPlaces[shownCupCount];
        u32 row = 0;
        for(u32 i = cup * arenasPerCup; i < (cup + 1) * arenasPerCup; ++i) {
            Arena& arena = arenas[i];
            arena.name[sizeof(arena.name) - 1] = arena.music[sizeof(arena.music) - 1] = '\0';
            if(!HasGoodSlot(arena)) arena.name[0] = arena.isGames = 0; //no arena of the game: nothing it could run as
            if(HasArena(arena)) places[row++] = GetPlaceOfIndex(i);
        }
        if(row == 0) continue; //a cup without any arena is left out
        shownArenaCount += row;
        for(; row < arenasPerCup; ++row) places[row] = emptyPlace;
        shownCups[shownCupCount++] = static_cast<u8>(cup);
    }
}

bool IsArena(u32 course) {
    const u32 idx = GetIndex(course);
    return idx < arenaCount && HasArena(arenas[idx]);
}

u32 GetShownCupCount() { return shownCupCount; }
u32 GetCupOfShown(u32 shownCup) { return shownCup < shownCupCount ? shownCups[shownCup] : 0; }
u32 GetPlace(u32 shownCup, u32 row) { return shownCup < shownCupCount && row < arenasPerCup ? shownPlaces[shownCup][row] : emptyPlace; }

//Where the battle menus read a cup's places from the game's tables: shownPlaces instead. Each replaces the instruction that finishes the
//table's address (an addi to the lis before it), in a function that has already saved its LR
asmFunc CupPlacesR4() { //CtrlMenuBattleCupSelectStage::UpdateStageList (the cup select's arena names) and BattleCupSelect::LoadNextPage
    ASM(
        nofralloc;
    lis r4, shownPlaces@ha;
    addi r4, r4, shownPlaces@l;
    blr;
        )
}
kmCall(0x807e0f04, CupPlacesR4);
kmCall(0x808395c0, CupPlacesR4); //LoadNextPage: SectionParams::lastSelectedArena, the cup's first place when it was another cup's

asmFunc CupPlacesR7() { //BattleCupSelect::LoadNextPage offline: the menus' course, the cup's first place
    ASM(
        nofralloc;
    lis r7, shownPlaces@ha;
    addi r7, r7, shownPlaces@l;
    blr;
        )
}
kmCall(0x808395fc, CupPlacesR7);

asmFunc CupPlacesR0() { //r0 can't be the base of an addi
    ASM(
        nofralloc;
    lis r0, shownPlaces@h;
    ori r0, r0, shownPlaces@l;
    blr;
        )
}
kmCall(0x807e1000, CupPlacesR0); //CtrlMenuBattleCupSelectStage::InitSelf, the arena names when the cup select comes up
kmCall(0x807e1f48, CupPlacesR0); //CtrlMenuBattleStageSelectStage::InitSelf: the stage buttons, whose ids are the places

//The shown cup a place is in: as the game's SectionParams::ArenaIdToCupIdx (805e4074) for its 2 cups, which this
//replaces (BattleCupSelect::OnActivate and LoadNextPage)
s32 GetCupOfPlace(u32 place) {
    if(place != emptyPlace) for(u32 cup = 0; cup < shownCupCount; ++cup) for(u32 row = 0; row < arenasPerCup; ++row) if(shownPlaces[cup][row] == place) return static_cast<s32>(cup);
    return -1;
}
kmBranch(0x805e4074, GetCupOfPlace);

static bool HasFile(const Arena& arena) {
    if(arena.name[0] == '\0') return false;
    char path[0x80];
    snprintf(path, 0x80, "Race/Course/%s.szs", arena.name);
    return DVD::ConvertPathToEntryNum(path) >= 0;
}

CourseId GetSlot(u32 place) { return IsArena(place) ? static_cast<CourseId>(arenas[GetIndex(place)].slot) : static_cast<CourseId>(place); }

u32 PickRandomPlace(Random& random) {
    if(shownArenaCount == 0) return DELFINO_PIER;
    u32 n = random.NextLimited(shownArenaCount);
    for(u32 i = 0; i < arenaCount; ++i) if(HasArena(arenas[i]) && n-- == 0) return GetPlaceOfIndex(i);
    return DELFINO_PIER;
}

//---------------- the names ----------------

u32 GetNameBmgId(u32 place) {
    const u32 idx = GetIndex(place);
    if(idx < arenaCount && HasArena(arenas[idx])) {
        const u32 own = UI::BMG_ARENA_TEXTS + idx;
        if(UI::GetCustomMsg(own) != nullptr) return own;
        return UI::BMG_BATTLE + (arenas[idx].isGames || idx >= 20 ? arenas[idx].slot : place);
    }
    return UI::BMG_ARENA_NONE;
}

u32 GetAuthorBmgId(u32 place) {
    const u32 idx = GetIndex(place);
    const u32 own = UI::BMG_ARENA_TEXT_AUTHORS + idx;
    if(idx < arenaCount && UI::GetCustomMsg(own) != nullptr) return own;
    if(idx >= arenaCount || idx >= 20 || arenas[idx].isGames) return UI::BMG_NINTENDO;
    return UI::BMG_ARENA_AUTHORS + (place - DELFINO_PIER);
}

u32 GetCupNameBmgId(u32 cup) {
    const u32 own = UI::BMG_BATTLE_CUP_TEXTS + cup;
    return UI::GetCustomMsg(own) != nullptr ? own : UI::BMG_BATTLE_CUPS + (cup < 4 ? cup : 0);
}

//The game's two functions for a course's name (getTrackBmgId) and an arena's (getArenaBmgId, the cup and stage selects' lists)
static u32 GetCourseNameBmgId(s32 course) {
    if(course >= 0 && course < 32) return 0x2454 + course;
    if(course == GALAXY_COLOSSEUM) return 0x23f8;
    if(course == SUNSET_LUIGI_CIRCUIT) return 0x245c;
    return GetNameBmgId(course);
}
kmBranch(0x80833670, GetCourseNameBmgId);
kmBranch(0x80833734, GetNameBmgId);

//Pages::Vote::StartRoulette, the winning arena's name: r3 is the place, r27 the page
static void SetWinningArenaName(u32 place) {
    register Pages::Vote* vote;
    asm(mr vote, r27;);
    vote->trackBmgId = GetNameBmgId(place);
}
kmCall(0x80644360, SetWinningArenaName); //was: stw r0,5808(r27)

//The game's checks of a course id for one of its 10 arenas, where every place has to pass
kmWrite32(0x80837e1c, 0x2c000080); //Pages::Menu::OnResume, remembering the last arena (SectionParams::lastSelectedArena): cmpwi r0,42 -> 128
kmWrite32(0x80644130, 0x2800005f); //Vote::FillVoteControl, a battle vote's name: cmplwi r0,9 (id - 0x20) -> 95, else it reads "random"
kmWrite32(0x80644354, 0x2800005f); //Vote::StartRoulette, the winning arena's name: the same

//---------------- the race ----------------

static CourseId currentPlace = COURSEID_NONE; //set by every Racedata::InitRace

static bool IsBattleMode(GameMode mode) {
    return mode == MODE_BATTLE || mode == MODE_PUBLIC_BATTLE || mode == MODE_PRIVATE_BATTLE;
}

CourseId GetCurrentPlace() {
    if(currentPlace == COURSEID_NONE) return COURSEID_NONE;
    //a race that wasn't set up by InitRace (the credits) leaves the last place behind: the race's own scenario has to agree
    const RacedataSettings& race = Racedata::sInstance->racesScenario.settings;
    if(!IsBattleMode(race.gamemode) || race.courseId != arenas[GetIndex(currentPlace)].slot) return COURSEID_NONE;
    return currentPlace;
}

const Arena* GetCurrent() {
    const CourseId place = GetCurrentPlace();
    if(place == COURSEID_NONE) return nullptr;
    const Arena& arena = arenas[GetIndex(place)];
    if(!HasFile(arena)) return nullptr; //without its file: the slot's own arena, with its own music
    return &arena;
}

//Racedata::InitRace, where it reads the menus' course to copy it to the race's scenario: the place stays in the menus' scenario,
//which every next-battle, vote and restart path reads and writes, and the race gets the slot
CourseId SetRaceCourse(Racedata& racedata) {
    const RacedataSettings& menu = racedata.menusScenario.settings;
    const CourseId course = menu.courseId;
    currentPlace = COURSEID_NONE;
    if(!IsBattleMode(menu.gamemode) || !IsArena(course)) return course;
    currentPlace = course;
    //the stage select and the online vote set this too; a random, in-order or next battle only gets here
    CupsConfig::sInstance->SetWinning(static_cast<PulsarId>(course), 0);
    return static_cast<CourseId>(arenas[GetIndex(course)].slot);
}

//r31 is Racedata; r22 receives the course, which the instruction replaced loaded from the menus' scenario. r23 is free: the next
//instruction but one loads it, as every other register this could change
asmFunc SetRaceCourseWrapper() {
    ASM(
        nofralloc;
    mflr r23;
    mr r3, r31;
    bl SetRaceCourse;
    mr r22, r3;
    mtlr r23;
    blr;
        )
}
kmCall(0x805304e4, SetRaceCourseWrapper);

/*
The next-battle list (SectionParams::battleArenas, 10 places), for a battle of several rounds that doesn't let the players choose each time:
- In Order (SetBattleArenas, from BattleStageSelect::LoadNextPage): the arena picked, then the rest of its cup and the next cups', round and
  round. The game's (805e38fc) does the same round its 2, where 10 places are all of them.
- Random (RandomizeBattleArenas, from the battle settings): 10 different places in a random order, as far as there are 10. The game's (805e3858) shuffles
  its 10.
The battles read the list round by round, from the start again after 10 (808606d0).
*/
static void SetBattleArenas(SectionParams& params, u32 firstPlaceId) {
    s32 cup = GetCupOfPlace(firstPlaceId);
    if(cup < 0) cup = 0;
    u32 row = 0;
    while(row < arenasPerCup - 1 && shownPlaces[cup][row] != firstPlaceId) ++row;
    if(shownPlaces[cup][row] != firstPlaceId) row = 0;
    for(u32 n = 0; n < 10;) {
        const u32 place = shownPlaces[cup][row];
        if(place != emptyPlace) params.battleArenas[n++] = static_cast<CourseId>(place);
        if(++row == arenasPerCup) {
            row = 0;
            cup = (cup + 1) % shownCupCount;
        }
    }
}
kmBranch(0x805e38fc, SetBattleArenas);

static void RandomizeBattleArenas(SectionParams& params) {
    u32 places[maxArenas];
    u32 count = 0;
    for(u32 i = 0; i < arenaCount; ++i) if(HasArena(arenas[i])) places[count++] = GetPlaceOfIndex(i);
    Random random;
    for(u32 n = 0; n < 10; ++n) {
        const u32 done = n % count; //with fewer than 10 arenas they come round again, in another order
        const u32 pick = done + random.NextLimited(count - done);
        const u32 place = places[pick];
        places[pick] = places[done];
        places[done] = place;
        params.battleArenas[n] = static_cast<CourseId>(place);
    }
}
kmBranch(0x805e3858, RandomizeBattleArenas);

/*
A respawn point's setting names its floor, and GMDataBattle::Init keeps each floor's lowest and highest point in two tables, which
it only makes when some point is on a floor above 0. Of the game's arenas only Delfino Pier has floors. On Delfino Pier's slot the sea
rises (Raceinfo::ComputeDelfinoPierTideState), and from then on every battle mode's update reads those tables to tell which floors
are under water, floor 0 included, whether they were made or not. A custom arena on that slot without floors (DS Palm Shore) read
a null pointer there: a crash on a console and in Dolphin with its MMU on (first seen 2026-12-11, Coin Runners, RMCJ), a silent 0
in Dolphin without. So the tables are always made: with no point on floor 0 its one entry never reads as under water.
*/
kmWrite32(0x805390c8, 0x60000000); //was: no floor above 0, skip the tables

}//namespace BattleArenas
}//namespace Pulsar
