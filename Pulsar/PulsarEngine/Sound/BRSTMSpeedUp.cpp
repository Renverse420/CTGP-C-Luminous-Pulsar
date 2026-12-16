#include <kamek.hpp>
#include <MarioKartWii/Race/Raceinfo/Raceinfo.hpp>
#include <MarioKartWii/Audio/RSARPlayer.hpp>
#include <MarioKartWii/Audio/RaceMgr.hpp>
#include <MarioKartWii/Audio/AudioManager.hpp>
#include <MarioKartWii/Audio/Actors/KartActor.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceGhostDiffTime.hpp>
#include <Settings/Settings.hpp>


/*Music speedup:
When the player reaches the final lap (if the track has >1 laps) and if the setting is set, the music will
speedup instead of transitioning to the _f file. The jingle will still play.
*/

namespace Pulsar {
namespace Sound {

using namespace nw4r;
static void MusicSpeedup(Audio::RaceRSARPlayer* rsarSoundPlayer, u32 jingle, u8 hudSlotId) {
    //static u8 hudSlotIdFinalLap;

    u8 isSpeedUp = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_SPEEDUP);
    Audio::RaceMgr* raceAudioMgr = Audio::RaceMgr::sInstance;
    const u8 maxLap = raceAudioMgr->maxLap;
    const u8 curLap = raceAudioMgr->lap;
    const RacedataSettings& raceDataSettings = Racedata::sInstance->racesScenario.settings;
    //const u8 idFirstFinalLap = hudSlotIdFinalLap;
    if(maxLap == 1) return;
    if(maxLap == raceDataSettings.lapCount) {

        register Audio::KartActor* kartActor;
        asm(mr kartActor, r29;);
        snd::detail::BasicSound& sound =  kartActor->soundArchivePlayer->soundPlayerArray[0].soundList.GetFront();
        if(isSpeedUp == RACESETTING_SPEEDUP_ENABLED || sound.soundId == SOUND_ID_GALAXY_COLOSSEUM) {
            const Raceinfo* raceInfo = Raceinfo::sInstance;
            const Timer& raceTimer = raceInfo->timerMgr->timers[0];
            const Timer& playerTimer = raceInfo->players[raceDataSettings.hudPlayerIds[hudSlotId]]->lapSplits[maxLap - 2];
            const Timer difference = CtrlRaceGhostDiffTime::SubtractTimers(raceTimer, playerTimer);
            if(difference.minutes < 1 && difference.seconds < 5) {
                sound.ambientParam.pitch += 0.0002f;
            }
            if(maxLap != curLap) rsarSoundPlayer->PlaySound(SOUND_ID_FINAL_LAP, hudSlotId);
        }
        else if((maxLap != curLap) && (raceAudioMgr->raceState == 0x4 || raceAudioMgr->raceState == 0x6)) {
            raceAudioMgr->SetRaceState(Audio::RACE_STATE_FAST);
        }
    }
    else if(maxLap != curLap) {
        rsarSoundPlayer->PlaySound(SOUND_ID_NORMAL_LAP, hudSlotId);
        //hudSlotIdFinalLap = raceAudioMgr->playerIdFirstLocalPlayer;
    }
    return;
}
kmCall(0x8070b2f8, MusicSpeedup);
kmWrite32(0x8070b2c0, 0x60000000);
kmWrite32(0x8070b2d4, 0x60000000);

/*A battle has no laps: its music changes to the fast version when the timer comes down to the last minute, which is where a battle's
normal state calls SetRaceState in Audio::RaceMgr::CheckRaceState. With the setting, the music speeds up instead, as on a race's
final lap: the jingle plays over it and the pitch goes up for 5 seconds. The state goes straight to the fast music's (6, after the
jingle's 5), which is the one that beeps through the last 10 seconds.
Without the setting the game changes the music itself; a custom arena has no fast file, so its normal one is played faster
(SlotExpansion/BRSTMExpansion.cpp)*/
static u32 battleSpeedupFrames = 0; //what is left of the 5 seconds

static void BattleFastMusic(Audio::RaceMgr& raceAudioMgr, Audio::RaceState state) {
    const u8 isSpeedUp = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_SPEEDUP);
    if(isSpeedUp != RACESETTING_SPEEDUP_ENABLED) {
        raceAudioMgr.SetRaceState(state);
        return;
    }
    battleSpeedupFrames = 5 * 60;
    Audio::RSARPlayer::sInstance->PlaySound(SOUND_ID_FINAL_LAP, 0xFF); //no player's own sound, as the game's last beeps
    raceAudioMgr.raceState = static_cast<Audio::RaceState>(Audio::RACE_STATE_FAST + 1);
}
kmCall(0x8071284c, BattleFastMusic);

static void BattleSpeedupFrame() {
    if(battleSpeedupFrames == 0) return;
    --battleSpeedupFrames;
    const Audio::RaceMgr* raceAudioMgr = Audio::RaceMgr::sInstance;
    if(raceAudioMgr == nullptr || raceAudioMgr->raceState == Audio::RACE_STATE_FINISHED) { //the battle ended in those 5 seconds
        battleSpeedupFrames = 0;
        return;
    }
    snd::SoundPlayer& musicPlayer = Audio::Manager::sInstance->soundArchivePlayer->soundPlayerArray[0];
    if(!musicPlayer.soundList.IsEmpty()) musicPlayer.soundList.GetFront().ambientParam.pitch += 0.0002f;
}
static RaceFrameHook BattleSpeedupHook(BattleSpeedupFrame);

static void ResetBattleSpeedup() {
    battleSpeedupFrames = 0;
}
static RaceLoadHook BattleSpeedupReset(ResetBattleSpeedup);

}//namespace Sound
}//namespace Pulsar