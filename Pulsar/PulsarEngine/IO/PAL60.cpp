#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Scene/RaceScene.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <IO/MyStuff.hpp>
#include <IO/PAL60.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>

/*60 Hz (2026-12-27), a setting for PAL consoles set to 50 Hz. There the game races at 60 steps a second as everywhere, but the TV only shows 50 pictures of
them. When the game asks the console for its setting (System Settings' 60 Hz (480i)), at its start, this answers for it. By then the pack's code is there but
its settings aren't read yet: MyStuff::ReadEarly takes this one from the settings file, so a change counts from the next start.
A TV that can't show 60 Hz stays black then, and with it the way back to the setting. So a start with it is only tried (a note in the settings file) until a race has begun, as
nobody gets that far without a picture. After a start that didn't get there the setting is off again*/
namespace Pulsar {

extern "C" {
    u32 SCGetEuRgb60Mode();
    u32 VIGetTvFormat(); //0 NTSC, 1 PAL, 2 MPAL, 5 a PAL console's 60 Hz
}

//5 as well as 1: when the game asks first, the format is still the one the Wii Menu left
static bool IsPAL() {
    const u32 format = VIGetTvFormat();
    return format == 1 || format == 5;
}

static bool isBySetting = false; //this start's 60 Hz

static u32 GetEuRgb60Mode() {
    const u32 mode = SCGetEuRgb60Mode();
    if(mode != 0 || !IsPAL() || !MyStuff::IsPAL60On()) return mode;
    isBySetting = true;
    return 1;
}
kmCall(0x80243f5c, GetEuRgb60Mode); //EGG::Video::GetStandardRenderModeObj: the TV's mode
kmCall(0x8000acec, GetEuRgb60Mode); //SystemManager::Init: whether the race's steps have a clock of their own

static void NoteTry() { //the first menu
    static bool isDone = false;
    if(isDone || !Settings::Mgr::IsLoaded()) return;
    isDone = true;
    if(MyStuff::IsPAL60GivenUp()) {
        Settings::Mgr::ChangeSetting(Settings::SETTINGSTYPE_HUDSOUND, SETTINGHUDSOUND_RADIO_PAL60, SETTING_OFF);
        Settings::Mgr::ChangeNotes(0, SETTINGSMOVE2_PAL60TRIED);
    }
    else if(isBySetting && (Settings::Mgr::Get().GetNotes() & SETTINGSMOVE2_PAL60WORKS) == 0) Settings::Mgr::ChangeNotes(SETTINGSMOVE2_PAL60TRIED, 0);
}
static SectionLoadHook noteTryHook(NoteTry);

static void NoteWorks() {
    if(!isBySetting || SectionMgr::sInstance->curSection->sectionId == SECTION_DEMO) return; //the title's demo comes by itself
    if((Settings::Mgr::Get().GetNotes() & SETTINGSMOVE2_PAL60WORKS) == 0) Settings::Mgr::ChangeNotes(SETTINGSMOVE2_PAL60WORKS, SETTINGSMOVE2_PAL60TRIED);
}
static RaceLoadHook noteWorksHook(NoteWorks);

bool IsPAL50Console() {
    return IsPAL() && SCGetEuRgb60Mode() == 0 && SystemManager::sInstance->isProgressiveScan == 0;
}

}//namespace Pulsar
