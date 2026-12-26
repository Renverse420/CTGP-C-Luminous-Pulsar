#include <Ghost/GhostManager.hpp>
#include <Extensions/SP/SaveStateManager.hpp>
#include <Settings/Settings.hpp>
#include <IO/IO.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <core/System/SystemManager.hpp>
#include <IO/FastLoads.hpp>

namespace Pulsar {
namespace Ghosts {
Mgr* Mgr::sInstance = nullptr;

Mgr::RKGCallback Mgr::cb = nullptr;

char Mgr::folderPath[IOS::ipcMaxPath] = "";

Mgr* Mgr::CreateInstance() {
    Mgr* self = Mgr::sInstance;
    if(self == nullptr) {
        self = new(System::sInstance->heap, 0x20) Mgr;
        Mgr::sInstance = self;
    }
    self->Reset();
    return self;
}

void Mgr::DestroyInstance() {
    delete(Mgr::sInstance);
    Mgr::sInstance = nullptr;
}

/*
Cornerstone function; Creates the folders if they have been deleted somehow,
reads them, fetches the leaderboard, creates GhostDatas based on the rkgs, sets the expert time
*/

void Mgr::Init(PulsarId id, u8 variantIdx) {
    this->Reset();
    this->pulsarId = id;
    this->variantIdx = variantIdx;
    IO* io = IO::sInstance;
    const System* system = System::sInstance;
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const TTMode ttMode = system->ttMode;
    cupsConfig->GetTrackGhostFolder(folderPath, id, variantIdx);
    if(variantIdx > 0) { //a variant's folder is usually inside its track's: without that one (only the variant was ever picked) nothing could be saved
        char outerPath[IOS::ipcMaxPath];
        snprintf(outerPath, IOS::ipcMaxPath, "%s", folderPath);
        u32 end = strlen(outerPath);
        while(end > 0 && outerPath[end] != '/') --end;
        if(end != 0) {
            outerPath[end] = '\0';
            if(!io->FolderExists(outerPath)) io->CreateFolder(outerPath);
        }
    }

    bool exists = io->FolderExists(folderPath); //Create CRC32 folder
    if(!exists) io->CreateFolder(folderPath);
    char folderModePath[IOS::ipcMaxPath];
    snprintf(folderModePath, IOS::ipcMaxPath, "%s/%s", folderPath, System::ttModeFolders[ttMode]);
    exists = io->FolderExists(folderModePath); //Create 150/150F etc..
    if(!exists) io->CreateFolder(folderModePath);
    else io->ReadFolder(folderModePath); //Reads all files contained in the folder

    new (&this->leaderboard) Leaderboard(folderPath, id, true);
    RKG* decompressed = new (system->heap) RKG;
    this->files = new (system->heap) GhostData[1 + io->GetFileCount()];


    //Check if expert exists, read it, insert it at the last position of the array
    s32 expertCRC32 = -1;
    DVD::FileInfo info;
    char expertName[IOS::ipcMaxPath];
    cupsConfig->GetExpertPath(expertName, id, ttMode, variantIdx);
    this->expertEntryNum = DVD::ConvertPathToEntryNum(expertName);
    if(this->expertEntryNum >= 0) {

        const bool isThere = DVD::FastOpen(this->expertEntryNum, &info);
        const bool isOpen = isThere && info.length <= sizeof(RKG);


        GhostData& curData = this->files[0];
        this->rkg.ClearBuffer();

        if(isOpen) DVD::ReadPrio(&info, &this->rkg, info.length, 0, 2);
        if(isOpen && this->rkg.CheckValidity()) {
            curData.Init(rkg);
            expertCRC32 = this->GetRKGcrc32(this->rkg);
            if(this->cb != nullptr) {
                rkg.DecompressTo(*decompressed);
                this->cb(*decompressed, IS_LOADING_LEADERBOARDS, 0);
            }
            curData.courseId = static_cast<CourseId>(id);
            if(curData.type == EXPERT_STAFF_GHOST) { //very easy to fake/manipulate, but 0 security so it doesn't matter
                this->expertGhost.minutes = rkg.header.minutes;
                this->expertGhost.seconds = rkg.header.seconds;
                this->expertGhost.milliseconds = rkg.header.milliseconds;
                this->expertGhost.isActive = true;
            }
            curData.padding = expertFileIdx;
            if(ttMode <= TTMODE_200 && this->leaderboard.GetFavGhost(ttMode)[0] == '?') this->favGhostFileIndex[ttMode] = expertFileIdx;
        }
        if(isThere) DVD::Close(&info);
        if(!isOpen) this->expertEntryNum = -1;
    }
    u32 counter = this->HasExpert(); //starts at 1 if the expert for this track exists

    for(int i = 0; i < io->GetFileCount(); ++i) {
        this->rkg.ClearBuffer();
        GhostData& curData = this->files[counter];
        s32 ret = io->ReadFolderFile(&this->rkg, i, sizeof(RKG));
        if(ret > 0 && this->rkg.CheckValidity() && this->GetRKGcrc32(this->rkg) != expertCRC32) {

            curData.Init(rkg);
            if(this->cb != nullptr) {
                rkg.DecompressTo(*decompressed);
                this->cb(*decompressed, IS_LOADING_LEADERBOARDS, counter);
            }
            curData.courseId = static_cast<CourseId>(id);
            curData.padding = i;
            if(this->GetRKGcrc32(this->rkg) == this->leaderboard.GetPulEntry(ENTRY_1ST).rkgCRC32) this->bestGhostIndex = counter;
            if(ttMode <= TTMODE_200 && this->favGhostFileIndex[ttMode] == 0xFF) {
                if(strcmp(this->leaderboard.GetFavGhost(ttMode), Mgr::GetGhostFileName(i)) == 0) {
                    this->favGhostFileIndex[ttMode] = i;
                }
            }
            ++counter;
        }
    }
    this->rkgCount = counter;
    delete decompressed;
}

void Mgr::Reset() {
    IO::sInstance->CloseFolder();
    this->pulsarId = PULSARID_NONE;
    this->lastUsedSlot = 0;
    this->expertGhost.isActive = false;
    mainGhostIndex = 0xFF;
    bestGhostIndex = 0xFF;
    for(int i = 0; i < 3; ++i) selGhostsIndex[i] = 0xFF;
    this->favGhostFileIndex[0] = 0xFF;
    this->favGhostFileIndex[1] = 0xFF;
    new(&this->expertGhost) Timer;
    delete[] this->files;
    this->files = nullptr;
    this->rkgCount = 0;
    Racedata* racedata = Racedata::sInstance;
    racedata->menusScenario.players[1].playerType = PLAYER_NONE;
    racedata->menusScenario.players[2].playerType = PLAYER_NONE;
    racedata->menusScenario.players[3].playerType = PLAYER_NONE;
}

void Mgr::SaveLeaderboard() {
    char folderPath[IOS::ipcMaxPath];
    CupsConfig::sInstance->GetTrackGhostFolder(folderPath, this->pulsarId, this->variantIdx);
    this->leaderboard.Save(folderPath);
}
/*
u32 Mgr::GetGhostIndex(const GhostListEntry& entry) const {
    u32 index = 0xFF;
    for(int i = 0; i < this->rkgCount; ++i) {
        if(&this->files[i] == entry.data) {
            index = i;
            break;
        }
    }
    return index;
}
*/

//Enables ghost for loading when GhostSelect's ToggleButton is pressed to true and when Challenge/Watch is pressed
bool Mgr::EnableGhost(const GhostListEntry& entry, bool isMain) {
    const u32 index = entry.padding[0];
    const bool exists = index != 0xFF;
    if(exists) {
        if(isMain) this->mainGhostIndex = index;
        else {
            this->selGhostsIndex[this->lastUsedSlot] = index;
            this->lastUsedSlot = (this->lastUsedSlot + 1) % 3;
        }
    }
    return exists;
}

//Used when GhostSelect' ToggleButton is pressed to false
void Mgr::DisableGhost(const GhostListEntry& entry) {
    const u32 index = entry.padding[0];
    for(int i = 0; i < 3; ++i) {
        if(this->selGhostsIndex[i] == index) {
            this->lastUsedSlot = i;
            this->selGhostsIndex[i] = 0xFF;
        }
    }
}

//Loads and checks validity of a RKG
bool Mgr::LoadGhost(RKG& rkg, u32 fileIndex) const {
    rkg.ClearBuffer();
    if(fileIndex == expertFileIdx && this->HasExpert() == true) {
        DVD::FileInfo info;
        if(DVD::FastOpen(this->expertEntryNum, &info)) {
            if(info.length <= sizeof(RKG)) DVD::ReadPrio(&info, &rkg, info.length, 0, 2);
            DVD::Close(&info);
        }
    }
    else IO::sInstance->ReadFolderFile(&rkg, fileIndex, sizeof(RKG));
    return rkg.CheckValidity();
}

//Copies ghost from src to racedata's RKG buffers and adds mii if ghost race
void Mgr::LoadAllGhosts(u32 maxGhosts, bool isGhostRace) {
    u8 position = 1;
    for(int i = 0; i < maxGhosts; ++i) {
        if(this->selGhostsIndex[i] != 0xFF) {
            if(this->LoadGhost(this->rkg, this->GetGhostData(this->selGhostsIndex[i]).padding)) {
                Racedata* racedata = Racedata::sInstance;
                RKG& dest = racedata->ghosts[position];
                bool isCompressed = false;
                if(this->rkg.header.compressed) {
                    this->rkg.DecompressTo(dest); //0x2800
                }
                else memcpy(&dest, &this->rkg, sizeof(RKG));
                if(this->cb != nullptr) {
                    this->cb(dest, IS_SETTING_RACE, i);
                }

                racedata->menusScenario.players[position + isGhostRace].playerType = PLAYER_GHOST;
                SectionMgr::sInstance->sectionParams->playerMiis.LoadMii(position + isGhostRace, &dest.header.miiData);
                ++position;
            }
        }
    }
}

bool Mgr::SaveGhost(const RKSYS::LicenseLdbEntry& entry, u32 ldbPosition, bool isFlap) {
    //Compare against leaderboard and save; no ghost from a time trial in which a state was loaded or the item wheel used (Extensions/SP)
    if(!areGhostsSaving || SP::IsRunUsed()) return false;
    if(isFlap) this->leaderboard.Update(ENTRY_FLAP, this->entry, -1);
    GhostData data;
    data.Fill(0);
    RKG buffer;
    buffer.ClearBuffer();

    bool gotTrophy = false;
    if(data.CreateRKG(buffer) && buffer.CompressTo(this->rkg)) {
        if(this->cb != nullptr) {
            this->cb(buffer, IS_SAVING_GHOST, -1);
        }
        u32 crc32 = Mgr::GetRKGcrc32(this->rkg);
        if (ldbPosition <= ENTRY_10TH) this->leaderboard.Update(ldbPosition, entry, crc32);
        const System* system = System::sInstance;

        //before the task: it writes the trophy's file (Settings::Mgr::SaveTrophy) and the leaderboard
        const Timer& expert = this->GetExpert();
        if(expert.isActive && expert > entry.timer && system->GetInfo().HasTrophies()) {
            gotTrophy = true;
            Settings::Mgr::sInstance->AddTrophy(this->GetPulsarId(), system->ttMode);
            this->leaderboard.AddTrophy();
        }
        system->taskThread->Request(&Mgr::CreateAndSaveFiles, this, 0);
    }
    return gotTrophy;
}

//When a request has been sent, creates and writes to a RKG, updates Settings and updates the leaderboard
void Mgr::CreateAndSaveFiles(Mgr* self) {
    char path[IOS::ipcMaxPath];
    const RKG& rkg = self->rkg;
    s8 repeatCount = self->leaderboard.GetRepeatCount(rkg);

    IO* io = IO::sInstance;
    const u32 minutes = rkg.header.minutes;
    const u32 seconds = rkg.header.seconds;
    u32 milliseconds = rkg.header.milliseconds;
    const char* format = "%s/%01dm%02ds%03d.rkg";
    const char* folder = io->GetFolderName();
    char letter = '?';
    if(repeatCount > 1) {
        format = "%s/%01dm%02ds%02d%c.rkg";
        letter += repeatCount;
        milliseconds = milliseconds / 10;
    }
    snprintf(path, IOS::ipcMaxPath, format, folder, minutes, seconds, milliseconds, letter);

    io->CreateAndOpen(path, FILE_MODE_WRITE);
    io->Overwrite(GetRKGLength(rkg), &rkg);
    io->Close();

    self->SaveLeaderboard();
    Settings::Mgr::sInstance->SaveTrophy(); //a trophy this run won: Trophy.pul in the track's ghost folder, no longer in the settings file

    //Init reads the folder again, so the ghost that was raced against is looked for by its name afterwards
    //A solo run has none: mainGhostIndex is then 0xFF, past the end of files. On a track's first run there are no file names yet either, which crashed snprintf
    char prevGhostFile[IOS::ipcMaxPath];
    prevGhostFile[0] = '\0';
    bool wasExpert = false;
    if(self->mainGhostIndex < self->rkgCount) {
        const u32 prevFileIndex = self->files[self->mainGhostIndex].padding;
        wasExpert = prevFileIndex == expertFileIdx;
        if(!wasExpert) io->GetFolderFilePath(prevGhostFile, prevFileIndex);
    }

    self->Init(CupsConfig::sInstance->GetWinning(), CupsConfig::sInstance->GetCurVariantIdx());

    if(wasExpert) self->mainGhostIndex = 0;
    else if(prevGhostFile[0] != '\0') for(int i = self->HasExpert(); i < self->rkgCount; ++i) { //the expert is always first if there is one
        char curFileName[IOS::ipcMaxPath];
        io->GetFolderFilePath(curFileName, self->files[i].padding);
        if(strcmp(prevGhostFile, curFileName) == 0) {
            self->mainGhostIndex = i;
            break;
        }
    }

    SectionMgr::sInstance->sectionParams->isNewTime = true;
}

//Inits MultiGhostMgr and uses it to fill the GhostList
void Mgr::InsertCustomGroupToList(GhostList* list, CourseId) { //check id here
    Mgr* self = Mgr::sInstance;
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    self->Init(cupsConfig->GetWinning(), cupsConfig->GetCurVariantIdx());
    u32 index = 0;
    const u32 rkgCount = IO::sInstance->GetFileCount();
    for(int i = 0; i < rkgCount; ++i) {
        if(index == 37) break;
        const GhostData& data = self->GetGhostData(i);
        if(data.isValid) {
            list->entries[index].data = &data;
            list->entries[index].index = index;
            list->entries[index].padding[0] = i;
            ++index;
        }
    }
    if(self->expertGhost.isActive == true) {
        const GhostData& data = self->GetGhostData(rkgCount);
        if(data.isValid) {
            list->entries[index].data = &data;
            list->entries[index].index = index;
            list->entries[index].padding[0] = rkgCount;
            ++index;
        }
    }
    list->count = index;
    for(int i = list->count; i < 38; ++i) list->entries[i].index = 0xFF;
    qsort(list, list->count, sizeof(GhostListEntry), reinterpret_cast<int (*)(const void*, const void*)>(&GhostList::CompareEntries));

};
kmCall(0x806394f0, Mgr::InsertCustomGroupToList);

//80856fec Race get ldr position for animation almost certainly
//80855c6c save ghost (get ldr position) r4 timer r5 savedatamanagerlicence
//8051ca80 write ghost file
static s32 PlayCorrectFinishAnim(RKSYS::LicenseMgr*, const Timer& timer, CourseId courseId) {
    return Mgr::GetInstance()->GetLeaderboard().GetPosition(timer);
}
kmCall(0x80856fec, PlayCorrectFinishAnim);



//make racedata bigger to have 2 more rkgs
static int IncreaseRacedataSize() {
    return 0xC3F0;
}
kmCall(0x8052fe78, IncreaseRacedataSize);
kmWrite32(0x80531f44, 0x4800001c); //make it so the game will only use the first rkg buffer for normal ghost usage

//Patch needed since we now have 4 rkgs which are used in order
static bool RacedataCheckCorrectRKG() {
    u8 offset = 0;
    u32 index;
    if(System::sInstance->IsContext(PULSAR_MODE_OTT)) index = 0;
    else {
        register u32 id;
        asm(mr id, r27;);
        if(Racedata::sInstance->menusScenario.players[0].playerType != PLAYER_GHOST) offset = 1;
        index = id - offset;
    }
    return Racedata::sInstance->ghosts[index].CheckValidity();
}
kmCall(0x8052f5c8, RacedataCheckCorrectRKG);

//Same as above
static void GhostHeaderGetCorrectRKG(GhostData& header) { //id = index of the current local/ghost player
    u8 offset = 0;
    Racedata* racedata = Racedata::sInstance;
    RacedataScenario& scenario = racedata->menusScenario;
    u32 index;
    if(System::sInstance->IsContext(PULSAR_MODE_OTT)) index = 0;
    else {
        register u32 id;
        asm(mr id, r27;);
        if(scenario.players[0].playerType != PLAYER_GHOST) offset = 1;
        scenario.players[id].hudSlotId = id;
        scenario.settings.hudPlayerIds[id] = id;
        index = id - offset;
    }
    header.Init(racedata->ghosts[index]);
    header.courseId = scenario.settings.courseId;
}
kmCall(0x8052f5e4, GhostHeaderGetCorrectRKG);

//Function name says it all
void Mgr::LoadCorrectMainGhost(Pages::GhostManager& ghostManager, u8 r4) {
    Mgr* self = Mgr::sInstance;
    u32 index = self->mainGhostIndex;
    if(index >= self->rkgCount) index = self->bestGhostIndex; //Retry after a solo run, the game asks for a ghost because one has just been saved: the best time's
    if(index >= self->rkgCount) {
        ghostManager.state = IDLE; //what the game itself does when there is nothing to load (805e1aec)
        return;
    }
    self->LoadGhost(*ghostManager.rkgPointer, self->GetGhostData(index).padding);
    if(ghostManager.state == SAVED_GHOST_RACE_FROM_MENU) ghostManager.state = STAFF_GHOST_RACE_FROM_MENU;
    //faking that it's a staff so it copies from the buffer and not savadatamanager
}
kmCall(0x805e158c, Mgr::LoadCorrectMainGhost);

//Loads all the ghosts while setting up the ghost race/replay
void Mgr::ExtendSetupGhostRace(Pages::GhostManager& ghostManager, bool isStaffGhost, bool replaceGhostMiiByPlayer, bool disablePlayerMii) {
    ghostManager.SetupGhostRace(true, replaceGhostMiiByPlayer, disablePlayerMii);
    Mgr::sInstance->LoadAllGhosts(2, true);

}
kmCall(0x805e13ac, Mgr::ExtendSetupGhostRace);
kmCall(0x805e13e4, Mgr::ExtendSetupGhostRace);
kmCall(0x805e141c, Mgr::ExtendSetupGhostRace);
kmCall(0x805e149c, Mgr::ExtendSetupGhostRace);
kmCall(0x805e14c8, Mgr::ExtendSetupGhostRace);
kmCall(0x805e14f4, Mgr::ExtendSetupGhostRace);

void Mgr::ExtendSetupGhostReplay(Pages::GhostManager& ghostManager, bool isStaffGhosts) {
    ghostManager.SetupGhostReplay(true);
    Mgr::sInstance->LoadAllGhosts(3, false);
}
kmCall(0x805e144c, Mgr::ExtendSetupGhostReplay);
kmCall(0x805e1518, Mgr::ExtendSetupGhostReplay);

//SectionParams slot patch, used for ghost stuff (ghosts check that the rkg has the same trackID as the current for example)
static void SetCorrectGhostRaceSlot(const GhostList& list, s32 entryIdx) {
    list.SetSectionParamsGhostValues(entryIdx);
    if(entryIdx >= 0 && entryIdx < list.count) {
        const CourseId slot = CupsConfig::sInstance->GetCorrectTrackSlot();
        SectionMgr::sInstance->sectionParams->courseId = slot;
    }
}
kmCall(0x805c7b6c, SetCorrectGhostRaceSlot);
kmCall(0x805c7d2c, SetCorrectGhostRaceSlot);
kmCall(0x80639e54, SetCorrectGhostRaceSlot);
kmCall(0x80639fb0, SetCorrectGhostRaceSlot);

kmWrite32(0x8085b260, 0x60000000); //nop the check that replaces the currently raced ghost ONLY if it's a new best time and your pb

/*A ghost group's two lists (GhostGroup's constructor: the ghosts, 32 of 216 bytes for most groups, and their flags) come from the scene's
MEM2 heap, and nothing checks that they came. The online menu's and the friend room's ghost page (GhostManager::OnInit, a page of every
online menu section) once got no list for a staff ghost group, and the save thread (RKSYS::Mgr::LoadGhostGroup, GhostGroup::DisableGhostData)
then wrote through it to address 0: Crash.pul of 2026-12-21 (RMCE, a DSI on the task thread, said to be during a battle's vote). So a group
without its lists is loaded as an empty one: with a count of 0 the load, GetGhostData and DisableGhostData leave it alone. Every group load
goes through RKSYSRequester::HandleRequest's two calls*/
static void LoadGhostGroupIfListed(RKSYS::Mgr& rksys, u32 licenseIdx, GhostGroup& group) {
    if(group.files == nullptr || group.hasLoaded == nullptr) {
        OS::Report("Ghosts: a ghost group (type %d) has no lists (no memory for them), it stays empty\n", group.ghostType);
        group.count = 0;
    }
    rksys.LoadGhostGroupAsync(licenseIdx, group);
}
kmCall(0x80621184, LoadGhostGroupIfListed);
kmCall(0x8062119c, LoadGhostGroupIfListed);

/*The original game's 64 staff ghosts (2026-12-25): its ghost page (GhostManager::OnInit, a page of every single player, time trial and
online menu section) read all of them each time, a file a displayed frame: 1.1 seconds of a time trial's 2, and of every retry. The time
trial's ghost lists are the pack's own (InsertCustomGroupToList), so they are no longer asked for, and a staff group has room for one
ghost instead of 32 (14 KB less in those sections). Only the Mario Kart Channel's rankings look at them, one at a time and without
checking that it is there (RankingGraphControlTimeAttack, RankingItemSelectable): GetGhostData's two staff cases read just that file*/
kmWrite32(0x805e0f24, 0x60000000); //RequestGetGroupGhosts for the easy ones, and the wait for them
kmWrite32(0x805e0f30, 0x60000000);
kmWrite32(0x805e0f40, 0x60000000); //the fast ones
kmWrite32(0x805e0f4c, 0x60000000);
kmWrite32(0x8051cf00, 0x38000001); //GhostGroup's constructor: li r0, 32 -> 1 for the staff types

static GhostGroup* LoadStaffGhost(Pages::GhostManager& page, GhostType type, CourseId course) {
    const bool isEasy = type == EASY_STAFF_GHOST;
    GhostGroup* group = isEasy ? page.easyStaffGhostsGroup : page.expertStaffGhostsGroup;
    if(group == nullptr || group->count == 0 || group->files == nullptr || page.rkgPointer == nullptr) return group;
    GhostData& ghost = group->files[0];
    if(ghost.isValid && ghost.courseId == course) return group;
    ghost.isValid = false;
    ArchiveMgr::LoadStaffGhostAsync(isEasy ? GROUP_EASY_STAFF : GROUP_EXPERT_STAFF, course, *page.rkgPointer);
    SystemManager* system = SystemManager::sInstance;
    while(FastLoads::IsTaskStillThere(system->taskThread)) {}
    if(system->rippedFile != nullptr) ghost.ReadRKG(*page.rkgPointer);
    return group;
}
//in place of lwz r31, 104(r3) and 108(r3): r3 the page, r4 the type, r6 the course; r30 is free until the instruction after next sets it
asmFunc GetStaffGhostGroup() {
    ASM(
        nofralloc;
    mflr r30;
    mr r5, r6;
    bl LoadStaffGhost;
    mtlr r30;
    mr r31, r3;
    blr;
        )
}
kmCall(0x805e16a0, GetStaffGhostGroup);
kmCall(0x805e16b0, GetStaffGhostGroup);
}//namespace Ghosts
}//namespace Pulsar

