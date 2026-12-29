#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Layout/ControlGroup.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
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
    bool isWithKart; //the drift meter: up and down it stays with its player's kart
};
static const u32 maxPlaceCount = 64; //the 4 player HUD has 34 parts
static Place places[maxPlaceCount];
static u32 placeCount = 0;
static float placedWidthFactor = 1.0f;
static float placedHeightFactor = 1.0f;
static u32 shiftCount = 0;
static float nameEdge = 416.0f; //how far from the middle a name is still shown

static void ResetPlaces() {
    placeCount = 0;
    placedWidthFactor = 1.0f;
    placedHeightFactor = 1.0f;
}
static RaceLoadHook resetPlacesHook(ResetPlaces);

//how far a part at x or y goes out: what is near an edge as far as the screen's edge does, what is in the middle not at all. Where the screen is split that way,
//a part can be in the middle of a player's own picture (GO, the drift meter), which goes out half as far
static float GetShift(float at, float halfSize, float factor, bool isSplit) {
    const float edgeShift = halfSize * (factor - 1.0f);
    const float place = (at < 0.0f ? -at : at) / halfSize; //1: the edge of the 16:9 or 4:3 screen
    float shift = 0.0f;
    if(place > 0.37f && place < 1.5f) shift = isSplit && place < 0.67f ? edgeShift / 2.0f : edgeShift; //1.5 and more: kept off the screen
    return at < 0.0f ? -shift : shift;
}

static bool IsAtEdges() { return Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_WIDEHUD) == WIDEHUD_EDGES; }

//3 and 4 players are also side by side, 2 only one above the other
float GetHUDShiftX(float x) {
    return IsAtEdges() ? GetShift(x, IsWide() ? 416.0f : 304.0f, GetScreenWidthFactor(), Racedata::sInstance->racesScenario.localPlayerCount > 2) : 0.0f;
}
float GetHUDShiftY(float y) { return IsAtEdges() ? GetShift(y, halfScreenHeight, GetScreenHeightFactor(), Racedata::sInstance->racesScenario.localPlayerCount > 1) : 0.0f; }
u32 GetHUDShiftCount() { return shiftCount; }

static void PlaceWideHUD() {
    const float screenFactor = GetScreenWidthFactor();
    const Section* section = SectionMgr::sInstance->curSection;
    nameEdge = section->pointerTranslationBoxSize.x * screenFactor;
    const bool isAtEdges = IsAtEdges();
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
            Place& place = places[placeCount];
            place.control = control;
            place.x = control->positionAndscale[0].position.x;
            place.y = control->positionAndscale[0].position.y;
            place.isWithKart = strcmp(name, "CtrlRaceBase") == 0 && strcmp(static_cast<LayoutUIControl*>(control)->layout.lytName, "PULDriftMeter") == 0;
            ++placeCount;
        }
    }
    const u32 localPlayerCount = Racedata::sInstance->racesScenario.localPlayerCount;
    for(u32 i = 0; i < placeCount; ++i) {
        const Place& place = places[i];
        float shiftY = GetHUDShiftY(place.y);
        if(place.isWithKart) { //the middle of each picture goes out half as far as the edges, and the kart with it
            const float middleShift = halfScreenHeight * (heightFactor - 1.0f) / 2.0f;
            shiftY = localPlayerCount < 2 ? 0.0f : place.y > -halfScreenHeight / 2.0f ? middleShift : -middleShift;
        }
        Vec3& position = place.control->positionAndscale[0].position;
        position.x = place.x + GetHUDShiftX(place.x);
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
