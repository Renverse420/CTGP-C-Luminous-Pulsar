#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <core/egg/Thread.hpp>
#include <core/rvl/OS/OS.hpp>
#include <Settings/Settings.hpp>

extern "C" void OSSleepTicks(s64 ticks); //801aaca8

namespace Pulsar {
namespace UI {

/*A menu's kart previews (the character's allkart archive, which the character select asks for) go in the same kart slots
(ArchiveMgr::kartModelsHolders) the race loads the racers' karts in. Leaving the menu, ModelRenderer::OnDispose empties the slots and destroys
the previews' heaps (ArchiveMgr::ResetAllkartArchivesLoaders), but leaves a preview that is still loading on the archive task thread alone:
that load then mounts its allkart archive into the slot anyway, from the heap just destroyed. The race keeps it, as ArchiveMgr::LoadKartArchive
skips a slot that has archives, so the racer's own kart is never loaded and Kart::BRRESHandle::LoadKartBRRES crashes on the missing
kart_model.brres (Crash.pul of 2026-12-10, RMCJ, after a time trial). Fast Menus makes this likely: the section ends right after the last
button press, while the preview may still be loading. So the previews are reset only once the archive task thread is done (the game's own
WaitForLoad waits for the same thing), at most 5 seconds*/
static void ResetKartPreviewsWhenLoaded(ArchiveMgr* archiveMgr) {
    const s64 frame = OS::GetTimerClock() / 60;
    for(int i = 0; i < 5 * 60 && archiveMgr->taskThread->isTaskExist(); ++i) OSSleepTicks(frame);
    archiveMgr->ResetAllkartArchivesLoaders();
}
kmBranch(0x805f5518, ResetKartPreviewsWhenLoaded); //ModelRenderer::OnDispose's tail call to ResetAllkartArchivesLoaders, r3 the ArchiveMgr
//Adapted from east_'s code
static void FasterMenusOnSceneChange(SectionMgr* sectionMgr, u32 delay, u32 color) {
    if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_FASTMENUS) == MENUSETTING_FASTMENUS_ENABLED) delay = 0;
    sectionMgr->RequestSceneChange(delay, color);
}
kmCall(0x80602510, FasterMenusOnSceneChange);

//Adapted from east_'s code
static void FasterMenuPatchTransitionDelay() {
    const u8 val = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_FASTMENUS);
    float transitionDelay = 176.0f;
    if(val == MENUSETTING_FASTMENUS_ENABLED) {
        transitionDelay -= transitionDelay;
    }
    Page::transitionDelay = transitionDelay;
};
static Settings::Hook FasterMenus(FasterMenuPatchTransitionDelay);
BootHook FasterMenusBoot(FasterMenuPatchTransitionDelay, 3);

}//namespace UI
}//namespace Pulsar