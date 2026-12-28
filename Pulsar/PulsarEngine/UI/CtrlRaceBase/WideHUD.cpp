#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Layout/ControlGroup.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <UI/CtrlRaceBase/WideHUD.hpp>

/*Wide Screen HUD (2026-12-27), a setting. The native version (WiiCompiled) shows more of the race on a screen wider than 16:9: it makes the game's own two
screen sizes (EGG::Screen's, 4:3 and 16:9) wider. What the game places by fixed numbers stays in the 16:9 middle then: the race HUD, whose parts at the sides
this moves out to the screen's edges, the black curtain of a respawn and of the race's start, and the names over the racers, which go away at the 16:9 edges.
On a console and in Dolphin the sizes are always the game's, and nothing here does anything*/
namespace Pulsar {
namespace UI {

struct EggScreenSize { //EGG::Screen's 4:3 one, then the 16:9 one
    u16 width; //608 and 832
    u16 height;
    float scaleX;
    float scaleY;
};
extern "C" const EggScreenSize eggScreenSizes[2];

static bool IsWide() { return SystemManager::sInstance->isWideScreen == 1; }

float GetScreenWidthFactor() {
    const float factor = IsWide() ? static_cast<float>(eggScreenSizes[1].width) / 832.0f : static_cast<float>(eggScreenSizes[0].width) / 608.0f;
    return factor > 1.0f ? factor : 1.0f;
}

//A part's own place, as its layout has it, from the first time it is moved: the race HUD is set up twice, and the player can make the window wider at any time
struct Place {
    UIControl* control;
    float x;
};
static const u32 maxPlaceCount = 64; //the 4 player HUD has 34 parts
static Place places[maxPlaceCount];
static u32 placeCount = 0;
static float placedFactor = 1.0f;
static float nameEdge = 416.0f; //how far from the middle a name is still shown

static void ResetPlaces() {
    placeCount = 0;
    placedFactor = 1.0f;
}
static RaceLoadHook resetPlacesHook(ResetPlaces);

//how far a part at x goes out: what is at the sides as far as the screen's edge does, what is in the middle not at all. With 3 or 4 players a part can be
//in the middle of a quarter (GO, the drift meter), which goes out half as far
static float GetShift(float x, float factor, bool isQuarters) {
    const float halfWidth = IsWide() ? 416.0f : 304.0f;
    const float edgeShift = halfWidth * (factor - 1.0f);
    const float place = (x < 0.0f ? -x : x) / halfWidth; //1: the edge of the 16:9 or 4:3 screen
    float shift = 0.0f;
    if(place > 0.37f && place < 1.5f) shift = isQuarters && place < 0.67f ? edgeShift / 2.0f : edgeShift; //1.5 and more: kept off the screen
    return x < 0.0f ? -shift : shift;
}

static void PlaceWideHUD() {
    const float screenFactor = GetScreenWidthFactor();
    const Section* section = SectionMgr::sInstance->curSection;
    nameEdge = section->pointerTranslationBoxSize.x * screenFactor;
    const bool isAtEdges = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_WIDEHUD) == WIDEHUD_EDGES;
    const float factor = isAtEdges ? screenFactor : 1.0f;
    const Pages::RaceHUD* page = Pages::RaceHUD::sInstance;
    if(factor == placedFactor || page == nullptr) return;
    if(placeCount == 0) {
        const ControlGroup& group = page->controlGroup;
        for(u32 i = 0; i < group.controlCount && placeCount < maxPlaceCount; ++i) {
            UIControl* control = group.controlArray[i];
            if(control == nullptr) continue;
            const char* name = control->GetClassName();
            if(strcmp(name, "CtrlRaceNameBalloon") == 0 || strcmp(name, "CtrlRaceItemBalloon") == 0) continue; //with the karts
            places[placeCount].control = control;
            places[placeCount].x = control->positionAndscale[0].position.x;
            ++placeCount;
        }
    }
    const bool isQuarters = Racedata::sInstance->racesScenario.localPlayerCount > 2;
    for(u32 i = 0; i < placeCount; ++i) {
        const Place& place = places[i];
        place.control->positionAndscale[0].position.x = place.x + GetShift(place.x, factor, isQuarters);
        place.control->CalcPositions();
    }
    placedFactor = factor;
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
    const float factor = GetScreenWidthFactor();
    PositionAndScale& place = loader->layoutUIControl->positionAndscale[0];
    place.position.x *= factor;
    place.scale.x *= factor;
    loader->layoutUIControl->CalcPositions();
}
kmCall(0x806521b8, LoadCurtain);

}//namespace UI
}//namespace Pulsar
