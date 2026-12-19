#include <kamek.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/System/Random.hpp>
#include <MarioKartWii/UI/Section/SectionParams.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>

namespace Pulsar {
namespace BattleArenas {

//By place, from the game's first arena id. The battle cups show the places in this order: 0x21, 0x20, 0x23, 0x22, 0x24 (first cup),
//0x27, 0x28, 0x29, 0x25, 0x26 (second cup), then 0x2A to 0x2E (third) and 0x2F to 0x33 (fourth): cupPlaces
static const Arena arenas[placeCount] = {
    { "DS MR_stage1", DS_TWILIGHT_HOUSE },            //0x20, Delfino Pier's place: first cup, 2nd
    { "CNK Velo's Citadel", THWOMP_DESERT },          //0x21, Block Plaza's: first cup, 1st
    { "DS Palm Shore", DELFINO_PIER },                //0x22, Chain Chomp Wheel's: first cup, 4th
    { "DS MR_stage3", DS_TWILIGHT_HOUSE },            //0x23, Funky Stadium's: first cup, 3rd
    { "GCN Tilt-a-Kart", GCN_COOKIE_LAND },           //0x24, Thwomp Desert's: first cup, 5th
    { "SK2DC Hebijo Academy", N64_SKYSCRAPER },       //0x25, GCN Cookie Land's: second cup, 4th
    { "The Divine Arena", GBA_BATTLE_COURSE_3 },      //0x26, DS Twilight House's: second cup, 5th
    { "KH Traverse Town", DS_TWILIGHT_HOUSE },        //0x27, SNES Battle Course 4's: second cup, 1st
    { "Natural Disaster Survival", DELFINO_PIER },    //0x28, GBA Battle Course 3's: second cup, 2nd
    { "Nintendo DS", DS_TWILIGHT_HOUSE },             //0x29, N64 Skyscraper's: second cup, 3rd
    //"lum battle" (2026-12-11), in its !slots.txt order: the third cup, then the fourth
    { "3DS Sherbet Rank", DELFINO_PIER },             //0x2A
    { "N64 Block Fort", FUNKY_STADIUM },              //0x2B
    { "N64 Double Deck", THWOMP_DESERT },             //0x2C
    { "3DS Wuhu Town", N64_SKYSCRAPER },              //0x2D
    { "GCN Luigi's Mansion", DS_TWILIGHT_HOUSE },     //0x2E
    { "Musee Champignon", GCN_COOKIE_LAND },          //0x2F, its files renamed from "Musée": a path is safer in ASCII; the name it shows keeps the é
    { "Nintendo Gamecube", SNES_BATTLE_COURSE_4 },    //0x30
    { "GCN Pipe Plaza", GBA_BATTLE_COURSE_3 },        //0x31
    { "Battlerock Galaxy", CHAIN_CHOMP_WHEEL },       //0x32
    { "3DS Honeybee Hive", BLOCK_PLAZA },             //0x33
};

//The game's tables of its 2 cups (CtrlMenuBattleCupSelectStage 808a77d8, CtrlMenuBattleStageSelectStage 808a7a60, BattleCupSelect 808acbc0,
//SectionParams 808952b8) give way to this one, by the stubs in UI/ExpBattleCupSelect.cpp and the functions below
const u32 cupPlaces[cupCount][arenasPerCup] = {
    { BLOCK_PLAZA, DELFINO_PIER, FUNKY_STADIUM, CHAIN_CHOMP_WHEEL, THWOMP_DESERT },
    { SNES_BATTLE_COURSE_4, GBA_BATTLE_COURSE_3, N64_SKYSCRAPER, GCN_COOKIE_LAND, DS_TWILIGHT_HOUSE },
    { 0x2A, 0x2B, 0x2C, 0x2D, 0x2E },
    { 0x2F, 0x30, 0x31, 0x32, 0x33 },
};

//Where the battle menus read a cup's places from the game's tables: cupPlaces instead. Each replaces the instruction that finishes the
//table's address (an addi to the lis before it), in a function that has already saved its LR
asmFunc CupPlacesR4() { //CtrlMenuBattleCupSelectStage::UpdateStageList (the cup select's arena names) and BattleCupSelect::LoadNextPage
    ASM(
        nofralloc;
    lis r4, cupPlaces@ha;
    addi r4, r4, cupPlaces@l;
    blr;
        )
}
kmCall(0x807e0f04, CupPlacesR4);
kmCall(0x808395c0, CupPlacesR4); //LoadNextPage: SectionParams::lastSelectedArena, the cup's first place when it was another cup's

asmFunc CupPlacesR7() { //BattleCupSelect::LoadNextPage offline: the menus' course, the cup's first place
    ASM(
        nofralloc;
    lis r7, cupPlaces@ha;
    addi r7, r7, cupPlaces@l;
    blr;
        )
}
kmCall(0x808395fc, CupPlacesR7);

asmFunc CupPlacesR0() { //r0 can't be the base of an addi
    ASM(
        nofralloc;
    lis r0, cupPlaces@h;
    ori r0, r0, cupPlaces@l;
    blr;
        )
}
kmCall(0x807e1000, CupPlacesR0); //CtrlMenuBattleCupSelectStage::InitSelf, the arena names when the cup select comes up
kmCall(0x807e1f48, CupPlacesR0); //CtrlMenuBattleStageSelectStage::InitSelf: the stage buttons, whose ids are the places

//The cup a place is in: as the game's SectionParams::ArenaIdToCupIdx (805e4074) for its 2 cups (0x20-0x24, 0x25-0x29), which this
//replaces (BattleCupSelect::OnActivate and LoadNextPage); the places of a cup are always 5 in a row
s32 GetCupOfPlace(u32 place) {
    if (!IsArena(place)) return -1;
    return static_cast<s32>((place - DELFINO_PIER) / arenasPerCup);
}
kmBranch(0x805e4074, GetCupOfPlace);

static bool HasFile(const Arena& arena) {
    char path[0x80];
    snprintf(path, 0x80, "Race/Course/%s.szs", arena.name);
    return DVD::ConvertPathToEntryNum(path) >= 0;
}

CourseId GetSlot(u32 place) {
    const Arena& arena = arenas[place - DELFINO_PIER];
    if (HasFile(arena) || IsNewPlace(place)) return arena.slot; //a new place has no arena of the game's: without its file, its slot's
    return static_cast<CourseId>(place); //the game's own arena, as itself
}

static CourseId currentPlace = COURSEID_NONE; //set by every Racedata::InitRace

static bool IsBattleMode(GameMode mode) {
    return mode == MODE_BATTLE || mode == MODE_PUBLIC_BATTLE || mode == MODE_PRIVATE_BATTLE;
}

CourseId GetCurrentPlace() {
    if (currentPlace == COURSEID_NONE) return COURSEID_NONE;
    //a race that wasn't set up by InitRace (the credits) leaves the last place behind: the race's own scenario has to agree
    const RacedataSettings& race = Racedata::sInstance->racesScenario.settings;
    if (!IsBattleMode(race.gamemode) || race.courseId != arenas[currentPlace - DELFINO_PIER].slot) return COURSEID_NONE;
    return currentPlace;
}

const Arena* GetCurrent() {
    const CourseId place = GetCurrentPlace();
    if (place == COURSEID_NONE) return nullptr;
    return &arenas[place - DELFINO_PIER];
}

//Racedata::InitRace, where it reads the menus' course to copy it to the race's scenario: the place stays in the menus' scenario,
//which every next-battle, vote and restart path reads and writes, and the race gets the slot
CourseId SetRaceCourse(Racedata& racedata) {
    const RacedataSettings& menu = racedata.menusScenario.settings;
    const CourseId course = menu.courseId;
    currentPlace = COURSEID_NONE;
    if (!IsBattleMode(menu.gamemode) || !IsArena(course)) return course;

    const Arena& arena = arenas[course - DELFINO_PIER];
    if (!HasFile(arena)) return IsNewPlace(course) ? arena.slot : course; //not in the pack: the game's arena of that place, or of the slot

    currentPlace = course;
    //the stage select and the online vote set this too; a random, in-order or next battle only gets here
    CupsConfig::sInstance->SetWinning(static_cast<PulsarId>(course), 0);
    return arena.slot;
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
- In Order (SetBattleArenas, from BattleStageSelect::LoadNextPage): the arena picked, then the rest of its cup and the next cups', round
  the 4 cups. The game's (805e38fc) does the same round its 2, where 10 places are all of them.
- Random (RandomizeBattleArenas, from the battle settings): 10 different places of the 20 in a random order. The game's (805e3858) shuffles
  its 10.
The battles read the list round by round, from the start again after 10 (808606d0).
*/
static void SetBattleArenas(SectionParams& params, u32 firstPlace) {
    u32 cup = 0;
    u32 idx = 0;
    bool found = false;
    for (u32 c = 0; c < cupCount && !found; ++c) {
        for (u32 i = 0; i < arenasPerCup; ++i) {
            if (cupPlaces[c][i] != firstPlace) continue;
            cup = c;
            idx = i;
            found = true;
            break;
        }
    }
    for (u32 n = 0; n < 10; ++n) {
        params.battleArenas[n] = static_cast<CourseId>(cupPlaces[cup][idx]);
        if (++idx == arenasPerCup) {
            idx = 0;
            cup = (cup + 1) % cupCount;
        }
    }
}
kmBranch(0x805e38fc, SetBattleArenas);

static void RandomizeBattleArenas(SectionParams& params) {
    u32 places[placeCount];
    for (u32 i = 0; i < placeCount; ++i) places[i] = DELFINO_PIER + i;
    Random random;
    for (u32 n = 0; n < 10; ++n) {
        const u32 pick = n + random.NextLimited(placeCount - n);
        const u32 place = places[pick];
        places[pick] = places[n];
        places[n] = place;
        params.battleArenas[n] = static_cast<CourseId>(place);
    }
}
kmBranch(0x805e3858, RandomizeBattleArenas);

//The game's checks of a course id for one of its 10 arenas, where a place past them has to pass too
kmWrite32(0x80837e1c, 0x2c000034); //Pages::Menu::OnResume, remembering the last arena (SectionParams::lastSelectedArena): cmpwi r0,42 -> 52
kmWrite32(0x8083368c, 0x2c030034); //getTrackBmgId: cmpwi r3,42 -> 52, BMG_BATTLE + id
kmWrite32(0x808336bc, 0x2c030034);
kmWrite32(0x80833740, 0x2c030034); //getArenaBmgId (the cup and stage selects' names): the same
kmWrite32(0x80644130, 0x28000013); //Vote::FillVoteControl, a battle vote's name: cmplwi r0,9 (id - 0x20) -> 19, else it reads "random"
kmWrite32(0x80644354, 0x28000013); //Vote::StartRoulette, the winning arena's name: the same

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
