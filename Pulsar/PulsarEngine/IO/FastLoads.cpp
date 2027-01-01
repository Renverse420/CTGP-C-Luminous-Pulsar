/*Loading times (2026-12-25), measured with a test game that noted every half millisecond what it was doing. The same files are loaded as before and
every function here gives the same results as the game's own; what was asked for one after another is only waited for less, read meanwhile or
found sooner. In Dolphin's time: a time trial again 1.95 s -> 0.46, single player 2.15 -> 0.45, the online menu 1.94 -> 0.34, a race with 12 karts
1.35 -> 0.62 and after its intro 0.57 -> 0.24, a vote 0.77 -> 0.33, the title 0.48 -> 0.30.
    On a console most of a load is the disc drive's. With the disc at its own speed (the Wii launcher's game in Dolphin): a time trial again
3.70 s -> 1.40, its first start 3.64 -> 2.20, single player 3.57 -> 1.86, the main menu again 1.20 -> 0.81, a race with 12 karts 3.70 -> 3.01, its second
one 2.46, and after the intro 2.74 -> 1.90.
    The waits. The game loads on other threads and looks once a displayed frame whether they are done, so a file that takes a millisecond
costs 17: a race's archives one after another, and most of all the original game's 64 staff ghosts, which aren't loaded at all any more
(Ghost/GhostManager.cpp). Now it looks every tenth of a millisecond.
    The sounds, which are read while the scene is made. The race's own stay from one race to the next.
    Unpacking (Yaz0), which the game does one byte at a time.
    Names. The game compares every name of an archive's folder letter by letter, through a table of small letters, for each thing it looks
for; the object table's and the effects' names likewise. Most are told apart by a few letters at once.
    The save (SaveOnSD.cpp), which isn't written again when nothing in it changed, and is written while a cup is picked (ExpCupSelect.cpp).
    The pack's own menu archives (Misc.cpp), read in fewer pieces.
    On a console, what the disc drive has to search for: small things that took long are kept once they are read*/
#include <kamek.hpp>
#include <core/egg/Thread.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/arc/arc.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Audio/AudioManager.hpp>
#include <MarioKartWii/Audio/GameAudioHeap.hpp>
#include <MarioKartWii/Audio/FileManager.hpp>
#include <MarioKartWii/Audio/SinglePlayer.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/Scene/RootScene.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <IO/FastLoads.hpp>
#include <Launcher.hpp>
#include <IO/MyStuff.hpp>
#include <IO/StartFiles.hpp>

extern "C" void OSSleepTicks(s64 ticks); //801aaca8
extern "C" BOOL OSSetThreadPriority(OS::Thread* thread, s32 priority); //801aab98
extern "C" int SectionGetRaceSoundType(SectionId id); //80632080, 3: a race with its racers' voices
extern "C" void* GlobeMgrCreateInstance(); //8074d650
extern "C" const u32 characterSoundGroups[]; //808afb58, a character's first group in the sound archive

namespace Pulsar {
namespace OTT { bool AreOthersMuted(); } //OnlineTT.cpp: an Online TT without the others' sounds
namespace FastLoads {

static void SleepBriefly() { OSSleepTicks(OS::GetTimerClock() / 10000); }

/*The two places where the game waits for a file (ArchiveMgr::WaitForLoad, SystemManager::RipFromDiscImpl) go round once a displayed frame:
is the task still there, then the frame (power and reset buttons, a disc that can't be read). The frame comes only every quarter of a
second now, for as long as a task takes; what is done sooner doesn't wait for one*/
bool IsTaskStillThere(EGG::TaskThread* thread) {
    const u32 start = OS::GetTick();
    while(thread->isTaskExist()) {
        if(OS::GetTick() - start >= OS::GetTimerClock() / 4) return true;
        SleepBriefly();
    }
    return false;
}
kmCall(0x805401cc, IsTaskStillThere);
kmCall(0x8000b518, IsTaskStillThere);
kmCall(0x8062120c, SleepBriefly); //RKSYSRequester::HandleAllRequests, in place of a wait for the next displayed frame

/*RootScene::enter, at the end of the game's start: if a flag says so, it waits until 1.7 seconds have passed since a noted time. Nothing in the game
ever sets either (offsets 0xc70 and 0xc74): they are whatever the memory held, and one start in 40, by the clock, waited for nothing*/
kmWrite32(0x80543c18, 0x4800004c); //beq -> b

static bool IsRace(SectionId id) {
    return (id >= SECTION_GP_INTRO && id <= SECTION_GHOST_RACE_2) || (id >= SECTION_P1_WIFI_VS && id <= SECTION_P2_WIFI_FRIEND_COIN);
}

/*Reads that took long. A Wii's disc drive needs 40 to 150 ms to get to a place, however little is read there, and every menu reads the
Miis' bodies (197 KB) and a file of texts (30 KB) again, every race the texts of Common (20 KB, 157 ms), the karts, the racers' voices (12 of each: 1.1 and
1.6 seconds) and a dozen sounds of a few hundred bytes each. What took longer than 20 ms is kept, and so is what lies right behind it and was read next, however fast
that went (a sound group is a few numbers, then the sounds): without it the drive would have to go there after all. The same with small things that were only fast because
the drive had just read what lies before them. When there is no room left, what
saves the least time a KB goes, but only for something that saves more; what no scene has asked for lately counts for less and less. (By age alone, as before
2026-12-27, the 12 voices pushed each other out in a circle, race after race: the one that went was always the next one asked for.) The room (5.75 MB since 2026-12-27, 0.6 before: too little for 12 karts) is what the game
took for nothing (SpareMemory.cpp). Not in Dolphin, where a modded game reads at full speed (only the launcher's
game, made from the disc image, is as slow as on a console). Only the archive thread comes here (the archives' files and the sound groups), so
nothing has to be locked*/
struct KeptRead {
    u32 file, fileSize, offset, size; //where the file lies on the disc (or which one of the SD card's it is), what was read of it
    s32 result;
    u32 place, room; //in keptData, which has no gaps
    u32 time, worth; //microseconds: how long it took, and that a KB
    u32 scene; //the last one that asked for it (sceneCount)
};
static const u32 keptDataSize = 0x5C0000, maxKeptSize = 0x130000, maxKeptReads = 128;
static u8* keptData = nullptr;
static KeptRead* keptReads = nullptr; //behind keptData
static u32 keptCount = 0, keptEnd = 0; //keptEnd: how much of keptData is used
static u32 sceneCount = 0;
static u32 lastFile = 0, lastEnd = 0, lastTime = 0; //the last one kept or taken: its file, where it ends, how long it took

void CreateKeptReads() {
    if(Dolphin::IsEmulator() && !Launcher::IsThere()) return; //nothing to gain there, so the memory stays free
    keptData = EGG::Heap::alloc<u8>(keptDataSize + maxKeptReads * sizeof(KeptRead), 0x20, RootScene::sInstance->expHeapGroup.heaps[1]); //none, and all is read again
    keptReads = reinterpret_cast<KeptRead*>(keptData + keptDataSize);
}

bool HasKeptReads() { return keptData != nullptr; }

static void TakeOutRead(u32 index) { //leaves a gap in keptData
    keptEnd -= keptReads[index].room;
    --keptCount;
    keptReads[index] = keptReads[keptCount];
}
static void CloseGaps() { //in one go for all that were taken out: it can be megabytes that move
    u32 place = 0;
    for(u32 done = 0; done < keptCount; ++done) {
        u32 next = keptCount; //the one that comes next in keptData
        for(u32 i = 0; i < keptCount; ++i) if(keptReads[i].place >= place && (next == keptCount || keptReads[i].place < keptReads[next].place)) next = i;
        KeptRead& read = keptReads[next];
        if(read.place != place) memmove(&keptData[place], &keptData[read.place], read.room);
        read.place = place;
        place += read.room;
    }
}
static void DropRead(s32 index) {
    if(index < 0) return;
    TakeOutRead(index);
    CloseGaps();
}
static s32 FindRead(u32 file, u32 end) { //the one that ends there
    for(u32 i = 0; i < keptCount; ++i) if(keptReads[i].file == file && keptReads[i].offset + keptReads[i].size == end) return i;
    return -1;
}
//All of a race's come again within 3 scenes: its intro, the race, the next intro
static u32 GetWorthNow(const KeptRead& read) {
    const u32 age = sceneCount - read.scene;
    return age <= 3 ? read.worth : read.worth / (age - 2);
}
//What a trip of the drive takes at least: the way there, and 6.5 MB a second. The next time it won't be there already
static const u32 smallReadSize = 0x10000;
static bool IsOnDisc(const DVD::FileInfo& info) { return info.startAddr < 0x46000000; } //in words: 4.7 GB. The launcher's files from the SD card have other numbers
static u32 GetTripTime(u32 size) { return 60000 + size * 2 / 13; }

static bool Keep(const DVD::FileInfo& info, const void* buffer, u32 size, u32 offset, s32 result, u32 time) {
    const u32 room = nw4r::ut::RoundUp(size, 0x20), worth = time / ((size >> 10) + 1);
    //is there enough that is worth less: only then does anything go
    u32 count = keptCount, end = keptEnd;
    bool isGoing[maxKeptReads];
    for(u32 i = 0; i < keptCount; ++i) isGoing[i] = false;
    while(count == maxKeptReads || end + room > keptDataSize) {
        s32 lowest = -1;
        for(u32 i = 0; i < keptCount; ++i) if(!isGoing[i] && (lowest < 0 || GetWorthNow(keptReads[i]) < GetWorthNow(keptReads[lowest]))) lowest = i;
        if(lowest < 0 || GetWorthNow(keptReads[lowest]) >= worth) return false;
        isGoing[lowest] = true;
        --count;
        end -= keptReads[lowest].room;
    }
    if(count != keptCount) {
        for(u32 i = keptCount; i > 0; --i) if(isGoing[i - 1]) TakeOutRead(i - 1); //from the end: the last one takes the place of each that goes
        CloseGaps();
    }
    KeptRead& read = keptReads[keptCount];
    read.file = info.startAddr;
    read.fileSize = info.length;
    read.offset = offset;
    read.size = size;
    read.result = result;
    read.place = keptEnd;
    read.room = room;
    read.time = time;
    read.worth = worth;
    read.scene = sceneCount;
    memcpy(&keptData[keptEnd], buffer, size);
    keptEnd += room;
    ++keptCount;
    lastFile = info.startAddr;
    lastEnd = offset + size;
    lastTime = time;
    return true;
}
static s32 ReadOrTakeKept(DVD::FileInfo* info, void* buffer, s32 length, s32 offset, s32 prio) {
    const ArchiveMgr* archives = ArchiveMgr::sInstance;
    if(keptData == nullptr || archives == nullptr || *reinterpret_cast<OS::Thread* const*>(0x800000e4) != archives->taskThread->osThread) {
        return DVD::ReadPrio(info, buffer, length, offset, prio);
    }
    const u32 size = length, from = offset;
    const bool isNext = lastFile == info->startAddr && lastEnd == from;
    if(size - 1 >= maxKeptSize) {
        if(isNext) DropRead(FindRead(lastFile, from)); //no use without this
        return DVD::ReadPrio(info, buffer, length, offset, prio);
    }
    for(u32 i = 0; i < keptCount; ++i) {
        KeptRead& read = keptReads[i];
        if(read.file != info->startAddr || read.offset != from || read.size != size || read.fileSize != info->length) continue;
        read.scene = sceneCount;
        lastFile = read.file;
        lastEnd = from + size;
        lastTime = read.time;
        memcpy(buffer, &keptData[read.place], size);
        OS::DCStoreRange(buffer, size); //as if the drive had written it: some of it is for the sound processor, and the callers drop what the cache holds
        return read.result;
    }
    const u32 start = OS::GetTick();
    const s32 result = DVD::ReadPrio(info, buffer, length, offset, prio);
    u32 time = (OS::GetTick() - start) / (OS::GetTimerClock() / 1000000);
    const bool isDisc = IsOnDisc(*info);
    if(result > 0 && (time > 20000 || isNext || (isDisc && size <= smallReadSize))) {
        //the two are one trip of the drive: both or none
        const s32 first = isNext ? FindRead(lastFile, from) : -1;
        if(isNext) time += lastTime;
        else if(isDisc && time < GetTripTime(size)) time = GetTripTime(size);
        if(!Keep(*info, buffer, size, from, result, time) && first >= 0) DropRead(first);
    }
    return result;
}
kmCall(0x802228d4, ReadOrTakeKept); //EGG::DvdRipper::LoadToMainRAM: every archive
kmCall(0x800b03e0, ReadOrTakeKept); //nw4r::ut::DvdFileStream::Read: the sound groups (and the songs, on another thread)

/*Sounds. A scene's sounds (7 MB for the single player menus) were read while nothing else went on, after everything else of the scene was
made, which takes about as long. Now the archive thread reads them meanwhile, from the moment the scene has its sound heap; when the game
asks for the same groups later (RSARPlayer::Prepare, GroupBankRequester), it waits for the archive thread as always and finds them there
(nw4r's LoadGroup reads no group twice). Only the reading is early: what the game does with a new group (its ambience, the background
sound) still happens at its own time. The archive thread ranks below the main one, which makes the scene without a pause: it gets ahead
of it for these reads, which leave the processor to the main thread but for a moment each*/
static const u32 raceGroup = 14; //every race's own sounds, 2 MB
static u32 earlyGroups[16]; //the main thread adds, the archive thread takes
static volatile u32 earlyCount = 0, earlyDone = 0;
static volatile bool isLoadingEarly = false;
static int keptLevel = 0; //of the game's sound heap: right after raceGroup, 0 when that isn't there
static const s32 archivePriority = 24, earlyPriority = 15; //the main thread's: 16

static void LoadGroup(u32 group) {
    Audio::Manager* manager = Audio::Manager::sInstance;
    //which of the two sound heaps, as in Audio::FileManager::LoadGroupAsync
    nw4r::snd::SoundHeap* const mainHeap = &static_cast<EGG::SoundHeapMgr*>(manager)->heap;
    nw4r::snd::SoundHeap* heap = mainHeap;
    if(group - 70 <= 417 || group - 15 <= 41 || group == 7 || group == 8 || group == 10 || group == 12) {
        Audio::GameHeap* gameHeap = Audio::GameHeap::sInstance;
        if(*reinterpret_cast<const u32*>(reinterpret_cast<const u8*>(gameHeap) + 0x20) != 0) heap = &static_cast<EGG::SoundHeapMgr*>(gameHeap)->heap;
    }
    const bool isLoaded = static_cast<EGG::ArcPlayer*>(manager)->LoadGroup(group, heap, 0);
    if(group == raceGroup && isLoaded && keptLevel == 0) {
        const int level = mainHeap->SaveState();
        if(level > 0) keptLevel = level;
    }
}

static void LoadEarlyGroups(void*) { //the archive thread, which ranks above the main one until the last line: that one can only go on while this waits for a read
    for(; earlyDone < earlyCount; ++earlyDone) LoadGroup(earlyGroups[earlyDone]);
    isLoadingEarly = false;
    OSSetThreadPriority(ArchiveMgr::sInstance->taskThread->osThread, archivePriority);
}

static void StartEarlyGroups() { //once some are added
    if(isLoadingEarly || earlyDone == earlyCount) return;
    ArchiveMgr* archives = ArchiveMgr::sInstance;
    if(archives->taskThread->isTaskExist()) return; //it unpacks something: not ahead of the main thread
    isLoadingEarly = true;
    OSSetThreadPriority(archives->taskThread->osThread, earlyPriority);
    if(!archives->RequestTask(&LoadEarlyGroups, nullptr, 0)) {
        OSSetThreadPriority(archives->taskThread->osThread, archivePriority);
        isLoadingEarly = false;
    }
}
static void AddEarlyGroup(u32 group) {
    if(group == 0xFFFFFFFF || earlyCount == sizeof(earlyGroups) / sizeof(earlyGroups[0])) return;
    for(u32 i = 0; i < earlyCount; ++i) if(earlyGroups[i] == group) return;
    earlyGroups[earlyCount] = group;
    ++earlyCount;
}
static void ClearEarlyGroups() { //a new scene: the archive thread was waited for since the last one
    ++sceneCount;
    if(!isLoadingEarly) earlyCount = earlyDone = 0;
}

void ForgetSounds() {
    keptLevel = 0;
    if(!isLoadingEarly) earlyCount = earlyDone = 0;
}

static void StartMenuGroup() {
    const u32 group = Section::GetGroupId(SectionMgr::sInstance->nextSectionId);
    ClearEarlyGroups();
    if(group != 5) AddEarlyGroup(group); //5 (the title and main menu): not while a certain sound still plays
    StartEarlyGroups();
}
static void InitMenuSoundHeap(Audio::GameHeap& gameHeap, EGG::Heap* heap) { //MenuScene::CreateAndInitInstances
    gameHeap.Initialize(heap);
    StartMenuGroup();
}
kmCall(0x805551bc, InitMenuSoundHeap);
static void* CreateGlobe() { //GlobeScene::CreateAndInitInstances: the online menus' group is in the main heap
    StartFiles::Switch();
    StartMenuGroup();
    return GlobeMgrCreateInstance();
}
kmCall(0x805539dc, CreateGlobe);

/*The racers' voices, 300 KB each, which a race asks for at the very end (RaceRSARPlayer::LoadCharacterGroups) as Audio::CharacterActor::GetCharacterGroupId
has them: the character's group for the players of this console, the one after it, with fewer sounds, for the others (three characters have only one).
A Mii's depends on more than who races and is left to the game, as is everything else of the local players'*/
static void AddEarlyVoices() {
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    const bool areOthersMuted = OTT::AreOthersMuted();
    const u32 firstVoice = earlyCount;
    for(u32 i = 0; i < scenario.playerCount && i < 12; ++i) {
        const RacedataPlayer& player = scenario.players[i];
        const u32 character = player.characterId;
        if(character >= 24 || player.playerType == PLAYER_GHOST || player.playerType == PLAYER_NONE) continue;
        const bool isLocal = player.playerType == PLAYER_REAL_LOCAL && player.hudSlotId >= 0;
        if(!isLocal && areOthersMuted) continue;
        const u32 group = characterSoundGroups[character];
        if(group != 0xFFFFFFFF) AddEarlyGroup(group + (isLocal || character == 5 || character == 14 || character == 19 ? 0 : 1));
    }
    for(u32 i = firstVoice + 1; i < earlyCount; ++i) { //in the order they lie on the disc: the drive's ways are shorter
        const u32 group = earlyGroups[i];
        u32 k = i;
        for(; k > firstVoice && earlyGroups[k - 1] > group; --k) earlyGroups[k] = earlyGroups[k - 1];
        earlyGroups[k] = group;
    }
}

/*How much of the second memory a race's sounds get. The game takes 10 MB for every race but a battle (7 MB). What a race can ask for at most, from the sound
archive: 1.7 MB for the course, 1.75 for the voice of a player of this console with its cheers at the goal and its cannon shot, 0.6 for that of anybody else. So
3.5 MB for one racer alone (ghosts have no voices) and 7.8 for one with 11 others. With more players on this console it can be more than the game has room for; what
finds none isn't heard. A sound archive of the player's own may hold more: it gets the game's 10 MB*/
static u32 raceSoundSize = 0;
static u32 SetRaceSoundSize(Audio::GameHeap& gameHeap, u32 type) { //RaceScene::CreateAndInitInstances, in place of Audio::GameHeap::SetType: the size of the heap around it
    StartFiles::Switch();
    gameHeap.type = type;
    raceSoundSize = 0xA00000;
    if(!MyStuff::IsOwnSoundArchive()) {
        const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
        u32 voices = 0, localPlayers = 0;
        for(u32 i = 0; i < scenario.playerCount && i < 12; ++i) {
            const PlayerType playerType = scenario.players[i].playerType;
            if(playerType != PLAYER_GHOST && playerType != PLAYER_NONE) ++voices;
            if(playerType == PLAYER_REAL_LOCAL) ++localPlayers;
        }
        if(voices <= 1) raceSoundSize = 0x400000;
        else if(localPlayers <= 1) raceSoundSize = 0x800000;
    }
    return raceSoundSize + 0x100;
}
kmCall(0x805542bc, SetRaceSoundSize);

static void InitRaceSoundHeap(Audio::GameHeap& gameHeap, EGG::Heap* heap) { //RaceScene::CreateAndInitInstances
    if(gameHeap.type == 1) {
        static_cast<EGG::SoundHeapMgr&>(gameHeap).Initialize(heap, raceSoundSize);
        gameHeap.isInitialized = true;
    }
    else gameHeap.Initialize(heap); //a battle's
    ClearEarlyGroups();
    const SectionId section = SectionMgr::sInstance->nextSectionId;
    const CourseId course = Racedata::sInstance->racesScenario.settings.courseId;
    if(section == SECTION_DEMO || static_cast<u32>(course) > 41) return; //the title's demo has no sounds
    AddEarlyGroup(raceGroup);
    AddEarlyGroup(course + 15); //the course's (RaceRSARPlayer::Prepare)
    if(SectionGetRaceSoundType(section) == 3) AddEarlyVoices();
    StartEarlyGroups();
}
kmCall(0x805542ec, InitRaceSoundHeap);

/*Each scene's end takes all the sounds loaded since the game started out of the heap again (every RSARPlayer::Close, to the level the game noted
once its own group 1 was in). The next scene of a race's intro is the race, of a race often the next intro or, in a time trial, the same race again:
all with the same 2 MB, which now stay*/
static void ResetSounds() {
    int level = Audio::GroupBankRequester::currentHeapLevel;
    if(keptLevel != 0) {
        if(IsRace(SectionMgr::sInstance->nextSectionId)) level = keptLevel;
        else keptLevel = 0;
    }
    static_cast<EGG::SoundHeapMgr*>(Audio::Manager::sInstance)->LoadState(level);
}
kmBranch(0x80700184, ResetSounds);

/*EGG::Decomp::decodeSZS. Yaz0: a byte of eight flags, then eight things, each either a byte as it is (flag 1) or two or three bytes that
say how far back in what is already unpacked and how many bytes to take from there. As long as a whole group fits before the end, up to
seven bytes too many are written (the next ones overwrite them), so everything goes by two words; the last 2200 bytes go byte by byte and
never past the end. Words at any address are fine for this processor, floats are not*/
static asm s32 DecodeSZS(const u8* src, u8* dst) {
    nofralloc
    lwz r12, 4(r3)          //the unpacked size, also what the game's function gives back
    addi r3, r3, 15         //both point to the byte before the next one
    add r5, r4, r12
    addi r6, r5, -2200
    addi r4, r4, -1
    addi r5, r5, -1
    cmpwi r12, 2200
    ble tailGroup
group:
    cmplw r4, r6
    bge tailGroup
    lbzu r7, 1(r3)
    cmplwi r7, 255
    beq literals
    slwi r7, r7, 23
    li r0, 8
    mtctr r0
chunk:
    add. r7, r7, r7
    bge reference
    lbzu r0, 1(r3)
    stbu r0, 1(r4)
    bdnz chunk
    b group
literals:                   //eight bytes as they are
    lwz r0, 1(r3)
    lwz r8, 5(r3)
    addi r3, r3, 8
    stw r0, 1(r4)
    stw r8, 5(r4)
    addi r4, r4, 8
    b group
reference:
    lhz r8, 1(r3)
    srwi. r9, r8, 12
    clrlwi r10, r8, 20      //how far back, less one
    beq longer
    addi r3, r3, 2
    addi r9, r9, 2          //how many
    subf r11, r10, r4       //the first of them
    cmplwi r10, 7
    blt near
far:                        //from 8 bytes back or more: by two words
    lwz r0, 0(r11)
    lwz r8, 4(r11)
    addic. r9, r9, -8
    stw r0, 1(r4)
    stw r8, 5(r4)
    addi r4, r4, 8
    addi r11, r11, 8
    bgt far
    add r4, r4, r9          //back to where it should end
    bdnz chunk
    b group
longer:
    lbz r9, 3(r3)
    addi r3, r3, 3
    subf r11, r10, r4
    addi r9, r9, 18
    cmplwi r10, 7
    bge far
near:                       //a pattern of 1 to 7 bytes: eight one by one, then from the smallest multiple of it that is 8 bytes back or more
    lbz r0, 0(r11)
    stb r0, 1(r4)
    lbz r0, 1(r11)
    stb r0, 2(r4)
    lbz r0, 2(r11)
    stb r0, 3(r4)
    lbz r0, 3(r11)
    stb r0, 4(r4)
    lbz r0, 4(r11)
    stb r0, 5(r4)
    lbz r0, 5(r11)
    stb r0, 6(r4)
    lbz r0, 6(r11)
    stb r0, 7(r4)
    lbz r0, 7(r11)
    addic. r9, r9, -8
    stb r0, 8(r4)
    addi r4, r4, 8
    bgt pattern
    add r4, r4, r9
    bdnz chunk
    b group
pattern:
    lis r8, 0xECA9          //a digit for each length: 1 8, 2 8, 3 9, 4 8, 5 10, 6 12, 7 14
    addi r8, r8, -0x6780    //=0xECA89880
    addi r10, r10, 1
    slwi r10, r10, 2
    srw r8, r8, r10
    clrlwi r8, r8, 28
    addi r11, r4, 1
    subf r11, r8, r11
    b far

tailGroup:
    cmplw r4, r5
    bge done
    lbzu r7, 1(r3)
    slwi r7, r7, 23
    li r0, 8
    mtctr r0
tailChunk:
    cmplw r4, r5
    bge done
    add. r7, r7, r7
    bge tailReference
    lbzu r0, 1(r3)
    stbu r0, 1(r4)
    bdnz tailChunk
    b tailGroup
tailReference:
    lhz r8, 1(r3)
    srwi. r9, r8, 12
    clrlwi r10, r8, 20
    addi r3, r3, 2
    addi r9, r9, 2
    bne tailCopy
    lbzu r9, 1(r3)
    addi r9, r9, 18
tailCopy:
    subf r11, r10, r4
    subf r8, r4, r5
    cmpw r9, r8
    ble tailByte
    mr r9, r8
tailByte:
    lbz r0, 0(r11)
    addi r11, r11, 1
    stbu r0, 1(r4)
    addic. r9, r9, -1
    bgt tailByte
    bdnz tailChunk
    b tailGroup
done:
    mr r3, r12
    blr
}
kmBranch(0x80218c2c, DecodeSZS);

//Names. All of these are the game's own functions, whole, with the same answers

static inline u32 WordAt(const char* text) { return *reinterpret_cast<const u32*>(text); }
static const u32 smallLetters = 0x20202020; //or'ed in, two texts that differ only in capitals are the same (some that differ too: only to sort out)

static inline bool IsLetterCaseOnly(u8 a, u8 b) { return (a ^ b) == 0x20 && static_cast<u8>((a | 0x20) - 'a') < 26; }
//the same letters but for capitals, up to the end of name; then text has to end there too
static inline bool IsSameName(const char* name, const char* text, u32 length) {
    for(u32 i = 0; i < length; ++i) {
        const u8 a = name[i], b = text[i];
        if(a != b && !IsLetterCaseOnly(a, b)) return false;
        if(a == '\0') return false;
    }
    return name[length] == '\0';
}
//a name's first and last four letters as numbers, to tell most other names from it at once
struct NameEnds {
    NameEnds(const char* text, u32 length) : first(WordAt(text) | smallLetters), lastAt(length - 4), last(WordAt(text + length - 4) | smallLetters) {}
    inline bool IsLike(const char* name) const { return (WordAt(name) | smallLetters) == first && (WordAt(name + lastAt) | smallLetters) == last; }
    const u32 first, lastAt, last;
};
static inline bool IsDot(const char* name) { return name[0] == '.' && name[1] == '\0'; } //an entry the game steps over

//the entry of a folder (node i to end) named text: a folder when isFolder, else a file or a folder; -1: none
static s32 FindInFolder(const ARC::Handle* handle, u32 i, u32 end, const char* text, u32 length, bool isFolder) {
    const u32* nodes = reinterpret_cast<const u32*>(handle->nodes);
    const char* names = handle->fstStringPtr;
    if(length < 4) {
        while(i < end) {
            const u32* node = nodes + i * 3;
            const bool isNodeFolder = (node[0] & 0xFF000000) != 0;
            const char* name = names + (node[0] & 0x00FFFFFF);
            if(isNodeFolder || !isFolder) {
                if(IsDot(name)) { ++i; continue; }
                if(IsSameName(name, text, length)) return i;
            }
            i = isNodeFolder ? node[2] : i + 1;
        }
        return -1;
    }
    const NameEnds ends(text, length);
    const u32* const endNode = nodes + end * 3;
    const u32* node = nodes + i * 3;
    while(node < endNode) {
        const u32 word = node[0];
        const char* name = names + (word & 0x00FFFFFF);
        if((word & 0xFF000000) == 0) {
            if((WordAt(name) | smallLetters) == ends.first && !isFolder && ends.IsLike(name) && IsSameName(name, text, length)) return (node - nodes) / 3;
            node += 3;
        }
        else if(IsDot(name)) node += 3;
        else {
            if(ends.IsLike(name) && IsSameName(name, text, length)) return (node - nodes) / 3;
            node = nodes + node[2] * 3;
        }
    }
    return -1;
}

static s32 ConvertPathToEntrynum(const ARC::Handle* handle, const char* path) {
    const u32* nodes = reinterpret_cast<const u32*>(handle->nodes);
    u32 folder = handle->curDir;
    for(;;) {
        if(path[0] == '\0') return folder;
        if(path[0] == '/') { folder = 0; ++path; continue; }
        if(path[0] == '.') {
            if(path[1] == '.') {
                if(path[2] == '/') { folder = nodes[folder * 3 + 1]; path += 3; continue; }
                if(path[2] == '\0') return nodes[folder * 3 + 1];
            }
            else if(path[1] == '/') { path += 2; continue; }
            else if(path[1] == '\0') return folder;
        }
        u32 length = 0;
        while(path[length] != '\0' && path[length] != '/') ++length;
        const bool isFolder = path[length] != '\0';
        const s32 entry = FindInFolder(handle, folder + 1, nodes[folder * 3 + 2], path, length, isFolder);
        if(entry < 0) return -1;
        if(!isFolder) return entry;
        folder = entry;
        path += length + 1;
    }
}
kmBranch(0x80124894, ConvertPathToEntrynum);

//nw4r::lyt::ArcResourceAccessor::FindNameResource: the first file of that name in the current folder and everything below it
static s32 FindNameResource(const ARC::Handle* handle, const char* text) {
    const u32* nodes = reinterpret_cast<const u32*>(handle->nodes);
    const char* names = handle->fstStringPtr;
    const u32 length = strlen(text);
    const u32* const endNode = nodes + nodes[handle->curDir * 3 + 2] * 3;
    const u32* node = nodes + (handle->curDir + 1) * 3;
    if(length < 4) {
        for(; node < endNode; node += 3) {
            const char* name = names + (node[0] & 0x00FFFFFF);
            if((node[0] & 0xFF000000) == 0 && !IsDot(name) && IsSameName(name, text, length)) return (node - nodes) / 3;
        }
        return -1;
    }
    const NameEnds ends(text, length);
    for(; node < endNode; node += 3) {
        const char* name = names + (node[0] & 0x00FFFFFF);
        if((WordAt(name) | smallLetters) != ends.first) continue;
        if((node[0] & 0xFF000000) == 0 && ends.IsLike(name) && IsSameName(name, text, length)) return (node - nodes) / 3;
    }
    return -1;
}
kmBranch(0x80083d10, FindNameResource);

//a name to look for letter by letter (strcmp), with its first eight letters as two numbers
struct NameStart {
    explicit NameStart(const char* text) {
        bool isOver = false;
        for(u32 i = 0; i < 2; ++i) {
            u32 word = 0, mask = 0;
            for(u32 k = 0; k < 4; ++k) {
                word = word << 8 | (isOver ? 0 : static_cast<u8>(*text));
                mask = mask << 8 | (isOver ? 0 : 0xFF);
                if(!isOver && *text++ == '\0') isOver = true;
            }
            words[i] = word;
            masks[i] = mask;
        }
    }
    inline bool IsLike(const char* name) const { return (WordAt(name) & masks[0]) == words[0] && (WordAt(name + 4) & masks[1]) == words[1]; }
    u32 words[2], masks[2];
};

//ObjFlowHolder::GetObjIDByName: 116 bytes an object, its number, then its name (32 letters)
static u32 GetObjIDByName(const u8* holder, const char* name) {
    const NameStart start(name);
    const char* objectName = *reinterpret_cast<const char* const*>(holder + 8) + 2;
    const u32 first = start.words[0], mask = start.masks[0];
    for(s32 count = *reinterpret_cast<const s16*>(holder + 4); count > 0; --count, objectName += 116) {
        if((WordAt(objectName) & mask) != first) continue;
        if(start.IsLike(objectName) && strcmp(name, objectName) == 0) return *reinterpret_cast<const u16*>(objectName - 2);
    }
    return 0;
}
kmBranch(0x8082c178, GetObjIDByName);

/*nw4r::ef::BreffSearchName and BreftSearchName (an effect's or an effect texture's data by its name) and BreffIndexOf (by its place in the
list). The list: its count at 4, from 8 on each name's length (u16), the name, where the data are and their size*/
static const u8* GetNameTable(const u8* project) { return project + *reinterpret_cast<const u32*>(project); }
static const u8* SearchEffectName(const u8* project, const char* name) {
    const u8* table = GetNameTable(project);
    const NameStart start(name);
    const u32 first = start.words[0], mask = start.masks[0];
    const u8* entry = table + 8;
    for(u32 count = *reinterpret_cast<const u16*>(table + 4); count != 0; --count) {
        const char* entryName = reinterpret_cast<const char*>(entry + 2);
        entry += *reinterpret_cast<const u16*>(entry) + 10;
        if((WordAt(entryName) & mask) != first) continue;
        if(start.IsLike(entryName) && strcmp(name, entryName) == 0) return table + *reinterpret_cast<const u32*>(entry - 8);
    }
    return nullptr;
}
kmBranch(0x80035ac0, SearchEffectName);
kmBranch(0x80035cb0, SearchEffectName);
static const u8* GetEffectByIndex(const u8* project, u32 index) {
    const u8* table = GetNameTable(project);
    if(index >= *reinterpret_cast<const u16*>(table + 4)) return nullptr;
    const u8* entry = table + 8;
    for(; index != 0; --index) entry += *reinterpret_cast<const u16*>(entry) + 10;
    return table + *reinterpret_cast<const u32*>(entry + 2 + *reinterpret_cast<const u16*>(entry));
}
kmBranch(0x80035b80, GetEffectByIndex);

/*__fill_mem, all of memset: a scene's heaps clear all they give out, tens of MB at each load. Many zeros in memory the cache holds go by whole
cache lines (dcbz, which doesn't read them first), everything else by words as before*/
static asm void FillMemory(void* dst, s32 value, u32 size) {
    nofralloc
    clrlwi r4, r4, 24
    cmplwi r5, 32
    blt bytes
toWord:
    andi. r6, r3, 3
    beq words
    stb r4, 0(r3)
    addi r3, r3, 1
    addi r5, r5, -1
    b toWord
words:
    rlwimi r4, r4, 8, 16, 23
    rlwimi r4, r4, 16, 0, 15
    cmpwi r4, 0
    bne eights
    cmplwi r5, 256
    blt eights
    srwi r0, r3, 29
    cmplwi r0, 4            //0x80000000 to 0x9FFFFFFF: cached
    bne eights
toLine:
    andi. r6, r3, 31
    beq lines
    stw r4, 0(r3)
    addi r3, r3, 4
    addi r5, r5, -4
    b toLine
lines:                      //four at a time
    srwi r6, r5, 7
    mtctr r6
    li r6, 32
    li r7, 64
    li r8, 96
line:
    dcbz r0, r3
    dcbz r6, r3
    dcbz r7, r3
    dcbz r8, r3
    addi r3, r3, 128
    bdnz line
    clrlwi r5, r5, 25
eights:
    srwi. r6, r5, 5
    beq rest
    mtctr r6
eight:
    stw r4, 0(r3)
    stw r4, 4(r3)
    stw r4, 8(r3)
    stw r4, 12(r3)
    stw r4, 16(r3)
    stw r4, 20(r3)
    stw r4, 24(r3)
    stw r4, 28(r3)
    addi r3, r3, 32
    bdnz eight
rest:
    rlwinm. r6, r5, 30, 29, 31
    beq restBytes
    mtctr r6
word:
    stw r4, 0(r3)
    addi r3, r3, 4
    bdnz word
restBytes:
    clrlwi r5, r5, 30
bytes:
    cmpwi r5, 0
    beqlr
    mtctr r5
byte:
    stb r4, 0(r3)
    addi r3, r3, 1
    bdnz byte
    blr
}
kmBranch(0x80005f84, FillMemory);

}//namespace FastLoads
}//namespace Pulsar
