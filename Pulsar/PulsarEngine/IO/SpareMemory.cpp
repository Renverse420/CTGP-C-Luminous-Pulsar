/*Memory (2026-12-27): what the game takes and never uses, and what doesn't have to be in the smaller of its two memories. Found by going through the
heaps of games that were running, block by block, and then read in the game's code: who takes it, who reads it.
    The first memory (MEM1) has 24 MB: the game's code, the pack's, and every menu page and layout. The second (MEM2) has 54: tracks, karts, sounds.
What is given back here goes to the scenes, which share out all that is left of both when the game starts*/
#include <kamek.hpp>
#include <core/rvl/OS/OSModule.hpp>
#include <core/egg/Effect/EffectManager.hpp>
#include <core/egg/mem/ExpHeap.hpp>
#include <core/egg/3D/Texture.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <MarioKartWii/Scene/RaceScene.hpp>
#include <IO/FastLoads.hpp>
#include <IO/SpareMemory.hpp>

extern "C" void* EGGSaveBannerCreate(EGG::Heap* heap); //8023a884
extern "C" void EGGCpuTextureAlloc(EGG::CpuTexture* texture, EGG::Heap* heap); //8021895c
extern "C" void GameSceneAddArchives(GameScene* scene, ArchivesHolder* holder, u32 idx); //8051aa58

namespace Pulsar {

/*3.1 MB of MEM2: room for the next track's file, which the game starts to read before its race begins (AsyncCourseArchiveLoader). The race takes it from
there only when it is the same course, and in the pack every custom track is on some course: it always reads its own (SlotExpansion.cpp, 0x805407d4). So whole
tracks were read for nothing, after each race of a Grand Prix and after each vote. Without the room the game doesn't start to*/
kmWrite32(0x80541a70, 0x4e800020); //AsyncCourseArchiveLoader::Init: blr

/*2.4 MB of MEM2: /contents/HomeButton.arc and HomeButtonSe.arc. The HOME menu is made from other files (/hbm), nothing ever asks for these two. A console also
starts about half a second sooner without them*/
kmWrite32(0x8051d714, 0x60000000); //HomeMenuMgr::__ct: nop
kmWrite32(0x8051d724, 0x60000000);

/*0.35 MB of MEM2 and a file less to load: the globe's model (Earth.szs), in every menu. Only the online menus' scene shows it, which loads it itself*/
kmWrite32(0x8055510c, 0x48000030); //MenuScene::OnEnter: b

/*0.65 MB of MEM1: the parts all Miis are made of (RFLRes01.arc). They are only ever copied from by the processor, which reads both memories*/
kmWrite32(0x80526de4, 0x80c40034); //MiiManager::Init: RootScene's heap in MEM2

/*2.3 MB of MEM1 in the online menus and the friend room, which have the least left of it: the drivers' models (Driver.szs) go into MEM2 there too, as in every
other menu*/
static ArchivesHolder* LoadDrivers(ArchiveMgr* archives, ArchiveSource type, EGG::Heap* heap, const char* name) { //GlobeScene::OnEnter
    const GameScene* scene = GameScene::GetCurrent();
    if(scene != nullptr && !FastLoads::HasKeptReads()) heap = scene->archiveHeapMem2; //a console keeps files of the disc in MEM2 (FastLoads.cpp): the models stay where they were
    return archives->LoadArchive(type, heap, name);
}
kmCall(0x8055398c, LoadDrivers);

/*0.9 MB of MEM1: the game's second code file (StaticR.rel) ends with lists of the places that depend on where it is put. Once it is put there, at the start, nothing
reads them again. They become a heap for what stays for good and has to be in MEM1, or was there: the effects' memory, Retro WFC's code (Network/WiiLink.cpp), the
save's banner. nullptr when the file isn't where the game puts it*/
static EGG::ExpHeap* linkListsHeap = nullptr;
static bool isLinkListsHeapMade = false;

static EGG::ExpHeap* GetLinkListsHeap() {
    if(isLinkListsHeapMade) return linkListsHeap;
    isLinkListsHeapMade = true;
    const OS::ModuleHeader* const module = *reinterpret_cast<const OS::ModuleHeader* const*>(0x800030c8); //the first module linked, there is only this one
    const u32 address = reinterpret_cast<u32>(module);
    if(address < 0x804f0000 || address >= 0x80520000 || (address & 3) != 0 || module->info.moduleId != 1) return nullptr;
    const u32 start = nw4r::ut::RoundUp(module->fixSize, 0x20); //an address once linked
    const u32 end = (address + *reinterpret_cast<const u32*>(address - 0xc)) & ~0x1f; //the size of the heap's block it is in
    if(start <= address || end <= start || end - start < 0x80000 || end - start > 0x100000) return nullptr;
    memset(reinterpret_cast<void*>(start), 0, end - start); //heaps don't clear what they give out, and the game's classes count on zeros here (System::AllocPermanent)
    linkListsHeap = EGG::ExpHeap::Create(reinterpret_cast<void*>(start), end - start, 0);
    return linkListsHeap;
}

EGG::Heap* GetSpareHeap(u32 size, EGG::Heap* otherwise) {
    EGG::ExpHeap* heap = GetLinkListsHeap();
    return heap != nullptr && heap->getAllocatableSize(0x20) >= size ? heap : otherwise;
}

static void CreateEffectMemory(EGG::EffectManager* manager, EGG::EffectManager::EffectArg* args) { //Effects::Mgr::CreateInstance, once: 507 KB
    args->heap = GetSpareHeap(0x7e000, args->heap);
    manager->CreateMemoryManager(args);
}
kmCall(0x8067b568, CreateEffectMemory);

/*0.3 MB of MEM1 in races. The karts' files get a heap of their own, as large as they can be, which shrinks to what they needed once they are there. It was made before the texts of
every race (Common.szs) were loaded, right behind it: what it gave back lay between the two, where nothing could be put. Now it is made behind them*/
static u32 kartHeapSize = 0;
static EGG::Heap* kartHeapParent = nullptr;
static EGG::ExpHeap* NoteKartHeap(u32 size, EGG::Heap* parent, u16 flags) { //RaceScene::OnEnter, before Common.szs
    kartHeapSize = size;
    kartHeapParent = parent;
    return nullptr;
}
kmCall(0x80553cd0, NoteKartHeap);
static void CreateKartHeap(RaceScene* scene, ArchivesHolder* course, u32 idx) { //after the track's file (that one is in MEM2)
    GameSceneAddArchives(scene, course, idx);
    *reinterpret_cast<EGG::ExpHeap**>(reinterpret_cast<u8*>(scene) + 0x2568) = EGG::ExpHeap::Create(static_cast<int>(kartHeapSize), kartHeapParent, 0); //RaceScene.hpp has the field 12 bytes too low
}
kmCall(0x80553e24, CreateKartHeap);

/*0.63 MB of MEM1 in races: the pictures of the racers' Miis (16 small ones, 4 large). The graphics chip draws them and reads them, from either memory. Not where files
of the disc are kept in MEM2, on a console: there it is the smaller one, and four players with a larger file of their own (My Stuff) would fill it*/
static void AllocMiiPicture(EGG::CpuTexture* picture, EGG::Heap* heap) { //MiiRenderMgr::CreateTextures
    const GameScene* scene = GameScene::GetCurrent();
    EGGCpuTextureAlloc(picture, scene != nullptr && !FastLoads::HasKeptReads() ? scene->structsHeaps.heaps[1] : heap);
}
kmCall(0x8077f75c, AllocMiiPicture);
kmCall(0x8077f7ec, AllocMiiPicture);

/*0.13 MB of MEM1 a player in the menus, 0.5 more in single player: what is copied from the screen (the vehicles behind the buttons). Not on a console either. The game
takes the heap from the answer's word 0xc94, which is the scene's in MEM1; the next word is the one in MEM2*/
static const u8* GetPictureHeap() { //TextureHolder::__ct without a heap given: GameScene::GetCurrent
    const u8* scene = reinterpret_cast<const u8*>(GameScene::GetCurrent());
    return FastLoads::HasKeptReads() ? scene : scene + 4;
}
kmCall(0x80563d1c, GetPictureHeap);

static void* CreateSaveBanner(EGG::Heap* heap) { return EGGSaveBannerCreate(GetSpareHeap(0xf400, heap)); } //NandMgr::Init, once: 62 KB
kmCall(0x8052c044, CreateSaveBanner);

}//namespace Pulsar
