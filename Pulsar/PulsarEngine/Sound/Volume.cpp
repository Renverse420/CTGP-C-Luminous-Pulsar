#include <kamek.hpp>
#include <core/nw4r/snd.hpp>
#include <Settings/Settings.hpp>
#include <Settings/SettingsParam.hpp>

/*Music Volume and Volume, 0 to 10 each (2026-12-27), on the HUD & Sound settings. Music Volume took the place of Disable Music, which is its 0.
Both only multiply what the game has worked out, where it hands that on: a pause still halves the music, and a change on the settings page is heard at once*/
extern "C" void AXSetMasterVolume(u16 volume); //80126608

namespace Pulsar {
namespace Sound {

static u32 GetVolume(u32 setting) {
    if(!Settings::Mgr::IsLoaded()) return maxVolume; //sounds already play while the game starts
    const u32 volume = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDSOUND, setting);
    return volume < maxVolume ? volume : maxVolume;
}

//Audio::PlayersVolumeMgr::Calc, every frame for each of the 11 sound players; the first one plays the music
static void SetPlayerVolume(nw4r::snd::SoundPlayer& player, float volume) {
    register u32 idx;
    asm(mr idx, r29;);
    if(idx == 0) volume *= static_cast<float>(GetVolume(SETTINGHUDSOUND_SCROLL_MUSIC)) / maxVolume;
    player.SetVolume(volume);
}
kmCall(0x8070f438, SetPlayerVolume);

//nw4r's AxManager::Update, for every piece of sound
static void SetMasterVolume(u16 volume) {
    AXSetMasterVolume(static_cast<u16>(volume * GetVolume(SETTINGHUDSOUND_SCROLL_SOUND) / maxVolume));
}
kmCall(0x80088e6c, SetMasterVolume);

}//namespace Sound
}//namespace Pulsar
