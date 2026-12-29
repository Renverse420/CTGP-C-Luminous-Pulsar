#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBase.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <Extensions/SP/SaveStateManager.hpp>
#include <IO/SpareMemory.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/CtrlRaceBase/WideHUD.hpp>
#include <UI/UI.hpp>

/*Live Gap (2026-12-27), a setting: the time to the ghost during a whole time trial, not only at the end of a lap, and in races the time to the racer ahead
and to the one behind. A lap has 256 marks (a part of the way, as the game counts it for the positions), and each racer's time at them is noted. The gap is
the time between two racers at the last mark the one behind has passed; one that is stuck has it counted on. It only reads: a ghost set with it is as good as
any*/
namespace Pulsar {
namespace UI {

static const u32 marksPerLap = 256;
static const u32 markCount = 2 * marksPerLap; //those of the last 2 laps
static const u32 maxRacers = 12;
static const float msPerFrame = 1001.0f / 60.0f;

struct Passages { //one racer's
    bool Has(s32 mark) const { return mark > this->first && mark <= this->last && this->last - mark < static_cast<s32>(markCount); }

    float frames[markCount]; //when it passed the marks, by the mark's number modulo markCount
    s32 first; //the first and the last mark noted
    s32 last;
    float completion; //a frame ago
};
static Passages* passages = nullptr; //maxRacers of them, 25 KB, once a race asks for them
static float raceFrame = 0.0f;

static bool IsTimeTrial() {
    const GameMode mode = Racedata::sInstance->racesScenario.settings.gamemode;
    return mode == MODE_TIME_TRIAL || mode == MODE_GHOST_RACE;
}

static u32 GetLineCount() { //what the race HUD shows of it: nothing, the ghost or the racer ahead, both ahead and behind
    const u8 setting = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_GAP);
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    if(setting == LIVEGAP_DISABLED || scenario.localPlayerCount > 1 || scenario.playerCount < 2 || scenario.playerCount > maxRacers) return 0;
    if(IsTimeTrial()) return 1;
    const GameMode mode = scenario.settings.gamemode;
    if(setting != LIVEGAP_ALWAYS || mode == MODE_BATTLE || mode == MODE_PUBLIC_BATTLE || mode == MODE_PRIVATE_BATTLE || mode == MODE_MISSION_TOURNAMENT) return 0;
    return 2;
}

bool HasLiveGap() { return GetLineCount() != 0; }

static void ResetPassages() {
    raceFrame = 0.0f;
    if(passages != nullptr) for(u32 i = 0; i < maxRacers; ++i) passages[i].first = passages[i].last = -1;
}

static void NotePassages() {
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    if(passages == nullptr || raceinfo == nullptr || raceinfo->stage != RACESTAGE_RACE || GetLineCount() == 0) return;
    const u32 count = Racedata::sInstance->racesScenario.playerCount;
    raceFrame += 1.0f;
    for(u32 i = 0; i < count; ++i) {
        Passages& own = passages[i];
        float completion = raceinfo->players[i]->raceCompletionMax; //1 at the start line, 2 a lap later
        const bool isUsedRun = i == 0 && SP::IsRunUsed(); //a time trial whose player took the kart back: it passes those marks again
        if(isUsedRun) completion = raceinfo->players[i]->raceCompletion;
        const s32 mark = static_cast<s32>(completion * marksPerLap);
        if(isUsedRun && mark < own.last && mark >= own.first) own.last = mark;
        if(own.last < 0) own.first = own.last = mark; //where it stands on the grid: not passed
        else if(mark > own.last) {
            s32 next = own.last + 1;
            if(mark - next >= static_cast<s32>(markCount)) next = mark - markCount + 1;
            for(; next <= mark; ++next) { //between the last frame and this one
                const float part = (static_cast<float>(next) / marksPerLap - own.completion) / (completion - own.completion);
                own.frames[next % markCount] = raceFrame - 1.0f + part;
            }
            own.last = mark;
        }
        own.completion = completion;
    }
}
static RaceFrameHook notePassagesHook(NotePassages);

//how many milliseconds the one behind comes after the one ahead: the time between them at the last mark it has passed, or since the one ahead was at the next
//mark, once that is more: then it is slower. So the number stays as it is from mark to mark at the same speed, and never jumps. false: nothing to compare
static bool GetGap(u32 ahead, u32 behind, s32& ms) {
    const Passages& first = passages[ahead];
    const Passages& second = passages[behind];
    const s32 place = static_cast<s32>(Raceinfo::sInstance->players[behind]->raceCompletion * marksPerLap);
    const bool isBack = place < second.last; //it drove back, or was put back
    const s32 mark = isBack ? place : second.last;
    const bool isBoth = !isBack && mark > second.first && first.Has(mark);
    const bool isNext = first.Has(mark + 1);
    if(!isBoth && !isNext) return false;
    float frames = isBoth ? second.frames[mark % markCount] - first.frames[mark % markCount] : 0.0f;
    if(isNext) {
        const float since = raceFrame - first.frames[(mark + 1) % markCount];
        if(since > frames) frames = since;
    }
    ms = frames > 0.0f ? static_cast<s32>(frames * msPerFrame) : 0; //0: just overtaken
    return true;
}
//the same with the ghost, less than 0 while the player is ahead of it
static bool GetGhostGap(u32 racer, u32 ghost, s32& ms) {
    const Passages& own = passages[racer];
    const Passages& other = passages[ghost];
    bool isBehind = own.last < other.last;
    if(own.last == other.last) isBehind = own.frames[own.last % markCount] > other.frames[own.last % markCount];
    if(isBehind) return GetGap(ghost, racer, ms);
    if(!GetGap(racer, ghost, ms)) return false;
    ms = -ms;
    return true;
}

static bool IsPauseMenuUp() { //also while it opens
    const Page* page = SectionMgr::sInstance->curSection->GetTopLayerPage();
    if(page != nullptr) switch(page->pageId) {
        case PAGE_GP_PAUSE_MENU:
        case PAGE_TT_PAUSE_MENU:
        case PAGE_VS_RACE_PAUSE_MENU:
        case PAGE_BATTLE_PAUSE_MENU:
        case PAGE_GHOST_RACE_PAUSE_MENU: //a ghost from the Mario Kart Channel
        case PAGE_GHOST_REPLAY_PAUSE_MENU:
            return true;
    }
    return false;
}

//where it is: in time trials at the bottom, under the kart (where the user marked it), and at the top while the game's "Unable to create a ghost." is down
//there. In races always at the top: at the bottom the game warns of what comes from behind
class CtrlRaceLiveGap : public CtrlRaceBase {
public:
    static u32 Count() {
        const u32 count = GetLineCount();
        if(count == 0 || !HasRaceControl("PULLiveGap")) return 0;
        if(passages == nullptr) passages = EGG::Heap::alloc<Passages>(sizeof(Passages) * maxRacers, 4, GetSpareHeap(sizeof(Passages) * maxRacers, System::sInstance->heap));
        if(passages == nullptr) return 0;
        ResetPassages();
        return count;
    }
    static void Create(Page& page, u32 index, u32 count) {
        for(u32 i = 0; i < count; ++i) {
            CtrlRaceLiveGap* gap = new(CtrlRaceLiveGap);
            page.AddControl(index + i, *gap, 0);
            gap->Load(i);
        }
    }
    void OnUpdate() override {
        s32 ms;
        const bool isShown = !IsPauseMenuUp() && this->FindGap(ms); //the game's own displays slide out in a pause (UpdatePausePosition), which this layout can't
        if(isShown != this->isShown) {
            this->text->flag = isShown ? this->text->flag | 1 : this->text->flag & ~1;
            this->isShown = isShown;
        }
        if(!isShown) return;
        if(this->isGhosts) {
            const bool isAtTop = SP::IsGhostMessageUp();
            const float x = isAtTop ? -78.0f : this->bottom.x;
            float y = isAtTop ? 200.0f : this->bottom.y;
            y += GetHUDShiftY(y, HUDPART_LIVE_GAP);
            Vec3& place = this->positionAndscale[0].position;
            if(place.x != x || place.y != y) {
                place.x = x;
                place.y = y;
                this->CalcPositions();
            }
        }
        if(ms == this->shownMs) return;
        this->shownMs = ms;
        const bool isBehind = this->isGhosts ? ms > 0 : this->line == 0; //to the ghost, or to the racer ahead: that is what is missing
        const u32 size = ms < 0 ? -ms : ms;
        Text::Info info;
        info.intToPass[0] = size / 1000;
        info.intToPass[1] = size % 1000;
        u32 bmgId;
        if(this->isGhosts) bmgId = isBehind ? BMG_LIVEGAP_PLUS : BMG_LIVEGAP_MINUS;
        else bmgId = this->line == 0 ? BMG_LIVEGAP_AHEAD : BMG_LIVEGAP_BEHIND;
        this->SetMessage(bmgId, &info);
        GX::ColorS10& color = this->text->material->tevColours[1];
        color.r = isBehind ? 255 : 120;
        color.g = isBehind ? 110 : 255;
        color.b = isBehind ? 90 : 120;
        color.a = 255;
    }

private:
    void Load(u32 line) {
        this->hudSlotId = 0;
        this->line = line;
        this->isGhosts = IsTimeTrial();
        this->isShown = false;
        this->shownMs = 0x7FFFFFFF;
        TextBoxChars chars(16);
        ControlLoader loader(this);
        loader.Load(UI::raceFolder, "PULLiveGap", this->isGhosts ? "LiveGap_TT" : line == 0 ? "LiveGap_0" : "LiveGap_1", nullptr);
        this->bottom = this->positionAndscale[0].position;
        this->text = this->layout.GetPaneByName("number");
        this->text->alpha = 255; //the layout has 1: the game's time differences are faded in
        this->text->flag &= ~1;
    }
    bool FindGap(s32& ms) const {
        const Raceinfo* raceinfo = Raceinfo::sInstance;
        const u32 count = Racedata::sInstance->racesScenario.playerCount;
        const u32 racer = this->GetPlayerId();
        if(racer >= count || raceinfo->stage != RACESTAGE_RACE || (raceinfo->players[racer]->stateFlags & 0x2) != 0) return false; //0x2: over the line
        if(this->isGhosts) return GetGhostGap(racer, racer == 0 ? 1 : 0, ms);
        const u32 position = raceinfo->players[racer]->position; //1 for the first
        if(this->line == 0 ? position < 2 : position == 0 || position >= count) return false;
        const u32 other = raceinfo->playerIdInEachPosition[this->line == 0 ? position - 2 : position];
        if(other >= count || (raceinfo->players[other]->stateFlags & 0x10) != 0) return false; //0x10: no longer there
        return this->line == 0 ? GetGap(other, racer, ms) : GetGap(racer, other, ms);
    }

    nw4r::lyt::Pane* text;
    Vec3 bottom; //the brctr's place of LiveGap_TT
    s32 shownMs;
    u32 line; //0: to the ghost or the racer ahead, 1: to the one behind
    bool isGhosts;
    bool isShown;
};
static CustomCtrlBuilder liveGapBuilder(CtrlRaceLiveGap::Count, CtrlRaceLiveGap::Create);

}//namespace UI
}//namespace Pulsar
