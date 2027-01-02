#include <Settings/Settings.hpp>
#include <PulsarSystem.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <IO/IO.hpp>
#include <DirectJoin/DirectJoin.hpp>

namespace Pulsar {
namespace Settings {

DoFuncsHook* Hook::settingsHooks = nullptr;

Mgr* Mgr::sInstance = nullptr;

u8 Mgr::GetHostGameMode() const {
    const u8 mode = Params::GetValidScrollerValue(SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_GAMEMODE - Params::maxRadioCount,
        this->GetSettingValue(SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_GAMEMODE));
    //a Direct Join room never turns into a Retro WFC worldwide (Network/FriendRoomRegional.cpp), and its host settings don't offer them
    if(mode == HOSTGAMEMODE_WORLDWIDE && DirectJoin::Mgr::IsActive()) return HOSTGAMEMODE_NORMAL;
    return mode;
}

u8 Mgr::GetHostLiveMode() const {
    const u8 mode = this->GetHostGameMode();
    if(mode == HOSTGAMEMODE_WORLDWIDE && this->GetSettingValue(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_WORLDWIDE) == HOSTWORLDWIDE_OTT) {
        return HOSTLIVEMODE_OTTWORLDWIDE;
    }
    return mode;
}

void Mgr::SaveTask(void*) {
    sInstance->Save();
}

int Mgr::GetSettingsBinSize(u32 trackCount) const {

    u32 size = sizeof(BinaryHeader) + sizeof(u32) * (Binary::sectionCount - 1)
        + sizeof(PagesHolder) + sizeof(Page) * (this->pulsarPageCount + this->userPageCount - 1)
        + sizeof(MiscParams)
        + sizeof(TrophiesHolder) + sizeof(TrackTrophy) * (trackCount - 1)
        + sizeof(GPSection) + sizeof(GPCupStatus) * (trackCount / 4 - 1);
    return size;
}

void Mgr::Save() {
    IO* io = IO::sInstance;
    io->OpenFile(this->filePath, FILE_MODE_WRITE);
    io->Overwrite(this->rawBin->header.fileSize, this->rawBin);
    io->Close();
};

//the file stays loaded for good; whole blocks of 0x20 bytes, as the card and the console's memory are read and written in
static Binary* AllocBinary(u32 size) { return static_cast<Binary*>(System::AllocPermanent(nw4r::ut::RoundUp(size, 0x20))); }

//A file that was being written when the console lost its power, or Dolphin was closed by force, has its new beginning and its old end. If the number of tracks had
//changed, its parts aren't where the beginning says: the game ended with an error at every start, until the file was deleted (a test console's, 2026-12-31). The settings
//are in the beginning, so they are kept. The rest starts anew: the trophies have files of their own (TrophyFile)
static const u32 maxFileSize = 0x10000;

bool Mgr::HasSection(const Binary& file, u32 index, u32 magic, u32 size) {
    const u32 offset = file.header.offsets[index];
    if(offset < sizeof(BinaryHeader) || offset + sizeof(SectionHeader) > size) return false;
    const SectionHeader& header = *reinterpret_cast<const SectionHeader*>(ut::AddU32ToPtr(&file, offset));
    return header.magic == magic && header.size <= size && offset + header.size <= size + 0x20;
}

bool Mgr::IsWhole(const Binary& file, u32 size) {
    return HasSection(file, PagesHolder::index, PagesHolder::pageMagic, size) && HasSection(file, MiscParams::index, MiscParams::miscMagic, size)
        && HasSection(file, TrophiesHolder::index, TrophiesHolder::tropMagic, size) && HasSection(file, GPSection::index, GPSection::gpMagic, size);
}

bool Mgr::KeepSettings(Binary& file, const Binary& broken, u32 size) {
    if(!HasSection(broken, PagesHolder::index, PagesHolder::pageMagic, size) || !HasSection(broken, MiscParams::index, MiscParams::miscMagic, size)) return false;
    PagesHolder& pages = file.GetSection<PagesHolder>();
    const PagesHolder& oldPages = broken.GetSection<PagesHolder>();
    if(oldPages.pulsarPageCount != pages.pulsarPageCount || oldPages.userPageCount != pages.userPageCount) return false;
    memcpy(pages.pages, oldPages.pages, sizeof(Page) * (pages.pulsarPageCount + pages.userPageCount));
    MiscParams& params = file.GetSection<MiscParams>();
    const MiscParams& oldParams = broken.GetSection<MiscParams>();
    memcpy(params.extraSettings, oldParams.extraSettings, sizeof(params.extraSettings));
    params.lastSelectedCup = oldParams.lastSelectedCup;
    return true;
}

void Mgr::Init(const u16* totalTrophyCount, const char* path/*, const char *curMagic, u32 curVersion*/) {
    this->pulsarPageCount = Settings::Params::pulsarPageCount;
    this->userPageCount = Settings::Params::userPageCount;

    for(int i = 0; i < 4; ++i) this->totalTrophyCount[i] = totalTrophyCount[i];
    strncpy(this->filePath, path, IOS::ipcMaxPath);

    const u32 trackCount = CupsConfig::sInstance->GetEffectiveTrackCount();
    const u32 size = this->GetSettingsBinSize(trackCount);
    System* system = System::sInstance;
    IO* io = IO::sInstance;

    Binary* buffer;
    Binary* broken = nullptr;
    s32 read = 0;
    bool isKept = false;
    bool ret = io->OpenFile(this->filePath, FILE_MODE_READ_WRITE);
    if(!ret) {
        io->CreateAndOpen(this->filePath, FILE_MODE_READ_WRITE);
    }
    else {
        alignas(0x20) BinaryHeader header;
        ret = io->Read(sizeof(BinaryHeader), &header) == sizeof(BinaryHeader);
        if(header.magic != Binary::binMagic || header.fileSize < sizeof(BinaryHeader) || header.fileSize > maxFileSize) ret = false;
        else {
            buffer = AllocBinary(header.fileSize);
            io->Seek(0);
            read = io->Read(header.fileSize, buffer);
            if(header.version != Binary::curVersion) {
                buffer = this->CreateFromOld(buffer);
                if(buffer == nullptr) ret = false;
            }
            else if(read < static_cast<s32>(sizeof(BinaryHeader)) || !IsWhole(*buffer, read)) {
                OS::Report("Settings: the file is broken (%d of %d bytes)\n", read, header.fileSize);
                broken = buffer;
                ret = false;
            }
        }
    }
    if(!ret) {
        buffer = AllocBinary(size);
        new(buffer) Binary(this->pulsarPageCount, this->userPageCount, trackCount);
        if(broken != nullptr && read >= static_cast<s32>(sizeof(BinaryHeader))) isKept = KeepSettings(*buffer, *broken, read);
    }

    TrophiesHolder& trophies = buffer->GetSection<TrophiesHolder>();
    for(int i = 0; i < 4; ++i) {
        u32 curTotalCount = this->GetTotalTrophyCount(static_cast<TTMode>(i));
        if(trophies.trophyCount[i] > curTotalCount) trophies.trophyCount[i] = curTotalCount;
    }

    this->rawBin = buffer;
    this->AdjustSections();
    if(!ret && !isKept) { //a new file: every page is new
        this->InitNewPages(0);
        this->InitNewUserPages(0);
    }
    this->MoveExtendedTeamsSettings();
    this->MoveSettings();
    io->Overwrite(this->rawBin->header.fileSize, this->rawBin);
    io->Close();
    this->StartTrophies(); //after the settings file is closed: IO::sInstance has one file at a time
}

//Settings are numbered radios first, then scrollers from Params::maxRadioCount (the enums in SettingsParam.hpp).
//A Page only saves 6 of each, so the 7th and 8th radio/scroller of every page go in MiscParams' extraSettings; older files keep their values.
//A page's 9th radio (Beta 131) has a byte of its own after all of those, as the 4 of a page have no room between them
static const u32 extraRadioCount = 2;
static const u32 extraScrollerCount = Params::maxScrollerCount - Page::scrollerCount;
static const u32 extraSettingsPerPage = extraRadioCount + extraScrollerCount;
static const u32 ninthRadiosIdx = 0x40;
static_assert(Params::maxRadioCount == Page::radioCount + extraRadioCount + 1, "a 10th radio needs a place in the file");
//the last extra byte belongs to no page: the settings Mgr::MoveSettings has moved (SettingsMove). No version wrote it before (0 in every file)
static const u32 movedSettingsIdx = MiscParams::extraSettingsSize - 1;
//the second byte of marks (SettingsMove2), and the two bytes before it: its magic. No setting wrote there before Beta 98, but an older loader could
//leave other bytes in a new file, so the byte only counts with its magic
static const u32 movedSettings2Idx = MiscParams::extraSettingsSize - 2;
static const u32 movedSettings2MagicIdx = MiscParams::extraSettingsSize - 4;
static_assert(Params::pageCount * extraSettingsPerPage <= ninthRadiosIdx, "MiscParams has no room for every page's extra settings");
static_assert(ninthRadiosIdx + Params::pageCount <= movedSettings2MagicIdx, "MiscParams has no room for every page's 9th radio");

u8& Mgr::GetSettingByte(u32 pageIdx, u32 setting) const {
    Page& page = this->rawBin->GetSection<PagesHolder>().pages[pageIdx];
    u32 extraIdx;
    if(setting < Params::maxRadioCount) {
        if(setting < Page::radioCount) return page.radioSetting[setting];
        extraIdx = setting - Page::radioCount;
        if(extraIdx >= extraRadioCount) return this->rawBin->GetSection<MiscParams>().extraSettings[ninthRadiosIdx + pageIdx];
    }
    else {
        const u32 scrollerIdx = setting - Params::maxRadioCount;
        if(scrollerIdx < Page::scrollerCount) return page.scrollSetting[scrollerIdx];
        extraIdx = extraRadioCount + scrollerIdx - Page::scrollerCount;
    }
    return this->rawBin->GetSection<MiscParams>().extraSettings[pageIdx * extraSettingsPerPage + extraIdx];
}

u8 Mgr::GetNotes() const { return this->rawBin->GetSection<MiscParams>().extraSettings[movedSettings2Idx]; }
void Mgr::ChangeNotes(u8 added, u8 gone) {
    u8& notes = sInstance->rawBin->GetSection<MiscParams>().extraSettings[movedSettings2Idx];
    notes = notes & ~gone | added;
    sInstance->RequestSave();
}

u8 Mgr::GetSettingValue(Type type, u32 setting) const {
    return this->GetSettingByte(type, setting);
}
u8 Mgr::GetUserSettingValue(UserType type, u32 setting) const {
    return this->GetSettingByte(type + this->rawBin->GetSection<PagesHolder>().pulsarPageCount, setting);
}

void Mgr::SetSettingValue(Type type, u32 setting, u8 value) {
    this->GetSettingByte(type, setting) = value;
}
void Mgr::SetUserSettingValue(UserType type, u32 setting, u8 value) {
    this->GetSettingByte(type + this->rawBin->GetSection<PagesHolder>().pulsarPageCount, setting) = value;
}

//a HUD color's picker set to preset, and its Custom color (Red, Green and Blue) set to that preset's color, to start from
static void SetHUDColor(u8& picker, u8& red, u8& green, u8& blue, u8 preset) {
    picker = preset;
    const u8* color = Params::hudColorPresets[preset];
    red = color[0];
    green = color[1];
    blue = color[2];
}

//Gives the pages from firstPage on, which the file didn't have, their first values: 0 for every setting, except the HUD colors, which
//keep the presets the player had picked on the menu 2 page before the HUD color page (White for a new file, whose menu 2 page is new too).
//Pages added to the file come with whatever the memory held, so they need this
void Mgr::InitNewPages(u32 firstPage) {
    PagesHolder& pages = this->rawBin->GetSection<PagesHolder>();
    MiscParams& params = this->rawBin->GetSection<MiscParams>();
    for(u32 page = firstPage; page < pages.pulsarPageCount; ++page) {
        memset(&pages.pages[page], 0, sizeof(Page));
        memset(&params.extraSettings[page * extraSettingsPerPage], 0, extraSettingsPerPage);
        params.extraSettings[ninthRadiosIdx + page] = 0;
        if(page != SETTINGSTYPE_HUDCOLOR) continue;
        u8 top = this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_SCROLL_COLOR2);
        if(top >= Params::hudColorPresetCount) top = HUDCOLOR_WHITE; //what the HUD showed
        u8 bottom = this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_SCROLL_COLOR);
        if(bottom >= Params::hudColorPresetCount) bottom = HUDCOLOR_BLACK;
        SetHUDColor(this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_TOP), this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_TOP_RED),
            this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_TOP_GREEN), this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_TOP_BLUE), top);
        SetHUDColor(this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_BOTTOM), this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_BOTTOM_RED),
            this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_BOTTOM_GREEN), this->GetSettingByte(page, SETTINGHUDCOLOR_SCROLL_BOTTOM_BLUE), bottom);
    }
}

//Gives the user pages from firstUserPage on, which the file didn't have, 0 for every setting (Extended Teams' old page: off, not moved
//yet). They come after the Pulsar pages, and their 7th/8th settings too, by the page's index
void Mgr::InitNewUserPages(u32 firstUserPage) {
    PagesHolder& pages = this->rawBin->GetSection<PagesHolder>();
    MiscParams& params = this->rawBin->GetSection<MiscParams>();
    for(u32 user = firstUserPage; user < pages.userPageCount; ++user) {
        const u32 page = pages.pulsarPageCount + user;
        memset(&pages.pages[page], 0, sizeof(Page));
        memset(&params.extraSettings[page * extraSettingsPerPage], 0, extraSettingsPerPage);
        params.extraSettings[ninthRadiosIdx + page] = 0;
    }
}

//Extended Teams' settings had their own page (the user page SETTINGSTYPE_EXTENDEDTEAMS): on/off is on the host page now, Name Line and
//Offline Team Size on menu 2. Once per file they take the values players had picked on the old page, 0 (Disabled, Team, 2 players) if
//they never had it. That also clears what an older version had left in those bytes: the host page's row 4 was once "Start Worldwide", whose
//OPTWW would read as Enabled, and Offline Team Size's scroller has the byte of menu 2's old HUD Color (Bottom) picker, which InitNewPages
//has read by now if it needed it. Builds of 2026-12-10 moved them elsewhere first (OldExtendedTeamsMoved): a file one of them moved keeps
//the values picked there. The old page keeps its values, after the Pulsar pages as before (Init has given the file its user pages)
void Mgr::MoveExtendedTeamsSettings() {
    const u32 oldPage = this->rawBin->GetSection<PagesHolder>().pulsarPageCount + SETTINGSTYPE_EXTENDEDTEAMS;
    u8& moved = this->GetSettingByte(oldPage, OLDEXTENDEDTEAMS_RADIO_MOVED);
    if(moved == OLDEXTENDEDTEAMS_MOVED) return;
    u8& line = this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_RADIO_EXTENDEDTEAMSLINE);
    u8& players = this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_SCROLL_EXTENDEDTEAMSPLAYERS);
    u8& hostLine = this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OLDEXTENDEDTEAMSLINE);
    if(moved == OLDEXTENDEDTEAMS_MOVED_SIZE_RADIO) {
        players = line; //Name Line's byte had the team size
        line = hostLine;
    }
    else if(moved == OLDEXTENDEDTEAMS_MOVED_LINE_HOST) line = hostLine;
    else {
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_EXTENDEDTEAMS) = this->GetSettingByte(oldPage, OLDEXTENDEDTEAMS_RADIO_ENABLED);
        line = this->GetSettingByte(oldPage, OLDEXTENDEDTEAMS_RADIO_LINE);
        players = this->GetSettingByte(oldPage, OLDEXTENDEDTEAMS_SCROLL_PLAYERS);
    }
    hostLine = 0; //free again
    moved = OLDEXTENDEDTEAMS_MOVED;
}

//A setting moved to another page takes, once per file, the value players had picked in its old place (0 in a new file). The old place
//keeps it, so an older build still finds it there; a value picked since in the new place stays, as each move is marked done
void Mgr::MoveSettings() {
    u8& moved = this->rawBin->GetSection<MiscParams>().extraSettings[movedSettingsIdx];
    if((moved & SETTINGSMOVE_INPUTDISPLAY) == 0) {
        this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_RADIO_INPUT) = this->GetSettingByte(SETTINGSTYPE_MENU, SETTINGMENU_RADIO_OLDINPUT);
        moved |= SETTINGSMOVE_INPUTDISPLAY;
    }
    //Boot To Retro WFC takes the byte of menu 2's old HUD Color (Top) picker, which InitNewPages has read by now if it needed it
    if((moved & SETTINGSMOVE_MISCPAGE) == 0) {
        this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_RADIO_FASTMENUS) = this->GetSettingByte(SETTINGSTYPE_MENU, SETTINGMENU_RADIO_OLDFASTMENUS);
        this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_RADIO_OLDDISABLEMUSIC) = this->GetSettingByte(SETTINGSTYPE_MENU, SETTINGMENU_RADIO_OLDDISABLEMUSIC);
        this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_RADIO_OLDBRSAR) = this->GetSettingByte(SETTINGSTYPE_MENU, SETTINGMENU_RADIO_OLDBRSAR);
        this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_SCROLL_BOOT) = this->GetSettingByte(SETTINGSTYPE_MENU, SETTINGMENU_SCROLL_OLDBOOT);
        moved |= SETTINGSMOVE_MISCPAGE;
    }
    //Host Online TT (in what became Game Mode's radio) takes the host page's row 5, where builds of 2026-12-10 had Name Line:
    //MoveExtendedTeamsSettings, which Init runs first, has moved that out and cleared it
    if((moved & SETTINGSMOVE_OTTPAGE) == 0) {
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OLDGAMEMODE) = this->GetSettingByte(SETTINGSTYPE_OTT, SETTINGOTT_OLDONLINE);
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OTTCHANGECOMBO) = this->GetSettingByte(SETTINGSTYPE_OTT, SETTINGOTT_OLDALLOWCHANGECOMBO);
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OTTSOUNDS) = this->GetSettingByte(SETTINGSTYPE_OTT, SETTINGOTT_OLDMUTEPTANDPLAYERS);
        moved |= SETTINGSMOVE_OTTPAGE;
    }
    //the KO radios take the bytes of the host page's old CC and Tracks settings, which nothing reads any more (Host KO in what is now
    //SETTINGHOST_RADIO_OLDKO)
    if((moved & SETTINGSMOVE_KOPAGE) == 0) {
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OLDKO) = this->GetSettingByte(SETTINGSTYPE_KO, SETTINGKO_OLDENABLED);
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_KOFINAL) = this->GetSettingByte(SETTINGSTYPE_KO, SETTINGKO_OLDFINAL);
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_KOPERRACE) = this->GetSettingByte(SETTINGSTYPE_KO, SETTINGKO_OLDKOPERRACE);
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_RACESPERKO) = this->GetSettingByte(SETTINGSTYPE_KO, SETTINGKO_OLDRACESPERKO);
        moved |= SETTINGSMOVE_KOPAGE;
    }
    //Host Online TT and Host KO fused into Game Mode, in Host Online TT's byte: a bit for each that was on (an old Feather counts as on).
    //After the two moves above, as it uses what they put there. Host KO's byte is free again
    if((moved & SETTINGSMOVE_GAMEMODE) == 0) {
        u8& gameMode = this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OLDGAMEMODE);
        u8& hostKO = this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OLDKO);
        gameMode = (gameMode != OTTSETTING_ONLINE_DISABLED ? HOSTGAMEMODE_OTT : 0) | (hostKO != KOSETTING_DISABLED ? HOSTGAMEMODE_KO : 0);
        hostKO = 0;
        moved |= SETTINGSMOVE_GAMEMODE;
    }
    //Game Mode from its radio to a scroller, after the fusion above: Normal, Online TT and KO keep their values, and anything else becomes
    //Normal, OTT + KO (3: both bits), no longer offered, included, as 3 is Mogi on the scroller. The radio's byte is free again
    if((moved & SETTINGSMOVE_GAMEMODESCROLLER) == 0) {
        u8& oldGameMode = this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OLDGAMEMODE);
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_GAMEMODE) = oldGameMode <= HOSTGAMEMODE_KO ? oldGameMode : HOSTGAMEMODE_NORMAL;
        oldGameMode = 0;
        moved |= SETTINGSMOVE_GAMEMODESCROLLER;
    }
    //Speedometer from its radio to a scroller, where the options have other values. The radio keeps its own, for an older build (the pack's, when a
    //downloaded beta doesn't start)
    if((moved & SETTINGSMOVE_SPEEDOMETER) == 0) {
        static const u8 fromRadio[] ={ RACESETTING_SOM_CLASSIC_RIGHT, RACESETTING_SOM_LEFT, RACESETTING_SOM_RIGHT, RACESETTING_SOM_DISABLED,
            RACESETTING_SOM_CLASSIC_LEFT, RACESETTING_SOM_SP };
        const u8 radio = this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_RADIO_OLDSOM);
        this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_SCROLL_SPEEDOMETER) = radio < sizeof(fromRadio) ? fromRadio[radio] : RACESETTING_SOM_CLASSIC_RIGHT;
        moved |= SETTINGSMOVE_SPEEDOMETER;
    }
    if((moved & SETTINGSMOVE_MYSTUFF) == 0) {
        this->GetSettingByte(SETTINGSTYPE_MENU2, SETTINGMENU2_SCROLL_MYSTUFF) = MENUSETTING2_MYSTUFF_DISABLED;
        moved |= SETTINGSMOVE_MYSTUFF;
    }
    u8* extra = this->rawBin->GetSection<MiscParams>().extraSettings;
    if(extra[movedSettings2MagicIdx] != 'M' || extra[movedSettings2MagicIdx + 1] != '2') { //a file before Beta 98: nothing done yet
        extra[movedSettings2MagicIdx] = 'M';
        extra[movedSettings2MagicIdx + 1] = '2';
        extra[movedSettings2Idx] = 0;
    }
    u8& moved2 = extra[movedSettings2Idx];
    //Pack Music on once (Beta 98, when it became on by default; no setting since Beta 99): an older build still reads it
    if((moved2 & SETTINGSMOVE2_PACKMUSIC) == 0) {
        this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_RADIO_OLDBRSTM) = RACESETTING_BRSTM_ENABLED;
        moved2 |= SETTINGSMOVE2_PACKMUSIC;
    }
    //the 9th radios' bytes, which nothing used before Beta 131 but an older loader could have left something in: Smooth Netcode starts on Enabled
    if((moved2 & SETTINGSMOVE2_NINTHRADIOS) == 0) {
        memset(&extra[ninthRadiosIdx], 0, movedSettings2MagicIdx - ninthRadiosIdx);
        moved2 |= SETTINGSMOVE2_NINTHRADIOS;
    }
    if((moved2 & SETTINGSMOVE2_LISTED) == 0) {
        this->GetSettingByte(SETTINGSTYPE_HOST, SETTINGHOST_RADIO_LISTED) = HOSTLISTED_YES;
        moved2 |= SETTINGSMOVE2_LISTED;
    }
    //the HUD & Sound page in the KO page's place (after SETTINGSMOVE_KOPAGE, which read that one's values): everything as the game has it, and no music for
    //who had it off with Disable Music
    if((moved2 & SETTINGSMOVE2_HUDSOUND) == 0) {
        for(u32 i = 0; i < Params::maxRadioCount + Params::maxScrollerCount; ++i) this->GetSettingByte(SETTINGSTYPE_HUDSOUND, i) = 0;
        const bool isMusicOff = this->GetSettingByte(SETTINGSTYPE_RACE, SETTINGRACE_RADIO_OLDDISABLEMUSIC) == MENUSETTING_DISABLEMUSIC_ENABLED;
        this->GetSettingByte(SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_SCROLL_MUSIC) = isMusicOff ? 0 : maxVolume;
        this->GetSettingByte(SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_SCROLL_SOUND) = maxVolume;
        this->GetSettingByte(SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_SCROLL_NAMES) = gameNameTags;
        moved2 |= SETTINGSMOVE2_HUDSOUND;
    }
}

//---------------- trophies: a Trophy.pul in each track's ghost folder (TrophyFile, Settings.hpp) ----------------

static const char trophyFileName[] = "Trophy.pul";

//A file's 0x18 bytes in a buffer that has a whole cache line to itself: IOS reads and writes it in place
union TrophyBuffer {
    TrophyFile file;
    u8 line[0x20];
};

s32 Mgr::GetTrophyIdx(PulsarId id) const { //the reverse of CupsConfig::ConvertTrack_IdxToPulsarId
    const CupsConfig* cups = CupsConfig::sInstance;
    if(this->trophyFlags == nullptr || id == PULSARID_NONE) return -1;
    s32 idx;
    if(id < PULSARID_FIRSTCT) {
        if(!cups->HasRegs() || id >= 32) return -1;
        idx = id;
    }
    else idx = (id - PULSARID_FIRSTCT) + (cups->HasRegs() ? 32 : 0);
    return idx < cups->GetEffectiveTrackCount() ? idx : -1;
}

void Mgr::GetTrophyPath(char* path, PulsarId id) const {
    char folder[IOS::ipcMaxPath];
    CupsConfig::sInstance->GetTrackGhostFolder(folder, id, 0); //the track's own folder, also for its variants
    snprintf(path, IOS::ipcMaxPath, "%s/%s", folder, trophyFileName);
}

bool Mgr::ReadTrophyFile(PulsarId id, u8& flags) const {
    char path[IOS::ipcMaxPath];
    this->GetTrophyPath(path, id);
    IO* io = this->trophyIO;
    if(!io->OpenFile(path, FILE_MODE_READ)) return false;
    alignas(0x20) TrophyBuffer buffer;
    const TrophyFile& file = buffer.file;
    const bool isGood = io->Read(sizeof(TrophyBuffer), &buffer) >= static_cast<s32>(sizeof(TrophyFile)) && file.header.magic == TrophyFile::fileMagic
        && file.header.version == TrophyFile::fileVersion && file.crc32 == CupsConfig::sInstance->GetCRC32(id); //not another track's file
    io->Close();
    if(!isGood) return false;
    for(int mode = 0; mode < 4; ++mode) if(file.hasTrophy[mode] != 0) flags |= 1 << mode;
    return true;
}

bool Mgr::WriteTrophyFile(PulsarId id) const {
    const s32 idx = this->GetTrophyIdx(id);
    if(idx < 0) return false;
    IO* io = this->trophyIO;
    char path[IOS::ipcMaxPath];
    CupsConfig::sInstance->GetTrackGhostFolder(path, id, 0); //made when the track is first picked in a time trial: not there yet for a trophy of the settings file
    if(!io->FolderExists(path) && !io->CreateFolder(path)) return false;
    this->GetTrophyPath(path, id);

    alignas(0x20) TrophyBuffer buffer;
    memset(&buffer, 0, sizeof(TrophyBuffer));
    TrophyFile& file = buffer.file;
    file.header.magic = TrophyFile::fileMagic;
    file.header.version = TrophyFile::fileVersion;
    file.header.size = sizeof(TrophyFile);
    file.crc32 = CupsConfig::sInstance->GetCRC32(id);
    for(int mode = 0; mode < 4; ++mode) file.hasTrophy[mode] = (this->trophyFlags[idx] >> mode) & 1;
    if(!io->OpenFile(path, FILE_MODE_WRITE) && !io->CreateAndOpen(path, FILE_MODE_WRITE)) return false;
    const bool isWritten = io->Overwrite(sizeof(TrophyFile), &buffer) == static_cast<s32>(sizeof(TrophyFile));
    io->Close();
    return isWritten;
}

void Mgr::CountTrophies() {
    for(int mode = 0; mode < 4; ++mode) this->trophyCount[mode] = 0;
    const u32 count = CupsConfig::sInstance->GetEffectiveTrackCount();
    for(u32 idx = 0; idx < count; ++idx) {
        for(int mode = 0; mode < 4; ++mode) if(((this->trophyFlags[idx] >> mode) & 1) != 0) ++this->trophyCount[mode];
    }
    this->areTrophiesCounted = true;
}

//The trophies at the start of the game. Since Beta 124 their files are read on the task thread, so that the title screen doesn't wait for a try at each
//track's (572 of them: 0.07 s in Dolphin, more from an SD card); no page asks for a trophy in the game's first seconds, and the files are read with
//an IO of their own. At once, as before, while the settings file's trophies are still to be moved (MoveTrophiesToFiles saves the settings), or if the
//thread has no place for the task
void Mgr::LoadTrophiesTask(Mgr* self) { self->LoadTrophies(); }

void Mgr::StartTrophies() {
    const System* system = System::sInstance;
    const u32 count = CupsConfig::sInstance->GetEffectiveTrackCount();
    this->trophyIO = IO::CreateSeparate(IO::sInstance->type, system->heap, system->taskThread);
    this->trophyFlags = static_cast<u8*>(System::AllocPermanent(count));
    const bool isMoved = (this->rawBin->GetSection<MiscParams>().extraSettings[movedSettings2Idx] & SETTINGSMOVE2_TROPHYFILES) != 0;
    if(isMoved && system->taskThread->Request(&Mgr::LoadTrophiesTask, this, 0)) return;
    this->LoadTrophies();
    this->MoveTrophiesToFiles();
}

//Every track's file, once: a file each, also where there is none (Retro Rewind does the same)
void Mgr::LoadTrophies() {
    const CupsConfig* cups = CupsConfig::sInstance;
    const u32 count = cups->GetEffectiveTrackCount();

    const s64 start = OS::GetTime();
    u32 tried = 0;
    u32 found = 0;
    for(u32 idx = 0; idx < count; ++idx) {
        const PulsarId id = cups->ConvertTrack_IdxToPulsarId(idx);
        if(cups->GetCRC32(id) == 0) continue; //an empty place of a cup
        ++tried;
        if(this->ReadTrophyFile(id, this->trophyFlags[idx])) ++found;
    }
    this->CountTrophies();
    OS::Report("Pulsar: trophies: %d of %d tracks have a %s, %d of them at 150cc, read in %d ms\n", found, tried, trophyFileName, this->trophyCount[TTMODE_150],
        static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime() - start)));
}

//The trophies the settings file had (TrophiesHolder: a track's crc32, then a bool per TTMode) into their tracks' files, once: at the next start again if a file
//couldn't be written. The settings file keeps them as they were (an older beta still shows them)
void Mgr::MoveTrophiesToFiles() {
    u8& moved2 = this->rawBin->GetSection<MiscParams>().extraSettings[movedSettings2Idx]; //its magic is there: MoveSettings
    if((moved2 & SETTINGSMOVE2_TROPHYFILES) != 0) return;
    const CupsConfig* cups = CupsConfig::sInstance;
    const TrophiesHolder& old = this->rawBin->GetSection<TrophiesHolder>();
    const u32 slots = (old.header.size - sizeof(TrophiesHolder)) / sizeof(TrackTrophy) + 1;
    const u32 trackCount = this->rawBin->GetSection<MiscParams>().trackCount;
    const u32 oldCount = trackCount < slots ? trackCount : slots;
    const u32 count = cups->GetEffectiveTrackCount();
    bool isDone = true;
    u32 written = 0;
    for(u32 i = 0; i < oldCount; ++i) {
        const TrackTrophy& trophy = old.trophies[i];
        u8 flags = 0;
        for(int mode = 0; mode < 4; ++mode) if(trophy.hastrophy[mode]) flags |= 1 << mode;
        if(trophy.crc32 == 0 || flags == 0) continue;
        for(u32 idx = 0; idx < count; ++idx) {
            const PulsarId id = cups->ConvertTrack_IdxToPulsarId(idx);
            if(cups->GetCRC32(id) != trophy.crc32) continue;
            if((this->trophyFlags[idx] | flags) != this->trophyFlags[idx]) {
                this->trophyFlags[idx] |= flags;
                if(this->WriteTrophyFile(id)) ++written;
                else isDone = false;
            }
            break;
        }
    }
    this->CountTrophies();
    OS::Report("Pulsar: trophies: %d moved from the settings file into %s files%s\n", written, trophyFileName, isDone ? "" : ", some couldn't be written");
    if(isDone) {
        moved2 |= SETTINGSMOVE2_TROPHYFILES;
        this->Save();
    }
}

void Mgr::AddTrophy(PulsarId id, TTMode mode) {
    const s32 idx = this->GetTrophyIdx(id);
    if(idx < 0 || ((this->trophyFlags[idx] >> mode) & 1) != 0) return;
    this->trophyFlags[idx] |= 1 << mode;
    ++this->trophyCount[mode];
    this->trophyToSave = id;
}

void Mgr::SaveTrophy() {
    const PulsarId id = this->trophyToSave;
    if(id == PULSARID_NONE) return;
    this->trophyToSave = PULSARID_NONE;
    if(!this->WriteTrophyFile(id)) OS::Report("Pulsar: trophies: the %s couldn't be written\n", trophyFileName);
}

bool Mgr::HasTrophy(PulsarId id, TTMode mode) const {
    const s32 idx = this->GetTrophyIdx(id);
    return idx >= 0 && ((this->trophyFlags[idx] >> mode) & 1) != 0;
}

void Mgr::AdjustSections() {

    MiscParams& params = this->rawBin->GetSection<MiscParams>();
    TrophiesHolder& trophiesHolder = this->rawBin->GetSection<TrophiesHolder>();

    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const u32 oldTrackCount = params.trackCount;
    const u32 trackCount = cupsConfig->GetEffectiveTrackCount();

    EGG::Heap* heap = System::sInstance->heap;
    u16* missingCRCIndex = new (heap) u16[trackCount]; //24
    memset(missingCRCIndex, 0xFFFF, sizeof(u16) * trackCount); //if it's 0xFFFF, it's missing
    u16* toberemovedCRCIndex = new (heap) u16[oldTrackCount]; //24
    memset(toberemovedCRCIndex, 0xFFFF, sizeof(u16) * oldTrackCount);

    //A crc32 of 0 is no track: an empty place of a cup (CupsConfig::IsEmptyTrack), which needs no spot, or in the file a spot nothing uses yet
    TrackTrophy* trophies = trophiesHolder.trophies;
    for(int curNew = 0; curNew < trackCount; ++curNew) {
        if(cupsConfig->GetCRC32(cupsConfig->ConvertTrack_IdxToPulsarId(curNew)) == 0) missingCRCIndex[curNew] = 0; //not missing
        for(int curOld = 0; curOld < oldTrackCount; ++curOld) {
            if(cupsConfig->GetCRC32(cupsConfig->ConvertTrack_IdxToPulsarId(curNew)) == trophies[curOld].crc32) {
                missingCRCIndex[curNew] = curOld; //this new track crc32 is already in the file
                break;
            }
        }
    }

    for(int curOld = 0; curOld < oldTrackCount; ++curOld) {
        if(trophies[curOld].crc32 == 0) continue; //stays free
        for(int curNew = 0; curNew < trackCount; ++curNew) {
            if(trophies[curOld].crc32 == cupsConfig->GetCRC32(cupsConfig->ConvertTrack_IdxToPulsarId(curNew))) {
                toberemovedCRCIndex[curOld] = curNew; //this old track still exists
                break;
            }
        }
    }

    for(int curNew = 0; curNew < trackCount; ++curNew) {
        if(missingCRCIndex[curNew] == 0xFFFF) {
            for(int curOld = 0; curOld < oldTrackCount; ++curOld) {
                if(toberemovedCRCIndex[curOld] == 0xFFFF) {
                    missingCRCIndex[curNew] = curOld; //found a spot to put the missing track in, reset that spot and use it for the new track
                    toberemovedCRCIndex[curOld] = 0;
                    trophies[curOld].crc32 = cupsConfig->GetCRC32(cupsConfig->ConvertTrack_IdxToPulsarId(curNew));
                    for(int mode = 0; mode < 4; ++mode) {
                        if(trophies[curOld].hastrophy[mode] == true) {
                            trophies[curOld].hastrophy[mode] = false;
                            trophiesHolder.trophyCount[mode]--;
                        }
                    }

                    break;
                }
            }
        }
    }
    this->AdjustSectionsSizes();
    if(oldTrackCount < trackCount) { //the surplus of tracks is simply put continuously at the end of the file, which has been resized to fit the additional tracks
        trophies = this->rawBin->GetSection<TrophiesHolder>().trophies;
        u32 idx = oldTrackCount;
        for(int curNew = 0; curNew < trackCount; ++curNew) { //4032 4132
            if(missingCRCIndex[curNew] == 0xFFFF) {
                trophies[idx].crc32 = cupsConfig->GetCRC32(cupsConfig->ConvertTrack_IdxToPulsarId(curNew));
                for(int mode = 0; mode < 4; ++mode) trophies[idx].hastrophy[mode] = false;

                ++idx;
            }
        }
        for(; idx < trackCount; ++idx) memset(&trophies[idx], 0, sizeof(TrackTrophy)); //more spots than tracks: free ones
        this->Save();
    }
    else if(oldTrackCount > trackCount) {
        TrophiesHolder& trophiesHolder = this->rawBin->GetSection<TrophiesHolder>(); //with new pages it is another file now, and the old one's memory is free
        trophies = trophiesHolder.trophies;
        for(int curOld = 0; curOld < oldTrackCount; ++curOld) { //4032 4132
            if(toberemovedCRCIndex[curOld] == 0xFFFF) {
                for(int mode = 0; mode < 4; ++mode) {
                    if(trophies[curOld].hastrophy[mode] == true) {
                        trophies[curOld].hastrophy[mode] = false;
                        trophiesHolder.trophyCount[mode]--;
                    }
                }
            }
        }
    }
    delete[](missingCRCIndex);
    delete[](toberemovedCRCIndex);
}

void Mgr::AdjustSectionsSizes() {

    Binary* oldBin = this->rawBin;
    PagesHolder& srcPages = oldBin->GetSection<PagesHolder>();
    MiscParams& srcParams = oldBin->GetSection<MiscParams>();
    TrophiesHolder& srcTrophiesHolder = oldBin->GetSection<TrophiesHolder>();
    GPSection& srcGp = oldBin->GetSection<GPSection>();
    const u32 oldPulsarPageCount = srcPages.pulsarPageCount;
    const u32 oldUserPageCount = srcPages.userPageCount;

    u32 newTrackCount = CupsConfig::sInstance->GetEffectiveTrackCount();
    //A file with more tracks than the pack keeps its places. It was made smaller here as soon as it also got new pages, but its old trophies and cups were copied whole,
    //past the new file's end: the first start crashed for everybody who came from CTGP Classic v4.0.x (400 tracks) to its v5 (296). Here it needs a track update that
    //takes a cup away, and after it a beta with a new page
    if(newTrackCount < srcParams.trackCount) newTrackCount = srcParams.trackCount;

    s32 pulsarPageDiff =  this->pulsarPageCount - srcPages.pulsarPageCount;
    s32 userPageDiff = this->userPageCount - srcPages.userPageCount;

    s32 trackDiff = newTrackCount - srcParams.trackCount;
    s32 trophySizeDiff = sizeof(TrackTrophy) * (trackDiff);
    s32 gpSizeDiff = sizeof(GPCupStatus) * (trackDiff / 4);

    if(trophySizeDiff <= 0 && pulsarPageDiff <= 0 && userPageDiff <= 0) return; //no modifications necessary
    if(pulsarPageDiff < 0) pulsarPageDiff = 0; //if only one is negative (both would take the return above) then avoid a sum that is negative using this hacky trick
    if(userPageDiff < 0) userPageDiff = 0;

    s32 totalPageDiff = sizeof(Page) * (pulsarPageDiff + userPageDiff);
    u32 newSize = oldBin->header.fileSize +
        totalPageDiff + //added pages
        //miscSizeDiff, nothing for now
        trophySizeDiff +
        gpSizeDiff;

    srcParams.trackCount = newTrackCount;

    Binary* buffer = AllocBinary(newSize);

    //Copy the sections one by one, then change the offsets and the section sizes
    //HEADER
    memcpy(buffer, oldBin, oldBin->header.offsets[0]); //copy header + page offset to section 0 = size of the header

    //PAGES
    //Pages offset should never be modified in this function
    PagesHolder& destPages = buffer->GetSection<PagesHolder>();
    memcpy(&destPages, &srcPages, srcPages.header.size - sizeof(Page) * srcPages.userPageCount); //start by copying the pulsarPages (and the header)
    destPages.pulsarPageCount = this->pulsarPageCount;
    destPages.userPageCount = this->userPageCount;

    Page& destUserPages = destPages.pages[destPages.pulsarPageCount]; //start of the user Page array
    Page& srcUserPages = srcPages.pages[srcPages.pulsarPageCount];
    memcpy(&destUserPages, &srcUserPages, srcPages.userPageCount * sizeof(Page));

    //MISC, NOT modified for now
    buffer->header.offsets[MiscParams::index] += totalPageDiff;
    memcpy(&buffer->GetSection<MiscParams>(), &srcParams, srcParams.header.size); //copy params

    //TROPHIES
    buffer->header.offsets[TrophiesHolder::index] += totalPageDiff;
    memcpy(&buffer->GetSection<TrophiesHolder>(), &srcTrophiesHolder, srcTrophiesHolder.header.size); //copy trophies

    //GP
    buffer->header.offsets[GPSection::index] += totalPageDiff + trophySizeDiff;
    memcpy(&buffer->GetSection<GPSection>(), &srcGp, srcGp.header.size);
    //new cups: not played (0xFF, as a new file's), not whatever the heap held, which reads as trophies and ranks (0 is a gold trophy)
    if(gpSizeDiff > 0) memset(reinterpret_cast<u8*>(&buffer->GetSection<GPSection>()) + srcGp.header.size, 0xFF, gpSizeDiff);

    //SIZES:
    buffer->GetSection<PagesHolder>().header.size += totalPageDiff;
    //buffer->GetSection<MiscParams>().header.size;
    buffer->GetSection<TrophiesHolder>().header.size += trophySizeDiff;
    buffer->GetSection<GPSection>().header.size += gpSizeDiff;

    buffer->header.fileSize = newSize;
    this->rawBin = buffer;
    delete oldBin;
    if(this->pulsarPageCount > oldPulsarPageCount) this->InitNewPages(oldPulsarPageCount);
    if(this->userPageCount > oldUserPageCount) this->InitNewUserPages(oldUserPageCount);
}


Binary* Mgr::CreateFromOld(const Binary* old) {
    Binary* ret;
    const u32 version = old->header.version;
    if(version < 2) ret = nullptr;
    else {
        const PagesHolderV1* oldPages;
        const MiscParams* oldParams;
        const TrophiesHolder* oldTrophies;

        if(version == 2) {
            const BinaryHeaderV1& oldHeader = reinterpret_cast<const BinaryHeaderV1&>(old->header);
            oldPages = reinterpret_cast<const PagesHolderV1*>(ut::AddU32ToPtr(old, oldHeader.offsetToPages));
            oldParams = reinterpret_cast<const MiscParams*>(ut::AddU32ToPtr(old, oldHeader.offsetToMisc));
            oldTrophies = reinterpret_cast<const TrophiesHolder*>(ut::AddU32ToPtr(old, oldHeader.offsetToTrophies));
        }
        else { //version 3
            oldPages = reinterpret_cast<const PagesHolderV1*>(&old->GetSection<PagesHolder>()); //since GetSection uses offset, this reinterpret_cast is completely safe
            oldParams = &old->GetSection<MiscParams>();
            oldTrophies = &old->GetSection<TrophiesHolder>();
        }
        const u32 pageCount = ut::Min(this->pulsarPageCount, oldPages->pageCount); //we use the minimum here, it's fine if some settings are lost
        const u32 trackCount = oldParams->trackCount; //we use the old track count to preserve all trophies
        ret = AllocBinary(this->GetSettingsBinSize(trackCount));
        new(ret) Binary(pageCount, 0, trackCount); //this didn't have userPageCount

        //PAGES, version 4 modifies the header and adds user pages so just copy the pulsar pages
        PagesHolder& pages = ret->GetSection<PagesHolder>();
        memcpy(&pages.pages[0], &oldPages->pages[0], pageCount * sizeof(Page));

        //MISC, unchanged from 2/3 to 4
        MiscParams& params = ret->GetSection<MiscParams>();
        memcpy(&params, oldParams, params.header.size);

        //TROPHIES, unchanged from 2/3 to 4
        TrophiesHolder& trophies = ret->GetSection<TrophiesHolder>();
        memcpy(&trophies, oldTrophies, trophies.header.size);

        //GP
        GPSection& gp = ret->GetSection<GPSection>(); //create GPSection
        if(version == 2) {
            const u32 cupCount = trackCount / 4;
            memset(&gp.gpStatus[0], 0xFF, sizeof(GPCupStatus) * cupCount);
        }
        else if(version == 3) {
            const GPSection& oldGp = old->GetSection<GPSection>();
            memcpy(&gp, &oldGp, oldGp.header.size);
        }

    }
    delete old;
    return ret;
}

void Mgr::SaveGPResult(RKSYSRequester* requester, u32 r4, u32 r5, u32 r6, u32 r7, u32 r8, u32 r9, bool isNew) {
    const PulsarCupId id = CupsConfig::sInstance->lastSelectedCup;
    if(!CupsConfig::IsRegCup(id)) {
        const u32 realCupId = CupsConfig::sInstance->GetCupNumber(id);
        const GPRank rank = Racedata::sInstance->awardScenario.players[0].ComputeGPRank();
        register u32 trophy;
        asm(mr trophy, r31;);
        register u32 cc;
        asm(mr cc, r29;);

        Mgr* self = Mgr::sInstance;
        GPSection& gp = self->rawBin->GetSection<GPSection>();
        u8 newStatus = trophy | (rank << 2);

        const u8 oldStatus = gp.gpStatus[realCupId].gpCCStatus[cc];
        bool isNew = false;
        if(oldStatus == 0xFF) isNew = true;
        else {
            const GPRank oldRank = ComputeRankFromStatus(oldStatus);
            const u32 oldTrophy = ComputeTrophyFromStatus(oldStatus);

            if(trophy < oldTrophy) isNew = true;
            else if(trophy == oldTrophy && rank < oldRank) isNew = true;
        }
        if(isNew) {
            gp.gpStatus[realCupId].gpCCStatus[cc] = newStatus;
            self->RequestSave();
        }
    }
    else if(isNew) requester->NotifyNewLicenseContent();
}
kmWrite32(0x805bd1d4, 0x418200d8);
kmCall(0x805bd2ac, Mgr::SaveGPResult);

} //namespace Settings
} //namespace Pulsar


