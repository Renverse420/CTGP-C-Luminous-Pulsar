#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Kart/KartMovement.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBase.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/UI.hpp>

/*Drift Meter (2026-12-27), a setting: how far a drift is on its way to its mini-turbo, under the kart, as long as the kart drifts. A kart's bar goes on to
the super mini-turbo (and to the ultra one where a room has it), with a mark where the first one is ready; a bike only has the first. The colors are the
sparks'. It only reads*/
namespace Pulsar {
namespace UI {

static const float barWidth = 120.0f; //of the brlyt's back and fill panes
static const s16 miniTurboCharge = 270; //Kart::Movement: what the counters go up to
static const s16 superMiniTurboCharge = 300;
static const s16 ultraMiniTurboCharge = 550; //Race/UltraMiniTurbos.cpp

class CtrlRaceDriftMeter : public CtrlRaceBase {
public:
    static u32 Count() {
        if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_DRIFTMETER) != SETTING_ON || !HasRaceControl("PULDriftMeter")) return 0;
        const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
        const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
        u32 count = scenario.localPlayerCount;
        if(count == 0 && sectionId >= SECTION_WATCH_GHOST_FROM_CHANNEL && sectionId <= SECTION_WATCH_GHOST_FROM_MENU) count = 1; //the ghost's
        return count;
    }
    static void Create(Page& page, u32 index, u32 count) {
        const u32 screens = count == 3 ? 4 : count;
        for(u32 i = 0; i < count; ++i) {
            CtrlRaceDriftMeter* meter = new(CtrlRaceDriftMeter);
            page.AddControl(index + i, *meter, 0);
            char variant[0x20];
            snprintf(variant, 0x20, "DriftMeter_%u_%u", screens, i);
            meter->Load(variant, i);
        }
    }
    void OnUpdate() override {
        this->UpdatePausePosition(); //also what brings it onto the screen: the layout has race_null, which starts outside
        const u32 playerId = this->GetPlayerId();
        const Kart::Player* kart = nullptr;
        if(playerId < Racedata::sInstance->racesScenario.playerCount && Kart::Manager::sInstance != nullptr) kart = Kart::Manager::sInstance->players[playerId];
        const Kart::Movement* movement = nullptr;
        if(kart != nullptr) movement = kart->pointers.kartMovement;
        u32 state = 0; //no drift, or an automatic one; 1: on its way, 2 to 4: a mini-turbo, a super and an ultra one
        if(movement != nullptr && movement->driftState >= 1 && movement->driftState <= 4) state = movement->driftState;
        this->Show(state != 0);
        if(state == 0) return;
        const bool isBike = kart->pointers.values->isBike != 0;
        const s16 further = isBike ? 0 : System::sInstance->IsContext(PULSAR_UMTS) ? ultraMiniTurboCharge : superMiniTurboCharge;
        const float whole = static_cast<float>(miniTurboCharge + further);
        s32 charge = movement->mtCharge;
        if(charge > miniTurboCharge) charge = miniTurboCharge;
        if(further != 0 && state > 1) {
            charge = miniTurboCharge + movement->smtCharge;
            if(charge > miniTurboCharge + further) charge = miniTurboCharge + further;
        }
        this->panes[FILL]->size.x = barWidth * (static_cast<float>(charge) / whole);
        this->panes[MARK]->trans.x = barWidth * (static_cast<float>(miniTurboCharge) / whole - 0.5f);
        this->panes[MARK]->flag = isBike ? this->panes[MARK]->flag & ~1 : this->panes[MARK]->flag | 1;
        if(state != this->state) {
            static const u8 colors[5][3] = { { 0, 0, 0 }, { 215, 225, 235 }, { 50, 150, 255 }, { 255, 150, 30 }, { 200, 70, 255 } };
            SetColor(*this->panes[FILL], colors[state][0], colors[state][1], colors[state][2], 255);
            this->state = state;
        }
    }

private:
    enum { FRAME, BACK, FILL, MARK, PANE_COUNT };

    static void SetColor(nw4r::lyt::Pane& pane, u8 r, u8 g, u8 b, u8 a) {
        GX::ColorS10& color = pane.material->tevColours[1];
        color.r = r;
        color.g = g;
        color.b = b;
        color.a = a;
    }
    void Load(const char* variant, u8 id) {
        static const char* const names[PANE_COUNT] = { "frame", "back", "fill", "mark" };
        this->hudSlotId = id;
        ControlLoader loader(this);
        loader.Load(UI::raceFolder, "PULDriftMeter", variant, nullptr);
        for(u32 i = 0; i < PANE_COUNT; ++i) this->panes[i] = this->layout.GetPaneByName(names[i]);
        SetColor(*this->panes[FRAME], 0, 0, 0, 170);
        SetColor(*this->panes[BACK], 60, 60, 60, 170);
        SetColor(*this->panes[MARK], 255, 255, 255, 220);
        this->state = 0;
        this->isShown = true;
        this->Show(false);
    }
    void Show(bool isShown) {
        if(isShown == this->isShown) return;
        for(u32 i = 0; i < PANE_COUNT; ++i) this->panes[i]->flag = isShown ? this->panes[i]->flag | 1 : this->panes[i]->flag & ~1;
        this->isShown = isShown;
    }

    nw4r::lyt::Pane* panes[PANE_COUNT];
    u32 state;
    bool isShown;
};
static CustomCtrlBuilder driftMeterBuilder(CtrlRaceDriftMeter::Count, CtrlRaceDriftMeter::Create);

}//namespace UI
}//namespace Pulsar
