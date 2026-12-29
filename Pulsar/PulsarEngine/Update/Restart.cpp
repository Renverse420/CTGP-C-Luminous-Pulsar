#include <core/rvl/OS/OS.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <runtimeWrite.hpp>
#include <PulsarSystem.hpp>
#include <IO/IO.hpp>
#include <Network/OnlineMode.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/Restart.hpp>
#include <Launcher.hpp>
#include <Dolphin/DolphinIOS.hpp>

extern "C" void OSSleepTicks(s64 ticks); //801aaca8
extern "C" void WPADGetAddress(s32 channel, u8* address); //801bf694
extern "C" s32 WPADProbe(s32 channel, u32* type); //801c0990 -1: no Wii Remote
extern "C" int btm_remove_acl(const u8* address); //801396c4 the Bluetooth library's: ends the connection at once

namespace Pulsar {
namespace Update {

EGG::ExpHeap* Restart::menuHeap = nullptr;
volatile Restart::State Restart::state = Restart::STATE_NONE;
u8* Restart::block = nullptr;
bool Restart::isRestarted = false;

struct Dol { //the start of a main.dol
    static const u32 sectionCount = 18; //7 of code, 11 of data
    u32 offsets[sectionCount];
    u32 addresses[sectionCount]; //0x48
    u32 sizes[sectionCount]; //0x90
    u32 bss; //0xD8
    u32 bssSize;
    u32 entry; //0xE0
    u32 zero[7];
};
size_assert(Dol, 0x100);

//The block: the program, then bi2, then the loader
static const u32 dolMax = 0x2C0000; //2.69 MB on the discs of all four regions
static const u32 bi2Size = 0x2000;
static const u32 bi2Place = 0x440; //on the disc
static const u32 loaderMax = 0x1F40; //up to the game's first function (loader/build_loader.ps1)
static const u32 gameBlockSize = dolMax + bi2Size + loaderMax;
static u32 loaderSize = 0;

//Started by the launcher (Launcher.hpp), the game's program from the disc would be of no use: the launcher's jumps in its disc functions wouldn't be in it, and
//the launcher's SD card functions would be left with files that Relaunch closes. So the block gets the launcher's own program instead (a homebrew program on the
//SD card, as the Homebrew Channel starts it), and Relaunch puts that in place and starts it: the launcher finds the note that Go left, and starts the game
//again at once, as it did the first time, with the update that was just downloaded
static bool isForLauncher = false;
static bool isForMenu = false; //PrepareLauncher: the launcher stays at its menu, so there is no note, no word for a restart, and no Attempt (this game doesn't come back)
static const char launcherProgram[] = "/apps/LuminousLauncher/boot.dol"; //for a launcher that doesn't say where its program is, or none
static const u32 launcherMax = 0x100000; //its program has 0.7 MB
static const u32 launcherLowest = 0x80003400; //homebrew programs begin at 80003F00, just below where the game's does
static bool isEmulator = false; //Dolphin, however the game was started

//What the launcher's program is started with, the way the Homebrew Channel hands a program its arguments (libogc's: the word "_arg" behind the program's
//first instruction, then a struct that the starting side fills in): the program's own path, and a word that says that this start is the game's own.
//The note that Go leaves can't say that by itself: after a restart that never arrived (the user's Wii with Beta 127, 2026-12-20: the Wii Menu came up)
//it is still there when the launcher is next started by hand, which then looked like a restart that worked. So the note now has something in it, which
//tells a launcher from 0.10.0 on to go by the argument; an older one goes by the note's being there, as before
static const u32 argumentsMagic = 0x5F617267; //"_arg"
static const char restartArgument[] = "restart";
static char launcherArguments[0x60];
static u32 launcherArgumentsSize = 0; //0: none (the path is longer than anybody's), and the note stays empty

//The XML's memory patches. It also empties 7 words between 80002370 and 80002510: they still are, unless Dolphin has its cheats' code there, which has to stay
static const u32 loaderAddress = 0x80004000;
kmRuntimeUse(0x80242698); //main.dol, a blr: the loader's first call
kmRuntimeUse(0x8000a3f4); //another one: when StaticR.rel is linked
static const u32 blr = 0x4E800020;
static const u32 starterSize = 0x100; //StartProgram, which has 0x9C: at the beginning of the program's .bss

static u32 GetBranch(u32 from, u32 to) { return 0x48000000 | ((to - from) & 0x03FFFFFC); }

//---------------- the preparation ----------------

void Restart::Prepare() {
    if(state != STATE_NONE && state != STATE_FAILED) return;
    state = STATE_FAILED;
    if(menuHeap == nullptr || HasFailed()) return;
    isForMenu = false;
    isForLauncher = Launcher::IsThere();
    if(isForLauncher) {
        if(Launcher::GetBlock().launcherDol == nullptr) return; //a launcher from before 0.9.1 doesn't say where its program is: by hand
    }
    else if(*reinterpret_cast<const u8*>(0x80003184) != 0x80) return; //0x80: started as a disc. OS::Restart has another way for channels
    StartReading(isForLauncher ? launcherMax : gameBlockSize);
}

void Restart::PrepareLauncher() {
    if(state != STATE_NONE && state != STATE_FAILED) return;
    state = STATE_FAILED;
    if(menuHeap == nullptr || HasFailed()) return;
    isForLauncher = true;
    isForMenu = true;
    StartReading(launcherMax);
}

//the block, then Read. It leaves STATE_FAILED if there is no room, or the task thread has too much to do
void Restart::StartReading(u32 blockSize) {
    const u16 locked = menuHeap->dameFlag; //a menu's heap refuses everybody once the menu is there, only so that nobody does it by mistake
    menuHeap->dameFlag = 0;
    const s32 left = menuHeap->getAllocatableSize(0x20);
    if(left >= static_cast<s32>(blockSize + 0x10000)) block = static_cast<u8*>(menuHeap->alloc(blockSize, -0x20));
    menuHeap->dameFlag = locked;
    OS::Report("Pulsar: restart: %d KB free, %d needed\n", left / 1024, blockSize / 1024);
    if(block == nullptr) return;
    state = STATE_READING;
    if(System::sInstance->taskThread->Request(&Restart::Read, static_cast<void*>(nullptr), 0)) return;
    Free(); //it has too much to do
    state = STATE_FAILED;
}

void Restart::End() {
    if(state == STATE_GOING) return;
    while(state == STATE_READING) OSSleepTicks(OS::GetTimerClock() / 200);
    Release();
    menuHeap = nullptr;
}

void Restart::Release() {
    if(state == STATE_READING || state == STATE_GOING) return;
    Free();
    state = STATE_NONE;
}

void Restart::Free() {
    if(block == nullptr) return;
    const u16 locked = menuHeap->dameFlag;
    menuHeap->dameFlag = 0;
    menuHeap->free(block);
    menuHeap->dameFlag = locked;
    block = nullptr;
}

static bool ReadPlace(u32 place, u8* buffer, u32 size) { //of the disc, in bytes: whole blocks of 0x20
    static const u32 pieceMax = 0x20000; //the music, which is read from the disc too, comes in between
    DVD::FileInfo info;
    memset(&info, 0, sizeof(DVD::FileInfo));
    info.startAddr = place / 4;
    info.length = size;
    for(u32 done = 0; done < size; done += pieceMax) {
        const u32 piece = size - done < pieceMax ? size - done : pieceMax;
        if(DVD::ReadPrio(&info, buffer + done, piece, done, 2) != static_cast<s32>(piece)) return false;
    }
    return true;
}

//Where the program has a word that will be at this address: nullptr if it has none
static u32* FindWord(u8* file, u32 address) {
    const Dol& dol = *reinterpret_cast<const Dol*>(file);
    for(u32 i = 0; i < Dol::sectionCount; ++i) if(address - dol.addresses[i] < dol.sizes[i]) return reinterpret_cast<u32*>(file + dol.offsets[i] + (address - dol.addresses[i]));
    return nullptr;
}

//When the pack's files come over the network (RiiFS), Riivolution keeps the game from ending the connection: it changes two instructions
kmRuntimeUse(0x801ec430); //SOStartup
kmRuntimeUse(0x801e5ff4); //NWC24iCleanupSocket
static void KeepInstruction(u8* file, u32 address, u32 changed) {
    u32* word = FindWord(file, address);
    if(word != nullptr && *reinterpret_cast<const u32*>(address) == changed) *word = changed;
}

//It changes a letter of the devices' names too. What the game runs with now is right for the next time as well
static void KeepDeviceNames(u8* file) {
    const Dol& dol = *reinterpret_cast<const Dol*>(file);
    for(u32 i = 0; i < Dol::sectionCount; ++i) {
        const u8* end = file + dol.offsets[i] + dol.sizes[i];
        for(u8* to = file + dol.offsets[i]; to + 6 < end; ++to) {
            if(to[0] != '/' || to[1] != 'd' || to[2] != 'e' || to[3] != 'v' || to[4] != '/') continue;
            const char* now = reinterpret_cast<const char*>(dol.addresses[i] + (to - (file + dol.offsets[i])));
            const u32 length = strlen(reinterpret_cast<const char*>(to));
            if(strncmp(now, "/dev/", 5) != 0 || strlen(now) != length || memcmp(now, to, length) == 0) continue;
            OS::Report("Pulsar: restart: %s stays %s\n", to, now);
            memcpy(to, now, length);
        }
    }
}

bool Restart::ReadAll() {
    alignas(0x20) u32 places[8];
    if(!ReadPlace(0x420, reinterpret_cast<u8*>(places), sizeof(places))) return false; //the program's place, in words, is the first one
    const u32 place = places[0] * 4;
    if(!ReadPlace(place, block, sizeof(Dol))) return false;

    //the same program that runs now? Nothing of it may end up behind that one's end: there is this code, which has to stay until the program starts
    const Dol dol = *reinterpret_cast<const Dol*>(block);
    const u32 programEnd = SystemManager::sInstance->dolEnd;
    u32 size = sizeof(Dol);
    for(u32 i = 0; i < Dol::sectionCount; ++i) {
        if(dol.sizes[i] == 0) continue;
        const u32 end = dol.offsets[i] + dol.sizes[i];
        if(dol.offsets[i] < sizeof(Dol) || end > dolMax || (dol.sizes[i] & 3) != 0 || (dol.addresses[i] & 3) != 0 || dol.addresses[i] < loaderAddress
            || dol.addresses[i] + dol.sizes[i] > programEnd || (dol.addresses[i] < dol.bss + starterSize && dol.addresses[i] + dol.sizes[i] > dol.bss)) return false;
        if(end > size) size = end;
    }
    if(dol.bss < loaderAddress || dol.bss + dol.bssSize > programEnd || dol.entry < loaderAddress || dol.entry >= dol.bss) return false;
    if(!ReadPlace(place, block, nw4r::ut::RoundUp(size, 0x20)) || !ReadPlace(bi2Place, block + dolMax, bi2Size)) return false;
    const u32 first = kmRuntimeAddr(0x80242698), second = kmRuntimeAddr(0x8000a3f4);
    u32* firstWord = FindWord(block, first);
    u32* secondWord = FindWord(block, second);
    if(firstWord == nullptr || secondWord == nullptr || *firstWord != blr || *secondWord != blr) return false;
    *firstWord = GetBranch(first, loaderAddress);
    *secondWord = GetBranch(second, loaderAddress);
    KeepDeviceNames(block);
    KeepInstruction(block, kmRuntimeAddr(0x801ec430), 0x3A400000); //li r18, 0
    KeepInstruction(block, kmRuntimeAddr(0x801e5ff4), blr);

    const s32 entry = DVD::ConvertPathToEntryNum("/Binaries/Loader.pul");
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return false;
    loaderSize = info.length;
    const bool isRead = loaderSize != 0 && loaderSize <= loaderMax && DVD::ReadPrio(&info, block + dolMax + bi2Size, nw4r::ut::RoundUp(loaderSize, 0x20), 0, 2) > 0;
    DVD::Close(&info);
    return isRead;
}

static const char* GetLauncherProgram() {
    if(Launcher::IsThere() && Launcher::GetBlock().launcherDol != nullptr) return Launcher::GetBlock().launcherDol;
    return launcherProgram;
}

//Its size, 0 if it isn't there. Through the launcher's SD card functions, or from Riivolution's card, as the pack's own files there (IO/RiivoIO). Dolphin has neither
static u32 ReadLauncherFile(u8* block) {
    if(Launcher::IsThere()) {
        const Launcher::SDFunctions& sd = Launcher::SD();
        Launcher::FileStruct file;
        if(sd.Open(&file, GetLauncherProgram(), Launcher::SD_READ) == -1) return 0;
        const u32 size = file.size;
        const bool isRead = size >= sizeof(Dol) && size <= launcherMax && sd.Read(Launcher::GetFd(file), block, size) == static_cast<int>(size);
        sd.Close(Launcher::GetFd(file));
        return isRead ? size : 0;
    }
    if(IO::sInstance->type != IOType_RIIVO) return 0;
    char path[0x40];
    snprintf(path, sizeof(path), "file%s", GetLauncherProgram());
    const s32 file = IO::OpenFix(path, IOS::MODE_NONE); //Riivolution's "to read"
    if(file < 0) return 0;
    const s32 size = IOS::Seek(file, 0, IOS::SEEK_END);
    bool isRead = size >= static_cast<s32>(sizeof(Dol)) && size <= static_cast<s32>(launcherMax) && IOS::Seek(file, 0, IOS::SEEK_START) == 0;
    static const s32 pieceMax = 0x20000;
    for(s32 done = 0; isRead && done < size; done += pieceMax) {
        const s32 piece = size - done < pieceMax ? size - done : pieceMax;
        isRead = IOS::Read(file, block + done, piece) == piece;
    }
    IOS::Close(file);
    return isRead ? size : 0;
}

//The launcher's program, whole, from the SD card. The same care as with the game's: everything of it has to land inside what is the game's program now
//(Relaunch runs from the pack's code, which lies behind that), and nothing where the starter goes
static bool ReadLauncher(u8* block) {
    const u32 size = ReadLauncherFile(block);
    if(size == 0) return false;
    const Dol& dol = *reinterpret_cast<const Dol*>(block);
    const u32 highest = SystemManager::sInstance->dolEnd;
    bool hasEntry = false;
    for(u32 i = 0; i < Dol::sectionCount; ++i) {
        if(dol.sizes[i] == 0) continue;
        const u32 end = dol.offsets[i] + dol.sizes[i];
        if(dol.offsets[i] < sizeof(Dol) || end < dol.offsets[i] || end > size || (dol.addresses[i] & 3) != 0 || dol.addresses[i] < launcherLowest
            || dol.addresses[i] + dol.sizes[i] > highest || (dol.addresses[i] < dol.bss + starterSize && dol.addresses[i] + dol.sizes[i] > dol.bss)) return false;
        if(dol.entry - dol.addresses[i] < dol.sizes[i]) hasEntry = true;
    }
    return hasEntry && (dol.bss & 3) == 0 && dol.bss >= launcherLowest && dol.bssSize >= starterSize && dol.bss + dol.bssSize <= highest;
}

void Restart::Read(void*) {
    const bool isRead = isForLauncher ? ReadLauncher(block) : ReadAll();
    OS::Report("Pulsar: restart: %s\n", isRead ? "ready" : "not possible");
    state = isRead ? STATE_READY : STATE_FAILED;
}

//---------------- whether it works here ----------------

struct Attempt { //the file, there from Go to the title screen that follows
    static const u32 goodMagic = 0x4C555052; //'LUPR'
    static const u32 currentWay = 1; //another number when the restart is done in another way: that one deserves a try of its own
    u32 magic;
    u32 way;
    u32 zero[6];
};
static const char attemptFile[] = "Restart.pul";
static u32* const restartedFlag = reinterpret_cast<u32*>(0x800017F0); //after the Handoff (UpdateState.hpp): nobody uses it, and the program leaves it alone

//Dolphin does come back, and there somebody may well close it in the meantime
static bool IsUncertain() { return Storage::IsPossible() && Storage::IsOnCard(); }

bool Restart::HasFailed() {
    static s32 known = -1; //after a download it is, from this start's check on (Storage::LogStart)
    if(known < 0) {
        alignas(0x20) Attempt attempt;
        known = IsUncertain() && !isRestarted && Storage::ReadWhole(attemptFile, &attempt, sizeof(Attempt)) && attempt.magic == Attempt::goodMagic && attempt.way == Attempt::currentWay;
    }
    return known != 0;
}

static void NoteAttempt() {
    if(!IsUncertain()) return;
    alignas(0x20) Attempt attempt;
    memset(&attempt, 0, sizeof(Attempt));
    attempt.magic = Attempt::goodMagic;
    attempt.way = Attempt::currentWay;
    Storage::WriteWhole(attemptFile, &attempt, sizeof(Attempt));
}

static void DeleteAttempt(void*) { Storage::Delete(attemptFile); }

struct RestartStarter { //when the loader has put the code in place
    RestartStarter() {
        Restart::isRestarted = *restartedFlag == Attempt::goodMagic;
        *restartedFlag = 0;
        //through the launcher, the launcher says so: it found the note that Go left
        if(Launcher::IsThere()) Restart::isRestarted = (Launcher::GetBlock().flags & Launcher::Block::flagRestarted) != 0;
    }
};
static RestartStarter restartStarter;

static void OnSectionLoad() { //the first one: the title screen is about to come up, so this start has worked
    static bool isDone = false;
    if(isDone) return;
    isDone = true;
    if(!Restart::IsRestarted()) return;
    OS::Report("Pulsar: restart: done\n");
    if(IsUncertain()) System::sInstance->taskThread->Request(&DeleteAttempt, static_cast<void*>(nullptr), 0);
}
static SectionLoadHook noteRestarted(OnSectionLoad);

//---------------- the restart ----------------

kmRuntimeUse(0x801a86f4); //OS::Restart's call of OS::__Reboot, once everything is shut down
kmRuntimeUse(0x801a86b0); //where OS::Restart chooses its way by how the game was started (OS::GetAppType): that call is only on a disc's
kmRuntimeUse(0x801ebdf0); //NWC24Shutdown, one of the functions that OS::Restart calls for that, until each has returned true and then once more
static const SectionId restartSection = static_cast<SectionId>(5); //none of the game's menus: in place of loading it, SectionMgr calls SystemManager::RestartGame

//In place of NWC24Shutdown, which has the Wii's network service prepare for the end: here it goes on running, and would stay like that.
//Dolphin has to be told that the Wii Remotes are gone: it takes no notice of the reset that comes for them next, and wouldn't connect them again. The real ones do that by themselves
static BOOL EndRemotes(BOOL isLast, u32 event) {
    static u64 waitEnd = 0;
    if(isLast || !isEmulator) return true;
    const u64 now = OS::GetTime();
    bool isOneThere = false;
    for(s32 channel = 0; channel < 4; ++channel) {
        if(WPADProbe(channel, nullptr) == -1) continue;
        isOneThere = true;
        if(waitEnd != 0) continue;
        u8 address[8];
        WPADGetAddress(channel, address);
        const int level = OS::DisableInterrupts(); //which the library works in
        btm_remove_acl(address);
        OS::RestoreInterrupts(level);
    }
    if(waitEnd == 0) waitEnd = now + OS::GetTimerClock() / 2;
    return !isOneThere || now >= waitEnd;
}

void Restart::Go() {
    if(state != STATE_READY) return;
    state = STATE_GOING;
    isEmulator = Storage::IsPossible() && (Storage::GetHandoff()->device == DEVICE_DOLPHIN || (isForLauncher && Dolphin::IsEmulator()));
    if(!isForMenu) NoteAttempt();
    if(isForLauncher) {
        const char* path = GetLauncherProgram();
        const u32 length = strlen(path), wordSize = isForMenu ? 0 : sizeof(restartArgument);
        launcherArgumentsSize = 0;
        if(3 + length + 1 + wordSize <= sizeof(launcherArguments)) {
            memcpy(launcherArguments, "sd:", 3);
            memcpy(launcherArguments + 3, path, length + 1);
            if(wordSize != 0) memcpy(launcherArguments + 3 + length + 1, restartArgument, wordSize);
            launcherArgumentsSize = 3 + length + 1 + wordSize;
        }
    }
    if(isForLauncher && !isForMenu && Launcher::GetBlock().restartNote != nullptr) { //its being there is the message; what is in it says that the argument comes too
        Launcher::FileStruct note;
        if(Launcher::SD().Open(&note, Launcher::GetBlock().restartNote, Launcher::SD_READWRITE | Launcher::SD_CREATE | Launcher::SD_TRUNCATE) != -1) {
            if(launcherArgumentsSize != 0) Launcher::SD().Write(Launcher::GetFd(note), restartArgument, sizeof(restartArgument) - 1);
            Launcher::SD().Close(Launcher::GetFd(note));
        }
    }
    const u32 call = kmRuntimeAddr(0x801a86f4), service = kmRuntimeAddr(0x801ebdf0);
    *reinterpret_cast<u32*>(call) = GetBranch(call, reinterpret_cast<u32>(&Restart::Relaunch)) | 1;
    Network::FlushCode(call, 4);
    if(isForLauncher) {
        //OS::Restart goes one of three ways: a disc's (to the call above), a channel's (it has the system start the title again), and for anything else a
        //reset of the console. Which one, the byte at 80003184 says, and the launcher leaves that as the Homebrew Channel had it. Dolphin says "disc" there,
        //a console doesn't: its restart ended in the Wii Menu (the user's Wii, 2026-12-20, Beta 127). Riivolution starts the game as a disc's, so the other
        //way stays as it is. Here: straight to the disc's way, whatever the byte says
        const u32 choice = kmRuntimeAddr(0x801a86b0);
        *reinterpret_cast<u32*>(choice) = 0x4800002C; //b 801a86dc
        Network::FlushCode(choice, 4);
    }
    *reinterpret_cast<u32*>(service) = GetBranch(service, reinterpret_cast<u32>(&EndRemotes));
    Network::FlushCode(service, 4);
    SectionMgr* sectionMgr = SectionMgr::sInstance;
    sectionMgr->SetNextSection(restartSection, 0);
    sectionMgr->RequestSceneChange(20, 0xFF); //fades to black first
}

//From here on nothing of the game's own code runs any more: not even its memcpy

static void Copy(u32 to, const void* from, u32 size) { //they may overlap: the block can lie where bi2 belongs
    const u32* source = static_cast<const u32*>(from);
    u32* words = reinterpret_cast<u32*>(to);
    const u32 count = (size + 3) / 4;
    if(to < reinterpret_cast<u32>(from)) for(u32 i = 0; i < count; ++i) words[i] = source[i];
    else for(u32 i = count; i > 0; --i) words[i - 1] = source[i - 1];
}

static void Clear(u32 from, u32 end) {
    for(u32* word = reinterpret_cast<u32*>(from); word < reinterpret_cast<u32*>(end); ++word) *word = 0;
}

//Runs from the program's .bss, which the program empties itself when it starts: what lies behind the program is emptied here, and that is this pack and the stack too. So: registers only.
//Then everything out of the data cache, nothing old in the instruction cache, and off
static asm void StartProgram(register u32 entry, register u32 first, register u32 firstEnd, register u32 second, register u32 secondEnd, register u32 third, register u32 thirdEnd, register u32 memoryEnd) {
    nofralloc
clearFirst:
    cmplw r4, r5
    bge clearSecond
    dcbz r0, r4
    addi r4, r4, 0x20
    b clearFirst
clearSecond:
    cmplw r6, r7
    bge clearThird
    dcbz r0, r6
    addi r6, r6, 0x20
    b clearSecond
clearThird:
    cmplw r8, r9
    bge flush
    dcbz r0, r8
    addi r8, r8, 0x20
    b clearThird
flush:
    lis r4, 0x8000
    lis r5, 0x8180
flushFirst:
    dcbf r0, r4
    icbi r0, r4
    addi r4, r4, 0x20
    cmplw r4, r5
    blt flushFirst
    lis r4, 0x9000
flushSecond:
    dcbf r0, r4
    addi r4, r4, 0x20
    cmplw r4, r10
    blt flushSecond
    sync
    mfspr r6, HID0
    ori r6, r6, 0x0800 //flash invalidate of the instruction cache
    mtspr HID0, r6
    isync
    lis r6, 0x7FFF
    mtdec r6 //no timer before the program has set its own
    li r6, 0x2032 //as at a start: no interrupts
    mtmsr r6
    isync
    mtctr r3
    bctr
}

void Restart::Relaunch() {
    for(s32 file = 0; file < 32; ++file) IOS::Close(file); //as if the game hadn't opened any: those it needs, it opens again
    const u64 waitEnd = OS::GetTime() + OS::GetTimerClock() / 20;
    OS::RestoreInterrupts(true);
    while(OS::GetTime() < waitEnd) {} //the last answers of IOS to this program
    OS::DisableInterrupts();
    *reinterpret_cast<volatile u32*>(0xCC003004) = 0; //nor any device's interrupts, until the program asks for them
    *reinterpret_cast<volatile u16*>(0xCC00401C) = 0; //these two and the next as Riivolution leaves them: no protected memory
    *reinterpret_cast<volatile u16*>(0xCC004010) = 0xFF;
    *reinterpret_cast<volatile u32*>(0xCD006C00) = 0; //and the audio interface off

    const u8* file = block;
    const Dol& dol = *reinterpret_cast<const Dol*>(file);
    if(isForLauncher) {
        //The launcher's program in the place of the game's, and off: it sets up everything else itself, as when the Homebrew Channel starts it. Nothing
        //is emptied: where it has its variables, it empties them itself, and the starter sits at their beginning
        for(u32 i = 0; i < Dol::sectionCount; ++i) Copy(dol.addresses[i], file + dol.offsets[i], dol.sizes[i]);
        const u32 launcherEntry = dol.entry, launcherStarter = dol.bss;
        if(launcherArgumentsSize != 0 && *reinterpret_cast<const u32*>(launcherEntry + 4) == argumentsMagic) { //the program takes arguments: it moves them to where it wants them first of all
            u32* arguments = reinterpret_cast<u32*>(launcherEntry + 8);
            arguments[0] = argumentsMagic;
            arguments[1] = reinterpret_cast<u32>(launcherArguments);
            arguments[2] = launcherArgumentsSize;
        }
        Copy(launcherStarter, reinterpret_cast<const void*>(&StartProgram), starterSize);
        Network::FlushCode(launcherStarter, starterSize);
        reinterpret_cast<void (*)(u32, u32, u32, u32, u32, u32, u32, u32)>(launcherStarter)(launcherEntry, 0, 0, 0, 0, 0, 0, *reinterpret_cast<const u32*>(0x80003134));
    }
    const u32 programEnd = nw4r::ut::RoundUp(SystemManager::sInstance->dolEnd, 0x20); //(the pointer is in the .bss)
    Clear(dol.bss, dol.bss + dol.bssSize);
    for(u32 i = 0; i < Dol::sectionCount; ++i) Copy(dol.addresses[i], file + dol.offsets[i], dol.sizes[i]);
    Copy(loaderAddress, file + dolMax + bi2Size, loaderSize);

    //low memory: the debugger's and the threads' places, the pack's own (Frameskip, Retro WFC's, the Handoff), the interrupts' handlers, what was linked, the last start's parameters
    Clear(0x80000040, 0x800000C8);
    Clear(0x800000D4, 0x800000E8);
    Clear(0x80001600, 0x800017F0);
    Clear(0x80003000, 0x800030D4);
    Clear(0x800030E8, 0x800030F4);
    Clear(0x800031C0, 0x800031C8);
    *restartedFlag = Attempt::goodMagic;

    //the rest of the memory: up to the disc's table of files in the first one, whose only other content is bi2, and the game's part of the second one
    const u32 entry = dol.entry, starter = dol.bss, end = *reinterpret_cast<const u32*>(0x80003110) & ~0x1F, bi2 = *reinterpret_cast<const u32*>(0x800000F4);
    const bool isInside = bi2 >= programEnd && bi2 < end;
    if(bi2 != 0) Copy(bi2, file + dolMax, bi2Size);
    Copy(starter, reinterpret_cast<const void*>(&StartProgram), starterSize);
    Network::FlushCode(starter, starterSize);
    reinterpret_cast<void (*)(u32, u32, u32, u32, u32, u32, u32, u32)>(starter)(entry, programEnd, isInside ? bi2 & ~0x1F : end, isInside ? nw4r::ut::RoundUp(bi2 + bi2Size, 0x20) : end, end,
        *reinterpret_cast<const u32*>(0x80003124), *reinterpret_cast<const u32*>(0x80003128) & ~0x1F, *reinterpret_cast<const u32*>(0x80003134));
}

}//namespace Update
}//namespace Pulsar
