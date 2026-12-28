#include <core/rvl/OS/OS.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <Settings/Settings.hpp>
#include <Settings/SettingsParam.hpp>
#include <Settings/SettingsBinary.hpp>
#include <Update/UpdateState.hpp>
#include <Update/UpdateStorage.hpp>
#include <IO/MyStuff.hpp>
#include <Launcher.hpp>

extern "C" s32 DVDConvertPathToEntryNum2nd(const char* path); //8015df50, DVD::ConvertPathToEntryNum's second instruction
extern "C" s32 IOSOpen2nd(const char* path, u32 mode); //801938fc, IOS_Open's second instruction

namespace Pulsar {
namespace MyStuff {

//Riivolution/LuminousReduxBETA.xml puts them there: a change of these names needs one there
static const char packFolder[] = "/MyStuffPack/"; //LumReduxBETA/My Stuff
static const char ctgpFolder[] = "/MyStuffCTGP/"; //ctgpr/My Stuff

static const u32 myStuffScroller = SETTINGMENU2_SCROLL_MYSTUFF - Settings::Params::maxRadioCount;
static u8 earlyValue = MENUSETTING2_MYSTUFF_DISABLED; //ReadEarly's

u32 GetMode() {
    const u8 value = !Settings::Mgr::IsLoaded() ? earlyValue : Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_MENU2, SETTINGMENU2_SCROLL_MYSTUFF);
    return Settings::Params::GetValidScrollerValue(Settings::SETTINGSTYPE_MENU2, myStuffScroller, value);
}

//The game's own lookup: DVD::ConvertPathToEntryNum's first instruction, then the rest of it
static asm s32 GameLookup(register const char* path) {
    nofralloc
    stwu r1, -0x30(r1)
    b DVDConvertPathToEntryNum2nd
}

//The lookup this one took the place of. Started by the launcher (Launcher.hpp), that is the launcher's: the function's start was its jump, and the
//second instruction is no longer the game's. It finds the pack's files on the SD card, then asks the game
static s32 Lookup(const char* path) { return Launcher::IsThere() ? Launcher::ConvertPathToEntryNum(path) : GameLookup(path); }

s32 GetEntryNumWithout(const char* path) { return Lookup(path); }

static char ToLower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

static bool StartsWith(const char* path, const char* start) { //as the disc's names: whatever the letters' case
    while(*start != '\0') if(ToLower(*path++) != *start++) return false;
    return true;
}

//The entry of the player's file for this path, -1 for none. Any thread: the game reads music, sounds and archives on several
static s32 FindOwn(const char* path, u32 mode) {
    while(*path == '/') ++path;
    if(StartsWith(path, "binaries/") || StartsWith(path, "rel/")) return -1; //the pack's code, its settings and menus; the game's code
    if(mode == MENUSETTING2_MYSTUFF_CTGPMUSIC && !StartsWith(path, "sound/strm/") && !StartsWith(path, "sound/revo_kart.brsar")) return -1;
    const char* name = path;
    for(const char* c = path; *c != '\0'; ++c) if(*c == '/') name = c + 1;
    if(*name == '\0') return -1; //a folder
    char own[0x80];
    const char* folder = mode == MENUSETTING2_MYSTUFF_PACK ? packFolder : ctgpFolder;
    const u32 folderLength = sizeof(packFolder) - 1;
    u32 length = 0;
    while(name[length] != '\0') if(++length >= sizeof(own) - folderLength) return -1;
    memcpy(own, folder, folderLength);
    memcpy(own + folderLength, name, length + 1);
    return Lookup(own);
}

//The game opens its sound bank once, at its start, after the settings are read: whose it is stays so for the whole game
static volatile bool isSoundArchiveNoted = false;
static volatile bool isOwnSoundArchive = false;
static volatile u32 startMode = MENUSETTING2_MYSTUFF_DISABLED; //the setting then: the files the game loads only at its start came with it
bool IsOwnSoundArchive() { return isOwnSoundArchive; }

static bool IsSoundArchive(const char* path) {
    while(*path == '/') ++path;
    return StartsWith(path, "sound/revo_kart.brsar") && path[sizeof("sound/revo_kart.brsar") - 1] == '\0';
}

//DVD::ConvertPathToEntryNum: every file the game opens by its path comes here first (DVD::Open, EGG's DvdFile and DvdRipper, the sound archive)
static s32 ConvertPathToEntryNum(const char* path) {
    const u32 mode = GetMode();
    s32 own = -1;
    if(mode != MENUSETTING2_MYSTUFF_DISABLED && path != nullptr) own = FindOwn(path, mode);
    if(!isSoundArchiveNoted && path != nullptr && IsSoundArchive(path)) {
        isSoundArchiveNoted = true;
        isOwnSoundArchive = own >= 0;
        startMode = mode;
        if(own >= 0) OS::Report("Pulsar: My Stuff's sound archive: no BRSAR patch\n");
    }
    if(own >= 0) return own;
    s32 updated;
    if(Update::Storage::FindPath(path, updated)) return updated; //a file the update in use has new, or has taken away (Update/UpdateStorage.cpp)
    return Lookup(path);
}
kmBranch(0x8015df4c, ConvertPathToEntryNum);

//What the game loads only once, right after the sound bank (its lookups, 2026-12-18): the fonts, the HOME menu, the Mii parts. The boot screen is
//only seen at a start anyway, and menus, tracks, karts, songs and items are looked up again each time
static const char* const startFiles[] = { "/sound/revo_kart.brsar", "/Scene/UI/Font.szs", "/hbm/homeBtn.szs", "/hbm/HomeButtonSe.arc", "/hbm/SpeakerSe.arc",
    "/contents/RFLRes01.arc" };

static s32 FindFor(const char* path, u32 mode) { return mode == MENUSETTING2_MYSTUFF_DISABLED ? -1 : FindOwn(path, mode); }

bool NeedsRestart() {
    if(!isSoundArchiveNoted) return false;
    const u32 mode = GetMode();
    if(mode == startMode) return false;
    for(u32 i = 0; i < sizeof(startFiles) / sizeof(startFiles[0]); ++i) {
        if(FindFor(startFiles[i], startMode) != FindFor(startFiles[i], mode)) {
            OS::Report("Pulsar: My Stuff %d -> %d gives %s another file: a new start\n", startMode, mode, startFiles[i]);
            return true;
        }
    }
    return false;
}

//IOS_Open without its first instruction, which is done here: some launchers hook it (as in Update/UpdateStorage.cpp)
static asm s32 OpenFix(register const char* path, register u32 mode) {
    nofralloc
    stwu r1, -0x20(r1)
    b IOSOpen2nd
}

static bool isPAL60On = false;
static bool isPAL60GivenUp = false;

bool IsPAL60On() {
    ReadEarly();
    return isPAL60On;
}
bool IsPAL60GivenUp() { return isPAL60GivenUp; }

//The settings file as Settings::Mgr finds it: <mod folder>/Settings.pul on Riivolution's device or in Dolphin's NAND (IO's RiivoIO, NANDIO).
//The mod folder is Config.pul's, which isn't read yet: /LumRedux, as the update's folder (UpdateState.hpp). Only the current kind of file:
//an older one is converted when the settings are read, after the boot screen
void ReadEarly() {
    static bool isRead = false;
    if(isRead || Settings::Mgr::IsLoaded()) return;
    alignas(0x20) u8 start[0x100];
    s32 size;
    if(Launcher::IsThere()) size = Launcher::ReadFile("/LumRedux/Settings.pul", start, sizeof(start)); //on the SD card, as with Riivolution (IO's SDIO)
    else {
        const Update::Handoff* handoff = Update::Storage::GetHandoff();
        if(handoff == nullptr || handoff->device == Update::DEVICE_NONE) return;
        const bool isRiivolution = handoff->device == Update::DEVICE_RIIVOLUTION;
        alignas(0x20) char path[IOS::ipcMaxPath];
        strcpy(path, isRiivolution ? "file/LumRedux/Settings.pul" : "/shared2/Pulsar/LumRedux/Settings.pul");
        const s32 fd = OpenFix(path, isRiivolution ? 0 : IOS::MODE_READ); //Riivolution's modes count from 0
        if(fd < 0) return;
        size = IOS::Read(fd, start, sizeof(start));
        IOS::Close(fd);
    }
    isRead = true; //else the boot screen, a bit after the 60 Hz setting, tries once more
    const Settings::BinaryHeader& header = *reinterpret_cast<const Settings::BinaryHeader*>(start);
    static const u32 binaryMagic = 0x50554C50; //'PULP', Settings::Binary's
    static const u32 binaryVersion = 4;
    if(size < 0x20 || header.magic != binaryMagic || header.version != binaryVersion) return;
    const u32 pagesOffset = header.offsets[Settings::SECTION_PAGES];
    const u32 pagesEnd = pagesOffset + sizeof(Settings::PagesHolder) + Settings::SETTINGSTYPE_MENU2 * sizeof(Settings::Page);
    if(pagesOffset >= size || pagesEnd > static_cast<u32>(size) || (pagesOffset & 3) != 0) return;
    const Settings::PagesHolder& pages = *reinterpret_cast<const Settings::PagesHolder*>(start + pagesOffset);
    if(pages.header.magic != Settings::PagesHolder::pageMagic || pages.pulsarPageCount <= Settings::SETTINGSTYPE_MENU2) return;
    //what a build before Beta 97 left in the byte doesn't count (Settings::Mgr::MoveSettings clears it once and notes that in the misc section's last byte)
    const u32 movedAt = header.offsets[Settings::SECTION_MISC] + sizeof(Pulsar::SectionHeader) + Settings::MiscParams::extraSettingsSize - 1;
    if(movedAt >= static_cast<u32>(size) || (start[movedAt] & SETTINGSMOVE_MYSTUFF) == 0) return;
    //the HUD & Sound page's, where older builds had other settings: MoveSettings' second byte of marks, after its magic
    if(start[movedAt - 3] == 'M' && start[movedAt - 2] == '2' && (start[movedAt - 1] & SETTINGSMOVE2_HUDSOUND) != 0) {
        isPAL60On = pages.pages[Settings::SETTINGSTYPE_HUDSOUND].radioSetting[SETTINGHUDSOUND_RADIO_PAL60] == SETTING_ON;
        isPAL60GivenUp = isPAL60On && (start[movedAt - 1] & (SETTINGSMOVE2_PAL60TRIED | SETTINGSMOVE2_PAL60WORKS)) == SETTINGSMOVE2_PAL60TRIED;
        if(isPAL60GivenUp) isPAL60On = false;
    }
    earlyValue = pages.pages[Settings::SETTINGSTYPE_MENU2].scrollSetting[myStuffScroller];
    if(GetMode() != MENUSETTING2_MYSTUFF_DISABLED) OS::Report("Pulsar: My Stuff %d for the boot screen\n", GetMode());
}

}//namespace MyStuff
}//namespace Pulsar
