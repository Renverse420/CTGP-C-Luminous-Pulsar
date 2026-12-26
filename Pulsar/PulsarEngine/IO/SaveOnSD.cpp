#include <kamek.hpp>
#include <core/rvl/OS/OS.hpp>
#include <MarioKartWii/NAND/NandMgr.hpp>
#include <Launcher.hpp>

/*
The save file (rksys.dat) on the SD card when the pack was started by the launcher (Launcher.hpp).

Riivolution's <savegame external="..." clone="true"> redirects the save's whole folder to the SD card and, if nothing is there yet, starts it as a copy of
the console's own. The launcher only hands over the folder's name (the choice in its menu), so the five functions the game reaches its save file with are
replaced here, each doing on the card what the game's does in the console's memory (NandMgr; compared with their code, 2026-12-20). The folder and the file
are the ones Riivolution uses: a card can be started either way and has the same save.
After Retro Rewind's SDIO_RKSYS.cpp. Other than there, the copy of the console's save is made before the game first looks for the file, so the game
never sees one that isn't the player's yet.

Without a folder from the launcher (a choice of the XML that has no <savegame>), and always without the launcher, the game's own functions run.
*/

//The game's functions from their second instruction on (the first is the branch to the ones below)
extern "C" NandUtils::Result NandReadRKSYS2nd(NandMgr* mgr, void* buffer, u32 size, u32 offset, bool r7); //8052c0b4
extern "C" NandUtils::Result NandCheckRKSYSLength2nd(NandMgr* mgr, u32 length); //8052c210
extern "C" NandUtils::Result NandWriteToRKSYS2nd(NandMgr* mgr, const void* buffer, u32 size, u32 offset, bool r7); //8052c2d4
extern "C" NandUtils::Result NandCreateRKSYS2nd(NandMgr* mgr, u32 length); //8052c690
extern "C" NandUtils::Result NandDeleteRKSYS2nd(NandMgr* mgr, u32 length, bool r5); //8052c7e8

namespace Pulsar {
namespace SaveOnSD {

static asm NandUtils::Result GameRead(register NandMgr* mgr, void* buffer, u32 size, u32 offset, bool r7) {
    nofralloc
    stwu r1, -0xB0(r1)
    b NandReadRKSYS2nd
}
static asm NandUtils::Result GameCheckLength(register NandMgr* mgr, u32 length) {
    nofralloc
    stwu r1, -0xB0(r1)
    b NandCheckRKSYSLength2nd
}
static asm NandUtils::Result GameWrite(register NandMgr* mgr, const void* buffer, u32 size, u32 offset, bool r7) {
    nofralloc
    stwu r1, -0xB0(r1)
    b NandWriteToRKSYS2nd
}
static asm NandUtils::Result GameCreate(register NandMgr* mgr, u32 length) {
    nofralloc
    stwu r1, -0xB0(r1)
    b NandCreateRKSYS2nd
}
static asm NandUtils::Result GameDelete(register NandMgr* mgr, u32 length, bool r5) {
    nofralloc
    stwu r1, -0x30(r1)
    b NandDeleteRKSYS2nd
}

static bool IsOn() { return Launcher::IsThere() && Launcher::GetBlock().saveFolder != nullptr; }

static const u32 saveSize = 0x2BC000; //rksys.dat, always
static const u32 pieceSize = 0x2800; //the game's own buffer for its save (NandMgr's, 0x20), which it fills a new file from; the size is 280 of them

static void GetPath(char* path, u32 size) { snprintf(path, size, "%s/rksys.dat", Launcher::GetBlock().saveFolder); }

//Each folder of the path in turn: the card's functions make one at a time
static void MakeFolders() {
    char path[0x80];
    snprintf(path, sizeof(path), "%s", Launcher::GetBlock().saveFolder);
    const Launcher::SDFunctions& sd = Launcher::SD();
    for(u32 i = 1; path[i] != '\0'; ++i) {
        if(path[i] != '/') continue;
        path[i] = '\0';
        sd.MakeFolder(path); //there already: fine
        path[i] = '/';
    }
    sd.MakeFolder(path);
}

static bool Open(Launcher::FileStruct& file, int flags) {
    char path[0x80];
    GetPath(path, sizeof(path));
    return Launcher::SD().Open(&file, path, flags) != -1;
}

//Once a game: with no save on the card yet, the console's own is copied there (Riivolution's clone="true"). Without one in the console either, nothing
//is made, and the game finds that there is no save
static void CloneOnce(NandMgr* mgr) {
    static bool isDone = false;
    if(isDone) return;
    isDone = true;
    const Launcher::SDFunctions& sd = Launcher::SD();
    Launcher::FileStruct file;
    if(Open(file, Launcher::SD_READ)) {
        sd.Close(Launcher::GetFd(file));
        return;
    }
    void* piece = mgr->rkg;
    if(piece == nullptr || GameRead(mgr, piece, pieceSize, 0, true) != NandUtils::NAND_RESULT_OK) return;
    MakeFolders();
    if(!Open(file, Launcher::SD_READWRITE | Launcher::SD_CREATE | Launcher::SD_TRUNCATE)) return;
    const int fd = Launcher::GetFd(file);
    bool isCopied = true;
    for(u32 offset = 0; offset < saveSize && isCopied; offset += pieceSize) {
        if(offset != 0 && GameRead(mgr, piece, pieceSize, offset, true) != NandUtils::NAND_RESULT_OK) isCopied = false;
        else if(sd.Write(fd, piece, pieceSize) != static_cast<int>(pieceSize)) isCopied = false;
    }
    sd.Close(fd);
    if(!isCopied) { //half a save is worse than none
        char path[0x80];
        GetPath(path, sizeof(path));
        sd.Delete(path);
    }
    OS::Report("Pulsar: the console's save %s to %s\n", isCopied ? "copied" : "NOT copied", Launcher::GetBlock().saveFolder);
}

static NandUtils::Result ReadRKSYS(NandMgr* mgr, void* buffer, u32 size, u32 offset, bool r7) {
    if(!IsOn()) return GameRead(mgr, buffer, size, offset, r7);
    CloneOnce(mgr);
    Launcher::FileStruct file;
    NandUtils::Result result = NandUtils::NAND_RESULT_NOEXISTS;
    if(Open(file, Launcher::SD_READ)) {
        const Launcher::SDFunctions& sd = Launcher::SD();
        const int fd = Launcher::GetFd(file);
        int read = 0;
        if(sd.Seek(fd, offset, 0) != -1) read = sd.Read(fd, buffer, size);
        if(read < 0) read = 0;
        //a file that is too short: zeros for the rest, and the game's own check of its save says what it is worth
        if(static_cast<u32>(read) < size) memset(static_cast<u8*>(buffer) + read, 0, size - read);
        sd.Close(fd);
        result = NandUtils::NAND_RESULT_OK;
    }
    mgr->isBusy = false;
    return result;
}
kmBranch(0x8052c0b0, ReadRKSYS);

static NandUtils::Result CheckRKSYSLength(NandMgr* mgr, u32 length) {
    if(!IsOn()) return GameCheckLength(mgr, length);
    CloneOnce(mgr);
    Launcher::FileStruct file;
    NandUtils::Result result = NandUtils::NAND_RESULT_NOEXISTS;
    if(Open(file, Launcher::SD_READ)) {
        result = file.size == length ? NandUtils::NAND_RESULT_OK : NandUtils::NAND_RESULT_ACCESS; //as the game's
        Launcher::SD().Close(Launcher::GetFd(file));
    }
    mgr->isBusy = false;
    return result;
}
kmBranch(0x8052c20c, CheckRKSYSLength);

/*The save's main part (its first 0x28000 bytes, all but the ghosts; the last four are the checksum of the rest) is written whole each time, 0.2
seconds, and every time the single player menus are left, whether or not anything changed (VSSettings::OnDispose). What the file has already isn't
written again (2026-12-25). Known only after a write that went well: the first one of a game always happens*/
static const u32 mainSize = 0x28000;
static u32 writtenChecksum = 0;
static bool isWrittenKnown = false;

static NandUtils::Result WriteToFile(NandMgr* mgr, const void* buffer, u32 size, u32 offset, bool r7) {
    if(!IsOn()) return GameWrite(mgr, buffer, size, offset, r7);
    CloneOnce(mgr);
    Launcher::FileStruct file;
    if(!Open(file, Launcher::SD_READWRITE)) { //the game's makes the file too if there is none
        MakeFolders();
        if(!Open(file, Launcher::SD_READWRITE | Launcher::SD_CREATE)) {
            mgr->isBusy = false;
            return NandUtils::NAND_RESULT_OTHER_ERRORS;
        }
    }
    const Launcher::SDFunctions& sd = Launcher::SD();
    const int fd = Launcher::GetFd(file);
    const bool isWritten = sd.Seek(fd, offset, 0) != -1 && sd.Write(fd, buffer, size) == static_cast<int>(size);
    const bool isClosed = sd.Close(fd) == 0;
    mgr->isBusy = false;
    return isWritten && isClosed ? NandUtils::NAND_RESULT_OK : NandUtils::NAND_RESULT_OTHER_ERRORS;
}

static NandUtils::Result WriteToRKSYS(NandMgr* mgr, const void* buffer, u32 size, u32 offset, bool r7) {
    if(offset >= mainSize) return WriteToFile(mgr, buffer, size, offset, r7); //a ghost
    const bool isMain = offset == 0 && size == mainSize;
    const u32 checksum = isMain ? static_cast<const u32*>(buffer)[mainSize / 4 - 1] : 0;
    if(isMain && isWrittenKnown && checksum == writtenChecksum) {
        mgr->isBusy = false;
        return NandUtils::NAND_RESULT_OK;
    }
    isWrittenKnown = false;
    const NandUtils::Result result = WriteToFile(mgr, buffer, size, offset, r7);
    if(isMain && result == NandUtils::NAND_RESULT_OK) {
        writtenChecksum = checksum;
        isWrittenKnown = true;
    }
    return result;
}
kmBranch(0x8052c2d0, WriteToRKSYS);

//The game's makes a file of zeros of the whole length (and the save's banner in the console's memory, which is left out here)
static NandUtils::Result CreateRKSYS(NandMgr* mgr, u32 length) {
    isWrittenKnown = false;
    if(!IsOn()) return GameCreate(mgr, length);
    CloneOnce(mgr);
    void* piece = mgr->rkg;
    if(piece == nullptr) return NandUtils::NAND_RESULT_OTHER_ERRORS;
    memset(piece, 0, pieceSize);
    MakeFolders();
    Launcher::FileStruct file;
    if(!Open(file, Launcher::SD_READWRITE | Launcher::SD_CREATE | Launcher::SD_TRUNCATE)) return NandUtils::NAND_RESULT_OTHER_ERRORS;
    const Launcher::SDFunctions& sd = Launcher::SD();
    const int fd = Launcher::GetFd(file);
    bool isWritten = true;
    for(u32 offset = 0; offset < length && isWritten; offset += pieceSize) {
        const u32 size = length - offset < pieceSize ? length - offset : pieceSize;
        isWritten = sd.Write(fd, piece, size) == static_cast<int>(size);
    }
    const bool isClosed = sd.Close(fd) == 0;
    return isWritten && isClosed ? NandUtils::NAND_RESULT_OK : NandUtils::NAND_RESULT_OTHER_ERRORS;
}
kmBranch(0x8052c68c, CreateRKSYS);

//More than its name says: the game's deletes the save and the files that go with it, looks whether the console's memory has room for a new one and
//makes it (CreateRKSYS). So a new save is: this, then a write of its first 0x28000 bytes. The console's own files are none of this code's business
static NandUtils::Result DeleteRKSYS(NandMgr* mgr, u32 length, bool r5) {
    isWrittenKnown = false;
    if(!IsOn()) return GameDelete(mgr, length, r5);
    char path[0x80];
    GetPath(path, sizeof(path));
    Launcher::SD().Delete(path); //none there: just as good
    const NandUtils::Result result = CreateRKSYS(mgr, length);
    mgr->isBusy = false;
    mgr->unknown_0x15 = 0; //the game's clears both
    return result;
}
kmBranch(0x8052c7e4, DeleteRKSYS);

}//namespace SaveOnSD
}//namespace Pulsar
