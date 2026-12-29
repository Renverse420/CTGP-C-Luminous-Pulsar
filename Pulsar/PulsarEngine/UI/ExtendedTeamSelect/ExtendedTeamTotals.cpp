#include <kamek.hpp>
#include <core/System/SystemManager.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/nw4r/lyt/TexMap.hpp>
#include <MarioKartWii/Race/Raceinfo/Raceinfo.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBase.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/CtrlRaceBase/WideHUD.hpp>
#include <UI/CtrlRaceBase/Speedometer.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>

namespace Pulsar {
namespace UI {

/*
    Every team's total on an Extended Teams battle's HUD (2026-12-21, the user: "can you also make it so each teams score is always shown
    just like regular battle but move it to the top right of the screen and make it different sizes depending on the amount of teams so it
    looks proper", then "can you add a - just like it is in normal battle and make it blend to the color team its next to"). The game's team
    battles show the red and the blue team's points under the timer ("0-18", CtrlRaceBattleTotalPoint, battle_total_point.brctr
    total_point_1: at (250, 130) in 16:9 and (190, 130) in 4:3, its digits 40 apart, the dash 41 from the digits next to it), the numbers
    popping when they change. An Extended Teams battle hides it (nobody is red or blue there, LoadBattleTotalPoint in
    ExtendedTeamBattle.cpp); here each team in play gets its total in a row under the timer instead, "12-8-5-3":
    - one control a team (CtrlRaceTeamTotal), on the HUD point counter's layout (point.brctr on coin.brlyt: one text box in the game's
      number font), its number in the team's color as the counter shows it: the game's red font for red, its blue one (message 1901) for
      blue, a recolored copy of the blue one for any other color (GetTeamNumbers / ShowTeamNumbers: one copy a team for the whole race,
      shared with the counters and the results' totals, which make the same ones in a regular battle);
    - between two teams the game's own dash (CtrlRaceTeamDash: battle_total_point.brctr's layout with its digits off, its "hifun"
      picture): a bar whose inside goes from the game's red into its blue-purple, recolored for the two teams next to it, the left one's
      color into the right one's (RecolorDash: a copy of the picture a pair, 23 KB; red keeps the game's orange-red, blue is the team's blue);
    - the teams in their order (the team select's), each number as wide as its digits, a dash evenly between two; the row is centered
      under the timer, at the game's size for 2 teams and smaller as more teams share it, never wider than the timer and a little
      (maxRowWidth; 6 teams and more, asked the same day, go on to the left of the timer, so their digits stay bigger): its size is the
      team count's, not the points';
    - with the MKW-SP speedometer, whose SPEED is on that line, the row goes right under SPEED, as the game's score does (MoveHudForSP);
    - with 2 to 4 players on the console, the row is where the game's total_point_2/3/4 put the game's.
    A total is the points of the team's players (Raceinfo), as the game's red and blue totals are, up to 999. Every control does
    CtrlRaceBase's pause slide (UpdatePausePosition), as the game's own HUD controls do.
*/
class CtrlRaceTeamTotal : public CtrlRaceBase {
public:
    void Init() override;
    void OnUpdate() override;
    const char* GetClassName() const override { return "CtrlRaceTeamTotal"; }
    void Load(u32 slot, u32 slotCount);
private:
    void Place(const u32* totals);
    void Show(u32 total);
    nw4r::lyt::Pane* textPane;
    TeamNumbers* numbers;
    ExtendedTeamID team;
    u32 shownTotal;
    float textScale; //the text pane's own scale (0.55 in coin.brlyt), read in Load: the race HUD runs Init twice
    u8 slot; //its team's place in the row
    u8 slotCount;
    u8 popFrames;
    u32 placedKey; //the row's layout it was placed for (RowLayout::key)
    u32 placedShift; //and the race HUD's shift on a screen that isn't 16:9 (GetHUDShiftCount)
};

class CtrlRaceTeamDash : public CtrlRaceBase {
public:
    void Init() override;
    void OnUpdate() override;
    const char* GetClassName() const override { return "CtrlRaceTeamDash"; }
    void Load(u32 gap, u32 slotCount);
private:
    void Place(const u32* totals);
    u8 gap; //between the slots gap and gap + 1
    u8 slotCount;
    u32 placedKey;
    u32 placedShift;
};

static u32 TeamTotalsCount();
static void CreateTeamTotals(Page& page, u32 index, u32 count);
static CustomCtrlBuilder TEAMTOTALS(TeamTotalsCount, CreateTeamTotals);

static const float DIGIT_WIDTH = 40.0f; //the game's total: its digits 40 apart at its full size
static const float SLOT_GAP = 42.0f; //between two teams' slots at that size: 82 from digit to digit across the dash, as the game's
static const float DIGIT_ADVANCE = 46.0f; //mario_font_number's digits, in its texels (and the text box's units: its font size is the font's)
static const float POP_FRAMES = 12.0f;
static const float POP_GROWTH = 0.3f;
static const u32 KEEP_FREE = 0x40000; //a team's copy of the number font or a dash's picture is left out if it would leave less in the race's heap

//the teams in play, in their order; their count
static u32 GetRowTeams(ExtendedTeamID* teams) {
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager == nullptr || Racedata::sInstance == nullptr || !ExtendedTeamManager::IsBattleActivated()) return 0;
    bool inPlay[TEAM_COUNT] ={ false };
    const u32 playerCount = Racedata::sInstance->racesScenario.playerCount;
    for(u32 i = 0; i < playerCount && i < 12; ++i) {
        const ExtendedTeamID team = manager->GetPlayerTeam(i);
        if(team < TEAM_COUNT) inPlay[team] = true;
    }
    u32 count = 0;
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        if(!inPlay[t]) continue;
        if(teams != nullptr) teams[count] = static_cast<ExtendedTeamID>(t);
        ++count;
    }
    return count;
}

//every team's total, by team
static void GetTotals(u32* totals) {
    for(u32 t = 0; t < TEAM_COUNT; ++t) totals[t] = 0;
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    if(manager == nullptr || raceinfo == nullptr || raceinfo->players == nullptr) return;
    const u32 playerCount = Racedata::sInstance->racesScenario.playerCount;
    for(u32 i = 0; i < playerCount && i < 12; ++i) {
        const ExtendedTeamID team = manager->GetPlayerTeam(i);
        const RaceinfoPlayer* player = raceinfo->players[i];
        if(team < TEAM_COUNT && player != nullptr) totals[team] += player->battleScore;
    }
    for(u32 t = 0; t < TEAM_COUNT; ++t) if(totals[t] > 999) totals[t] = 999;
}

static u32 DigitCount(u32 value) {
    return value >= 100 ? 3 : value >= 10 ? 2 : 1;
}

//each team's total's digits, in the row's order: the numbers take the room their digits need, the dashes stay evenly between them
struct RowLayout {
    u32 count;
    u8 digits[TEAM_COUNT];
    u32 key; //every count of digits, 2 bits a team: the row is placed again when it changes (a total reaching 10 or 100)
};
static void GetRowLayout(const u32* totals, RowLayout& layout) {
    ExtendedTeamID teams[TEAM_COUNT];
    layout.count = GetRowTeams(teams);
    layout.key = 0;
    for(u32 i = 0; i < layout.count; ++i) {
        layout.digits[i] = static_cast<u8>(DigitCount(totals[teams[i]]));
        layout.key |= static_cast<u32>(layout.digits[i]) << (i * 2);
    }
}

/*
    The row: the numbers with the dashes' gaps between them (SLOT_GAP: from digit to digit across a dash, as the game's), centered under the
    timer, as big as the game's total (its digits DIGIT_WIDTH apart) or smaller: its size is the team count's, the one that keeps a row of
    2-digit totals (3 once one has 3) within maxRowWidth, so it doesn't change as the points come. One player: centered under the timer
    (TIME 0:00.000 spans 104 to 364 in 16:9, 66 to 275 in 4:3; the game's total is at 250 / 190, a little right of that); 2 to 4: the
    game's total_point_<n> (battle_total_point.brctr), its middle and size by how many players the console has
*/
struct RowPlace {
    float y;
    float size; //1: the game's total's size
    float gap;
    float left[TEAM_COUNT]; //each number's left edge
    float width[TEAM_COUNT];
};
static void GetRowPlace(const RowLayout& layout, RowPlace& place) {
    const bool isWide = SystemManager::sInstance->isWideScreen == 1;
    const u32 localPlayers = Racedata::sInstance->racesScenario.localPlayerCount;
    float x = isWide ? 234.0f : 170.0f;
    float y = 130.0f;
    float size = 1.0f;
    if(localPlayers == 2) { x = isWide ? 280.0f : 190.0f; y = isWide ? 145.0f : 140.0f; size = isWide ? 1.0f : 0.9f; }
    else if(localPlayers == 3) { x = 0.0f; y = 90.0f; }
    else if(localPlayers >= 4) { x = 0.0f; y = isWide ? 140.0f : 125.0f; size = isWide ? 1.0f : 0.9f; }
    const float shiftX = GetHUDShiftX(x); //with one player as far as the timer, on a screen that isn't 16:9 (WideHUD.cpp)
    const float shiftY = GetHUDShiftY(y);
    x += shiftX;
    float maxRowWidth = isWide ? 320.0f : 240.0f; //the timer's width and a little more on each side
    float rightEdge = x + maxRowWidth / 2.0f;
    if(shiftX != 0.0f) { //the timer goes closer to the edge than a wide row has room for
        const float screenEdge = (isWide ? 416.0f : 304.0f) * GetScreenWidthFactor() - 16.0f;
        if(rightEdge > screenEdge) rightEdge = screenEdge;
    }
    //6 teams and more (the user, seeing them: "can you increase the texture sizes for 6 teams and up"): with one player the row may go on
    //to the left of the timer, its right end where a timer-wide row's is
    if(localPlayers <= 1 && layout.count >= 6) maxRowWidth = isWide ? 520.0f : 400.0f;
    u32 sizeDigits = 2;
    for(u32 i = 0; i < layout.count; ++i) if(layout.digits[i] > sizeDigits) sizeDigits = layout.digits[i];
    const float count = static_cast<float>(layout.count);
    const float fullWidth = count * sizeDigits * DIGIT_WIDTH + (count - 1.0f) * SLOT_GAP;
    if(fullWidth * size > maxRowWidth) size = maxRowWidth / fullWidth;
    place.gap = SLOT_GAP * size;
    float rowWidth = 0.0f;
    for(u32 i = 0; i < layout.count; ++i) rowWidth += layout.digits[i] * DIGIT_WIDTH * size + (i > 0 ? place.gap : 0.0f);
    float left = x - rowWidth / 2.0f;
    if(left + rowWidth > rightEdge) left = rightEdge - rowWidth;
    for(u32 i = 0; i < layout.count; ++i) {
        place.left[i] = left;
        place.width[i] = layout.digits[i] * DIGIT_WIDTH * size;
        left += place.width[i] + place.gap;
    }
    //the MKW-SP speedometer's SPEED is on that line (one player): the row's top right under it, as the game's score goes (its glyphs
    //end 125 above the middle in 16:9, 127.5 in 4:3; the game's score is 25 above and below its middle at its full size)
    if(localPlayers <= 1 && IsSPSpeedometerShown()) y = (isWide ? 122.5f : 121.5f) - 25.0f * size;
    place.y = y + shiftY;
    place.size = size;
}

static void PlaceControl(UIControl& control, float x, float y, float scale) {
    PositionAndScale& placement = control.positionAndscale[0];
    placement.position.x = x;
    placement.position.y = y;
    placement.scale.x = scale;
    placement.scale.z = scale;
    control.CalcPositions();
}

//numbers first, then the dashes between them
static u32 TeamTotalsCount() {
    const u32 teams = GetRowTeams(nullptr);
    return teams == 0 ? 0 : teams * 2 - 1;
}
static void CreateTeamTotals(Page& page, u32 index, u32 count) {
    const u32 teams = (count + 1) / 2;
    for(u32 i = 0; i < teams; ++i) {
        CtrlRaceTeamTotal* total = new(CtrlRaceTeamTotal);
        page.AddControl(index + i, *total, 0);
        total->Load(i, teams);
    }
    for(u32 i = 0; i + 1 < teams; ++i) {
        CtrlRaceTeamDash* dash = new(CtrlRaceTeamDash);
        page.AddControl(index + teams + i, *dash, 0);
        dash->Load(i, teams);
    }
}

//---- a team's total
void CtrlRaceTeamTotal::Load(u32 slot, u32 slotCount) {
    this->hudSlotId = 0;
    this->slot = slot;
    this->slotCount = slotCount;
    ExtendedTeamID teams[TEAM_COUNT];
    const u32 count = GetRowTeams(teams);
    this->team = slot < count ? teams[slot] : TEAM_COUNT;
    ControlLoader loader(this);
    const char* anims[] ={ nullptr };
    loader.Load(UI::raceFolder, "point", "CtrlRacePoint_1_0", anims); //the HUD point counter's: coin.brlyt, its text box mario_text_red
    this->textPane = this->layout.GetPaneByName("mario_text_red");
    this->textScale = this->textPane != nullptr ? this->textPane->scale.x : 1.0f;
    this->numbers = GetTeamNumbers(this->team, *this, KEEP_FREE); //none for red and blue
    u32 totals[TEAM_COUNT];
    GetTotals(totals);
    this->Place(totals); //before Init's CtrlRaceBase::InitSelf, which picks the pause slide's way by the control's height (see OnUpdate)
}

void CtrlRaceTeamTotal::Init() {
    LayoutUIControl::Init(); //runs CtrlRaceBase::InitSelf, which takes race_null over
    this->shownTotal = 0xFFFFFFFF;
    this->popFrames = 0;
    if(this->textPane != nullptr) {
        this->textPane->scale.x = this->textScale;
        this->textPane->scale.z = this->textScale;
    }
    u32 totals[TEAM_COUNT];
    GetTotals(totals);
    this->Place(totals);
    if(this->team < TEAM_COUNT) this->Show(totals[this->team]);
}

//in the middle of its number's room; the control's scale makes the text box's digits (DIGIT_ADVANCE at the text pane's scale) DIGIT_WIDTH * size apart
void CtrlRaceTeamTotal::Place(const u32* totals) {
    RowLayout layout;
    GetRowLayout(totals, layout);
    this->placedKey = layout.key;
    this->placedShift = GetHUDShiftCount();
    if(this->slot >= layout.count) return;
    RowPlace place;
    GetRowPlace(layout, place);
    const float textScale = this->textScale > 0.0f ? this->textScale : 1.0f;
    PlaceControl(*this, place.left[this->slot] + place.width[this->slot] / 2.0f, place.y, DIGIT_WIDTH * place.size / (DIGIT_ADVANCE * textScale));
}

void CtrlRaceTeamTotal::Show(u32 total) {
    Text::Info info;
    info.intToPass[0] = total;
    this->SetMessage(this->team == TEAM_RED ? BMG_RED_NUMBER : BMG_BLUE_NUMBER, &info);
    if(this->team != TEAM_RED && this->team != TEAM_BLUE) ShowTeamNumbers(*this, this->numbers, this->team);
    if(this->shownTotal != 0xFFFFFFFF) this->popFrames = static_cast<u8>(POP_FRAMES); //the game's total pops when it changes
    this->shownTotal = total;
}

//CtrlRaceBase's own pause slide first, as every race HUD control does: InitSelf puts race_null off the screen (360 up for a control in the
//top half), and UpdatePausePosition brings it in, and out again while the game is paused
void CtrlRaceTeamTotal::OnUpdate() {
    this->UpdatePausePosition();
    if(this->team >= TEAM_COUNT) return;
    u32 totals[TEAM_COUNT];
    GetTotals(totals);
    RowLayout layout;
    GetRowLayout(totals, layout);
    if(layout.key != this->placedKey || GetHUDShiftCount() != this->placedShift) this->Place(totals);
    if(totals[this->team] != this->shownTotal) this->Show(totals[this->team]);
    if(this->textPane != nullptr) {
        float growth = 0.0f;
        if(this->popFrames > 0) {
            --this->popFrames;
            growth = POP_GROWTH * this->popFrames / POP_FRAMES;
        }
        this->textPane->scale.x = this->textScale * (1.0f + growth);
        this->textPane->scale.z = this->textScale * (1.0f + growth);
    }
}

//---- a dash between two teams
//the game's dash picture (tt_mario_battle_font_red_haifun.tpl, RGB5A3 105x105): a black outline, a silver rim, and inside a bar going from
//orange-red (238, 74, 0) on the left into blue-purple (82, 16, 238) on the right. The red team keeps the game's orange-red; every other
//team, blue too, has its own color (the user, seeing the game's: "can u make the blue look blue rather then purple")
static const u8 dashRed[3] ={ 238, 74, 0 };
static const float dashBlueShare = 238.0f / (82.0f + 238.0f); //the game's blue-purple's blue against its red and blue

static void GetDashColor(ExtendedTeamID team, u8 color[3]) {
    if(team == TEAM_RED) { color[0] = dashRed[0]; color[1] = dashRed[1]; color[2] = dashRed[2]; }
    else ExtendedTeamSelect::GetTeamColor(team, color[0], color[1], color[2]);
}

/*
    One RGB5A3 pixel of the dash for a pair of teams. Gray pixels (the outline, the rim, the shadow) stay; a colored one is split into its
    white (its lowest channel) and its color, whose place between the game's red and blue (its blue against its red and blue) blends the
    left team's color into the right one's, as strong as the color was (the game's inside is 238 at its brightest)
*/
static u16 RecolorDashPixel(u16 v, const u8 left[3], const u8 right[3]) {
    u32 r, g, b, a;
    if(v & 0x8000) {
        r = (v >> 10) & 0x1F; g = (v >> 5) & 0x1F; b = v & 0x1F;
        r = r << 3 | r >> 2; g = g << 3 | g >> 2; b = b << 3 | b >> 2;
        a = 0xFF;
    }
    else {
        a = (v >> 12) & 7; a = a << 5 | a << 2 | a >> 1;
        r = ((v >> 8) & 0xF) * 17; g = ((v >> 4) & 0xF) * 17; b = (v & 0xF) * 17;
    }
    const u32 high = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const u32 low = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if(high - low < 24) return v;
    const float redPart = static_cast<float>(r - low);
    const float bluePart = static_cast<float>(b - low);
    float t = redPart + bluePart > 0.0f ? bluePart / (redPart + bluePart) / dashBlueShare : 0.0f;
    if(t > 1.0f) t = 1.0f;
    const float strength = static_cast<float>(high - low) / 238.0f;
    u32 out[3];
    for(int c = 0; c < 3; ++c) {
        const float teamColor = left[c] * (1.0f - t) + right[c] * t;
        float value = low + teamColor * strength;
        if(value > 255.0f) value = 255.0f;
        out[c] = static_cast<u32>(value);
    }
    if(a >= 0xE0) return static_cast<u16>(0x8000 | (out[0] >> 3) << 10 | (out[1] >> 3) << 5 | out[2] >> 3);
    return static_cast<u16>((a >> 5) << 12 | (out[0] >> 4) << 8 | (out[1] >> 4) << 4 | out[2] >> 4);
}

//its picture for the two teams: a copy of the game's, recolored, from the race's MEM2 heap as the race loads
static void RecolorDash(nw4r::lyt::Pane& dash, ExtendedTeamID leftTeam, ExtendedTeamID rightTeam) {
    nw4r::lyt::Material* material = dash.GetMaterial();
    const GameScene* scene = GameScene::GetCurrent();
    if(material == nullptr || scene == nullptr) return;
    nw4r::lyt::TexMap& map = material->GetTexMapAry()[0];
    if(map.image == nullptr || map.bits.textureFormat != GX::GX_TF_RGB5A3) return;
    const u32 size = ((map.width + 3) & ~3) * ((map.height + 3) & ~3) * 2;
    EGG::Heap* heap = scene->structsHeaps.heaps[1];
    if(heap->getAllocatableSize(0x20) < size + KEEP_FREE) {
        dash.flag &= ~1; //no dash rather than the game's red and blue one
        OS::Report("Extended Teams: a team dash left out, %d bytes free in the race's heap\n", heap->getAllocatableSize(0x20));
        return;
    }
    u16* copy = EGG::Heap::alloc<u16>(size, 0x20, heap);
    if(copy == nullptr) { dash.flag &= ~1; return; }
    u8 left[3], right[3];
    GetDashColor(leftTeam, left);
    GetDashColor(rightTeam, right);
    const u16* source = static_cast<const u16*>(map.image);
    for(u32 i = 0; i < size / 2; ++i) copy[i] = RecolorDashPixel(source[i], left, right);
    OS::DCFlushRange(copy, size);
    map.image = copy;
}

void CtrlRaceTeamDash::Load(u32 gap, u32 slotCount) {
    this->hudSlotId = 0;
    this->gap = gap;
    this->slotCount = slotCount;
    ControlLoader loader(this);
    const char* anims[] ={ nullptr };
    loader.Load(UI::raceFolder, "battle_total_point", "total_point_1", anims); //the game's team score: its dash, "hifun", alone
    static const char* const digitPanes[6] ={ "red_a", "red_b", "red_c", "blue_a", "blue_b", "blue_c" };
    for(int i = 0; i < 6; ++i) {
        nw4r::lyt::Pane* pane = this->layout.GetPaneByName(digitPanes[i]);
        if(pane != nullptr) pane->flag &= ~1;
    }
    nw4r::lyt::Pane* dash = this->layout.GetPaneByName("hifun");
    ExtendedTeamID teams[TEAM_COUNT];
    const u32 count = GetRowTeams(teams);
    if(dash != nullptr && gap + 1 < count) RecolorDash(*dash, teams[gap], teams[gap + 1]);
    u32 totals[TEAM_COUNT];
    GetTotals(totals);
    this->Place(totals); //before Init's CtrlRaceBase::InitSelf (see CtrlRaceTeamTotal::Load)
}

void CtrlRaceTeamDash::Init() {
    LayoutUIControl::Init();
    u32 totals[TEAM_COUNT];
    GetTotals(totals);
    this->Place(totals);
}

//in the middle of its gap, at the row's size (its layout is the game's total's: at scale 1 its dash goes with digits 40 apart)
void CtrlRaceTeamDash::Place(const u32* totals) {
    RowLayout layout;
    GetRowLayout(totals, layout);
    this->placedKey = layout.key;
    this->placedShift = GetHUDShiftCount();
    if(this->gap + 1u >= layout.count) return;
    RowPlace place;
    GetRowPlace(layout, place);
    PlaceControl(*this, place.left[this->gap] + place.width[this->gap] + place.gap / 2.0f, place.y, place.size);
}

void CtrlRaceTeamDash::OnUpdate() {
    this->UpdatePausePosition();
    u32 totals[TEAM_COUNT];
    GetTotals(totals);
    RowLayout layout;
    GetRowLayout(totals, layout);
    if(layout.key != this->placedKey || GetHUDShiftCount() != this->placedShift) this->Place(totals);
}

}//namespace UI
}//namespace Pulsar
