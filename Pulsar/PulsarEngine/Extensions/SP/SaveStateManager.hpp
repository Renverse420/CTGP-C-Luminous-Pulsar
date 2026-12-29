#pragma once

#include <kamek.hpp>
#include <MarioKartWii/System/Identifiers.hpp>
#include <Extensions/SP/KartSaveState.hpp>

/*
Save states and the item wheel in time trials, ported from mkw-sp (github.com/mkw-sp/mkw-sp: payload/sp/SaveStateManager, payload/game/kart/
KartSaveState, payload/game/item/KartItem and ItemInventory, payload/game/ui/page/RaceMenuPage and TaRaceMenuPage) on 2026-12-16:
  - the time trial pause menu's Save States & Item Wheel switches both on or off (one button since 2026-12-16, the user's wish; off
    whenever the game starts, not in the settings file). While it's on, Save State and Load State are out under it (SaveStatePause.cpp,
    RaceAssets' PauseMenuTimeAttackSP.brctr) and a Classic Controller's - also saves (tapped) or loads (held 1 s), as in mkw-sp
  - and each press of GameCube Y, Classic ZL, Wii Remote + Nunchuk D-Pad Down or Wii Wheel - gives the next item (SaveStateHooks.cpp)
  - and holding GameCube Z, Classic ZR, Wii Remote + Nunchuk - or Wii Wheel - rewinds: the kart goes back over the last 20 s, for as long as
    it's held (2026-12-27, not mkw-sp's; Rewind.cpp)
  - a run in which a state was loaded or the item wheel was used saves no ghost, no record and no trophy, and the HUD says so; other runs
    save as usual (the user's choice; mkw-sp blocks ghosts whenever its wheel setting is on, and never for loaded states)
What a state holds is Beta 77's KartSaveState, more than mkw-sp's: also the drift charge, tricks, wheelies, the kart's status bits, the lap
and checkpoint, and the camera, so a load doesn't confuse the lap count
*/
namespace Pulsar {
namespace SP {

bool IsActive(); //a time trial the local player drives (not a replay, not online): the pause menu has the buttons, the hooks run
bool IsSaveStatesOn(); //the pause menu's Save States & Item Wheel switch: save states and the item wheel (off at each game start)
void SetSaveStates(bool isOn);
bool IsGhostMessageUp(); //the race HUD's "Unable to create a ghost.", at the bottom; also while a pause menu hides it
bool IsRunUsed(); //a state was loaded or the item wheel used in this run: no ghost, record or trophy
bool SaveState(); //false: not now (not racing, out of bounds or respawning)
bool LoadState(); //false: no state saved in this race yet, or not now
void SetRunUsed(); //by a rewind
bool IsKartRespawning(); //out of bounds or respawning: a state is neither saved nor loaded then
//the item wheel's button on that controller while the wheel is on: MiscRace's names toggle (the same buttons) leaves it alone
bool TakesButton(ControllerType type, u16 button);

//each race frame of such a time trial while the switch is on: notes where the kart is, or takes it back while the button is held. true once a Wii Wheel's
//- was only tapped: that is for the item wheel
bool UpdateRewind(ControllerType type, u16 buttons, u16& actions);
void ResetRewind();
void PrepareRewind(); //a race was loaded

class SaveStateManager {
public:
    void save();
    bool reload(); //false: nothing saved
    static bool SaveTo(KartSaveState& state); //false: no kart to save
    static bool LoadFrom(KartSaveState& state);
    void reset();
    bool hasState() const { return m_hasSaveState; }

    static SaveStateManager* Instance();

private:
    KartSaveState m_kartSaveState;
    bool m_hasSaveState;

    static SaveStateManager* s_instance;
};

} // namespace SP
} // namespace Pulsar
