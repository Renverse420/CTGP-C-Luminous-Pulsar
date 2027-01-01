#include <Permanent.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Layout/ControlGroup.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <UI/CtrlRaceBase/Speedometer.hpp>
#include <UI/CtrlRaceBase/WideHUD.hpp>

/*HUD Position (2026-12-27), a setting. The native version (WiiCompiled) shows more of the race on a screen that isn't 16:9. On a wider one it makes the game's own
two screen sizes (EGG::Screen's, 4:3 and 16:9) wider; on a taller one, such as 16:10 and a MacBook's (2026-12-29), it draws everything smaller from top to bottom
(EGG::Screen's global scale), so there is more above and below. What the game places by fixed numbers stays in the 16:9 middle then: the race HUD, whose parts at
the sides or at the top and bottom this moves out to the screen's edges, the black curtain of a respawn and of the race's start, and the names over the racers,
which go away at the 16:9 edges on the left and right.
On a console and in Dolphin the sizes and the scale are always the game's, and nothing here does anything*/
namespace Pulsar {
namespace UI {

struct EggScreenSize { //EGG::Screen's 4:3 one, then the 16:9 one
    u16 width; //608 and 832
    u16 height;
    float scaleX;
    float scaleY;
};
extern "C" const EggScreenSize eggScreenSizes[2];
extern "C" const float eggScreenGlobalScale[2]; //x and y, 1 each; the native version writes y
static const float halfScreenHeight = 228.0f;

static bool IsWide() { return SystemManager::sInstance->isWideScreen == 1; }

float GetScreenWidthFactor() {
    const float factor = IsWide() ? static_cast<float>(eggScreenSizes[1].width) / 832.0f : static_cast<float>(eggScreenSizes[0].width) / 608.0f;
    return factor > 1.0f ? factor : 1.0f;
}

float GetScreenHeightFactor() { return eggScreenGlobalScale[1] > 1.0f ? eggScreenGlobalScale[1] : 1.0f; }

//A part's own place, as its layout has it, from the first time it is moved: the race HUD is set up twice, and the player can change the window's shape at any time
struct Place {
    UIControl* control;
    float x;
    float y;
    float shownX; //where it is seen, which says how it goes out: its own place, but for Classic Left (its layout has it on the right, and the speedometer mirrors what is
    float shownY; //in it) and the times to the ghosts (controls of their own in one that is at 0, 0)
    HUDPart part;
    bool isWithKart; //the drift meter: up and down it stays with its player's kart
};
static const u32 maxPlaceCount = 64; //the 4 player HUD has 34 parts
struct Places {
    Place all[maxPlaceCount];
};
static Permanent<Places> places;
static u32 placeCount = 0;
static float placedWidthFactor = 1.0f;
static float placedHeightFactor = 1.0f;
static u32 shiftCount = 0;
static float nameEdge = 832.0f; //the width in which names are shown: the game takes the section's pointerTranslationBoxSize

static void ResetPlaces() {
    placeCount = 0;
    placedWidthFactor = 1.0f;
    placedHeightFactor = 1.0f;
}
static RaceLoadHook resetPlacesHook(ResetPlaces);

//The game keeps its parts away from the edges, which old televisions cut off: with one player about 52 at the sides, 34 at the top and 24 at the bottom. At the
//edges of a screen that isn't 16:9 they go this much closer to them (2026-12-29, the user, with a photo of a race on a MacBook: "you can definitely move it more
//towards the edges"), so that about 20 are left on every side, clear of round corners and of the frame counter in the top right one. 2 players have a little less room, 3 and 4 less than that already, and so has a 4:3
//screen at its sides
enum HUDEdge {
    HUDEDGE_SIDE,
    HUDEDGE_TOP,
    HUDEDGE_BOTTOM,
    HUDEDGE_COUNT
};
static const float closers[HUDPART_COUNT][HUDEDGE_COUNT] = {
    { 32.0f, 14.0f, 8.0f },
    { 14.0f, 14.0f, 8.0f }, //a wide track's map leaves 30 at the side
    { 0.0f, 0.0f, 0.0f }, //close to the bottom already
    { 32.0f, 0.0f, 8.0f },
    { 20.0f, 14.0f, 8.0f }, //leaves 39 at the side
    { 16.0f, 14.0f, 8.0f }, //with three digits its blue number ends 22 from the side
    { 20.0f, 14.0f, 8.0f }, //its number is centered over km/h: 54 with 5 characters, less with 7
    { 0.0f, 0.0f, 0.0f }, //in the corner already
    { 0.0f, 14.0f, 8.0f },
    { 32.0f, 14.0f, 0.0f },
    { 0.0f, 14.0f, 0.0f } //its middle stays over the speedometer's
};
static const float closers2P[HUDEDGE_COUNT] = { 22.0f, 14.0f, 6.0f }; //at most

//all of it from a screen that is 5% wider or taller than 16:9 on, less before that: a window a few pixels off doesn't make the HUD jump
static float GetCloser(HUDEdge edge, HUDPart part) {
    const u32 localPlayerCount = Racedata::sInstance->racesScenario.localPlayerCount; //0 in a replay
    if(localPlayerCount > 2 || (localPlayerCount == 2 && part == HUDPART_MAP)) return 0.0f; //2 players' map leaves only 16
    float closer = closers[part][edge];
    if(localPlayerCount == 2 && closer > closers2P[edge]) closer = closers2P[edge];
    const float share = (GetScreenWidthFactor() + GetScreenHeightFactor() - 2.0f) * 20.0f;
    return share < 1.0f ? closer * share : closer;
}

//how far a part at x or y goes out: what is near an edge as far as the screen's edge does and closer to it, what is in the middle not at all. Where the screen is
//split that way, a part can be in the middle of a player's own picture (GO, the drift meter), which goes out half as far
static float GetShift(float at, float halfSize, float factor, bool isSplit, float closer) {
    const float edgeShift = halfSize * (factor - 1.0f);
    const float place = (at < 0.0f ? -at : at) / halfSize; //1: the edge of the 16:9 or 4:3 screen
    float shift = 0.0f;
    if(place > 0.37f && place < 1.5f) shift = isSplit && place < 0.67f ? edgeShift / 2.0f : edgeShift + closer; //1.5 and more: kept off the screen
    return at < 0.0f ? -shift : shift;
}

bool IsHUDAtEdges() { return Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_WIDEHUD) == WIDEHUD_EDGES; }

static bool IsMoved() { return (GetScreenWidthFactor() != 1.0f || GetScreenHeightFactor() != 1.0f) && IsHUDAtEdges(); }

//3 and 4 players are also side by side, 2 only one above the other
float GetHUDShiftX(float x, HUDPart part) {
    if(!IsMoved()) return 0.0f;
    return GetShift(x, IsWide() ? 416.0f : 304.0f, GetScreenWidthFactor(), Racedata::sInstance->racesScenario.localPlayerCount > 2,
        IsWide() ? GetCloser(HUDEDGE_SIDE, part) : 0.0f);
}
float GetHUDShiftY(float y, HUDPart part) {
    if(!IsMoved()) return 0.0f;
    return GetShift(y, halfScreenHeight, GetScreenHeightFactor(), Racedata::sInstance->racesScenario.localPlayerCount > 1,
        GetCloser(y < 0.0f ? HUDEDGE_BOTTOM : HUDEDGE_TOP, part));
}
u32 GetHUDShiftCount() { return shiftCount; }

//by its class and its layout
static HUDPart FindHUDPart(const UIControl& control, const char* className, const char* layoutName, const Pages::RaceHUD& page) {
    if(strncmp(className, "CtrlRace2DMap", 13) == 0) return HUDPART_MAP;
    const bool isInput = strncmp(layoutName, "PULInputViewer", 14) == 0;
    if(isInput) return IsPulsarLeftSpeedometerShown() ? HUDPART_INPUT_OVER_SPEEDO : HUDPART_INPUT;
    if(strcmp(className, "CtrlRaceRankNum") == 0) return IsPulsarLeftSpeedometerShown() ? HUDPART_RANK_OVER_SPEEDO : HUDPART_GAME;
    if(strcmp(className, "CtrlRaceBattleTotalPoint") == 0) return HUDPART_BATTLE_TOTAL;
    if(strcmp(layoutName, "live_message") == 0) return HUDPART_MESSAGE;
    if(strcmp(layoutName, "digital_font_number") == 0) return HUDPART_LIVE_GAP;
    if(strcmp(layoutName, "speedometer_layout") == 0) return HUDPART_SPEEDO_KAZUKI;
    if(strcmp(layoutName, "PULSpeedo2") == 0 || strcmp(layoutName, "PULSpeedo4") == 0) return HUDPART_SPEEDO_PULSAR;
    if(strcmp(layoutName, "PULSpeedo") == 0) {
        //Classic Left stands beside the race position, and goes with it, where there is one
        const ControlGroup& group = page.controlGroup;
        for(u32 i = 0; i < group.controlCount && IsClassicLeftSpeedometerShown(); ++i) {
            if(group.controlArray[i] != nullptr && strcmp(group.controlArray[i]->GetClassName(), "CtrlRaceRankNum") == 0) return HUDPART_GAME;
        }
        return HUDPART_SPEEDO_CLASSIC;
    }
    return HUDPART_GAME;
}

static void PlaceWideHUD() {
    const float screenFactor = GetScreenWidthFactor();
    nameEdge = (IsWide() ? 832.0f : 608.0f) * screenFactor;
    const bool isAtEdges = IsHUDAtEdges();
    const float widthFactor = isAtEdges ? screenFactor : 1.0f;
    const float heightFactor = isAtEdges ? GetScreenHeightFactor() : 1.0f;
    const Pages::RaceHUD* page = Pages::RaceHUD::sInstance;
    if((widthFactor == placedWidthFactor && heightFactor == placedHeightFactor) || page == nullptr) return;
    if(placeCount == 0) {
        const ControlGroup& group = page->controlGroup;
        for(u32 i = 0; i < group.controlCount && placeCount < maxPlaceCount; ++i) {
            UIControl* control = group.controlArray[i];
            if(control == nullptr) continue;
            const char* name = control->GetClassName();
            if(strcmp(name, "CtrlRaceNameBalloon") == 0 || strcmp(name, "CtrlRaceItemBalloon") == 0) continue; //with the karts
            if(strcmp(name, "CtrlRaceTeamTotal") == 0 || strcmp(name, "CtrlRaceTeamDash") == 0) continue; //one row, which places itself (ExtendedTeamTotals.cpp)
            if(strcmp(name, "CtrlRaceRoomMessage") == 0) continue; //goes with the item box (RoomMessages.cpp)
            Place& place = places->all[placeCount];
            place.control = control;
            place.x = control->positionAndscale[0].position.x;
            place.y = control->positionAndscale[0].position.y;
            const char* layoutName = strncmp(name, "CtrlRace", 8) == 0 ? static_cast<LayoutUIControl*>(control)->layout.lytName : ""; //only these are sure to have one
            place.part = FindHUDPart(*control, name, layoutName, *page);
            place.isWithKart = strcmp(layoutName, "PULDriftMeter") == 0;
            place.shownX = strcmp(layoutName, "PULSpeedo") == 0 && IsClassicLeftSpeedometerShown() ? -place.x : place.x;
            place.shownY = place.y;
            if(strcmp(name, "MultiGhostDiff") == 0 && control->childrenGroup.controlCount != 0 && control->childrenGroup.controlArray[0] != nullptr) {
                const Vec3& first = control->childrenGroup.controlArray[0]->positionAndscale[0].position;
                place.shownX = first.x;
                place.shownY = first.y;
            }
            ++placeCount;
        }
    }
    const u32 localPlayerCount = Racedata::sInstance->racesScenario.localPlayerCount;
    for(u32 i = 0; i < placeCount; ++i) {
        const Place& place = places->all[i];
        float shiftY = GetHUDShiftY(place.shownY, place.part);
        if(place.isWithKart) { //the middle of each picture goes out half as far as the edges, and the kart with it
            const float middleShift = halfScreenHeight * (heightFactor - 1.0f) / 2.0f;
            shiftY = localPlayerCount < 2 ? 0.0f : place.y > -halfScreenHeight / 2.0f ? middleShift : -middleShift;
        }
        Vec3& position = place.control->positionAndscale[0].position;
        position.x = place.x + GetHUDShiftX(place.shownX, place.part);
        position.y = place.y + shiftY;
        place.control->CalcPositions();
    }
    placedWidthFactor = widthFactor;
    placedHeightFactor = heightFactor;
    ++shiftCount;
}
static RaceFrameHook placeWideHUDHook(PlaceWideHUD);

//RaceBalloons::CalcNames asks three times whether a name is on the screen: lfs f0, 0x3f0(r3), the section's width of it. r12 is free there
asmFunc GetNameEdge() {
    ASM(
        nofralloc;
    lis r12, nameEdge@ha;
    lfs f0, nameEdge@l(r12);
    blr;
        )
}
kmCall(0x807f17dc, GetNameEdge);
kmCall(0x807f1848, GetNameEdge);
kmCall(0x807f1b28, GetNameEdge);

//Pages::Wipe::OnInit, for each player's curtain
static void LoadCurtain(ControlLoader* loader, const char* folder, const char* ctr, const char* variant, const char** anims) {
    loader->Load(folder, ctr, variant, anims);
    const float widthFactor = GetScreenWidthFactor();
    const float heightFactor = GetScreenHeightFactor();
    PositionAndScale& place = loader->layoutUIControl->positionAndscale[0];
    place.position.x *= widthFactor;
    place.scale.x *= widthFactor;
    place.position.y *= heightFactor;
    place.scale.z *= heightFactor;
    loader->layoutUIControl->CalcPositions();
}
kmCall(0x806521b8, LoadCurtain);

}//namespace UI
}//namespace Pulsar
