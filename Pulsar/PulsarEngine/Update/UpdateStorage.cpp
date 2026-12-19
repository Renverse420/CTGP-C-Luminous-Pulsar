#include <core/rvl/OS/OS.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/rvl/devfs/isfs.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <runtimeWrite.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <IO/IO.hpp>
#include <IO/RiivoIO.hpp>
#include <Network/OnlineMode.hpp>
#include <IO/MyStuff.hpp>
#include <Update/Restart.hpp>
#include <Update/UpdateStorage.hpp>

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

//IOS_Open without its first instruction, which is done here: some launchers hook it (IO::OpenFix does the same, but returns whatever is in r3)
static asm s32 OpenFix(register const char* path, register u32 mode) {
    nofralloc
    stwu r1, -0x20(r1)
    b IOSOpen2nd
}

static void GetPath(char* path, const char* name, bool hasDevice) {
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
    alignas(0x20) char path[IOS::ipcMaxPath];
    GetPath(path, name, true);
    const u32 mode = isWriting ? FILE_MODE_READ_WRITE : FILE_MODE_READ;
    return OpenFix(path, IsRiivolution() ? mode - 1 : mode); //Riivolution's count from 0
}

s32 Storage::Create(const char* name) {
    if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_CREATEFILE, name);
    else {
        alignas(0x20) char path[IOS::ipcMaxPath];
        GetPath(path, name, true);
        ISFS::CreateFile(path, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    }
    return Open(name, true);
}

void Storage::Delete(const char* name) {
    if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_DELETE, name);
    else {
        alignas(0x20) char path[IOS::ipcMaxPath];
        GetPath(path, name, true);
        ISFS::Delete(path);
    }
}

bool Storage::MakeFolder() {
    if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_CREATEDIR, nullptr); //an error is fine: it can be there already
    else ISFS::CreateDir("/shared2/Pulsar" PUL_UPDATE_FOLDER, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    alignas(0x20) u32 test[8];
    memset(test, 0, sizeof(test));
    return WriteWhole("Test.pul", test, sizeof(test)); //whether it is there and can be written to
}

bool Storage::ReadWhole(const char* name, void* buffer, u32 size) {
    const s32 fd = Open(name, false);
    if(fd < 0) return false;
    const s32 read = IOS::Read(fd, buffer, size);
    IOS::Close(fd);
    return read == static_cast<s32>(size);
}

bool Storage::WriteWhole(const char* name, const void* buffer, u32 size) {
    const s32 fd = Create(name);
    if(fd < 0) return false;
    const s32 written = IOS::Write(fd, buffer, size);
    const s32 closed = IOS::Close(fd);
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

void Storage::Note(const char* name) {
    Notes* notes = static_cast<Notes*>(RKNetSOAlloc(0, sizeof(Notes)));
    if(notes == nullptr) return;
    ReadNotes(*notes);
    u32 i = 0;
    while(i < notes->count && strcmp(notes->names[i], name) != 0) ++i;
    if(i == notes->count && i < Notes::maxNames) {
        strncpy(notes->names[i], name, sizeof(notes->names[i]) - 1);
        ++notes->count;
        WriteWhole(notesFile, notes, sizeof(Notes));
    }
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
    };
    Block* block = static_cast<Block*>(RKNetSOAlloc(0, sizeof(Block)));
    if(block == nullptr) return;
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
    IOS::Close(notes);

    static const s32 logMax = 0x2000; //about 90 starts, then it begins again
    State* state = static_cast<State*>(RKNetSOAlloc(0, sizeof(State)));
    if(state == nullptr) return;
    alignas(0x20) Trial trial;
    alignas(0x20) char line[0xA0];
    char stored[32], name[16];
    GetRegionName(name, "State", GetRegion());
    const s32 fd = Open(name, false);
    const s32 size = fd < 0 ? fd : IOS::Read(fd, state, sizeof(State));
    if(fd >= 0) IOS::Close(fd);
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
    if(log >= 0 && IOS::Seek(log, 0, IOS::SEEK_END) > logMax) {
        IOS::Close(log);
        Delete("Log.txt");
        log = Create("Log.txt");
    }
    if(log < 0) return;
    IOS::Write(log, line, length);
    IOS::Close(log);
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

static s32 entryNums[State::maxFiles]; //the files' numbers on the disc

//The end of DVD::FastOpen, with what its registers have then: the file is open, r7 is its entry's offset in the disc's table of files
static BOOL AfterFastOpen(BOOL isOpen, DVD::FileInfo* info, u32 size, u32 start, u32 entryOffset) {
    const State* state = Storage::GetActive();
    const s32 entryNum = entryOffset / 12;
    for(u32 i = 0; i < state->fileCount; ++i) {
        if(entryNums[i] != entryNum) continue;
        info->startAddr = firstPlace + i * placeSize;
        info->length = state->files[i].size;
        break;
    }
    return isOpen;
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
    const bool isRead = (offset == 0 || IOS::Seek(fd, offset, IOS::SEEK_START) >= 0) && (wanted == 0 || IOS::Read(fd, buffer, wanted) == static_cast<s32>(wanted));
    IOS::Close(fd);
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
    isTrialNoted = true;
    if(!isTrialTaken) {
        alignas(0x20) Trial trial;
        char name[16];
        GetRegionName(name, "Try", GetRegion());
        const State* active = Storage::GetActive();
        const u32 now = reinterpret_cast<u32>(howFar);
        if(Storage::ReadWhole(name, &trial, sizeof(Trial)) && trial.magic == Trial::goodMagic && trial.state == *reinterpret_cast<const u32*>(active->sha1) && trial.reached < now) {
            trial.reached = now;
            Storage::WriteWhole(name, &trial, sizeof(Trial));
            OS::Report("Pulsar: update: %s has reached %s\n", active->name, now == REACHED_MAINMENU ? "the main menu" : "the title");
        }
    }
    isTrialNoted = false;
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

kmRuntimeUse(0x8015e2b8); //DVD::FastOpen's end
kmRuntimeUse(0x8015e2bc); //DVD::Open
kmRuntimeUse(0x8015e7fc); //DVD::ReadAsyncPrio's and DVD::ReadPrio's call of DVD::ReadAbsAsyncPrio
kmRuntimeUse(0x8015e8dc);

//Runs when the loader has put the code in place: before the game opens its first file
struct Starter {
    Starter() {
        const State* state = Storage::GetActive();
        if(state == nullptr) return;
        //the disc's own files: one of the player's (My Stuff) takes the place of the update's as of the pack's
        for(u32 i = 0; i < state->fileCount; ++i) entryNums[i] = MyStuff::GetEntryNumWithout(state->files[i].path);
        WriteBranch(kmRuntimeAddr(0x8015e2b8), reinterpret_cast<u32>(&AfterFastOpen), false);
        WriteBranch(kmRuntimeAddr(0x8015e2bc), reinterpret_cast<u32>(&OpenPath), false);
        WriteBranch(kmRuntimeAddr(0x8015e7fc), reinterpret_cast<u32>(&ReadPlace), true);
        WriteBranch(kmRuntimeAddr(0x8015e8dc), reinterpret_cast<u32>(&ReadPlace), true);
        WriteBranch(kmRuntimeAddr(0x80009824), reinterpret_cast<u32>(&OnFrame), false);
        OS::Report("Pulsar: update: %s, %d files\n", state->name, state->fileCount);
    }
};
static Starter starter;

}//namespace Update
}//namespace Pulsar
