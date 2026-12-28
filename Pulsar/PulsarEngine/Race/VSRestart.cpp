#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>

/*Restart in the pause menu of offline VS races and battles (2026-12-27), between Continue and Quit: the race menus' own Restart button (id 2, a time
trial's), which loads the same section again. Points and wins only count at the end of a race, so nothing of them changes. The buttons' places are in
RaceAssets' PULPauseVS.brctr and PULPauseVSMulti.brctr; a RaceAssets without them (a player's own, from an older beta) keeps the game's 2 buttons*/
namespace Pulsar {
namespace Race {

static bool IsMulti() { return Racedata::sInstance->racesScenario.localPlayerCount > 1; }

static bool HasRestart() {
    const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
    return sectionId >= SECTION_P1VS && sectionId <= SECTION_P4BATTLE && ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "button/ctrl/PULPauseVS.brctr") != nullptr;
}

static u32 GetButtonCount() { return HasRestart() ? 3 : 2; }
kmBranch(0x80633340, GetButtonCount); //Pages::VSPause
kmBranch(0x8063327c, GetButtonCount); //Pages::BattlePause

static const u32* GetButtons() { //Pages::RaceMenu's: 0 Continue, 2 Restart, 1 Quit
    static const u32 withRestart[] ={ 0, 2, 1 };
    static const u32 without[] ={ 0, 1 };
    return HasRestart() ? withRestart : without;
}
kmBranch(0x80633334, GetButtons);
kmBranch(0x80633270, GetButtons);

static const char* GetVSLayout() {
    if(HasRestart()) return IsMulti() ? "PULPauseVSMulti" : "PULPauseVS";
    return IsMulti() ? "PauseMenuVSMulti" : "PauseMenuVS";
}
kmBranch(0x8063330c, GetVSLayout);

static const char* GetBattleLayout() {
    if(HasRestart()) return IsMulti() ? "PULPauseVSMulti" : "PULPauseVS";
    return IsMulti() ? "PauseMenuBTMulti" : "PauseMenuBT";
}
kmBranch(0x80633248, GetBattleLayout);

}//namespace Race
}//namespace Pulsar
