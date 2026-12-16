#ifndef _SETTINGS_
#define _SETTINGS_
#include <kamek.hpp>
#include <MarioKartWii/UI/Section/RKSYSRequester.hpp>
#include <PulsarSystem.hpp>
#include <Config.hpp>
#include <Settings/SettingsParam.hpp>
#include <Settings/SettingsBinary.hpp>
#include <Ghost/GhostManager.hpp>

namespace Pulsar {
namespace Ghosts { class Mgr; }
namespace UI { class SettingsPanel; }
namespace Settings {

class Hook : public DoFuncsHook {
    static DoFuncsHook* settingsHooks;
public:
    Hook(Func& f) : DoFuncsHook(f, &settingsHooks) {}
    static void Exec() { DoFuncsHook::Exec(settingsHooks); }
};

class Mgr {
private:



    static Mgr* sInstance;
    static void SaveTask(void*);
    void Init(const u16* totalTrophyCount, const char* path);
    int GetSettingsBinSize(u32 trackCount) const;
    char filePath[IOS::ipcMaxPath];
    Binary* rawBin;


    TrackTrophy* FindTrackTrophy(u32 crc32, TTMode mode) const;
    void AdjustSections();
    u8& GetSettingByte(u32 pageIdx, u32 setting) const; //where a page's setting is saved, see Settings.cpp
    void SetSettingValue(Type type, u32 setting, u8 value);
    void SetUserSettingValue(UserType type, u32 setting, u8 value);
    void AdjustSectionsSizes();
    void InitNewPages(u32 firstPage); //gives the pages the file didn't have their first values, see Settings.cpp
    void InitNewUserPages(u32 firstUserPage); //same for the user pages
    void MoveExtendedTeamsSettings(); //from their old page to the host page and menu 2, once per file (see OldExtendedTeamsSettings)
    void MoveSettings(); //settings moved to another page take their old value, once per file (see SettingsMove)
    Binary* CreateFromOld(const Binary* old);
    void Update() {
        Hook::Exec();
        this->RequestSave();
    }
    void RequestSave() {
        System::sInstance->taskThread->Request(&Mgr::SaveTask, nullptr, 0);
    }
    void Save();
    void AddTrophy(u32 crc32, TTMode mode);
    void SetLastSelectedCup(PulsarCupId id) { this->rawBin->GetSection<MiscParams>().lastSelectedCup = id; }

public:
    Mgr() : rawBin(nullptr) {}
    static const Mgr& Get() { return *sInstance; }
    static bool IsLoaded() { return sInstance != nullptr && sInstance->rawBin != nullptr; } //the settings file is read: code that may run before it asks first

    bool HasTrophy(u32 crc32, TTMode mode) const;
    bool HasTrophy(PulsarId id, TTMode mode) const;
    u16 GetTotalTrophyCount(TTMode mode) const { return totalTrophyCount[mode]; }
    int GetTrophyCount(TTMode mode) const { return this->rawBin->GetSection<TrophiesHolder>().trophyCount[mode]; }
    PulsarCupId GetSavedSelectedCup() const { return this->rawBin->GetSection<MiscParams>().lastSelectedCup; }

    //GP
    static u8 GetGPStatus(u32 idx, u32 cc) {
        Mgr* mgr = Mgr::sInstance;
        GPSection& gp = mgr->rawBin->GetSection<GPSection>();
        return gp.gpStatus[idx].gpCCStatus[cc];
    }
    static GPRank ComputeRankFromStatus(u8 gpStatus) {
        return static_cast<GPRank>(gpStatus >> 2);
    }
    static u32 ComputeTrophyFromStatus(u8 gpStatus) {
        return gpStatus & 0b11;
    }
    static void SaveGPResult(RKSYSRequester* requester, u32 r4, u32 r5, u32 r6, u32 r7, u32 r8, u32 r9, bool isNew);
    u8 GetSettingValue(Type type, u32 setting) const;
    u8 GetUserSettingValue(UserType type, u32 setting) const;
    //the host page's Game Mode (HostGameMode) as the settings page shows it: a value the scroller has no option for is Normal
    //the host's Game Mode (HostGameMode); Worldwide is Retro WFC's, so in a Direct Join room it is Normal (Settings.cpp)
    u8 GetHostGameMode() const;
    //the same for the friend room's mode bubble (PulROOM::liveGameMode): Worldwide on Online TT is HOSTLIVEMODE_OTTWORLDWIDE
    u8 GetHostLiveMode() const;
    //Host Always Wins and the host's Mii Heads as the host's rooms play them: a Mogi turns both off, a battle Mii Heads, whatever the page
    //has saved
    bool IsHostAlwaysWins() const {
        return this->GetHostGameMode() != HOSTGAMEMODE_MOGI && this->GetSettingValue(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_HOSTWINS) != HOSTSETTING_HOSTWINS_DISABLED;
    }
    bool AreHostMiiHeadsAllowed() const {
        const u8 mode = this->GetHostGameMode();
        return mode != HOSTGAMEMODE_MOGI && mode != HOSTGAMEMODE_BATTLE
            && this->GetSettingValue(SETTINGSTYPE_HOST, SETTINGHOST_ALLOW_MIIHEADS) != HOSTSETTING_ALLOW_MIIHEADS_DISABLED;
    }
    //a setting changed outside the settings panel (the cup select's CT order popup): the settings hooks run and the file is saved
    static void ChangeSetting(Type type, u32 setting, u8 value) {
        sInstance->SetSettingValue(type, setting, value);
        sInstance->Update();
    }
    //a setting no settings hook reads, changed mid-race (the time trial pause menu's Item Wheel): set and the file saved, without running the
    //hooks (one of them sets the music's volume)
    static void SaveSetting(Type type, u32 setting, u8 value) {
        sInstance->SetSettingValue(type, setting, value);
        sInstance->RequestSave();
    }
    static void Create();


private:
    u16 totalTrophyCount[4];
    u32 pulsarPageCount;
    u32 userPageCount;

    friend class System;
    friend class UI::SettingsPanel;
    //Two ghosts functions which save the settings
    friend bool Ghosts::Mgr::SaveGhost(const RKSYS::LicenseLdbEntry& entry, u32 ldbPosition, bool isFlap);
    friend void Ghosts::Mgr::CreateAndSaveFiles(Ghosts::Mgr* manager);
};
}//namespace Settings
}//namespace Pulsar



#endif