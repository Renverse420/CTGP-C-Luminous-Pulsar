#include <core/rvl/OS/OS.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/rvl/devfs/isfs.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/RK/RKSystem.hpp>
#include <runtimeWrite.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <IO/IO.hpp>
#include <IO/RiivoIO.hpp>
#include <Network/OnlineMode.hpp>
#include <IO/MyStuff.hpp>
#include <Update/Restart.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/UpdateInstall.hpp>
#include <Launcher.hpp>

//The network heap's two functions, behind its mutex: the other heaps are only safe on one thread (UpdateClient.cpp has more on it)
extern "C" void* RKNetSOAlloc(u32 id, s32 size); //80658418, 0x20-aligned
extern "C" void RKNetSOFree(u32 id, void* block, s32 size); //80658498
extern "C" s32 IOSOpen2nd(const char* path, u32 mode); //801938fc, IOS_Open's second instruction
extern "C" void OSSleepTicks(s64 ticks); //801aaca8

namespace Pulsar {
namespace Update {

const Handoff* Storage::GetHandoff() {
    const Handoff* handoff = reinterpret_cast<const Handoff*>(PUL_UPDATE_HANDOFF);
    if(handoff->magic != Handoff::goodMagic) return nullptr;
    return handoff;
}

bool Storage::IsPossible() {
    const Handoff* handoff = GetHandoff();
    return handoff != nullptr && handoff->device != DEVICE_NONE && handoff->base != 0;
}

const State* Storage::GetActive() {
    const Handoff* handoff = GetHandoff();
    if(handoff == nullptr || handoff->status != STATUS_ACTIVE) return nullptr;
    return handoff->state;
}

//---------------- the folder ----------------

static bool IsRiivolution() { return Storage::GetHandoff()->device == DEVICE_RIIVOLUTION; }
static bool IsLauncher() { return Storage::GetHandoff()->device == DEVICE_SD; }
bool Storage::IsOnCard() { return IsRiivolution() || IsLauncher(); }
bool Storage::CanInstall() { return IsPossible() && IsLauncher() && Launcher::CanInstall(); }
bool Storage::CanUpdateLauncher() { return CanInstall() && Launcher::CanUpdateItself(); }
u32 Storage::GetLauncherVersion() { return IsPossible() && IsLauncher() ? Launcher::GetVersion() : 0; }
s32 Storage::GetFreeKb() { return IsPossible() && IsLauncher() ? Launcher::GetFreeKb() : -1; }

//The launcher's SD card (Launcher.hpp): its functions want a FileStruct for each open file, and what they call a descriptor is that struct's address, which
//as a number is negative. So Open hands out cardFd + a place in this table, and Read, Write, Seek and Close know those from IOS's own (small numbers)
static const s32 cardFd = 0x1000;
static const u32 cardFileCount = 8; //the download's, the log's, and the disc reads of several threads at once (ReadStored)
static Launcher::FileStruct cardFiles[cardFileCount];
static volatile bool isCardFileUsed[cardFileCount];

static s32 OpenOnCard(const char* name, int flags) {
    char path[IOS::ipcMaxPath];
    snprintf(path, IOS::ipcMaxPath, PUL_UPDATE_FOLDER "/%s", name);
    s32 place = -1;
    const int level = OS::DisableInterrupts(); //any thread
    for(u32 i = 0; i < cardFileCount && place < 0; ++i) {
        if(isCardFileUsed[i]) continue;
        isCardFileUsed[i] = true;
        place = i;
    }
    OS::RestoreInterrupts(level);
    if(place < 0) return -1;
    if(Launcher::SD().Open(&cardFiles[place], path, flags) == -1) {
        isCardFileUsed[place] = false;
        return -1;
    }
    return cardFd + place;
}

static int GetCardFd(s32 fd) { return Launcher::GetFd(cardFiles[fd - cardFd]); }

s32 Storage::Read(s32 fd, void* buffer, u32 size) { return fd >= cardFd ? Launcher::SD().Read(GetCardFd(fd), buffer, size) : IOS::Read(fd, buffer, size); }
s32 Storage::Write(s32 fd, const void* buffer, u32 size) { return fd >= cardFd ? Launcher::SD().Write(GetCardFd(fd), buffer, size) : IOS::Write(fd, buffer, size); }
s32 Storage::Seek(s32 fd, s32 offset, IOS::SeekType from) { return fd >= cardFd ? Launcher::SD().Seek(GetCardFd(fd), offset, from) : IOS::Seek(fd, offset, from); }
s32 Storage::Close(s32 fd) {
    if(fd < cardFd) return IOS::Close(fd);
    const s32 ret = Launcher::SD().Close(GetCardFd(fd));
    isCardFileUsed[fd - cardFd] = false;
    return ret;
}

//IOS_Open without its first instruction, which is done here: some launchers hook it (IO::OpenFix does the same, but returns whatever is in r3)
static asm s32 OpenFix(register const char* path, register u32 mode) {
    nofralloc
    stwu r1, -0x20(r1)
    b IOSOpen2nd
}

static void GetPath(char* path, const char* name, bool hasDevice) { //(not the launcher's: OpenOnCard)
    const char* device = IsRiivolution() ? (hasDevice ? "file" : "") : "/shared2/Pulsar";
    snprintf(path, IOS::ipcMaxPath, "%s" PUL_UPDATE_FOLDER "/%s", device, name);
}

//Riivolution does these on its device, with the path as data (as RiivoIO)
static s32 AskRiivolution(RiivoIOCtlType what, const char* name) {
    alignas(0x20) char path[IOS::ipcMaxPath];
    if(name == nullptr) snprintf(path, IOS::ipcMaxPath, "%s", PUL_UPDATE_FOLDER);
    else GetPath(path, name, false);
    const s32 device = OpenFix("file", IOS::MODE_NONE);
    if(device < 0) return device;
    const s32 ret = IOS::IOCtl(device, static_cast<IOS::IOCtlType>(what), path, strlen(path) + 1, nullptr, 0);
    IOS::Close(device);
    return ret;
}

s32 Storage::Open(const char* name, bool isWriting) {
    if(IsLauncher()) return OpenOnCard(name, isWriting ? Launcher::SD_READWRITE : Launcher::SD_READ);
    alignas(0x20) char path[IOS::ipcMaxPath];
    GetPath(path, name, true);
    const u32 mode = isWriting ? FILE_MODE_READ_WRITE : FILE_MODE_READ;
    return OpenFix(path, IsRiivolution() ? mode - 1 : mode); //Riivolution's count from 0
}

s32 Storage::Create(const char* name) {
    if(IsLauncher()) return OpenOnCard(name, Launcher::SD_READWRITE | Launcher::SD_CREATE);
    if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_CREATEFILE, name);
    else {
        alignas(0x20) char path[IOS::ipcMaxPath];
        GetPath(path, name, true);
        ISFS::CreateFile(path, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    }
    return Open(name, true);
}

void Storage::Delete(const char* name) {
    if(IsLauncher()) {
        char path[IOS::ipcMaxPath];
        snprintf(path, IOS::ipcMaxPath, PUL_UPDATE_FOLDER "/%s", name);
        Launcher::SD().Delete(path);
        return;
    }
    if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_DELETE, name);
    else {
        alignas(0x20) char path[IOS::ipcMaxPath];
        GetPath(path, name, true);
        ISFS::Delete(path);
    }
}

bool Storage::MakeFolder() {
    if(IsLauncher()) Launcher::SD().MakeFolder(PUL_UPDATE_FOLDER);
    else if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_CREATEDIR, nullptr); //an error is fine: it can be there already
    else ISFS::CreateDir("/shared2/Pulsar" PUL_UPDATE_FOLDER, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    alignas(0x20) u32 test[8];
    memset(test, 0, sizeof(test));
    return WriteWhole("Test.pul", test, sizeof(test)); //whether it is there and can be written to
}

bool Storage::ReadWhole(const char* name, void* buffer, u32 size) {
    const s32 fd = Open(name, false);
    if(fd < 0) return false;
    const s32 read = Storage::Read(fd, buffer, size);
    Storage::Close(fd);
    return read == static_cast<s32>(size);
}

bool Storage::WriteWhole(const char* name, const void* buffer, u32 size) {
    const s32 fd = Create(name);
    if(fd < 0) return false;
    const s32 written = Storage::Write(fd, buffer, size);
    const s32 closed = Storage::Close(fd);
    return written == static_cast<s32>(size) && closed >= 0;
}

//---------------- the update for the next start ----------------

static const char regions[] = "PEJK"; //the discs' letters

static void GetRegionName(char* name, const char* kind, char region) { snprintf(name, 16, "%s%c.pul", kind, region); } //"StateP.pul"
static char GetRegion() { return *reinterpret_cast<const char*>(0x80000003); }

//The Trial of the update in use is written on the pack's task thread (NoteReached), the one of a new update on the download's thread. Both announce it first: so either the
//download waits for the other, or the other sees that it comes too late
static volatile bool isTrialTaken = false;
static volatile bool isTrialNoted = false;

bool Storage::Use(const State& state, State& buffer) {
    isTrialTaken = true;
    while(isTrialNoted) OSSleepTicks(OS::GetTimerClock() / 200);
    char name[16];
    Trial& trial = reinterpret_cast<Trial&>(buffer);
    memset(&trial, 0, sizeof(Trial));
    trial.magic = Trial::goodMagic;
    trial.state = *reinterpret_cast<const u32*>(state.sha1);
    GetRegionName(name, "Try", GetRegion());
    if(!WriteWhole(name, &trial, sizeof(Trial))) return false;
    GetRegionName(name, "State", GetRegion());
    return WriteWhole(name, &state, sizeof(State)) && ReadWhole(name, &buffer, sizeof(State)) && memcmp(&buffer, &state, sizeof(State)) == 0;
}

void Storage::Forget() {
    char name[16];
    GetRegionName(name, "State", GetRegion());
    Delete(name);
    GetRegionName(name, "Try", GetRegion());
    Delete(name);
}

//---------------- the files that are no longer needed ----------------

struct Notes {
    static const u32 goodMagic = 'LUPN';
    static const u32 maxNames = 126;
    u32 magic;
    u32 count;
    u32 zero[6];
    char names[maxNames][16];
}; //0x800
size_assert(Notes, 0x800);
static const char notesFile[] = "Notes.pul";

static void ReadNotes(Notes& notes) { //an empty list without a file
    if(Storage::ReadWhole(notesFile, &notes, sizeof(Notes)) && notes.magic == Notes::goodMagic && notes.count <= Notes::maxNames) return;
    memset(&notes, 0, sizeof(Notes));
    notes.magic = Notes::goodMagic;
}

void Storage::Note(const char* name) { Note(&name, 1); }

//All at once, before any of them is made (since Beta 112): one write of the notes for a whole release, not one a file
void Storage::Note(const char* const* names, u32 count) {
    Notes* notes = static_cast<Notes*>(RKNetSOAlloc(0, sizeof(Notes)));
    if(notes == nullptr) return;
    ReadNotes(*notes);
    bool isChanged = false;
    for(u32 n = 0; n < count; ++n) {
        u32 i = 0;
        while(i < notes->count && strcmp(notes->names[i], names[n]) != 0) ++i;
        if(i != notes->count || i >= Notes::maxNames) continue;
        strncpy(notes->names[i], names[n], sizeof(notes->names[i]) - 1);
        ++notes->count;
        isChanged = true;
    }
    if(isChanged) WriteWhole(notesFile, notes, sizeof(Notes));
    RKNetSOFree(0, notes, sizeof(Notes));
}

static bool IsIn(const State* state, const char* name) {
    if(state == nullptr) return false;
    if(strcmp(state->code.stored, name) == 0) return true;
    for(u32 i = 0; i < state->fileCount; ++i) if(strcmp(state->files[i].stored, name) == 0) return true;
    return false;
}

//Those stay that the update in use has, and the one for the next start, also on the player's discs of other regions, unless it was for another beta of the pack
void Storage::CleanUp() {
    struct Block {
        Notes notes;
        State states[4];
        InstallHeader install; //and of a list that waits for the launcher: its stored files
        InstallSource sources[InstallHeader::maxSources];
    };
    Block* block = static_cast<Block*>(RKNetSOAlloc(0, sizeof(Block)));
    if(block == nullptr) return;
    u32 sourceCount = 0;
    {
        const s32 fd = Open(installFile, false);
        if(fd >= 0) {
            InstallHeader& head = block->install;
            if(Storage::Read(fd, &head, sizeof(InstallHeader)) == sizeof(InstallHeader) && head.magic == InstallHeader::goodMagic && head.sourceCount <= InstallHeader::maxSources
                && Storage::Read(fd, block->sources, head.sourceCount * sizeof(InstallSource)) == static_cast<s32>(head.sourceCount * sizeof(InstallSource))) sourceCount = head.sourceCount;
            Storage::Close(fd);
        }
    }
    const State* states[5];
    states[4] = GetActive();
    for(int i = 0; i < 4; ++i) {
        char name[16];
        GetRegionName(name, "State", regions[i]);
        State& state = block->states[i];
        states[i] = nullptr;
        if(ReadWhole(name, &state, sizeof(State)) && state.magic == State::goodMagic && state.version == 1 && state.fileCount <= State::maxFiles && state.base == GetPackVersion()) states[i] = &state;
    }
    Notes& notes = block->notes;
    ReadNotes(notes);
    u32 kept = 0;
    for(u32 i = 0; i < notes.count; ++i) {
        bool isNeeded = false;
        for(int j = 0; j < 5; ++j) if(IsIn(states[j], notes.names[i])) isNeeded = true;
        for(u32 j = 0; j < sourceCount && !isNeeded; ++j) isNeeded = strncmp(block->sources[j].name, notes.names[i], sizeof(notes.names[i])) == 0;
        if(!isNeeded) Delete(notes.names[i]);
        else {
            if(kept != i) memcpy(notes.names[kept], notes.names[i], sizeof(notes.names[i]));
            ++kept;
        }
    }
    if(kept != notes.count) {
        OS::Report("Pulsar: update: %d old files deleted\n", notes.count - kept);
        memset(notes.names[kept], 0, (notes.count - kept) * sizeof(notes.names[0]));
        notes.count = kept;
        WriteWhole(notesFile, &notes, sizeof(Notes));
    }
    RKNetSOFree(0, block, sizeof(Block));
}

//---------------- an update for the launcher to install ----------------

bool Storage::WriteInstall(const void* list, u32 size) {
    Delete(installResultFile); //of an install before this one
    Delete(installGoodFile);
    Delete(installFile); //(Create leaves a file that is there as long as it is)
    return WriteWhole(installFile, list, size);
}

static u32 installResult = INSTALL_RESULT_NONE; //read once, when the code starts (Starter)
static char installResultName[24];
static bool isInstallOnTrial = false; //the launcher has installed a beta and waits to hear that it starts

u32 Storage::GetInstallResult(char* name, u32 nameSize) {
    if(installResult != INSTALL_RESULT_NONE && nameSize != 0) {
        strncpy(name, installResultName, nameSize - 1);
        name[nameSize - 1] = '\0';
    }
    return installResult;
}

void Storage::ForgetInstallResult() {
    if(installResult == INSTALL_RESULT_NONE) return;
    installResult = INSTALL_RESULT_NONE;
    Delete(installResultFile);
}

//---------------- the log ----------------

//"2026-12-16 16:40 pack 92, running 93, loader 1, stored 93 for 92, starts 1, reached 2": for whoever looks into an update that isn't used (a player's console said "You have
//Beta 92" after it had been updated to 93, 2026-12-16). The loader's number is a Status; stored and starts are what is in the folder now.
//"running 93 (restarted)": by itself, after the download; "(restart failed)": an earlier one didn't come back, and the player is asked to do it by hand since (Restart)
void Storage::LogStart(u32 running) {
    static bool isLogged = false;
    if(isLogged || !IsPossible()) return;
    isLogged = true;
    const s32 notes = Open(notesFile, false);
    if(notes < 0) return; //nothing was ever downloaded
    Storage::Close(notes);

    static const s32 logMax = 0x2000; //about 90 starts, then it begins again
    State* state = static_cast<State*>(RKNetSOAlloc(0, sizeof(State)));
    if(state == nullptr) return;
    alignas(0x20) Trial trial;
    alignas(0x20) char line[0xA0];
    char stored[32], name[16];
    GetRegionName(name, "State", GetRegion());
    const s32 fd = Open(name, false);
    const s32 size = fd < 0 ? fd : Storage::Read(fd, state, sizeof(State));
    if(fd >= 0) Storage::Close(fd);
    if(size < static_cast<s32>(State::headerSize) || state->magic != State::goodMagic) snprintf(stored, sizeof(stored), "nothing (%d)", size);
    else snprintf(stored, sizeof(stored), "%d for %d", state->number, state->base);
    RKNetSOFree(0, state, sizeof(State));
    GetRegionName(name, "Try", GetRegion());
    if(!ReadWhole(name, &trial, sizeof(Trial))) trial.starts = trial.reached = 99;
    OS::CalendarTime time;
    OS::TicksToCalendarTime(OS::GetTime(), &time);
    const int length = snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d pack %d, running %d%s, loader %d, stored %s, starts %d, reached %d\n", time.year, time.mon + 1, time.mday, time.hour,
        time.min, GetPackVersion(), running, Restart::IsRestarted() ? " (restarted)" : Restart::HasFailed() ? " (restart failed)" : "", GetHandoff()->status, stored, trial.starts, trial.reached);
    s32 log = Create("Log.txt");
    if(log >= 0 && Storage::Seek(log, 0, IOS::SEEK_END) > logMax) {
        Storage::Close(log);
        Delete("Log.txt");
        log = Create("Log.txt");
    }
    if(log < 0) return;
    Storage::Write(log, line, length);
    Storage::Close(log);
    OS::Report("Pulsar: update: %s", line);
}

//---------------- the game's disc functions, while an update is in use ----------------

static void WriteCode(u32 address, u32 instruction) {
    *reinterpret_cast<u32*>(address) = instruction;
    Network::FlushCode(address, 4);
}

static void WriteBranch(u32 address, u32 destination, bool isCall) { WriteCode(address, 0x48000000 | ((destination - address) & 0x03FFFFFC) | isCall); }

//A place on the disc (in words, as the disc library has them) that no disc has: the update's file i starts at firstPlace + i * placeSize
static const u32 firstPlace = 0xE0000000;
static const u32 placeSize = 0x01000000; //64 MB

//The files the update has for the game: each of its own files, and each one in its bundle. One the disc has goes by its entry, one it doesn't (new) or that
//the beta no longer has (gone) by its path
struct Served {
    s32 entryNum; //on the disc, -1: a new file
    u32 pathHash; //Hash(path)
    u32 place; //where ReadPlace finds it; 0: gone, the game is told that there is no such file
    u32 size;
}; //0x10
//From the system heap, one for each file of the update in use: none without an update (until Beta 122 a table of 512, 8 KB of the code's own memory on
//every console, downloaded beta or not)
static const u32 maxServed = 512;
static Served* served = nullptr;
static u32 servedMax = 0;
static u32 servedCount = 0;
static u32 byPathCount = 0; //the new and the gone ones: without them DVD::ConvertPathToEntryNum has nothing to ask
static const s32 virtualEntry = 0x7FFF0000; //a new file's entry number: virtualEntry + its index in served, far above any disc's (DVD::FastOpen refuses those)

//(a bundle's layout: UpdateStorage.hpp)

//A path as the disc's lookup compares it: without its first slashes, whatever the letters' case (FNV-1a)
static u32 Hash(const char* path) {
    while(*path == '/') ++path;
    u32 hash = 2166136261u;
    for(; *path != '\0'; ++path) {
        u8 c = static_cast<u8>(*path);
        if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
        hash = (hash ^ c) * 16777619u;
    }
    return hash;
}

static void AddServed(const char* path, u32 place, u32 size) {
    if(servedCount >= servedMax) return;
    Served& file = served[servedCount];
    file.entryNum = MyStuff::GetEntryNumWithout(path); //the disc's own file: one of the player's (My Stuff) takes the place of the update's as of the pack's
    file.pathHash = Hash(path);
    file.place = place;
    file.size = size;
    if(file.entryNum < 0 || place == 0) ++byPathCount;
    ++servedCount;
}

static void AddBundle(const StoredFile& stored, u32 place) {
    const s32 fd = Storage::Open(stored.stored, false);
    if(fd < 0) return;
    alignas(0x20) BundleEntry entries[8];
    const BundleHeader& header = *reinterpret_cast<const BundleHeader*>(entries);
    u32 left = 0;
    if(Storage::Read(fd, entries, sizeof(BundleHeader)) == sizeof(BundleHeader) && header.magic == BundleHeader::goodMagic && header.version == 1) left = header.count;
    while(left != 0) {
        const u32 count = left < 8 ? left : 8;
        if(Storage::Read(fd, entries, count * sizeof(BundleEntry)) != static_cast<s32>(count * sizeof(BundleEntry))) break;
        for(u32 i = 0; i < count; ++i) {
            BundleEntry& entry = entries[i];
            entry.path[sizeof(entry.path) - 1] = '\0';
            if((entry.flags & 1) != 0) AddServed(entry.path, 0, 0);
            else if((entry.offset & 3) == 0 && entry.offset <= stored.size && entry.size <= stored.size - entry.offset) AddServed(entry.path, place + entry.offset / 4, entry.size);
        }
        left -= count;
    }
    Storage::Close(fd);
}

//The end of DVD::FastOpen, with what its registers have then: the file is open, r7 is its entry's offset in the disc's table of files
static BOOL AfterFastOpen(BOOL isOpen, DVD::FileInfo* info, u32 size, u32 start, u32 entryOffset) {
    const s32 entryNum = entryOffset / 12;
    for(u32 i = 0; i < servedCount; ++i) {
        const Served& file = served[i];
        if(file.entryNum != entryNum || file.place == 0) continue;
        info->startAddr = file.place;
        info->length = file.size;
        break;
    }
    return isOpen;
}

//DVD::FastOpen from its second instruction on: its first one is the branch to FastOpen below while an update is in use
extern "C" BOOL DVDFastOpen2nd(s32 entryNum, DVD::FileInfo* info); //8015e258
static asm BOOL FastOpenRest(register s32 entryNum, register DVD::FileInfo* info) {
    nofralloc
    cmpwi r3, 0
    b DVDFastOpen2nd
}

//DVD::FastOpen's start: a new file's entry is opened here, as the game's code opens one of the disc (its place, its size, no callback, done)
static BOOL FastOpen(s32 entryNum, DVD::FileInfo* info) {
    u32 i = entryNum - virtualEntry;
    if(entryNum < virtualEntry) {
        if(!Launcher::IsThere()) return FastOpenRest(entryNum, info);
        if(entryNum < 0) return Launcher::FastOpen(entryNum, info); //no file: the game says so
        //Started by the launcher (Launcher.hpp): the pack's files have entry numbers of the launcher's, and one of those is opened without ever getting to
        //FastOpen's end (AfterFastOpen). So a file this update has is found here by its number. The others are the launcher's to open: FastOpen's start was
        //its jump, its second instruction is no longer the game's
        i = 0;
        while(i < servedCount && (served[i].entryNum != entryNum || served[i].place == 0)) ++i;
        if(i == servedCount) return Launcher::FastOpen(entryNum, info);
    }
    if(i >= servedCount || served[i].place == 0) return false;
    info->startAddr = served[i].place;
    info->length = served[i].size;
    info->callback = nullptr;
    info->commandBlock.state = 0;
    return true;
}

bool Storage::FindPath(const char* path, s32& entryNum) {
    if(byPathCount == 0 || path == nullptr) return false;
    const u32 hash = Hash(path);
    for(u32 i = 0; i < servedCount; ++i) {
        const Served& file = served[i];
        if(file.pathHash != hash || (file.entryNum >= 0 && file.place != 0)) continue; //a file the disc has goes by its entry (AfterFastOpen)
        entryNum = file.place == 0 ? -1 : virtualEntry + static_cast<s32>(i);
        return true;
    }
    return false;
}

//DVD::Open has FastOpen's code in it once more: this goes through FastOpen instead
static BOOL OpenPath(const char* path, DVD::FileInfo* info) {
    const s32 entryNum = DVD::ConvertPathToEntryNum(path);
    if(entryNum >= 0) return DVD::FastOpen(entryNum, info);
    OS::Report("Warning: DVDOpen(): file '%s' was not found.\n", path);
    return false;
}

static bool ReadStored(const StoredFile& file, void* buffer, u32 size, u32 offset) {
    if(offset > file.size) return false;
    const u32 wanted = size < file.size - offset ? size : file.size - offset; //the disc library asks for whole blocks of 0x20 bytes
    const s32 fd = Storage::Open(file.stored, false);
    if(fd < 0) return false;
    const bool isRead = (offset == 0 || Storage::Seek(fd, offset, IOS::SEEK_START) >= 0) && (wanted == 0 || Storage::Read(fd, buffer, wanted) == static_cast<s32>(wanted));
    Storage::Close(fd);
    if(isRead) memset(static_cast<u8*>(buffer) + wanted, 0, size - wanted);
    return isRead;
}

//In place of the two calls of DVD::ReadAbsAsyncPrio, which has the disc drive read and returns at once. This has read everything when it returns: whoever waits for it then
//finds it done, or has had its callback
static BOOL ReadPlace(DVD::FileInfo* info, void* buffer, u32 size, u32 place, DVD::Callback callback, s32 prio) {
    if(place < firstPlace) return DVD::ReadAbsAsyncPrio(info, buffer, size, place, callback, prio);
    DVD::CommandBlock& block = info->commandBlock;
    block.command = 1; //a read
    block.buffer = buffer;
    block.size = size;
    block.offset = place;
    const u32 file = (place - firstPlace) / placeSize;
    const bool isRead = file < Storage::GetActive()->fileCount && ReadStored(Storage::GetActive()->files[file], buffer, size, (place - firstPlace - file * placeSize) * 4);
    block.transferredSize = isRead ? size : 0;
    block.state = isRead ? 0 : -1; //done, or a fatal error
    if(callback != nullptr) callback(isRead ? size : -1, info);
    return true;
}

//---------------- a good start ----------------

static u32 reached = REACHED_NOTHING;
static bool isMainMenuReached = false;
kmRuntimeUse(0x80009824); //EGG::TSystem::OnEndFrame, which does nothing in this game

void Storage::SetMainMenuReached() { isMainMenuReached = true; }

static void NoteReached(void* howFar) {
    const u32 now = reinterpret_cast<u32>(howFar);
    const State* active = Storage::GetActive();
    isTrialNoted = true;
    if(!isTrialTaken && active != nullptr) {
        alignas(0x20) Trial trial;
        char name[16];
        GetRegionName(name, "Try", GetRegion());
        if(Storage::ReadWhole(name, &trial, sizeof(Trial)) && trial.magic == Trial::goodMagic && trial.state == *reinterpret_cast<const u32*>(active->sha1) && trial.reached < now) {
            trial.reached = now;
            Storage::WriteWhole(name, &trial, sizeof(Trial));
            OS::Report("Pulsar: update: %s has reached %s\n", active->name, now == REACHED_MAINMENU ? "the main menu" : "the title");
        }
    }
    isTrialNoted = false;
    //The beta that the launcher installed is the pack itself now: the note is for the launcher, which undoes the install if it never comes
    if(isInstallOnTrial && now != REACHED_NOTHING) {
        alignas(0x20) InstallGood good;
        memset(&good, 0, sizeof(InstallGood));
        good.magic = InstallGood::goodMagic;
        good.number = Storage::GetPackVersion();
        good.level = now == REACHED_MAINMENU ? 2 : 1;
        Storage::Delete(installGoodFile);
        const bool isWritten = Storage::WriteWhole(installGoodFile, &good, sizeof(InstallGood));
        OS::Report("Pulsar: update: the installed Beta %d has reached %s%s\n", good.number, now == REACHED_MAINMENU ? "the main menu" : "the title", isWritten ? "" : " (the note could not be written)");
    }
}

//Every frame, until the main menu has been there for 2 seconds (or 2 seconds have passed since). With Boot To Retro WFC the game begins in the online menu, and a player can go without the
//main menu for many starts: that one counts as much, or the loader would give up a good update
static void OnFrame() {
    static u32 sectionFrames = 0, mainMenuFrames = 0;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if(sectionMgr == nullptr || sectionMgr->curSection == nullptr || System::sInstance == nullptr) return;
    ++sectionFrames;
    if(isMainMenuReached || sectionMgr->curSection->sectionId == SECTION_P1_WIFI) ++mainMenuFrames;
    const u32 now = mainMenuFrames >= 120 ? REACHED_MAINMENU : sectionFrames >= 180 ? REACHED_SECTION : REACHED_NOTHING;
    if(now == reached || !System::sInstance->taskThread->Request(&NoteReached, reinterpret_cast<void*>(now), 0)) return; //the thread has too much to do: again in the next frame
    reached = now;
    if(now == REACHED_MAINMENU) WriteCode(kmRuntimeAddr(0x80009824), 0x4E800020); //blr, as it was
}

kmRuntimeUse(0x8015e254); //DVD::FastOpen's start
kmRuntimeUse(0x8015e2b8); //DVD::FastOpen's end
kmRuntimeUse(0x8015e2bc); //DVD::Open
kmRuntimeUse(0x8015e7fc); //DVD::ReadAsyncPrio's and DVD::ReadPrio's call of DVD::ReadAbsAsyncPrio
kmRuntimeUse(0x8015e8dc);

//How many files a bundle has for the game: its header alone
static u32 CountBundle(const StoredFile& stored) {
    const s32 fd = Storage::Open(stored.stored, false);
    if(fd < 0) return 0;
    alignas(0x20) BundleHeader header;
    u32 count = 0;
    if(Storage::Read(fd, &header, sizeof(BundleHeader)) == sizeof(BundleHeader) && header.magic == BundleHeader::goodMagic && header.version == 1) count = header.count;
    Storage::Close(fd);
    return count < maxServed ? count : maxServed;
}

//Runs when the loader has put the code in place: before the game opens its first file (and before the game's module is linked: the system heap, which the
//loader has just taken this code's memory from, is main.dol's)
struct Starter {
    Starter() {
        //The launcher's DVD::Open looks its SD card files up itself, past the pack's lookup (a player's own file in My Stuff, an update's new one):
        //through it and FastOpen instead, as the game's own does
        if(Launcher::IsThere()) WriteBranch(kmRuntimeAddr(0x8015e2bc), reinterpret_cast<u32>(&OpenPath), false);
        if(Storage::IsPossible()) { //what the launcher left about an install, if anything: two small files that are usually not there
            const s32 trial = Storage::Open(installTrialFile, false);
            if(trial >= 0) {
                Storage::Close(trial);
                isInstallOnTrial = true;
                WriteBranch(kmRuntimeAddr(0x80009824), reinterpret_cast<u32>(&OnFrame), false);
            }
            alignas(0x20) InstallResultNote note;
            if(Storage::ReadWhole(installResultFile, &note, sizeof(InstallResultNote)) && note.magic == InstallResultNote::goodMagic && note.result <= INSTALL_RESULT_NOSTART) {
                installResult = note.result;
                memcpy(installResultName, note.name, sizeof(installResultName));
                installResultName[sizeof(installResultName) - 1] = '\0';
                OS::Report("Pulsar: update: the launcher did not install %s (%d)\n", installResultName, installResult);
            }
        }
        const State* state = Storage::GetActive();
        if(state == nullptr) return;
        u32 count = 0;
        for(u32 i = 0; i < state->fileCount; ++i) {
            const StoredFile& file = state->files[i];
            count += strncmp(file.path, bundleFolder, sizeof(bundleFolder) - 1) == 0 ? CountBundle(file) : 1;
        }
        if(count > maxServed) count = maxServed;
        if(count != 0) served = static_cast<Served*>(EGG::Heap::alloc(count * sizeof(Served), 4, RKSystem::mInstance.EGGSystem));
        if(served != nullptr) servedMax = count;
        for(u32 i = 0; i < state->fileCount; ++i) {
            const StoredFile& file = state->files[i];
            if(strncmp(file.path, bundleFolder, sizeof(bundleFolder) - 1) == 0) AddBundle(file, firstPlace + i * placeSize);
            else AddServed(file.path, firstPlace + i * placeSize, file.size);
        }
        u32 gone = 0;
        for(u32 i = 0; i < servedCount; ++i) gone += served[i].place == 0;
        WriteBranch(kmRuntimeAddr(0x8015e254), reinterpret_cast<u32>(&FastOpen), false);
        WriteBranch(kmRuntimeAddr(0x8015e2b8), reinterpret_cast<u32>(&AfterFastOpen), false);
        WriteBranch(kmRuntimeAddr(0x8015e2bc), reinterpret_cast<u32>(&OpenPath), false);
        WriteBranch(kmRuntimeAddr(0x8015e7fc), reinterpret_cast<u32>(&ReadPlace), true);
        WriteBranch(kmRuntimeAddr(0x8015e8dc), reinterpret_cast<u32>(&ReadPlace), true);
        WriteBranch(kmRuntimeAddr(0x80009824), reinterpret_cast<u32>(&OnFrame), false);
        OS::Report("Pulsar: update: %s, %d files, %d for the game (%d by their path: %d gone)\n", state->name, state->fileCount, servedCount, byPathCount, gone);
    }
};
static Starter starter;

}//namespace Update
}//namespace Pulsar
