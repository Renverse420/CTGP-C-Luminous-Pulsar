#include <core/nw4r/snd.hpp>
#include <MarioKartWii/Audio/RSARPlayer.hpp>
#include <MarioKartWii/Audio/SinglePlayer.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/Race/Raceinfo/Raceinfo.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Race/HoldRestart.hpp>
#include <Settings/Settings.hpp>

//Hold to Restart (2026-12-27): what the time trial pause menu's Restart does, without the menu. The names button (MiscRace.cpp) is the one held
namespace Pulsar {
namespace Race {

static const u32 holdFrames = 30; //half a second
static const u32 letGoFrames = 3;
static u32 heldFrames = 0;
static u32 upFrames = 0; //the button has to be up first in every run, or one still held from the run before would restart this one too

static void ResetHold() {
    heldFrames = 0;
    upFrames = 0;
}
static RaceLoadHook resetHoldHook(ResetHold);

bool IsHoldRestartOn() {
    if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_HOLDRESTART) != SETTING_ON) return false;
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    return scenario.settings.gamemode == MODE_TIME_TRIAL && scenario.players[0].playerType == PLAYER_REAL_LOCAL && !System::sInstance->IsContext(PULSAR_MODE_OTT)
        && raceinfo != nullptr && (raceinfo->players[0]->stateFlags & 0x2) == 0 //0x2: over the line
        && (raceinfo->stage == RACESTAGE_COUNTDOWN || raceinfo->stage == RACESTAGE_RACE); //before that the race sees no buttons
}

static void Restart() { //the pause menu's (8085b024), whose section is a time trial's or a ghost race's
    SectionMgr* mgr = SectionMgr::sInstance;
    if(mgr->nextSectionId != SECTION_NONE) return; //on its way somewhere already
    const SectionId sectionId = mgr->curSection->sectionId;
    static_cast<Audio::RaceRSARPlayer*>(Audio::RSARPlayer::sInstance)->PlayEndRaceMenuButtonClickSound();
    Audio::SinglePlayer::sInstance->PrepareSound(Section::GetSoundId(sectionId), true);
    Racedata::sInstance->menusScenario.settings.gametype = static_cast<GameType>(0); //no replay
    mgr->SetNextSection(sectionId, 0);
    mgr->RequestSceneReinit(0, 0xff);
}

bool CountHoldRestart(bool isHeld) {
    if(isHeld) {
        if(upFrames < letGoFrames) upFrames = 0;
        else if(++heldFrames == holdFrames) Restart();
        return false;
    }
    const bool isTap = heldFrames != 0 && heldFrames < holdFrames;
    heldFrames = 0;
    if(upFrames < letGoFrames) ++upFrames;
    return isTap;
}

}//namespace Race
}//namespace Pulsar
