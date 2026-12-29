#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceRankNum.hpp>
#include <MarioKartWii/UI/Layout/ControlGroup.hpp>
#include <UI/CtrlRaceBase/Speedometer.hpp>
#include <UI/CtrlRaceBase/InputDisplay.hpp>
#include <Settings/Settings.hpp>

namespace Pulsar {
namespace UI {
//how many speedometers the race HUD has: the local player's, a watched ghost's or a spectator's view; none with 2 or more local players
static u32 GetSpeedoCount() {
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    if (scenario.localPlayerCount > 1) return 0;
    u32 localPlayerCount = scenario.localPlayerCount;
    const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
    if(sectionId >= SECTION_WATCH_GHOST_FROM_CHANNEL && sectionId <= SECTION_WATCH_GHOST_FROM_MENU) localPlayerCount += 1;
    if(localPlayerCount == 0 && (scenario.settings.gametype & GAMETYPE_ONLINE_SPECTATOR)) localPlayerCount = 1;
    return localPlayerCount;
}
//the Speedometer setting: a RaceSettingSOM
static u8 GetSpeedoSetting() {
    return Settings::Params::GetValidScrollerValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_SCROLL_SPEEDOMETER - Settings::Params::maxRadioCount,
        Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_SCROLL_SPEEDOMETER));
}
bool IsSPSpeedometerShown() {
    return GetSpeedoCount() == 1 && GetSpeedoSetting() == RACESETTING_SOM_SP;
}
bool IsClassicLeftSpeedometerShown() { return GetSpeedoCount() == 1 && GetSpeedoSetting() == RACESETTING_SOM_CLASSIC_LEFT; }
bool IsPulsarLeftSpeedometerShown() { return GetSpeedoCount() == 1 && GetSpeedoSetting() == RACESETTING_SOM_LEFT; }
u32 CtrlRaceSpeedo::Count() {
    const u32 count = GetSpeedoCount();
    return count == 1 && GetSpeedoSetting() == RACESETTING_SOM_KAZUKI ? 0 : count; //Kazuki's is CtrlRaceSpeedoKazuki (end of this file)
}
void CtrlRaceSpeedo::Create(Page& page, u32 index, u32 count) {
    const u8 setting = GetSpeedoSetting();
    u8 speedoType = (count == 3) ? 4 : count;
    for(int i = 0; i < count; ++i) {
        CtrlRaceSpeedo* som = new(CtrlRaceSpeedo);
        page.AddControl(index + i, *som, 0);
        char variant[0x20];
        int pos = i;
        if(count == 1 && setting == RACESETTING_SOM_CLASSIC_RIGHT) {
            pos = 1;
            snprintf(variant, 0x20, "Speedo_%1d_%1d", 1, 0);
        } else if(count == 1 && setting == RACESETTING_SOM_LEFT) {
            pos = 1;
            snprintf(variant, 0x20, "Speedo2_%1d_%1d", 1, 0);
        } else if(count == 1 && setting == RACESETTING_SOM_RIGHT) {
            pos = 1; 
            snprintf(variant, 0x20, "Speedo4_%1d_%1d", 4, 3);
        } else if(count == 1 && setting == RACESETTING_SOM_SP) {
            pos = 1;
            snprintf(variant, 0x20, "SpeedoSP_%1d_%1d", 1, 0); //PULSpeedoSP.brctr, on mkw-sp's line under the timer
        } else if(count == 1 && setting == RACESETTING_SOM_DISABLED){
            snprintf(variant, 0x20, "Speedo3_%1d_%1d", 4, 2);
        } else { //also the left classic speedometer, which Init mirrors
            pos = 1;
            snprintf(variant, 0x20, "Speedo_%1d_%1d", 1, 0);
        }
        som->Load(variant, i);
    }
}
static CustomCtrlBuilder SOM(CtrlRaceSpeedo::Count, CtrlRaceSpeedo::Create);

void CtrlRaceSpeedo::Load(const char* variant, u8 id) {
    this->hudSlotId = id;
    this->somLayout = SOM_LAYOUT_SLOTS;
    for(int i = 0; i < SP_MOVED_COUNT; ++i) this->hasSPBaseY[i] = false;
    ControlLoader loader(this);
    const char* anims[] ={
        "Hundreds", "Hundreds", nullptr,
        "Tens", "Tens", nullptr,
        "Units", "Units", nullptr,
        "Dot", "Dot",nullptr,
        "Tenths", "Tenths", nullptr,
        "Hundredths", "Hundredths", nullptr,
        "Thousandths", "Thousandths", nullptr,
        nullptr
    };
    const u8 setting = GetSpeedoSetting();
    if(id == 0 && setting == RACESETTING_SOM_CLASSIC_RIGHT) {
        loader.Load(UI::raceFolder, "PULSpeedo", variant, anims);
        this->somLayout = SOM_LAYOUT_CLASSIC; //set up in Init
    } else if(id == 0 && setting == RACESETTING_SOM_CLASSIC_LEFT) {
        loader.Load(UI::raceFolder, "PULSpeedo", variant, anims);
        this->somLayout = SOM_LAYOUT_CLASSIC_LEFT; //the classic speedometer, mirrored in Init
        const nw4r::lyt::Pane* kmh = this->layout.GetPaneByName("kmh");
        this->layoutKmhX = kmh != nullptr ? kmh->trans.x : 0.0f;
    } else if(id == 0 && setting == RACESETTING_SOM_LEFT) {
        loader.Load(UI::raceFolder, "PULSpeedo2", variant, anims);
        this->somLayout = SOM_LAYOUT_LEFT; //set up in Init
    } else if(id == 0 && setting == RACESETTING_SOM_RIGHT) {
        loader.Load(UI::raceFolder, "PULSpeedo4", variant, anims);
        this->somLayout = SOM_LAYOUT_RIGHT; //set up in Init
    } else if(id == 0 && setting == RACESETTING_SOM_SP) {
        loader.Load(UI::raceFolder, "PULSpeedoSP", variant, anims); //the right speedometer's layout with mkw-sp's SPEED label in km/h's pane
        this->somLayout = SOM_LAYOUT_SP; //set up in Init
    } else if (id == 0 && setting == RACESETTING_SOM_DISABLED) {
        loader.Load(UI::raceFolder, "PULSpeedo3", variant, anims);
    } else {
      loader.Load(UI::raceFolder, "PULSpeedo", variant, anims);
      this->somLayout = SOM_LAYOUT_CLASSIC; //same layout as the classic speedometer, set up in Init
    }
    this->Animate();
    return;
}

//frames of the digit animations: 0-9 are the digits
static const u32 BLANK_FRAME = 10;
static const u32 DOT_FRAME = 11;

//space between the edge of the screen and the readout, in screen units
static const float SOM_LEFT_MARGIN = 8.0f;
static const float SOM_RIGHT_MARGIN = 8.0f;
//space between the race position ("1st") and the left classic speedometer, in screen units
static const float SOM_RANK_GAP = 8.0f;
//transparent columns in the textures, used to line up what is actually drawn:
//every digit (som_d_number_3d_*, 64 wide) ends at column 53, they start at column 7 except the 1 (30) and the 3 (11)
static const float DIGIT_TEX_WIDTH = 64.0f;
static const float DIGIT_INK_LEFT = 7.0f;
static const float DIGIT_INK_RIGHT = 53.0f;
static const u8 digitInkLeft[10] = { 7, 30, 7, 11, 7, 7, 7, 7, 7, 7 };
//the dot (som_d_number_3d_coron, 64 wide) starts at column 23 and ends at column 45
static const float DOT_INK_LEFT = 23.0f;
static const float DOT_INK_RIGHT = 45.0f;
//km/h (speed.tpl, 125 wide) spans columns 4 to 121
static const float KMH_TEX_WIDTH = 125.0f;
static const float KMH_INK_LEFT = 4.0f;
static const float KMH_INK_RIGHT = 121.0f;

//PULSpeedo2 (left) and PULSpeedo4 (right) both lay out "km/h 123.45" from a fixed point; instead, both show "123.45 km/h" with the
//number's characters touching and km/h one space after it: the left one centered under the input display, the right one at the
//mirrored spot on the other side of the screen, and each against the edge of the screen on its side when there is no input display

//finds the digit and km/h panes, and spaces the characters so that what is drawn of them touches, with no space between them
//instead of the spacing of the layout's slots: every digit takes the width of the widest ones so the readout doesn't jitter as the
//digits change (the 1 and the 3 keep their own spot in it), and the dot touches its neighbours
bool CtrlRaceSpeedo::InitCharLayout() {
    char name[8];
    for(int i = 0; i < 7; ++i) {
        snprintf(name, 8, "speed%d", i);
        this->digitPanes[i] = this->layout.GetPaneByName(name);
        if(this->digitPanes[i] == nullptr) return false;
    }
    this->kmhPane = this->layout.GetPaneByName("kmh");
    if(this->kmhPane == nullptr) return false;

    this->digitTexel = this->digitPanes[0]->size.x * this->digitPanes[0]->scale.x / DIGIT_TEX_WIDTH;
    this->digitAdvance = (DIGIT_INK_RIGHT - DIGIT_INK_LEFT) * this->digitTexel;
    this->dotLeadAdvance = (DIGIT_INK_RIGHT - DOT_INK_LEFT) * this->digitTexel;
    this->dotTrailAdvance = (DOT_INK_RIGHT - DIGIT_INK_LEFT) * this->digitTexel;
    return true;
}

//converts an x on the screen (centered, 608 wide in 4:3 and 832 in 16:9) to the coordinates the digit panes are placed in
float CtrlRaceSpeedo::ScreenToDigitX(float screenX) const {
    //the control is drawn at the position and scale of its brctr variant (4:3 or 16:9 set)
    const PositionAndScale& placement = this->positionAndscale[1];
    float x = (screenX - placement.position.x) / (placement.scale.x > 0.0f ? placement.scale.x : 1.0f);

    //then come the panes between the root pane and the digits; CtrlRaceBase takes race_null over (this->pane) and moves it itself to
    //slide the HUD in and out, always keeping its x at 0, so the position the brlyt gives it never applies, only its scale
    const nw4r::lyt::Pane* parents[8];
    u32 depth = 0;
    for(const nw4r::lyt::Pane* p = this->digitPanes[0]->parent; p != nullptr && p->parent != nullptr && depth < 8; p = p->parent) parents[depth++] = p;
    while(depth > 0) {
        const nw4r::lyt::Pane* p = parents[--depth];
        if(p != this->pane) x -= p->trans.x;
        if(p->scale.x != 0.0f) x /= p->scale.x;
    }
    return x;
}

//characters showing a speed given in thousandths, left to right, as animation frames; returns how many (7 at most)
static u32 GetSpeedChars(u32 speedValue, u32 decimals, u32* chars) {
    u32 count = 0;
    if (speedValue >= 100000) chars[count++] = speedValue % 1000000 / 100000;
    if (speedValue >= 10000) chars[count++] = speedValue % 100000 / 10000;
    chars[count++] = speedValue % 10000 / 1000;
    if (decimals > 0) {
        chars[count++] = DOT_FRAME;
        chars[count++] = speedValue % 1000 / 100;
        if (decimals > 1) chars[count++] = speedValue % 100 / 10;
        if (decimals > 2) chars[count++] = speedValue % 10;
    }
    return count;
}

//centers of the characters relative to the first one, with the readout's spacing
void CtrlRaceSpeedo::GetCharOffsets(const u32* chars, u32 count, float* offsets) const {
    offsets[0] = 0.0f;
    for(u32 i = 1; i < count; ++i) {
        if(chars[i] == DOT_FRAME) offsets[i] = offsets[i - 1] + this->dotLeadAdvance;
        else if(chars[i - 1] == DOT_FRAME) offsets[i] = offsets[i - 1] + this->dotTrailAdvance;
        else offsets[i] = offsets[i - 1] + this->digitAdvance;
    }
}

//"123.45 km/h": km/h one space after the number, a space being as wide as the dot
void CtrlRaceSpeedo::InitKmhSpacing() {
    const float space = (DOT_INK_RIGHT - DOT_INK_LEFT) * this->digitTexel;
    const float kmhTexel = this->kmhPane->size.x * this->kmhPane->scale.x / KMH_TEX_WIDTH;
    this->kmhOffset = space + (KMH_TEX_WIDTH / 2.0f - KMH_INK_LEFT) * kmhTexel;
    this->kmhTail = this->kmhOffset + (KMH_INK_RIGHT - KMH_TEX_WIDTH / 2.0f) * kmhTexel;
}

//width of "123.45 km/h" from the left edge of the first digit's glyph to the right edge of km/h
float CtrlRaceSpeedo::GetReadoutWidth(const u32* chars, u32 count) const {
    float offsets[7];
    this->GetCharOffsets(chars, count, offsets);
    return offsets[count - 1] + (DIGIT_INK_RIGHT - digitInkLeft[chars[0]]) * this->digitTexel + this->kmhTail;
}

//classic speedometer (PULSpeedo): km/h stays where the layout puts it, under the number, and the number is centered over it
void CtrlRaceSpeedo::SetupClassicSpeedo() {
    if(!this->InitCharLayout()) this->somLayout = SOM_LAYOUT_SLOTS;
}

//what is drawn, from the left edge of the first glyph to the right edge of the last one, is centered on km/h whatever the number's
//length; km/h's glyphs are centered in its texture
void CtrlRaceSpeedo::PlaceClassicSpeedo(const u32* chars, u32 count) {
    float offsets[7];
    this->GetCharOffsets(chars, count, offsets);
    const float glyphLeft = (digitInkLeft[chars[0]] - DIGIT_TEX_WIDTH / 2.0f) * this->digitTexel; //the 1 and the 3 start further right
    const float glyphRight = offsets[count - 1] + (DIGIT_INK_RIGHT - DIGIT_TEX_WIDTH / 2.0f) * this->digitTexel; //the last character is a digit
    const float start = this->kmhPane->trans.x - (glyphLeft + glyphRight) / 2.0f;
    for(u32 i = 0; i < count; ++i) this->digitPanes[i]->trans.x = start + offsets[i];
}

//right edge of the first player's race position ("1st") on the screen (centered, 608 wide in 4:3 and 832 in 16:9): its control
//(CtrlRaceRankNum, game_image/ctrl/position.brctr) is in the speedometer's group, already loaded when the speedometer is initialized;
//false when the HUD has none (time trials)
static bool GetRankRightEdge(const UIControl& speedo, float& right) {
    const ControlGroup* group = speedo.parentGroup;
    if(group == nullptr || group->controlArray == nullptr) return false;
    for(u32 i = 0; i < group->controlCount; ++i) {
        const UIControl* control = group->controlArray[i];
        if(control == nullptr || strcmp(control->GetClassName(), "CtrlRaceRankNum") != 0) continue;
        const CtrlRaceRankNum* rank = static_cast<const CtrlRaceRankNum*>(control);
        if(rank->hudSlotId != 0) continue;
        const nw4r::lyt::Pane* pane = rank->layout.GetPaneByName("position");
        if(pane == nullptr) return false;

        //its box in its parent's coordinates (origin % 3: 0 left, 1 center, 2 right), up through the panes under the root pane (race_null's
        //x is always 0: CtrlRaceBase moves it itself), then the control's placement from its brctr variant, as the input display's span
        const float width = pane->size.x * pane->scale.x;
        float l = pane->trans.x - width * static_cast<float>(pane->origin % 3) / 2.0f;
        float r = l + width;
        for(const nw4r::lyt::Pane* p = pane->parent; p != nullptr && p->parent != nullptr; p = p->parent) {
            const float x = strcmp(p->name, "race_null") == 0 ? 0.0f : p->trans.x;
            l = x + l * p->scale.x;
            r = x + r * p->scale.x;
        }
        const PositionAndScale& placement = rank->positionAndscale[1];
        l = placement.position.x + l * placement.scale.x;
        r = placement.position.x + r * placement.scale.x;
        right = l > r ? l : r;
        return true;
    }
    return false;
}

//left classic speedometer: the classic one mirrored to the left side of the screen. That corner has the race position in races (time
//trials have none): there the readout moves right of it (PlaceClassicLeftSpeedo)
void CtrlRaceSpeedo::SetupClassicLeftSpeedo() {
    if(!this->InitCharLayout()) {
        this->somLayout = SOM_LAYOUT_SLOTS;
        return;
    }
    //km/h mirrored across the middle of the screen (screen x 0); then the number is centered over it every frame as on the classic one.
    //From km/h's x in the brlyt, never the pane's: the race HUD runs Init twice, and the pane has been mirrored by the second run
    this->mirroredKmhX = 2.0f * this->ScreenToDigitX(0.0f) - this->layoutKmhX;
    this->kmhPane->trans.x = this->mirroredKmhX; //without a race position (time trials) PlaceClassicSpeedo only reads it
    float rankRight;
    if(!GetRankRightEdge(*this, rankRight)) {
        this->somLayout = SOM_LAYOUT_CLASSIC;
        return;
    }
    this->rankEdgeX = this->ScreenToDigitX(rankRight + SOM_RANK_GAP);
    const float kmhTexel = this->kmhPane->size.x * this->kmhPane->scale.x / KMH_TEX_WIDTH;
    this->kmhHalfWidth = (KMH_INK_RIGHT - KMH_INK_LEFT) / 2.0f * kmhTexel; //km/h's glyphs are centered in its texture
}

//km/h where the mirror puts it, unless the readout would then reach over the race position: then right of it. Kept clear for the widest
//number the decimals show (3 digits before the dot), so the readout doesn't move with the speed
void CtrlRaceSpeedo::PlaceClassicLeftSpeedo(const u32* chars, u32 count, u32 decimals) {
    u32 widest[7];
    const u32 widestCount = GetSpeedChars(888888, decimals, widest);
    float offsets[7];
    this->GetCharOffsets(widest, widestCount, offsets);
    const float numberHalfWidth = (offsets[widestCount - 1] + (DIGIT_INK_RIGHT - digitInkLeft[8]) * this->digitTexel) / 2.0f;
    const float halfWidth = numberHalfWidth > this->kmhHalfWidth ? numberHalfWidth : this->kmhHalfWidth;
    float kmhX = this->mirroredKmhX;
    if(kmhX - halfWidth < this->rankEdgeX) kmhX = this->rankEdgeX + halfWidth;
    this->kmhPane->trans.x = kmhX;
    this->PlaceClassicSpeedo(chars, count);
}

//middle of the first player's input display on the screen; false when the race HUD has none. The HUD creates all its controls
//before initializing them, so the input display is already loaded when a speedometer is initialized
static bool GetInputDisplayCenter(float& center) {
    const CtrlRaceInputViewer* inputDisplay = CtrlRaceInputViewer::GetFirstPlayerViewer();
    float left, right;
    if(inputDisplay == nullptr || !inputDisplay->GetScreenSpan(left, right)) return false;
    center = (left + right) / 2.0f;
    return true;
}

//left speedometer: centered under the input display, against the left edge of the screen when there is none
void CtrlRaceSpeedo::SetupLeftSpeedo() {
    if(!this->InitCharLayout()) {
        this->somLayout = SOM_LAYOUT_SLOTS;
        return;
    }
    this->InitKmhSpacing();
    const float screenHalfWidth = SystemManager::sInstance->isWideScreen == 1 ? 416.0f : 304.0f; //same test ControlLoader uses to pick the brctr set
    this->edgeX = this->ScreenToDigitX(-screenHalfWidth + SOM_LEFT_MARGIN);
    float center;
    this->centerOnInputDisplay = GetInputDisplayCenter(center);
    if(this->centerOnInputDisplay) this->centerX = this->ScreenToDigitX(center);
}

//refChars: the readout at the kart's usual top speed, which is the one centered; the readout's left edge then holds still as the
//speed changes, and it only gets longer or shorter on the right when the speed gains or loses a digit
void CtrlRaceSpeedo::PlaceLeftSpeedo(const u32* chars, u32 count, const u32* refChars, u32 refCount) {
    float glyphLeft = this->edgeX;
    if(this->centerOnInputDisplay) {
        const float centered = this->centerX - this->GetReadoutWidth(refChars, refCount) / 2.0f;
        if(centered > glyphLeft) glyphLeft = centered; //never closer to the edge of the screen than the margin
    }
    float offsets[7];
    this->GetCharOffsets(chars, count, offsets);
    //the 1 and the 3 are drawn further right in their texture than the other digits, so they move left by the difference
    const float start = glyphLeft + (DIGIT_TEX_WIDTH / 2.0f - digitInkLeft[chars[0]]) * this->digitTexel;
    for(u32 i = 0; i < count; ++i) this->digitPanes[i]->trans.x = start + offsets[i];
    this->kmhPane->trans.x = start + offsets[count - 1] + (DIGIT_INK_RIGHT - DIGIT_TEX_WIDTH / 2.0f) * this->digitTexel + this->kmhOffset;
}

//right speedometer, the left one mirrored: centered on the input display's spot mirrored to the right side of the screen, against
//the right edge of the screen when there is no input display
void CtrlRaceSpeedo::SetupRightSpeedo() {
    if(!this->InitCharLayout()) {
        this->somLayout = SOM_LAYOUT_SLOTS;
        return;
    }
    this->InitKmhSpacing();
    const float screenHalfWidth = SystemManager::sInstance->isWideScreen == 1 ? 416.0f : 304.0f; //same test ControlLoader uses to pick the brctr set
    this->edgeX = this->ScreenToDigitX(screenHalfWidth - SOM_RIGHT_MARGIN);
    float center;
    this->centerOnInputDisplay = GetInputDisplayCenter(center);
    if(this->centerOnInputDisplay) this->centerX = this->ScreenToDigitX(-center);
}

//refChars: the readout at the kart's usual top speed, which is the one centered; the readout's right edge then holds still as the
//speed changes, and it only gets longer or shorter on the left when the speed gains or loses a digit
void CtrlRaceSpeedo::PlaceRightSpeedo(const u32* chars, u32 count, const u32* refChars, u32 refCount) {
    float kmhRight = this->edgeX;
    if(this->centerOnInputDisplay) {
        const float centered = this->centerX + this->GetReadoutWidth(refChars, refCount) / 2.0f;
        if(centered < kmhRight) kmhRight = centered; //never closer to the edge of the screen than the margin
    }
    float offsets[7];
    this->GetCharOffsets(chars, count, offsets);
    //the number's glyphs end one space before km/h, and every digit's glyph ends at the same column
    const float numberRight = kmhRight - this->kmhTail;
    const float start = numberRight - (DIGIT_INK_RIGHT - DIGIT_TEX_WIDTH / 2.0f) * this->digitTexel - offsets[count - 1];
    for(u32 i = 0; i < count; ++i) this->digitPanes[i]->trans.x = start + offsets[i];
    this->kmhPane->trans.x = numberRight + this->kmhOffset;
}

//mkw-sp's place (github.com/mkw-sp/mkw-sp, assets/game_image/ctrl/speed_number.brctr's CtrlRaceSpeed_1_0): the line under the timer,
//with the timer's x and size (x 188 at full size in 16:9, x 135 at 0.8 in 4:3, 44 lower). Its "SPEED 123.45" ends 176.5 right of that:
//its last digit, speed_04, at 166 and 32 wide, the glyph's last column 53 of 64. Its brlyt has race_null at x -81, but CtrlRaceBase takes
//race_null over and that never applies (the user's mkw-sp screenshot, 2026-12-16: the speed ends right under the timer's end). The number
//ends there and grows to the left. The height and size are SpeedoSP_1_0's, in PULSpeedoSP.brctr: mkw-sp's digit size, 0.5 in 16:9 and
//0.4 in 4:3 (its 32 and 25.6 a digit; this layout's digit panes are 64)
static const float SP_READOUT_RIGHT_169 = 188.0f + 176.5f;
static const float SP_READOUT_RIGHT_43 = 135.0f + 0.8f * 176.5f;
//its label, mkw-sp's own SPEED texture (tt_speed.tpl, MIT license, (c) Pablo Stebler), in PULSpeedoSP's km/h pane at the texture's shape
//(240x80, scale 1.4: twice mkw-sp's 0.7, as the digit panes are twice its 32). The letters are at its right: columns 99 to 236. mkw-sp puts
//them 2.6 before its first digit slot's glyph (5 texels of its digits), and its digits sit in fixed slots, blank ones in front of a short
//number: here the label is as far before where the widest number (3 digits before the dot) would start, so it holds still as well
static const float SPEED_TEX_WIDTH = 240.0f;
static const float SPEED_INK_RIGHT = 237.0f; //right edge of column 236
static const float SP_LABEL_GAP = 5.0f; //in texels of the digit textures
void CtrlRaceSpeedo::SetupSPSpeedo() {
    if(!this->InitCharLayout()) {
        this->somLayout = SOM_LAYOUT_SLOTS;
        return;
    }
    this->edgeX = this->ScreenToDigitX(SystemManager::sInstance->isWideScreen == 1 ? SP_READOUT_RIGHT_169 : SP_READOUT_RIGHT_43);
    this->MoveHudForSP();
}

//"SPEED 123.45": the number's last glyph ends on edgeX; the label (kmhPane) ends SP_LABEL_GAP before the widest number's first glyph
void CtrlRaceSpeedo::PlaceSPSpeedo(const u32* chars, u32 count, u32 decimals) {
    float offsets[7];
    this->GetCharOffsets(chars, count, offsets);
    const float start = this->edgeX - (DIGIT_INK_RIGHT - DIGIT_TEX_WIDTH / 2.0f) * this->digitTexel - offsets[count - 1];
    for(u32 i = 0; i < count; ++i) this->digitPanes[i]->trans.x = start + offsets[i];

    u32 widest[7];
    const u32 widestCount = GetSpeedChars(888888, decimals, widest);
    float widestOffsets[7];
    this->GetCharOffsets(widest, widestCount, widestOffsets);
    const float widestLeft = this->edgeX - widestOffsets[widestCount - 1] - (DIGIT_INK_RIGHT - DIGIT_INK_LEFT) * this->digitTexel;
    const float labelTexel = this->kmhPane->size.x * this->kmhPane->scale.x / SPEED_TEX_WIDTH;
    this->kmhPane->trans.x = widestLeft - SP_LABEL_GAP * this->digitTexel - (SPEED_INK_RIGHT - SPEED_TEX_WIDTH / 2.0f) * labelTexel;
}

//That line is the lap counter's ("LAP 1/3" under the timer), and mkw-sp moves the lap counter down for its speedometer: its own
//game_image_lap.brlyt has a "position" pane over race_null, which CtrlRaceLap moves with game_image_lap_position.brlan (one player: 43.75
//down in 16:9, 76.667 in 4:3, in the lap counter's units, so 35 and 46 at its 0.8 and 0.6). The same here: the first player's lap counter
//(the game's CtrlRaceLap, in the speedometer's group as the race position is) goes that much lower than its brctr places it
static const float SP_LAP_DROP_169 = 43.75f;
static const float SP_LAP_DROP_43 = 76.667f;
//A battle has no lap counter: there that line is the red and blue teams' score ("0 - 0", the game's CtrlRaceBattleTotalPoint, total_point_1
//at y 130, full size in 4:3 and 16:9). It goes down close under SPEED, whose glyphs end 125 (16:9) and 127.5 (4:3) above the middle of the
//screen. The score is 50 high with its shadow, from 25 above its y to 25 below, and in 16:9 the map of a big arena comes up to 74: a gap of
//2.5 there, 5.5 in 4:3, where the map is much lower
static const float SP_SCORE_DROP_169 = 32.5f;
static const float SP_SCORE_DROP_43 = 34.0f;
void CtrlRaceSpeedo::MoveHudForSP() {
    const ControlGroup* group = this->parentGroup;
    if(group == nullptr || group->controlArray == nullptr) return;
    const bool isWide = SystemManager::sInstance->isWideScreen == 1;
    for(u32 i = 0; i < group->controlCount; ++i) {
        UIControl* control = group->controlArray[i];
        if(control == nullptr) continue;
        const char* className = control->GetClassName();
        SPMoved moved;
        float drop;
        if(strcmp(className, "CtrlRaceLap") == 0) {
            if(static_cast<CtrlRaceBase*>(control)->hudSlotId != 0) continue;
            moved = SP_MOVED_LAP;
            drop = isWide ? SP_LAP_DROP_169 : SP_LAP_DROP_43;
        } else if(strcmp(className, "CtrlRaceBattleTotalPoint") == 0) {
            moved = SP_MOVED_SCORE;
            drop = isWide ? SP_SCORE_DROP_169 : SP_SCORE_DROP_43;
        } else continue;
        PositionAndScale& placement = control->positionAndscale[0];
        if(!this->hasSPBaseY[moved]) {
            this->spBaseY[moved] = placement.position.y;
            this->hasSPBaseY[moved] = true;
        }
        placement.position.y = this->spBaseY[moved] - drop * placement.scale.x;
        control->CalcPositions();
    }
}

void CtrlRaceSpeedo::Init() {
    this->HudSlotColorEnable("speed0", true);
    this->HudSlotColorEnable("speed1", true);
    this->HudSlotColorEnable("speed2", true);
    this->HudSlotColorEnable("speed3", true);
    this->HudSlotColorEnable("speed4", true);
    this->HudSlotColorEnable("speed5", true);
    this->HudSlotColorEnable("speed6", true);
    this->HudSlotColorEnable("kmh", true);
    this->HudSlotColorEnable("optpack", true);
    LayoutUIControl::Init(); //runs CtrlRaceBase::InitSelf, which takes race_null over
    if(this->somLayout == SOM_LAYOUT_CLASSIC) this->SetupClassicSpeedo();
    else if(this->somLayout == SOM_LAYOUT_CLASSIC_LEFT) this->SetupClassicLeftSpeedo();
    else if(this->somLayout == SOM_LAYOUT_LEFT) this->SetupLeftSpeedo();
    else if(this->somLayout == SOM_LAYOUT_RIGHT) this->SetupRightSpeedo();
    else if(this->somLayout == SOM_LAYOUT_SP) this->SetupSPSpeedo();
    return;
}

void CtrlRaceSpeedo::OnUpdate() {
    this->UpdatePausePosition();
    const u8 digits = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_SCROLL_SOM);
    const Kart::Pointers& pointers = Kart::Manager::sInstance->players[this->GetPlayerId()]->pointers;
    const Kart::Physics* physics = pointers.kartBody->kartPhysicsHolder->physics;

    Vec3 sum;
    MTX::PSVECAdd(&physics->engineSpeed, &physics->speed2, &sum);
    MTX::PSVECAdd(&physics->speed3, &sum, &sum);
    float speed = MTX::PSVECMag(&sum);
    float speedCap = pointers.kartMovement->hardSpeedLimit;
    if (speed > speedCap) speed = speedCap;

    const u32 speedValue = static_cast<u32>(speed * 1000.0f);

    u32 decimals;
    if (digits == 0) decimals = 1;
    else if (digits == 1) decimals = 2;
    else if (digits == 2) decimals = 3;
    else decimals = 0;

    u32 chars[7];
    const u32 count = GetSpeedChars(speedValue, decimals, chars);

    SpeedArg args;
    for (u32 i = 0; i < 7; ++i) args.values[i] = i < count ? chars[i] : BLANK_FRAME;
    if (this->somLayout == SOM_LAYOUT_CLASSIC) this->PlaceClassicSpeedo(chars, count);
    else if (this->somLayout == SOM_LAYOUT_CLASSIC_LEFT) this->PlaceClassicLeftSpeedo(chars, count, decimals);
    else if (this->somLayout == SOM_LAYOUT_SP) this->PlaceSPSpeedo(chars, count, decimals);
    else if (this->somLayout != SOM_LAYOUT_SLOTS) {
        //the readout at the kart's usual top speed, as its engine class makes it (200cc already scales baseSpeed), is the one centered
        const Kart::Movement* movement = pointers.kartMovement;
        u32 refChars[7];
        const u32 refCount = GetSpeedChars(static_cast<u32>(movement->baseSpeed * movement->speedMultiplier * 1000.0f), decimals, refChars);
        if (this->somLayout == SOM_LAYOUT_LEFT) this->PlaceLeftSpeedo(chars, count, refChars, refCount);
        else this->PlaceRightSpeedo(chars, count, refChars, refCount);
    }
    this->Animate(&args);
    return;
}

void CtrlRaceSpeedo::Animate(const SpeedArg* args) {
    for(int i = 0; i < 7; ++i) {
        AnimationGroup& group = this->animator.GetAnimationGroupById(i);
        float frame = 0.0f;
        if(args != nullptr) frame = static_cast<float>(args->values[i]);
        group.PlayAnimationAtFrameAndDisable(0, frame);
    }
}

//Kazuki's speedometer: one control for the one player, as CtrlRaceSpeedo would have it
u32 CtrlRaceSpeedoKazuki::Count() {
    return GetSpeedoCount() == 1 && GetSpeedoSetting() == RACESETTING_SOM_KAZUKI ? 1 : 0;
}
void CtrlRaceSpeedoKazuki::Create(Page& page, u32 index, u32 count) {
    for(u32 i = 0; i < count; ++i) {
        CtrlRaceSpeedoKazuki* som = new(CtrlRaceSpeedoKazuki);
        page.AddControl(index + i, *som, 0);
        som->Load(i);
    }
}
static CustomCtrlBuilder SOMKAZUKI(CtrlRaceSpeedoKazuki::Count, CtrlRaceSpeedoKazuki::Create);

//a pane's horizontal middle and where to put it for a given middle, by its origin (origin % 3: 0 left, 1 middle, 2 right)
static float GetPaneCenterX(const nw4r::lyt::Pane& pane) {
    return pane.trans.x + static_cast<float>(1 - static_cast<int>(pane.origin % 3)) * pane.size.x * pane.scale.x / 2.0f;
}

void CtrlRaceSpeedoKazuki::Load(u8 id) {
    this->hudSlotId = id;
    ControlLoader loader(this);
    const char* anims[] ={ nullptr, nullptr };
    loader.Load(UI::raceFolder, "speedometer", "CtrlSpeedometer_1_0", anims); //speedometer.brctr on speedometer_layout.brlyt
    const nw4r::lyt::Pane* kmh = this->layout.GetPaneByName("speedometer_kmh");
    this->layoutKmhCenterX = kmh != nullptr ? GetPaneCenterX(*kmh) : 0.0f;
}

void CtrlRaceSpeedoKazuki::Init() {
    LayoutUIControl::Init(); //runs CtrlRaceBase::InitSelf, which takes race_null over
    this->textPane = this->layout.GetPaneByName("speedometer_spd");
    this->kmhPane = this->layout.GetPaneByName("speedometer_kmh");
    //the right edge of the screen, less the speedometers' margin, in the coordinates of the panes under race_null: the control is drawn at its
    //brctr variant's position and scale (4:3 or 16:9 set), and race_null's x is always 0 (CtrlRaceBase moves it itself)
    const PositionAndScale& placement = this->positionAndscale[1];
    const float screenHalfWidth = SystemManager::sInstance->isWideScreen == 1 ? 416.0f : 304.0f; //same test ControlLoader uses to pick the brctr set
    float x = (screenHalfWidth - SOM_RIGHT_MARGIN - placement.position.x) / (placement.scale.x > 0.0f ? placement.scale.x : 1.0f);
    if(this->pane != nullptr && this->pane->scale.x != 0.0f) x /= this->pane->scale.x;
    this->edgeX = x;
}

/*The number centered over km/h, as the classic speedometer's is (PlaceClassicSpeedo): what is drawn of it, from the first glyph's left edge to
the last one's right edge, whatever its length. The text pane keeps Kazuki's right-aligned text and moves instead: the game puts the line's end
(its last advance) on the pane's right edge. Each glyph's drawn columns, from the pen: kart_kanji_font's circled numbers (left bearing, glyph
width and advance from its CWDH, the columns that have ink measured on the sheet, 2026-12-21), by character: 0-9, blank, dot. The scale is the
text pane's font size over the font's width (42 texels).
km/h stays where the layout puts it, unless the widest number the decimals show (3 digits before the dot) would then end past the right edge of
the screen (Kazuki's place in 4:3 is close to it): then km/h and the number move left as much, so the speedometer holds still as the speed
changes, as the left classic one does next to the race position*/
static const float KZ_FONT_WIDTH = 42.0f; //kart_kanji_font's width (FINF)
static const u8 kzInkLeft[12] = { 1, 17, 1, 4, 1, 1, 1, 1, 1, 1, 0, 4 }; //first drawn column, from the pen
static const u8 kzInkRight[12] = { 33, 33, 33, 33, 33, 33, 33, 33, 33, 33, 0, 19 }; //after the last drawn column, from the pen
static const u8 kzAdvance[12] = { 33, 33, 33, 33, 33, 33, 33, 33, 33, 33, 0, 20 };
//in font texels: the line's width (its advances) and how much of it is not drawn before the first and after the last glyph
static void GetKazukiExtent(const u32* chars, u32 count, float& width, float& lead, float& trail) {
    width = 0.0f;
    for(u32 i = 0; i < count; ++i) width += kzAdvance[chars[i]];
    lead = kzInkLeft[chars[0]];
    trail = static_cast<float>(kzAdvance[chars[count - 1]]) - kzInkRight[chars[count - 1]];
}
void CtrlRaceSpeedoKazuki::PlaceNumber(const u32* chars, u32 count, u32 decimals) {
    if(this->textPane == nullptr || this->kmhPane == nullptr || count == 0) return;
    const float scale = static_cast<const nw4r::lyt::TextBox*>(this->textPane)->fontSizeX / KZ_FONT_WIDTH;
    float width, lead, trail;

    u32 widest[7];
    const u32 widestCount = GetSpeedChars(888888, decimals, widest);
    GetKazukiExtent(widest, widestCount, width, lead, trail);
    float kmhCenter = this->layoutKmhCenterX;
    const float widestHalf = (width - lead - trail) * scale / 2.0f;
    if(kmhCenter + widestHalf > this->edgeX) kmhCenter = this->edgeX - widestHalf;
    this->kmhPane->trans.x += kmhCenter - GetPaneCenterX(*this->kmhPane);

    GetKazukiExtent(chars, count, width, lead, trail);
    const float lineEnd = kmhCenter + (width - lead + trail) * scale / 2.0f; //the drawn part, from lineEnd - (width - lead) to lineEnd - trail
    const float paneWidth = this->textPane->size.x * this->textPane->scale.x;
    this->textPane->trans.x = lineEnd - static_cast<float>(2 - static_cast<int>(this->textPane->origin % 3)) * paneWidth / 2.0f;
}

//the speed as the other speedometers show it (Speedometer Decimals, the kart's speed up to its limit), in the circled numbers
void CtrlRaceSpeedoKazuki::OnUpdate() {
    this->UpdatePausePosition();
    const u8 digits = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_SCROLL_SOM);
    const Kart::Pointers& pointers = Kart::Manager::sInstance->players[this->GetPlayerId()]->pointers;
    const Kart::Physics* physics = pointers.kartBody->kartPhysicsHolder->physics;
    Vec3 sum;
    MTX::PSVECAdd(&physics->engineSpeed, &physics->speed2, &sum);
    MTX::PSVECAdd(&physics->speed3, &sum, &sum);
    float speed = MTX::PSVECMag(&sum);
    const float speedCap = pointers.kartMovement->hardSpeedLimit;
    if(speed > speedCap) speed = speedCap;

    u32 decimals;
    if(digits == 0) decimals = 1;
    else if(digits == 1) decimals = 2;
    else if(digits == 2) decimals = 3;
    else decimals = 0;
    u32 chars[7];
    const u32 count = GetSpeedChars(static_cast<u32>(speed * 1000.0f), decimals, chars);
    this->PlaceNumber(chars, count, decimals);
    wchar_t text[8];
    for(u32 i = 0; i < count; ++i) text[i] = chars[i] == DOT_FRAME ? 0x246B : static_cast<wchar_t>(0x2460 + chars[i]);
    text[count] = 0;
    Text::Info info;
    info.strings[0] = text;
    this->SetMessage(BMG_TEXT, &info);
}
}//namespace UI
}//namespace Pulsar