#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/3D/Model/Menu/MenuModelMgr.hpp>
#include <MarioKartWii/3D/Model/Menu/MenuDriverModel.hpp>
#include <MarioKartWii/3D/Model/Menu/MenuKartModel.hpp>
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

/*A driver on his kart in a menu (the vote's arena select, the kart select) moves with a second set of animations, his "on a kart" ones
(MenuDriverModel::onKartTransformator, made by MenuDriverModelMgr::PrepareDriverOnKartAnms once a player's allkart archive has loaded),
and that set is made in the same heap as the archive. A new allkart archive for that player (ModelRenderer::LoadKartModelsByCharacter
when a character is clicked, the vote's own preview, the next race's menus) empties that heap (ArchiveMgr::LoadKartArchiveAsync's
FreeAll), and the game first takes only the vehicles away (MenuModelMgr::ResetKartModels): a driver still on his kart then draws with
animations in freed memory. Crash.pul of 2026-12-21 (RMCE, an Extended Teams battle): ModelTransformator::UpdateActiveAnms called a
function at 0x3f800000, a float that now lay where the set's vtable pointer had been (ScnMgr::DrawMain, ModelDirector::Update); the
same crash comes back at once in a test that loads another character's archive on the arena select. So before the vehicles are taken
away, every driver whose "on a kart" set is in that player's preview heaps stands up again (the character select's state, his own set)
and forgets it; the next archive's PrepareDriverOnKartAnms makes a new one, and the menu puts him on his kart again (2026-12-21)*/
static bool IsInHeap(const EGG::Heap* heap, const void* address) {
    if(heap == nullptr || heap->rvlHeap == nullptr) return false;
    return address >= heap->rvlHeap->startAddr && address < heap->rvlHeap->endAddr;
}
static void KeepDriversOffFreedAnms(MenuModelMgr* models, u8 hudSlotId) {
    const ArchiveMgr* archiveMgr = ArchiveMgr::sInstance;
    MenuDriverModelMgr* drivers = models->driverModels;
    if(archiveMgr == nullptr || drivers == nullptr || drivers->models == nullptr || hudSlotId >= 4) return;
    EGG::Heap* const* loaderHeaps = reinterpret_cast<EGG::Heap* const*>(&archiveMgr->allkartsModelsLoaders[hudSlotId]); //[1] mount, [2] dump
    //by the game's offsets: the header's MenuDriverModel has its fields 4 bytes off (MenuModel already holds the ModelDirector at 4); one
    //model is 0x28 bytes (MenuDriverModelMgr's ctor), its state at 8, its two sets at 0xc and 0x10
    u8* driverArray = reinterpret_cast<u8*>(drivers->models);
    for(u32 i = 0; i < drivers->modelCount; ++i) {
        u8* driver = driverArray + i * 0x28;
        ModelTransformator** onKart = reinterpret_cast<ModelTransformator**>(driver + 0x10);
        if(*onKart == nullptr || (!IsInHeap(loaderHeaps[1], *onKart) && !IsInHeap(loaderHeaps[2], *onKart))) continue;
        if(*reinterpret_cast<const u32*>(driver + 8) != MenuDriverModel::MENUDRIVERMODEL_STATE_ONCHARSELECT)
            reinterpret_cast<MenuDriverModel*>(driver)->SwitchState(hudSlotId, MenuDriverModel::MENUDRIVERMODEL_STATE_ONCHARSELECT);
        *onKart = nullptr; //SwitchState skips a missing set; PrepareDriverOnKartAnms makes the next one
    }
}
//MenuModelMgr::ResetKartModels (8059e550), which the game calls before every new allkart archive: the same, after the drivers
static void ResetKartModelsKeepingDrivers(MenuModelMgr* models, u8 hudSlotId) {
    if(!models->isActive) return;
    KeepDriversOffFreedAnms(models, hudSlotId);
    models->kartModels->Reset(hudSlotId);
}
kmBranch(0x8059e550, ResetKartModelsKeepingDrivers);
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