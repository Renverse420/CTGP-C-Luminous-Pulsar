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
class IO;
namespace Ghosts { class Mgr; }
namespace UI { class SettingsPanel; }
namespace Settings {

//Since Beta 100 a track's trophies are a file in its ghost folder, "Trophy.pul" next to its leaderboard, as Retro Rewind keeps them (in its own folder there), and
//no longer in the settings file (TrophiesHolder, which stays as it was but is no longer read or written): see Settings.cpp. Retro Rewind's layout
struct TrophyFile {
    static const u32 fileMagic = 'TRPH';
    static const u32 fileVersion = 1;
    Pulsar::SectionHeader header; //size: sizeof(TrophyFile)
    u32 crc32; //0xC the track's, as its folder's name
    u8 variantIdx; //0x10 always 0: a variant's expert gives its track the trophy
    u8 hasTrophy[4]; //0x11 per TTMode
    u8 reserved[3];
}; //0x18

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

    //The trophies (see TrophyFile), read once at the start of the game
    u8* trophyFlags; //per track place (CupsConfig::ConvertTrack_IdxToPulsarId): bit 1 << TTMode
    u16 trophyCount[4]; //the tracks with one, per TTMode
    volatile bool areTrophiesCounted; //the task thread sets it
    IO* trophyIO; //its own: the ghosts' files are written on the task thread with IO::sInstance
    PulsarId trophyToSave; //the track AddTrophy gave one, for SaveTrophy
    void LoadTrophies();
    void MoveTrophiesToFiles(); //once per settings file: the trophies its TrophiesHolder had (SETTINGSMOVE2_TROPHYFILES)
    s32 GetTrophyIdx(PulsarId id) const; //-1 if it has no place
    void GetTrophyPath(char* path, PulsarId id) const;
    bool ReadTrophyFile(PulsarId id, u8& flags) const;
    void StartTrophies(); //Init: their memory, then LoadTrophies on the task thread (at once while MoveTrophiesToFiles has work)
    static void LoadTrophiesTask(Mgr* self);
    bool WriteTrophyFile(PulsarId id) const;
    void CountTrophies();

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
    static bool HasSection(const Binary& file, u32 index, u32 magic, u32 size);
    static bool IsWhole(const Binary& file, u32 size);
    static bool KeepSettings(Binary& file, const Binary& broken, u32 size);
    void Update() {
        Hook::Exec();
        this->RequestSave();
    }
    void RequestSave() {
        System::sInstance->taskThread->Request(&Mgr::SaveTask, nullptr, 0);
    }
    void Save();
    void AddTrophy(PulsarId id, TTMode mode); //the main thread, when a time beats the expert
    void SaveTrophy(); //the task thread, after the ghost: the file of the track AddTrophy gave one
    void SetLastSelectedCup(PulsarCupId id) { this->rawBin->GetSection<MiscParams>().lastSelectedCup = id; }

public:
    Mgr() : rawBin(nullptr), trophyFlags(nullptr), areTrophiesCounted(false), trophyIO(nullptr), trophyToSave(PULSARID_NONE) {
        for(int i = 0; i < 4; ++i) this->trophyCount[i] = 0;
    }
    static const Mgr& Get() { return *sInstance; }
    u8 GetNotes() const; //SettingsMove2
    static void ChangeNotes(u8 added, u8 gone); //and saves the file
    static bool IsLoaded() { return sInstance != nullptr && sInstance->rawBin != nullptr; } //the settings file is read: code that may run before it asks first

    bool HasTrophy(PulsarId id, TTMode mode) const;
    bool HasCountedTrophies() const { return this->areTrophiesCounted; } //false for a moment at the start of the game
    u16 GetTotalTrophyCount(TTMode mode) const { return totalTrophyCount[mode]; }
    int GetTrophyCount(TTMode mode) const { //no more than there are experts, as before
        return this->trophyCount[mode] < this->totalTrophyCount[mode] ? this->trophyCount[mode] : this->totalTrophyCount[mode];
    }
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
    //Host Always Wins and the host's Mii Heads as the host's rooms play them: a Mogi and a battle turn both off, whatever the page has saved
    //(a battle's Host Always Wins since 2026-12-18, at the user's request: "make battle have host always on disabled")
    bool IsHostAlwaysWins() const {
        const u8 mode = this->GetHostGameMode();
        return mode != HOSTGAMEMODE_MOGI && mode != HOSTGAMEMODE_BATTLE
            && this->GetSettingValue(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_HOSTWINS) != HOSTSETTING_HOSTWINS_DISABLED;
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