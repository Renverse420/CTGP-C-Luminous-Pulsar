#include <core/RK/RKSystem.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <MarioKartWii/Scene/RootScene.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <PulsarSystem.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <SlotExpansion/UI/ExpansionUIMisc.hpp>
#include <DirectJoin/Net/Reachability.hpp>
#include <Extensions/LECODE/LECODEMgr.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Gamemodes/OnlineTT/OnlineTT.hpp>
#include <Settings/Settings.hpp>
#include <Config.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <SlotExpansion/CustomLayout.hpp>
#include <core/egg/DVD/DvdRipper.hpp>
#include <core/System/SystemManager.hpp>
#include <core/rvl/os/OS.hpp>
#include <core/rvl/MEM/MEMexpHeap.hpp>
#include <Network/PacketExpansion.hpp>
#include <Network/Rating/VRating.hpp>
#include <IO/SZSFile.hpp>
#include <IO/FastLoads.hpp>
#include <Launcher.hpp>
#include <Permanent.hpp>

namespace Pulsar {

System* System::sInstance = nullptr;
System::Inherit* System::inherit = nullptr;

//The game's task threads (their current task) and several classes of the mod never set every field and count on memory nobody used before, all zeros.
//The loader has just given the memory of its copy of the code file back to the system heap, with the file still in it, and in the second memory is, on a
//console, what the last program left there (Dolphin's is all zeros). Neither heap clears what it gives out, only the scenes' do. So: zeros in each free
//block, in its first most bytes
static void ClearFreeMemory(const EGG::ExpHeap& heap, u32 most) {
    const MEM::iExpHeapHead* blocks = reinterpret_cast<const MEM::iExpHeapHead*>(reinterpret_cast<const u8*>(heap.rvlHeap) + 0x3c);
    for(MEM::iExpHeapMBlockHead* block = blocks->freeBlocks.head; block != nullptr; block = block->nextBlock) memset(block + 1, 0, ut::Min(block->blockSize, most));
}

void* System::AllocPermanent(u32 size, u32 align) {
    void* block = nullptr;
    const RootScene* root = RootScene::sInstance;
    if(root != nullptr && root->expHeapGroup.heaps[1] != nullptr) block = EGG::Heap::alloc(size, align, root->expHeapGroup.heaps[1]);
    if(block == nullptr) block = EGG::Heap::alloc(size, align, RKSystem::mInstance.EGGSystem);
    if(block != nullptr) memset(block, 0, size);
    return block;
}

PermanentBlock* PermanentBlock::first = nullptr;
void PermanentBlock::CreateAll() {
    for(PermanentBlock* one = first; one != nullptr; one = one->next) one->block = System::AllocPermanent(one->size);
}

//For what comes and goes while the game runs, on any thread (System::heap): ghosts that are read, lists of files, the modes' managers. Until Beta 178 that was the system
//heap, which has the least room of all
static EGG::ExpHeap* CreateOwnHeap() {
    EGG::ExpHeap* heap = EGG::ExpHeap::Create(0x20000, RootScene::sInstance->expHeapGroup.heaps[1], 5); //what it gives out is all zeros (1), and two threads can use it (4)
    return heap != nullptr ? heap : RKSystem::mInstance.EGGSystem;
}

void System::CreateSystem() {
    if(sInstance != nullptr) return;
    ClearFreeMemory(*RKSystem::mInstance.EGGSystem, 0xFFFFFFFF);
    PermanentBlock::CreateAll();
    EGG::ExpHeap* heap = RootScene::sInstance->expHeapGroup.heaps[1]; //what is made here stays for good (AllocPermanent's comment)
    ClearFreeMemory(*heap, 0x200000); //many times what is made
    const EGG::Heap* prev = heap->BecomeCurrentHeap();
    System* system;
    if(inherit != nullptr) {
        system = inherit->create();
    }
    else system = new System();
    System::sInstance = system;
    UI::ExtendedTeamManager::CreateInstance(new UI::ExtendedTeamManager());
    ConfigFile& conf = ConfigFile::LoadConfig();
    system->Init(conf);
    prev->BecomeCurrentHeap();
    conf.Destroy();
    ClearFreeMemory(*heap, 0x200000); //what was only needed meanwhile: the game's own classes count on zeros in here too (the Home Menu's crashes without)
}
//kmCall(0x80543bb4, System::CreateSystem);
BootHook CreateSystem(System::CreateSystem, 0);

System::System() :
    heap(CreateOwnHeap()), taskThread(EGG::TaskThread::Create(8, 0, 0x4000, RootScene::sInstance->expHeapGroup.heaps[1])),
    //Modes
    koMgr(nullptr), ottHideNames(false), rawAssetBmg(nullptr) {
}

void System::Init(const ConfigFile& conf) {
    IOType type = IOType_ISO;
    if(Launcher::IsThere()) { //no Riivolution: the SD card through the launcher's functions, in Dolphin as on a console
        Launcher::Check();
        type = IOType_SD;
    }
    else {
        s32 ret = IO::OpenFix("file", IOS::MODE_NONE);
        if(ret >= 0) {
            type = IOType_RIIVO;
            IOS::Close(ret);
        }
        else {
            ret = IO::OpenFix("/dev/dolphin", IOS::MODE_NONE);
            if(ret >= 0) {
                type = IOType_DOLPHIN;
                IOS::Close(ret);
            }
        }
    }
    strncpy(this->modFolderName, conf.header.modFolderName, IOS::ipcMaxFileName);

    static char* pulMagic = reinterpret_cast<char*>(0x800017CC); //for RWFC
    strcpy(pulMagic, "PUL2"); //for RWFC
    
    //InitInstances
    CupsConfig::sInstance = new CupsConfig(conf.GetSection<CupsHolder>());
    BattleArenas::Load();
    this->info.Init(conf.GetSection<InfoHolder>().info);
    this->InitIO(type);
    this->InitSettings(&conf.GetSection<CupsHolder>().trophyCount[0]);


    //Track blocking
    u32 trackBlocking = 32;
    this->netMgr.lastTracks = new PulsarId[trackBlocking];
    for(int i = 0; i < trackBlocking; ++i) this->netMgr.lastTracks[i] = PULSARID_NONE;
    const BMGHeader* const confBMG = &conf.GetSection<PulBMG>().header;
    this->rawBmg = EGG::Heap::alloc<BMGHeader>(confBMG->fileLength, 0x4, RootScene::sInstance->expHeapGroup.heaps[1]);
    memcpy(this->rawBmg, confBMG, confBMG->fileLength);
    UI::RoomTable::CreatePictureHeap(RootScene::sInstance->expHeapGroup.heaps[1]);
    FastLoads::CreateKeptReads();
    UI::RoomTable::CreateTable();
    UI::EventTablePage::CreateRecords();
    UI::CreateBlockedNameBuffers();
    DirectJoin::Net::CreateHttpBuffer();
    this->customBmgs.Init(*this->rawBmg);
    this->InitAssetBMG();

    //Initialize last selected cup and courses, after the text: the Retros Only layout picks its tracks by their names
    const PulsarCupId last = Settings::Mgr::sInstance->GetSavedSelectedCup();
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    cupsConfig->FindRetros();
    CustomLayout::Load(); //it can look for its tracks by their names too
    cupsConfig->SetLayout();
    if(last != -1 && cupsConfig->IsValidCup(last) && cupsConfig->GetTotalCupCount() > CupsConfig::cupButtonCount) {
        cupsConfig->lastSelectedCup = last;
        cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(last, 0));
        cupsConfig->lastSelectedCupButtonIdx = last & 1;
    }
    this->AfterInit();
}

//BMG
static const char assetBMGArchive[] = "/RaceAssets.szs";
static const char assetBMGPath[] = "message/Config.bmg";
static const u32 bmgHeaderSize = 0x20;

//The asset BMG is edited by hand: check everything the text lookups (UI.cpp) and BMGHolder::Init read before they read it
static bool IsValidBMG(const BMGHeader& bmg, u32 size) {
    if(size < bmgHeaderSize || bmg.magic != 0x4D455347626D6731 || bmg.fileLength < bmgHeaderSize || bmg.fileLength > size) return false; //MESGbmg1
    if(bmg.encodingFormat != 2) return false; //UTF-16, all the game reads
    const u8* const file = reinterpret_cast<const u8*>(&bmg);
    const BMGInfo* info = nullptr;
    const BMGMessageIds* ids = nullptr;
    u32 infoSize = 0, dataSize = 0, idsSize = 0;
    u32 offset = bmgHeaderSize;
    for(u32 i = 0; i < bmg.dataBlocksNum; ++i) {
        if(bmg.fileLength - offset < sizeof(DataBlockHeader)) return false;
        const DataBlockHeader& block = *reinterpret_cast<const DataBlockHeader*>(file + offset);
        if(block.size < sizeof(DataBlockHeader) || block.size > bmg.fileLength - offset || (block.size & 3) != 0) return false;
        const void* body = file + offset + sizeof(DataBlockHeader);
        const u32 bodySize = block.size - sizeof(DataBlockHeader);
        switch(*reinterpret_cast<const u32*>(block.magic)) {
            case 'INF1': info = static_cast<const BMGInfo*>(body); infoSize = bodySize; break;
            case 'DAT1': dataSize = bodySize; break;
            case 'MID1': ids = static_cast<const BMGMessageIds*>(body); idsSize = bodySize; break;
        }
        offset += block.size;
    }
    if(info == nullptr || ids == nullptr || dataSize == 0) return false;
    const u32 count = info->msgCount;
    if(infoSize < 8 || info->entrySize != sizeof(MessageEntry) || (infoSize - 8) / sizeof(MessageEntry) < count) return false;
    if(idsSize < 8 || ids->msgCount != count || (idsSize - 8) / sizeof(u32) < count) return false;
    for(u32 i = 0; i < count; ++i) {
        if(info->entries[i].dat1Offset >= dataSize) return false;
        if(i > 0 && ids->messageIds[i] <= ids->messageIds[i - 1]) return false; //the lookups need the ids in increasing order
    }
    return true;
}

//Text in message/Config.bmg inside RaceAssets.szs replaces Config.pul's, so it can be edited with a BMG tool without rebuilding Config.pul
void System::InitAssetBMG() {
    EGG::Heap* bmgHeap = RootScene::sInstance->expHeapGroup.heaps[1];
    u32 size = 0;
    BMGHeader* bmg = static_cast<BMGHeader*>(LoadFileFromDiscSZS(assetBMGArchive, assetBMGPath, bmgHeap,
        RKSystem::mInstance.sceneManager->currentScene->mainMEMHeap, &size));
    if(bmg == nullptr) return; //no archive or no BMG in it: Config.pul's text only
    if(!IsValidBMG(*bmg, size)) {
        OS::Report("Pulsar: %s in %s is not a valid BMG, using Config.pul's text\n", assetBMGPath, assetBMGArchive);
        EGG::Heap::free(bmg, bmgHeap);
        return;
    }
    this->rawAssetBmg = bmg;
    this->assetBmgs.Init(*bmg);
}

//IO
#pragma suppress_warnings on
void System::InitIO(IOType type) const {

    IO* io = IO::CreateInstance(type, this->heap, this->taskThread);
    bool ret;
    if(io->type == IOType_DOLPHIN) ret = ISFS::CreateDir("/shared2/Pulsar", 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    const char* modFolder = this->GetModFolder();
    ret = io->CreateFolder(modFolder);
    if(!ret && io->type == IOType_DOLPHIN) {
        char path[0x100];
        snprintf(path, 0x100, "Unable to automatically create a folder for this CT distribution\nPlease create a Pulsar folder in Dolphin Emulator/Wii/shared2", modFolder);
        Debug::FatalError(path);
    }
    char ghostPath[IOS::ipcMaxPath];
    snprintf(ghostPath, IOS::ipcMaxPath, "%s%s", modFolder, "/ghosts");
    io->CreateFolder(ghostPath);
    Network::VRating::Init(*IO::CreateSeparate(type, this->heap, this->taskThread), modFolder); //before the settings file is made and the game reads the licenses
    CustomLayout::Init(*IO::CreateSeparate(type, this->heap, this->taskThread), modFolder);
}
#pragma suppress_warnings reset

void System::InitSettings(const u16* totalTrophyCount) const {
    Settings::Mgr* settings = new (this->heap) Settings::Mgr;
    char path[IOS::ipcMaxPath];
    snprintf(path, IOS::ipcMaxPath, "%s/%s", this->GetModFolder(), "Settings.pul");
    settings->Init(totalTrophyCount, path); //params
    Settings::Mgr::sInstance = settings;
}

void System::UpdateContext() {
    const RacedataSettings& racedataSettings = Racedata::sInstance->menusScenario.settings;
    this->ottMgr.Reset();
    const Settings::Mgr& settings = Settings::Mgr::Get();
    bool isCT = true;
    bool isHAW = false;
    bool isKO = false;
    bool isOTT = false;
    bool isMiiHeads = settings.GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_MII);
    bool isRegs = false;
    bool isRegsOnly = false;

    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const GameMode mode = racedataSettings.gamemode;
    Network::Mgr& netMgr = this->netMgr;
    const u32 sceneId = GameScene::GetCurrent()->id;

    bool isRegionalRoom = controller->roomType == RKNet::ROOMTYPE_VS_REGIONAL || controller->roomType == RKNet::ROOMTYPE_JOINING_REGIONAL 
    || controller->roomType == RKNet::ROOMTYPE_BT_REGIONAL;


    bool is200 = racedataSettings.engineClass == CC_100 && this->info.Has200cc();
    bool isFeather = this->info.HasFeather();
    bool isUMTs = this->info.HasUMTs();
    bool isMegaTC = this->info.HasMegaTC();

    bool isStartOPTWW = false;
    bool isStartOTWW = false;
    bool isExtendedTeams = false;


    u32 newContext = 0;
    if(sceneId != SCENE_ID_GLOBE && controller->connectionState != RKNet::CONNECTIONSTATE_SHUTDOWN) {
        switch(controller->roomType) {
            case(RKNet::ROOMTYPE_VS_REGIONAL):
            case(RKNet::ROOMTYPE_JOINING_REGIONAL):
                isOTT = netMgr.ownStatusData == true;
                break;
            case(RKNet::ROOMTYPE_FROOM_HOST):
            case(RKNet::ROOMTYPE_FROOM_NONHOST):
                isCT = mode != MODE_BATTLE && mode != MODE_PUBLIC_BATTLE && mode != MODE_PRIVATE_BATTLE;
                newContext = netMgr.hostContext;
                isHAW = newContext & (1 << PULSAR_HAW);
                isKO = newContext & (1 << PULSAR_MODE_KO);
                isOTT = newContext & (1 << PULSAR_MODE_OTT);
                isMiiHeads = newContext & (1 << PULSAR_MIIHEADS);
                //isRegs = newContext & (1 << PULSAR_REGS);
                //isRegsOnly = newContext & (1 << PULSAR_REGSONLY);
                isStartOPTWW = newContext & (1 << PULSAR_STARTOPTWW);
                isStartOTWW = newContext & (1 << PULSAR_STARTOTTWW);
                isExtendedTeams = newContext & (1 << PULSAR_EXTENDEDTEAMS);
                if(isOTT) {
                    isUMTs &= newContext & (1 << PULSAR_UMTS);
                    isFeather &= newContext & (1 << PULSAR_FEATHER);
                }
                break;
            default: isCT = false;
        }
    }
    else {
        const u8 ottOffline = settings.GetSettingValue(Settings::SETTINGSTYPE_OTT, SETTINGOTT_OFFLINE);
        isOTT = (mode == MODE_GRAND_PRIX || mode == MODE_VS_RACE) ? (ottOffline != OTTSETTING_OFFLINE_DISABLED) : false; //offlineOTT
        if(isOTT) {
            isFeather &= (ottOffline == OTTSETTING_OFFLINE_FEATHER);
            isUMTs &= ~settings.GetSettingValue(Settings::SETTINGSTYPE_OTT, SETTINGOTT_ALLOWUMTS);
        }
    }
    this->netMgr.hostContext = newContext;

    u32 preserved = this->context & ((1 << PULSAR_MODE_OTT));
    
    //Extended Teams also in a friend room's battles, where CTs are off (UI/ExtendedTeamSelect/ExtendedTeamBattle.cpp)
    u32 newContextValue = (isCT << PULSAR_CT) | (isHAW << PULSAR_HAW) | (isMiiHeads << PULSAR_MIIHEADS) | (isExtendedTeams << PULSAR_EXTENDEDTEAMS);
    if(isCT) { //contexts that should only exist when CTs are on
        newContextValue |= (is200 << PULSAR_200) | (isFeather << PULSAR_FEATHER) | (isUMTs << PULSAR_UMTS) | (isMegaTC << PULSAR_MEGATC) | (isOTT << PULSAR_MODE_OTT) | (isKO << PULSAR_MODE_KO) |
        (isStartOPTWW) << PULSAR_STARTOPTWW | (isStartOTWW) << PULSAR_STARTOTTWW;
    }
    this->context = newContextValue | preserved;


    const u32 region = this->netMgr.region;
    if (RKNet::Controller::sInstance->roomType == RKNet::ROOMTYPE_VS_REGIONAL || RKNet::Controller::sInstance->roomType == RKNet::ROOMTYPE_JOINING_REGIONAL) {
        switch (region) {
            case 0x29A: 
                this->context |= (1 << PULSAR_CT);
                sInstance->context &= ~(1 << PULSAR_MODE_OTT);
                break;
                
            case 0x29B: 
                this->context |= (1 << PULSAR_CT);
                this->context |= (1 << PULSAR_MODE_OTT);
                break;
        }
    }
    //Create temp instances if needed:
    /*
    if(sceneId == SCENE_ID_RACE) {
        if(this->lecodeMgr == nullptr) this->lecodeMgr = new (this->heap) LECODE::Mgr;
    }
    else if(this->lecodeMgr != nullptr) {
        delete this->lecodeMgr;
        this->lecodeMgr = nullptr;
    }
    */

    if(isKO) {
        if(sceneId == SCENE_ID_MENU && SectionMgr::sInstance->sectionParams->onlineParams.currentRaceNumber == -1) this->koMgr = new (this->heap) KO::Mgr; //create komgr when loading the select phase of the 1st race of a froom
    }
    if(!isKO && this->koMgr != nullptr || isKO && sceneId == SCENE_ID_GLOBE) {
        delete this->koMgr;
        this->koMgr = nullptr;
    }
}
s32 System::OnSceneEnter(Random& random) {
    System* self = System::sInstance;
    self->UpdateContext();
    //if(self->IsContext(PULSAR_MODE_OTT)) OTT::AddGhostToVS();
    //(Until Beta 159 a knockout with Host Always Wins on gave its players new places here. The vote before each race has done that, and with somebody gone it crashed the room)
    return random.NextLimited(8);
}
kmCall(0x8051ac40, System::OnSceneEnter);

asmFunc System::GetRaceCount() {
    ASM(
        nofralloc;
    lis r5, sInstance@ha;
    lwz r5, sInstance@l(r5);
    lbz r0, System.netMgr.racesPerGP(r5);
    blr;
        )
}

asmFunc System::GetNonTTGhostPlayersCount() {
    ASM(
        nofralloc;
    lis r12, sInstance@ha;
    lwz r12, sInstance@l(r12);
    lbz r29, System.nonTTGhostPlayersCount(r12);
    blr;
        )
}

//Unlock Everything Without Save (_tZ)
kmWrite32(0x80549974, 0x38600001);

//Skip ESRB page
kmRegionWrite32(0x80604094, 0x4800001c, 'E');

//Luminous Pack ID
kmWrite32(0x800017D0, 0x29A);

//Luminous Pack Version 259
kmWrite32(0x800017D4, 0x00000103);

const char System::pulsarString[] = "/Pulsar";
const char System::CommonAssets[] = "/CommonAssets.szs";
const char System::breff[] = "/Effect/Pulsar.breff";
const char System::breft[] = "/Effect/Pulsar.breft";
const char* System::ttModeFolders[] ={ "150", "200", "150F", "200F" };

}//namespace Pulsar