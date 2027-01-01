#include <core/rvl/OS/OS.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/rvl/devfs/isfs.hpp>
#include <core/rvl/NET/NETDigest.hpp>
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
#include <Update/CodeVersion.hpp>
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

//A name that begins with '@' is a file of the track updates' folder (Tracks/TrackUpdate.hpp)
static const char* GetFolder(const char*& name) {
    if(name[0] != '@') return PUL_UPDATE_FOLDER;
    ++name;
    return PUL_TRACKS_FOLDER;
}

static s32 OpenOnCard(const char* name, int flags) {
    char path[IOS::ipcMaxPath];
    const char* folder = GetFolder(name);
    snprintf(path, IOS::ipcMaxPath, "%s/%s", folder, name);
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
    const char* folder = GetFolder(name);
    snprintf(path, IOS::ipcMaxPath, "%s%s/%s", device, folder, name);
}

//Riivolution does these on its device, with the path as data (as RiivoIO)
static s32 AskRiivolution(RiivoIOCtlType what, const char* name, const char* folder = nullptr) {
    alignas(0x20) char path[IOS::ipcMaxPath];
    if(folder != nullptr) snprintf(path, IOS::ipcMaxPath, "%s", folder);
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
        const char* folder = GetFolder(name);
        snprintf(path, IOS::ipcMaxPath, "%s/%s", folder, name);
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

static bool MakeFolderAt(const char* folder, const char* nandFolder, const char* testName) {
    if(IsLauncher()) Launcher::SD().MakeFolder(folder);
    else if(IsRiivolution()) AskRiivolution(RIIVO_IOCTL_CREATEDIR, nullptr, folder); //an error is fine: it can be there already
    else ISFS::CreateDir(nandFolder, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    alignas(0x20) u32 test[8];
    memset(test, 0, sizeof(test));
    return Storage::WriteWhole(testName, test, sizeof(test)); //whether it is there and can be written to
}

bool Storage::MakeFolder() { return MakeFolderAt(PUL_UPDATE_FOLDER, "/shared2/Pulsar" PUL_UPDATE_FOLDER, "Test.pul"); }
bool Storage::MakeTracksFolder() { return MakeFolderAt(PUL_TRACKS_FOLDER, "/shared2/Pulsar" PUL_TRACKS_FOLDER, "@Test.pul"); }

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
    u8 stored[6]; //a track update's: its name in the folder (Tracks::StoredFile)
    u8 isTrackUpdates;
    u8 isBroken; //its file isn't there any more, or is another size: the disc's, if it has one, as without the track update
}; //0x18
//From the system heap, one for each file of the update in use: none without an update (until Beta 122 a table of 512, 8 KB of the code's own memory on
//every console, downloaded beta or not)
static const u32 maxServed = 512; //of a downloaded beta; a track update can have Tracks::maxFiles more
//A track update's file i of the table is at tracksPlace + i, and every read of it says which one with its FileInfo's start: so their places may overlap. No file of a downloaded
//beta gets here (State::maxFiles * placeSize)
static const u32 tracksPlace = 0xFE000000;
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
    const u32 hash = Hash(path);
    for(u32 i = 0; i < servedCount; ++i) if(served[i].isTrackUpdates && served[i].pathHash == hash) return; //the track update's goes over the beta's
    Served& file = served[servedCount];
    memset(&file, 0, sizeof(Served));
    file.entryNum = MyStuff::GetEntryNumWithout(path); //the disc's own file: one of the player's (My Stuff) takes the place of the update's as of the pack's
    file.pathHash = hash;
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

//Whether a track update's file is still there, before the game opens it: with somebody else's hands in the folder, or a card that lost it, the race would stop with a disc error.
//Without it the pack's own file is taken, and the next check of the main menu offers the track update again (GetFailedTracks)
static bool areTracksBroken = false;
static const u32 lostMagic = 0x4C4F5354; //'LOST', in the first empty word of the track update's trial
static void NoteTracksLost();
static bool IsStillThere(Served& file) {
    if(!file.isTrackUpdates || file.isBroken) return !file.isBroken;
    char name[16];
    snprintf(name, sizeof(name), "@%02x%02x%02x%02x%02x%02x", file.stored[0], file.stored[1], file.stored[2], file.stored[3], file.stored[4], file.stored[5]);
    const s32 fd = Storage::Open(name, false);
    const s32 size = fd < 0 ? -1 : Storage::Seek(fd, 0, IOS::SEEK_END);
    if(fd >= 0) Storage::Close(fd);
    if(size >= 0 && static_cast<u32>(size) >= file.size) return true;
    OS::Report("Pulsar: tracks: %s is missing (%d of %d bytes)\n", name + 1, size, file.size);
    file.isBroken = true;
    areTracksBroken = true;
    NoteTracksLost();
    return false;
}

//The end of DVD::FastOpen, with what its registers have then: the file is open, r7 is its entry's offset in the disc's table of files
static BOOL AfterFastOpen(BOOL isOpen, DVD::FileInfo* info, u32 size, u32 start, u32 entryOffset) {
    const s32 entryNum = entryOffset / 12;
    for(u32 i = 0; i < servedCount; ++i) {
        Served& file = served[i];
        if(file.entryNum != entryNum || file.place == 0 || !IsStillThere(file)) continue;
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
        while(i < servedCount && (served[i].entryNum != entryNum || served[i].place == 0 || !IsStillThere(served[i]))) ++i;
        if(i == servedCount) return Launcher::FastOpen(entryNum, info);
    }
    if(i >= servedCount || served[i].place == 0 || !IsStillThere(served[i])) return false;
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
        Served& file = served[i];
        if(file.pathHash != hash || (file.entryNum >= 0 && file.place != 0)) continue; //a file the disc has goes by its entry (AfterFastOpen)
        entryNum = file.place == 0 || !IsStillThere(file) ? -1 : virtualEntry + static_cast<s32>(i); //(lost: as if it had never been there, which the game's code copes with)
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

static bool ReadStored(const char* name, u32 fileSize, void* buffer, u32 size, u32 offset) {
    if(offset > fileSize) return false;
    const u32 wanted = size < fileSize - offset ? size : fileSize - offset; //the disc library asks for whole blocks of 0x20 bytes
    const s32 fd = Storage::Open(name, false);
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
    bool isRead = false;
    if(info->startAddr >= tracksPlace) { //a track update's (tracksPlace)
        const u32 idx = info->startAddr - tracksPlace;
        if(idx < servedCount) {
            const u8* stored = served[idx].stored;
            char name[16];
            snprintf(name, sizeof(name), "@%02x%02x%02x%02x%02x%02x", stored[0], stored[1], stored[2], stored[3], stored[4], stored[5]);
            isRead = ReadStored(name, served[idx].size, buffer, size, (place - info->startAddr) * 4);
        }
    }
    else {
        const u32 file = (place - firstPlace) / placeSize;
        const State* active = Storage::GetActive();
        isRead = active != nullptr && file < active->fileCount && ReadStored(active->files[file].stored, active->files[file].size, buffer, size, (place - firstPlace - file * placeSize) * 4);
    }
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

static void NoteTracksReached(u32 now);

static void NoteReached(void* howFar) {
    const u32 now = reinterpret_cast<u32>(howFar);
    NoteTracksReached(now);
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

//---------------- the track update in use ----------------

static u32 packRevision = 0;
static u32 trackRevision = 0;
static u32 trackFingerprint = 0;
static u32 tracksId = 0; //the first bytes of its state's SHA-1, 0: none in use
static bool isTracksTrialRunning = false; //it hasn't reached the main menu in any start yet
static bool isTracksTrialTaken = false; //what is stored isn't what this session uses any more: a newer one is there for the next start, or none. Its Trial isn't this one's either
static bool areTracksUsed = false; //a downloaded one is served now
static char failedTracks[24];
static u32 failedRevision = 0; //GetFailedRevision

u32 Storage::GetPackRevision() { return packRevision; }
u32 Storage::GetTrackRevision() { return trackRevision; }
u32 Storage::GetTrackFingerprint() { return trackFingerprint; }
u32 Storage::GetFailedRevision() { return failedRevision; }

const char* Storage::GetFailedTracks() {
    if(areTracksBroken && failedTracks[0] == '\0') snprintf(failedTracks, sizeof(failedTracks), "Track Update %d", trackRevision);
    if(failedTracks[0] == '\0') return nullptr;
    return failedTracks;
}

void Storage::GetTrackFileName(char* to, const u8* sha256) {
    snprintf(to, 16, "@%02x%02x%02x%02x%02x%02x", sha256[0], sha256[1], sha256[2], sha256[3], sha256[4], sha256[5]);
}

//The number and the fingerprint at the start of Binaries/Tracks.txt: "7 1A2B3C4D". Whatever is served there now
static void ReadRevision(u32& revision, u32& fingerprint) {
    revision = fingerprint = 0;
    const s32 entry = DVD::ConvertPathToEntryNum(Tracks::revisionFile);
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return;
    alignas(0x20) char text[0x20];
    const s32 read = info.length == 0 ? -1 : DVD::ReadPrio(&info, text, sizeof(text), 0, 2);
    DVD::Close(&info);
    if(read < 0) return;
    const u32 length = info.length < sizeof(text) ? info.length : sizeof(text);
    u32 i = 0;
    for(; i < length && text[i] >= '0' && text[i] <= '9'; ++i) revision = revision * 10 + text[i] - '0';
    if(i < length && text[i] == ' ') ++i;
    for(u32 digits = 0; i < length && digits < 8; ++i, ++digits) {
        const char c = text[i];
        if(c >= '0' && c <= '9') fingerprint = fingerprint << 4 | (c - '0');
        else if(c >= 'A' && c <= 'F') fingerprint = fingerprint << 4 | (c - 'A' + 10);
        else break;
    }
}

static bool IsTracksHash(const Tracks::State& state) {
    NET::SHA1Context sha1;
    u8 hash[20];
    NET::SHA1Init(&sha1);
    NET::SHA1Update(&sha1, reinterpret_cast<const u8*>(&state) + Tracks::stateHashStart, Tracks::GetStateSize(state.fileCount) - Tracks::stateHashStart);
    NET::SHA1GetDigest(&sha1, hash);
    return memcmp(hash, state.sha1, sizeof(hash)) == 0;
}

//A state of the tracks' folder, whole and as it was written, into a block of this heap (nullptr: of the network's); nullptr without a good one: isThere then says whether there is
//a file all the same, a damaged one or one that there is no memory for
static Tracks::State* ReadTracksState(const char* name, EGG::Heap* heap, u32& blockSize, bool& isThere) {
    alignas(0x20) u8 start[Tracks::State::headerSize];
    const s32 fd = Storage::Open(name, false);
    isThere = fd >= 0;
    if(fd < 0) return nullptr;
    Tracks::State* state = nullptr;
    const Tracks::State& head = *reinterpret_cast<const Tracks::State*>(start);
    if(Storage::Read(fd, start, sizeof(start)) == sizeof(start) && head.magic == Tracks::State::goodMagic && head.version == 1 && head.fileCount <= Tracks::maxFiles) {
        const u32 filesSize = head.fileCount * sizeof(Tracks::StoredFile);
        blockSize = sizeof(start) + filesSize;
        state = static_cast<Tracks::State*>(heap != nullptr ? EGG::Heap::alloc(blockSize, -0x20, heap) : RKNetSOAlloc(0, blockSize)); //from the heap's end: what stays is at its start
        if(state != nullptr) {
            memcpy(state, start, sizeof(start));
            if((filesSize != 0 && Storage::Read(fd, state->files, filesSize) != static_cast<s32>(filesSize)) || !IsTracksHash(*state)) {
                if(heap != nullptr) EGG::Heap::free(state, heap);
                else RKNetSOFree(0, state, blockSize);
                state = nullptr;
            }
        }
    }
    Storage::Close(fd);
    return state;
}

static bool IsStoredWhole(const Tracks::StoredFile& file) {
    char name[16];
    Storage::GetTrackFileName(name, file.name);
    const s32 fd = Storage::Open(name, false);
    if(fd < 0) return false;
    const s32 size = Storage::Seek(fd, 0, IOS::SEEK_END);
    Storage::Close(fd);
    return size >= 0 && static_cast<u32>(size) >= file.size;
}

//Whether the state's tracks are to be used at this start, and counts the start until it has reached the main menu once (as the loader does for a beta: Trial)
static bool TakesTracks(const Tracks::State& state) {
    if(packRevision >= state.revision) { //the pack has got them in the meantime
        OS::Report("Pulsar: tracks: the pack has revision %d, the downloaded %d isn't needed\n", packRevision, state.revision);
        return false;
    }
    //Its beta isn't the one that runs: it didn't start, couldn't be installed, or was downloaded with the disc of another region. The tracks wait for it
    const State* active = Storage::GetActive();
    const u32 beta = codeVersion.number != 0 ? codeVersion.number : active != nullptr ? active->number : Storage::GetPackVersion();
    if(beta < state.oldestBeta) {
        OS::Report("Pulsar: tracks: revision %d needs Beta %d, this is %d\n", state.revision, state.oldestBeta, beta);
        return false;
    }
    if(packRevision < state.base) { //an older pack was put back: files would be missing
        OS::Report("Pulsar: tracks: revision %d is for a pack with %d, this one has %d\n", state.revision, state.base, packRevision);
        return false;
    }
    bool isRight = true;
    for(u32 i = 0; i < state.fileCount && isRight; ++i) { //what the game reads at its start; the tracks are looked at when they are raced (IsStillThere)
        const Tracks::StoredFile& file = state.files[i];
        if((file.flags & 1) == 0 && strncmp(file.path, "/Binaries/", 10) == 0) isRight = IsStoredWhole(file);
    }
    alignas(0x20) Trial trial;
    const u32 id = *reinterpret_cast<const u32*>(state.sha1);
    if(!Storage::ReadWhole(Tracks::tryFile, &trial, sizeof(Trial)) || trial.magic != Trial::goodMagic || trial.state != id) { //lost, or the power went between UseTracks's two files:
        memset(&trial, 0, sizeof(Trial)); //it is counted from the beginning
        trial.magic = Trial::goodMagic;
        trial.state = id;
    }
    if(trial.zero[0] == lostMagic) isRight = false; //NoteTracksLost
    if(isRight && trial.reached < REACHED_MAINMENU) {
        if(trial.starts >= (trial.reached == REACHED_NOTHING ? Trial::maxStarts : Trial::maxStartsSection)) {
            isRight = false;
            failedRevision = state.revision; //(with files missing it is only damaged: downloaded again it starts)
        }
        else {
            ++trial.starts;
            isTracksTrialRunning = true;
            isRight = Storage::WriteWhole(Tracks::tryFile, &trial, sizeof(Trial)); //not without counting: one that doesn't start would be tried for ever
        }
    }
    if(!isRight) {
        strncpy(failedTracks, state.name, sizeof(failedTracks) - 1);
        OS::Report("Pulsar: tracks: %s isn't used: files are missing, or it didn't start\n", state.name);
        return false;
    }
    tracksId = id;
    return true;
}

static void AddTrackFile(const Tracks::StoredFile& stored) {
    if(servedCount >= servedMax || !Tracks::IsTrackPath(stored.path, sizeof(stored.path))) return;
    Served& file = served[servedCount];
    memset(&file, 0, sizeof(Served));
    file.entryNum = MyStuff::GetEntryNumWithout(stored.path);
    file.pathHash = Hash(stored.path);
    file.place = (stored.flags & 1) != 0 ? 0 : tracksPlace + servedCount;
    file.size = stored.size;
    memcpy(file.stored, stored.name, sizeof(file.stored));
    file.isTrackUpdates = 1;
    if(file.entryNum < 0 || file.place == 0) ++byPathCount;
    ++servedCount;
}

//A file of it is gone. The next start doesn't use it (TakesTracks), says so, and the check offers it again: also when this start ends in a crash (the race of a new track without its file)
static void NoteTracksLost() {
    if(tracksId == 0 || isTracksTrialTaken) return;
    isTracksTrialRunning = false;
    alignas(0x20) Trial trial;
    memset(&trial, 0, sizeof(Trial));
    trial.magic = Trial::goodMagic;
    trial.state = tracksId;
    trial.zero[0] = lostMagic;
    Storage::WriteWhole(Tracks::tryFile, &trial, sizeof(Trial));
}

static void NoteTracksReached(u32 now) {
    if(tracksId == 0 || !isTracksTrialRunning || isTracksTrialTaken) return;
    alignas(0x20) Trial trial;
    if(!Storage::ReadWhole(Tracks::tryFile, &trial, sizeof(Trial)) || trial.magic != Trial::goodMagic || trial.state != tracksId || trial.reached >= now) return;
    trial.reached = now;
    Storage::WriteWhole(Tracks::tryFile, &trial, sizeof(Trial));
    OS::Report("Pulsar: tracks: revision %d has reached %s\n", trackRevision, now == REACHED_MAINMENU ? "the main menu" : "the title");
}

static const u32 oldFileCount = 4;
static void GetOldFileName(char* to, u32 i) { snprintf(to, 16, "@Old%d.pul", i); }

//A list that another one takes the place of. Its files stay: they can be in use until the restart. The next start deletes the ones that no other list has (CleanUpTracks)
static void RetireTracks(const Tracks::State& state) {
    char name[16];
    for(u32 i = 0; i < oldFileCount; ++i) {
        GetOldFileName(name, i);
        const s32 fd = Storage::Open(name, false);
        if(fd < 0) {
            Storage::WriteWhole(name, &state, Tracks::GetStateSize(state.fileCount));
            return;
        }
        Storage::Close(fd);
    }
}

static void RetireTracks(const char* list, const Tracks::State& next) { //what is in that file, unless it is the same as what comes now
    u32 size;
    bool isThere;
    Tracks::State* state = ReadTracksState(list, nullptr, size, isThere);
    if(state == nullptr) return;
    if(memcmp(state->sha1, next.sha1, sizeof(state->sha1)) != 0) RetireTracks(*state);
    RKNetSOFree(0, state, size);
}

bool Storage::IsTrackFileInUse(const u8* sha256, u32 size) {
    for(u32 i = 0; i < servedCount; ++i) {
        Served& file = served[i];
        if(file.isTrackUpdates && file.place != 0 && file.size == size && memcmp(file.stored, sha256, sizeof(file.stored)) == 0) return IsStillThere(file);
    }
    return false;
}

bool Storage::NoteTracks(const Tracks::State& state) {
    RetireTracks(Tracks::nextFile, state); //another download that was stopped
    return WriteWhole(Tracks::nextFile, &state, Tracks::GetStateSize(state.fileCount));
}

bool Storage::UseTracks(const Tracks::State& state, void* buffer) {
    isTracksTrialTaken = true;
    const u32 size = Tracks::GetStateSize(state.fileCount);
    RetireTracks(Tracks::stateFile, state);
    alignas(0x20) Trial trial;
    memset(&trial, 0, sizeof(Trial));
    trial.magic = Trial::goodMagic;
    trial.state = *reinterpret_cast<const u32*>(state.sha1);
    if(!WriteWhole(Tracks::tryFile, &trial, sizeof(Trial)) || !WriteWhole(Tracks::stateFile, &state, size) || !ReadWhole(Tracks::stateFile, buffer, size) || memcmp(buffer, &state, size) != 0) return false;
    Delete(Tracks::nextFile);
    return true;
}

static volatile bool isCleaningTracks = false;

bool Storage::ForgetTracks() {
    while(isCleaningTracks) OSSleepTicks(OS::GetTimerClock() / 200); //(the check's thread, for a moment)
    failedTracks[0] = '\0';
    areTracksBroken = false;
    const bool isWaiting = isTracksTrialTaken; //a newer one was downloaded in the meantime: what is stored is that one's, for the next start
    if(areTracksUsed) { //it runs, but a file of it is lost, and the pack's own was taken in its place. From now on this console has a mixture that nobody else has: it meets nobody with
        isTracksTrialTaken = true; //the right tracks, and the next check offers them again. The other files are still in use
        trackRevision = packRevision;
        trackFingerprint = ~trackFingerprint;
    }
    if(isWaiting) return areTracksUsed;
    u32 size;
    bool isThere;
    Tracks::State* state = ReadTracksState(Tracks::stateFile, nullptr, size, isThere);
    if(state != nullptr) { //as a download that was stopped: the next one only needs what is missing, and they go when the pack has those tracks (CleanUpTracks)
        const s32 next = Open(Tracks::nextFile, false);
        if(next < 0) WriteWhole(Tracks::nextFile, state, size);
        else {
            Storage::Close(next);
            RetireTracks(*state);
        }
        RKNetSOFree(0, state, size);
    }
    Delete(Tracks::stateFile);
    if(failedRevision == 0) {
        Delete(Tracks::tryFile);
        return areTracksUsed;
    }
    alignas(0x20) Trial trial; //of no state: which one didn't start, for the next starts (CleanUpTracks). The next download writes its own over it
    memset(&trial, 0, sizeof(Trial));
    trial.magic = Trial::goodMagic;
    trial.starts = failedRevision;
    WriteWhole(Tracks::tryFile, &trial, sizeof(Trial));
    return areTracksUsed;
}

static bool HasTrackFile(const Tracks::State* state, const u8* name) {
    if(state == nullptr) return false;
    for(u32 i = 0; i < state->fileCount; ++i) if((state->files[i].flags & 1) == 0 && memcmp(state->files[i].name, name, sizeof(state->files[i].name)) == 0) return true;
    return false;
}

static void DeleteTrackFiles(const Tracks::State& state, const Tracks::State* kept, const Tracks::State* kept2, const volatile bool& isStopped) {
    u32 deleted = 0;
    for(u32 i = 0; i < state.fileCount && !isStopped; ++i) {
        const Tracks::StoredFile& file = state.files[i];
        if((file.flags & 1) != 0 || HasTrackFile(kept, file.name) || HasTrackFile(kept2, file.name)) continue;
        char name[16];
        Storage::GetTrackFileName(name, file.name);
        Storage::Delete(name);
        ++deleted;
    }
    if(deleted != 0) OS::Report("Pulsar: tracks: %d files of %s deleted\n", deleted, state.name);
}

//The files go that neither the track update in use has nor a download that is on its way: those of the lists that others took the place of, and all of them once the pack itself has
//those tracks. A list goes after its files, so one that was stopped in the middle goes on at the next start
void Storage::CleanUpTracks(const volatile bool& isStopped) {
    static bool isDone = false;
    if(isDone || !IsPossible() || isTracksTrialTaken) return;
    isDone = true;
    isCleaningTracks = true;
    u32 stateSize = 0, nextSize = 0;
    bool isStateThere, isNextThere;
    Tracks::State* state = ReadTracksState(Tracks::stateFile, nullptr, stateSize, isStateThere);
    Tracks::State* next = ReadTracksState(Tracks::nextFile, nullptr, nextSize, isNextThere);
    if(!isStateThere) { //perhaps ForgetTracks's note
        alignas(0x20) Trial trial;
        if(ReadWhole(Tracks::tryFile, &trial, sizeof(Trial)) && trial.magic == Trial::goodMagic && trial.state == 0) failedRevision = trial.starts;
    }
    if((state != nullptr || (!isStateThere && !areTracksUsed)) && (next != nullptr || !isNextThere)) { //with a list that can't be read nobody knows what is needed
        const bool isStateOver = state != nullptr && packRevision >= state->revision;
        const Tracks::State* kept = nullptr;
        if(!isStateOver) kept = state;
        const u32 newest = kept != nullptr ? kept->revision : packRevision;
        const bool isNextOver = next != nullptr && next->revision <= newest;
        const Tracks::State* keptNext = nullptr;
        if(!isNextOver) keptNext = next; //the next download goes on from there
        if(isStateOver) {
            DeleteTrackFiles(*state, kept, keptNext, isStopped);
            if(!isStopped) {
                Delete(Tracks::stateFile);
                Delete(Tracks::tryFile);
            }
        }
        if(isNextOver) {
            DeleteTrackFiles(*next, kept, keptNext, isStopped);
            if(!isStopped) Delete(Tracks::nextFile);
        }
        for(u32 i = 0; i < oldFileCount && !isStopped; ++i) {
            char name[16];
            GetOldFileName(name, i);
            u32 size;
            bool isThere;
            Tracks::State* old = ReadTracksState(name, nullptr, size, isThere);
            if(!isThere) continue;
            if(old != nullptr) {
                DeleteTrackFiles(*old, kept, keptNext, isStopped);
                RKNetSOFree(0, old, size);
            }
            if(!isStopped) Delete(name);
        }
    }
    if(next != nullptr) RKNetSOFree(0, next, nextSize);
    if(state != nullptr) RKNetSOFree(0, state, stateSize);
    isCleaningTracks = false;
}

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
        //the track update that was downloaded, unless the pack has those tracks itself by now
        ReadRevision(packRevision, trackFingerprint);
        if(Storage::GetPackVersion() != 0 && Storage::GetPackVersion() < Tracks::firstBeta) packRevision = trackFingerprint = 0; //an older zip was unpacked over a newer pack: that file is left over
        trackRevision = packRevision;
        //These lists (88 bytes a file, 24 for good) in the second memory: the system heap has just room for what the game takes from it next, GX's command buffer above all (512 KB in
        //one piece). Until Beta 177 a track update of 968 to 1022 files kept the game from starting, with Beta 178's code already 519
        EGG::Heap* heap = RKSystem::mInstance.EGGRootMEM2;
        if(heap == nullptr) heap = RKSystem::mInstance.EGGSystem;
        Tracks::State* tracks = nullptr;
        if(Storage::IsPossible()) {
            u32 size;
            bool isThere;
            tracks = ReadTracksState(Tracks::stateFile, heap, size, isThere);
            if(tracks != nullptr) {
                if(TakesTracks(*tracks)) {
                    areTracksUsed = true;
                    trackRevision = tracks->revision;
                    trackFingerprint = tracks->fingerprint;
                }
                else {
                    EGG::Heap::free(tracks, heap);
                    tracks = nullptr;
                }
            }
        }
        if(state == nullptr && tracks == nullptr) return;
        u32 count = 0;
        for(u32 i = 0; state != nullptr && i < state->fileCount; ++i) {
            const StoredFile& file = state->files[i];
            count += strncmp(file.path, bundleFolder, sizeof(bundleFolder) - 1) == 0 ? CountBundle(file) : 1;
        }
        if(count > maxServed) count = maxServed;
        if(tracks != nullptr) count += tracks->fileCount;
        if(count != 0) served = static_cast<Served*>(EGG::Heap::alloc(count * sizeof(Served), 4, heap));
        if(served != nullptr) servedMax = count;
        if(tracks != nullptr) { //first: they go over a downloaded beta's (AddServed)
            for(u32 i = 0; i < tracks->fileCount; ++i) AddTrackFile(tracks->files[i]);
            OS::Report("Pulsar: tracks: %s, %d files, on a pack with revision %d\n", tracks->name, tracks->fileCount, packRevision);
            EGG::Heap::free(tracks, heap);
        }
        for(u32 i = 0; state != nullptr && i < state->fileCount; ++i) {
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
        OS::Report("Pulsar: update: %s, %d files for the game (%d by their path: %d gone)\n", state != nullptr ? state->name : "no beta", servedCount, byPathCount, gone);
    }
};
static Starter starter;

}//namespace Update
}//namespace Pulsar
