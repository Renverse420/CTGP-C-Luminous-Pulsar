#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBalloon.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <UI/UI.hpp>

/*Name Tags (2026-12-27), a setting: how many other racers' names a race shows at once, 0 to 12; the players on a split screen share them. The game has 3
(2 for each player on a split screen): that is what the setting starts with, and what a time trial keeps. A Grand Prix never shows any.
From mkw-sp (payload/game/ui/ctrl/CtrlRaceNameBalloon.S). RaceBalloons has room for 3 names in one screen: 3 marks at its start, which say whether a name
has its control, then the 3 controls, then the 3 racers, then the 12 racers' places. The racers get the first of the places' room, up to 12 of them,
the marks 12 bytes behind them, and the places a room of their own, which the word behind the marks points to*/
namespace Pulsar {
namespace UI {

static const u32 maxNames = 12; //maxNameTags

struct Names { //RaceBalloons, as it is used here
    u8 unused_0x0[3];
    u8 screen; //whose it is: the local player's number
    u32 count;
    u8 unused_0x8[0x14 - 0x8];
    s32 racers[maxNames]; //whose name each one shows, -1: nobody's
    bool isTaken[maxNames]; //0x44
    Vec3* places; //0x50, the 12 racers' places on this screen
};
static_assert(sizeof(Names) == 0x54, "the instructions below have these offsets, and RaceBalloons has other things from 0xb0 on");
static_assert(maxNames == maxNameTags, "the names' room and the setting");

static Vec3 racerPlaces[4][maxNames];
static u8 areNamesOff = false;

static u32 GetNameCount(const Pages::RaceHUD* page) {
    const u32 ownCount = page->GetCtrlRaceNameBalloonCount();
    const u32 names = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_SCROLL_NAMES);
    areNamesOff = names == 0;
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    const GameMode mode = scenario.settings.gamemode;
    if(ownCount < 2 || names == 0 || names == gameNameTags || names > maxNames || mode == MODE_TIME_TRIAL || mode == MODE_GHOST_RACE) return ownCount;
    const u32 screens = scenario.localPlayerCount == 0 ? 1 : scenario.localPlayerCount;
    const u32 all = (scenario.playerCount - 1) * screens; //everybody's on every screen
    if(names < screens) return screens; //one for each player
    return names < all ? names : all;
}
kmCall(0x80857bc4, GetNameCount); //RaceHUD::GetCtrlRaceBaseCount
kmCall(0x8085828c, GetNameCount); //RaceHUD::InitCtrlRaceBase: how many are made
kmCall(0x80858340, GetNameCount); //and set up

static void InitNames(Names* names, u8 screen) { //RaceBalloons::Init, whole
    names->screen = screen;
    for(u32 i = 0; i < maxNames; ++i) {
        names->racers[i] = -1;
        names->isTaken[i] = false;
        Vec3& place = racerPlaces[screen & 3][i];
        place.x = 0.0f;
        place.y = 0.0f;
        place.z = 0.0f;
    }
    names->racers[0] = static_cast<s8>(Racedata::sInstance->GetPlayerIdOfLocalPlayer(screen));
    names->places = racerPlaces[screen & 3];
}
kmCall(0x80858268, InitNames);

static void AddName(Names* names) { ++names->count; } //RaceBalloons::AddNameBalloon also keeps the control, which nothing reads
kmCall(0x808582f0, AddName);

static void LoadName(CtrlRaceNameBalloon* name, u8 localPlayerCount, u8 screen, RaceBalloons* balloons) {
    TextBoxChars chars(40); //a Mii's name or a character's
    name->Load(localPlayerCount, screen, balloons);
}
kmCall(0x80858328, LoadName);

//no names: CtrlRaceNameBalloon::OnUpdate hides itself in a Grand Prix. lwz r4, 0xb70(r5), the race's mode
asmFunc GetNamesMode() {
    ASM(
        nofralloc;
    lis r12, areNamesOff@ha;
    lbz r12, areNamesOff@l(r12);
    lwz r4, 0xb70(r5);
    cmpwi r12, 0;
    beqlr;
    li r4, 0;
    blr;
        )
}
kmCall(0x807f071c, GetNamesMode);

//up to 12 instead of 3: cmpwi r4, 12
kmWrite32(0x807f000c, 0x2c04000c); //CtrlRaceNameBalloon::InitSelf
kmWrite32(0x807f08cc, 0x2c04000c); //OnUpdate
kmWrite32(0x807f0af0, 0x2c04000c);
kmWrite32(0x807f12f8, 0x2c04000c); //UpdatePosition

//the marks at 0x44: stbx r0, r3, r4 etc. (all of these functions have kept their return address; r12 is free)
asmFunc MarkR0R3R4() { ASM( nofralloc; add r12, r3, r4; stb r0, 0x44(r12); blr; ) }
kmCall(0x807f0024, MarkR0R3R4);
kmCall(0x807f08e4, MarkR0R3R4);
kmCall(0x807f0b08, MarkR0R3R4);
kmCall(0x807f1310, MarkR0R3R4);
asmFunc MarkR3R6R4() { ASM( nofralloc; add r12, r6, r4; stb r3, 0x44(r12); blr; ) }
kmCall(0x807f0c14, MarkR3R6R4);
asmFunc MarkR26R30R15() { ASM( nofralloc; add r12, r30, r15; stb r26, 0x44(r12); blr; ) }
kmCall(0x807f17f8, MarkR26R30R15);
asmFunc MarkR26R30R4() { ASM( nofralloc; add r12, r30, r4; stb r26, 0x44(r12); blr; ) }
kmCall(0x807f1a60, MarkR26R30R4);
asmFunc MarkR26R30R5() { ASM( nofralloc; add r12, r30, r5; stb r26, 0x44(r12); blr; ) }
kmCall(0x807f1b3c, MarkR26R30R5);
kmWrite32(0x807f0bf4, 0x88030044); //lbz r0, 0x44(r3)
kmWrite32(0x807f13c0, 0x98830044); //stb r4, 0x44(r3)
kmWrite32(0x807f1414, 0x98a30044); //stb r5, 0x44(r3)
kmWrite32(0x807f1494, 0x98a30044);

//the places behind the pointer at 0x50: add rX, <the names>, r0, whose places the game then reads and writes from 0x20(rX) on
asmFunc GetPlaceR6() { ASM( nofralloc; lwz r6, 0x50(r4); add r6, r6, r0; addi r6, r6, -0x20; blr; ) }
kmCall(0x807f1128, GetPlaceR6);
asmFunc GetPlaceR16() { ASM( nofralloc; lwz r16, 0x50(r30); add r16, r16, r0; addi r16, r16, -0x20; blr; ) }
kmCall(0x807f1758, GetPlaceR16);
asmFunc GetPlaceR4() { ASM( nofralloc; lwz r4, 0x50(r30); add r4, r4, r0; addi r4, r4, -0x20; blr; ) }
kmCall(0x807f1ad8, GetPlaceR4);

}//namespace UI
}//namespace Pulsar
