#include <core/rvl/OS/OS.hpp>
#include <core/rvl/devfs/isfs.hpp>
#include <core/rvl/RFL/Internal/RFLDatabase.hpp>
#include <MarioKartWii/Mii/MiiManager.hpp>
#include <PulsarSystem.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <IO/IO.hpp>
#include <UI/MiiCreator/MiiList.hpp>

#pragma optimize_for_size on //nothing here is time critical, and the code counts against what the mod may take at startup

namespace Pulsar {
namespace MiiList {

static const char menuFolder[] = "/shared2/menu";
static const char folder[] = "/shared2/menu/FaceLib";
static const char listFile[] = "/shared2/menu/FaceLib/RFL_DB.dat";
static const char firstFolder[] = "/tmp/miilist"; //a first list, until it is whole: a file can go into another folder, but keeps its name
static const char firstFile[] = "/tmp/miilist/RFL_DB.dat";
static const char givenFile[] = "/shared2/menu/FaceLib/RFL_DB.given"; //the PC launcher's, since 1.13
static const u32 fileSize = 0xbe6c0;
static const u8 modeWrite = 2; //NAND_ACCESS_WRITE
static const u32 notSpecial = 0x80000000, foreign = 0x40000000, temporary = 0x20000000; //a CreateID's first bits; then when it was made, in steps of 4 seconds since 2006

enum Step {
    STEP_IDLE,
    STEP_READ, //the file as it is now, where a launcher can have changed it since the game read it: a Mii that came into it would be gone
    STEP_BACKUP, //the list as it is, into the pack's folder
    STEP_FIRST, //a first list, the Mii in it
    STEP_OPEN,
    STEP_WRITE,
    STEP_CLOSE
};
enum Found { //by STEP_READ
    FOUND_NONE, //no file
    FOUND_BAD, //it can't be read, or is damaged
    FOUND_GOOD
};
static Step step = STEP_IDLE;
static Result result = RESULT_NONE;
static RFL::StoreData saving;
static RFL::RawData replaced; //what was in the place before
static s32 place = -1;
static u32 consolePart = 0; //of this console's IDs; 0: not asked for yet
static bool hasBackup = false; //since the game was started
static volatile bool isOnThread = false; //the pack's own reading and writing
static RFL::Database* buffer = nullptr; //for STEP_READ
static volatile Found found = FOUND_NONE;
static bool isOnlyRead = false; //Refresh
static volatile bool isFirstMade = false;
static u32 quietFrames = 0;

static RFL::Database* GetList() {
    if(!RFL::Available()) return nullptr;
    return *RFLiGetDBManager();
}
static const RFL::CreateID& GetID(const RFL::RawData& mii) { return reinterpret_cast<const RFL::StoreData&>(mii).createID; }
static bool IsSameID(const RFL::CreateID& a, const RFL::CreateID& b) { return a.miiId == b.miiId && a.systemId == b.systemId; }

State GetState() {
    if(GetList() == nullptr || RFLiNeedRepairError()) return STATE_BROKEN;
    if(RFLGetAsyncStatus() == RFL::RFLErrcode_Busy) return STATE_BUSY;
    return RFLiNotFoundError() ? STATE_NONE : STATE_READY;
}

s32 Find(const RFL::CreateID& id) {
    const RFL::Database* list = GetList();
    if(list == nullptr || (id.miiId == 0 && id.systemId == 0)) return -1;
    for(u32 i = 0; i < RFL::officialCount; ++i) if(IsSameID(GetID(list->miis[i]), id)) return i;
    return -1;
}

static s32 FindFree() { //a place whose Mii is no good isn't free
    const RFL::Database* list = GetList();
    if(list == nullptr) return -1;
    for(u32 i = 0; i < RFL::officialCount; ++i) if(GetID(list->miis[i]).miiId == 0 && GetID(list->miis[i]).systemId == 0) return i;
    return -1;
}

bool IsFull() { return FindFree() < 0; }

void SetChecksum(RFL::StoreData& mii) {
    mii.crc16 = 0; //the library counts it too
    mii.crc16 = RFL::CalcCRC16(&mii, sizeof(RFL::StoreData));
}

static u32 GetConsolePart() { //as the Mii Channel makes it, of the console's network address
    if(consolePart != 0) return consolePart;
    u8 address[6];
    memset(address, 0, sizeof(address));
    if(NETGetWirelessMacAddress(address) != 0) return 0;
    consolePart = ((address[0] + address[1] + address[2]) & 0xFF) << 24 | address[3] << 16 | address[4] << 8 | address[5];
    return consolePart;
}

bool IsOwn(const RFL::CreateID& id) {
    if((id.miiId & temporary) != 0 || Find(id) < 0) return false;
    if(Dolphin::IsEmulator()) return true;
    return (id.miiId & (notSpecial | foreign)) == notSpecial && id.systemId != 0 && id.systemId == GetConsolePart();
}

void MakeID(RFL::CreateID& id) {
    static const u32 to2006 = 189388800; //seconds: the console counts from 2000 on
    u32 seconds = OS::TicksToSeconds(OS::GetTime());
    if(seconds >= to2006) seconds -= to2006; //else its clock was never set
    u32 count = seconds / 4;
    id.systemId = GetConsolePart();
    do {
        id.miiId = notSpecial | (count & (temporary - 1));
        ++count;
    } while(Find(id) >= 0);
}

//---------------- files, on the thread that does all of the pack's reading and writing ----------------

static s32 GetFileError(const char* path) { //ISFS::ERROR_FILE_NOT_FOUND: there is none; 0: there is one
    u32 owner, attributes; //it writes whole words
    u16 group;
    IOS::Mode modes[3];
    return ISFS::GetAttr(path, &owner, &group, reinterpret_cast<u8*>(&attributes), &modes[0], &modes[1], &modes[2]);
}

static bool RunOnThread(void (*function)(void*)) {
    isOnThread = true;
    if(!System::sInstance->taskThread->Request(function, nullptr, 0)) isOnThread = false;
    return isOnThread;
}

static void ReadFile(void*) {
    found = GetFileError(listFile) == ISFS::ERROR_FILE_NOT_FOUND ? FOUND_NONE : FOUND_BAD;
    const s32 fd = ISFS::Open(const_cast<char*>(listFile), ISFS::MODE_READ);
    if(fd >= 0) {
        const s32 size = sizeof(RFL::Database);
        if(ISFS::Read(fd, buffer, size) == size && RFL::CalcCRC16(buffer, size) == 0) found = FOUND_GOOD; //its own checksum among them, that is what they come to
        ISFS::Close(fd);
    }
    isOnThread = false;
}

static void BackUp(void*) {
    IO* io = IO::sInstance;
    char path[IOS::ipcMaxPath];
    snprintf(path, IOS::ipcMaxPath, "%s/%s", System::sInstance->GetModFolder(), "Miis.bak");
    if(io->OpenFile(path, FILE_MODE_WRITE) || io->CreateAndOpen(path, FILE_MODE_WRITE)) {
        io->Overwrite(sizeof(RFL::Database), GetList()); //to go back: these bytes over the first ones of RFL_DB.dat
        io->Close();
    }
    isOnThread = false;
}

//A first list as RFLiFormatAsync makes it, with nothing behind the 100 places and what belongs to them, where the parade's Miis are. But the Mii is in it already, and it only comes to its place when it is whole: the library's own is a
//file of no use until it is closed. And in the native version (WiiCompiled) the library makes none at all: it is told twice that there is no file yet, makes it twice and gives up
static void MakeFirst(void*) {
    static const u32 nothingFrom = 96, nothingSize = 7296; //of the list: places that are free, from one multiple of 32 to another
    RFL::Database* list = GetList();
    list->crc = 0;
    list->crc = RFL::CalcCRC16(list, sizeof(RFL::Database));
    ISFS::CreateDir(firstFolder, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    ISFS::CreateDir(menuFolder, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    ISFS::CreateDir(folder, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    ISFS::Delete(const_cast<char*>(firstFile));
    ISFS::CreateFile(firstFile, 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    bool isMade = false;
    const s32 fd = ISFS::Open(const_cast<char*>(firstFile), ISFS::MODE_WRITE);
    if(fd >= 0) {
        const void* from = list;
        s32 size = sizeof(RFL::Database);
        s32 left = fileSize;
        do {
            isMade = ISFS::Write(fd, from, size) == size;
            left -= size;
            from = reinterpret_cast<const u8*>(list) + nothingFrom;
            size = left < static_cast<s32>(nothingSize) ? left : nothingSize;
        } while(isMade && left > 0);
        if(ISFS::Close(fd) < 0) isMade = false;
        if(isMade) isMade = GetFileError(listFile) == ISFS::ERROR_FILE_NOT_FOUND && ISFS::Rename(const_cast<char*>(firstFile), listFile) >= 0;
        if(!isMade) ISFS::Delete(const_cast<char*>(firstFile));
    }
    ISFS::Delete(const_cast<char*>(firstFolder));
    isFirstMade = isMade;
    isOnThread = false;
}

bool IsLauncherTooOld() { return Dolphin::IsWiiCompiled() && GetFileError(givenFile) < 0; }

//---------------- saving ----------------

static RFL::FileInfo& GetFile() { return *reinterpret_cast<RFL::FileInfo*>(RFLiGetManager() + 0x1b98); }

static void PutIn() { //the Mii, into its place in the library's copy of the list
    RFL::RawData& mii = GetList()->miis[place];
    memcpy(&replaced, &mii, sizeof(RFL::RawData));
    memcpy(&mii, &saving, sizeof(RFL::RawData));
}

static void StartFirst() {
    place = 0;
    PutIn();
    isFirstMade = false;
    step = STEP_FIRST;
    RunOnThread(&MakeFirst);
}

static void Finish() {
    MiiManager::sInstance->CountOfficialMiis(); //the game's pages count them at its start only
    step = STEP_IDLE;
    result = RESULT_SAVED;
}

static void Fail(const char* what) {
    OS::Report("Pulsar: Miis: %s failed (%d), the list stays as it was\n", what, RFLGetAsyncStatus());
    if(place >= 0) memcpy(&GetList()->miis[place], &replaced, sizeof(RFL::RawData));
    step = STEP_IDLE;
    result = RESULT_FAILED;
}

//What an opening, a writing or a closing leaves when it fails: the library's own way to close the file would put the half-written copy in the list's place, now or before the next save, and after a failed opening it closes nothing at all.
//The file's stage says how far it was (nandSafeOpenCallback, nandSafeCloseCallback): 2 the list is open, 3 the copy has a folder, 4 it is made, 5 it is open; then 6 the copy is closed, 7 the list, too, 8 the copy has taken its place
static void FailFile(const char* what) {
    u8* library = RFLiGetManager();
    RFL::FileInfo& file = GetFile();
    const u32 stage = file.stage;
    const bool isOpen = library[0x1d28] != 0;
    if(stage == 5 || (stage == 0 && isOpen)) ISFS::Close(file.fd); //0: the native version doesn't count them, and closing is enough there
    if(stage >= 2 && stage <= 6) ISFS::Close(file.originalFd);
    if(stage >= 4 && stage <= 7) ISFS::Delete(file.copyPath);
    if(stage >= 3) {
        u32 length = strlen(file.copyPath);
        while(length > 0 && file.copyPath[length] != '/') --length;
        file.copyPath[length] = '\0';
        if(length > 0) ISFS::Delete(file.copyPath);
    }
    file.stage = 0;
    library[0x1d28] = 0;
    *reinterpret_cast<u32*>(library + 0x1b40) = RFL::RFLErrcode_Success; //the library's last word, or every later question would get this error
    if(stage >= 8) Finish(); //only the empty folder was still there
    else Fail(what);
}

void SetBuffer(RFL::Database* memory) {
    while(isOnThread) OS::SleepTicks(OS::GetTimerClock() / 1000);
    if(step == STEP_READ) step = STEP_IDLE;
    buffer = memory;
}

static void StartReading() {
    quietFrames = 0;
    found = FOUND_BAD;
    step = STEP_READ;
    RunOnThread(&ReadFile);
}

void Refresh() {
    const State state = GetState();
    if(buffer == nullptr || step != STEP_IDLE || (state != STATE_READY && state != STATE_NONE)) return;
    isOnlyRead = true;
    StartReading();
}

bool StartSave(const RFL::StoreData& mii) {
    if(step != STEP_IDLE) return false;
    const State state = GetState();
    if(state != STATE_READY && state != STATE_NONE) return false;
    saving = mii;
    SetChecksum(saving);
    if(!RFL::CheckValidRaw(&saving) || (saving.createID.miiId & temporary) != 0) return false;
    if(Find(saving.createID) < 0 && IsFull()) return false;
    place = -1;
    quietFrames = 0;
    result = RESULT_SAVING;
    isOnlyRead = false;
    if(buffer != nullptr) StartReading();
    else if(state == STATE_NONE) StartFirst();
    else step = STEP_BACKUP;
    return true;
}

Result Update() {
    if(step == STEP_IDLE || isOnThread) return result;
    const RFL::ErrCode status = RFLGetAsyncStatus();
    if(status == RFL::RFLErrcode_Busy) {
        quietFrames = 0;
        return result;
    }
    if(++quietFrames < 2) return result; //its parts follow each other from its own callbacks
    quietFrames = 0;
    switch(step) {
        case STEP_READ:
            if(found == FOUND_GOOD) {
                memcpy(GetList(), buffer, sizeof(RFL::Database));
                RFLiGetManager()[0x1b3c] &= ~1; //what RFLiNotFoundError asks for: it can have been made since
            }
            if(isOnlyRead) step = STEP_IDLE;
            else if(found == FOUND_GOOD) step = STEP_BACKUP;
            else if(found == FOUND_NONE && RFLiNotFoundError()) StartFirst();
            else Fail("reading");
            break;
        case STEP_BACKUP:
            if(!hasBackup) {
                hasBackup = true;
                RunOnThread(&BackUp);
                break;
            }
            place = Find(saving.createID);
            if(place < 0) place = FindFree();
            if(place < 0) {
                Fail("finding a place");
                break;
            }
            PutIn();
            GetFile().stage = 0;
            step = STEP_OPEN;
            RFLiOpenAsync(RFL::FILETYPE_DATABASE, modeWrite, nullptr);
            break;
        case STEP_FIRST:
            if(!isFirstMade) {
                Fail("making the first list");
                break;
            }
            RFLiGetManager()[0x1b3c] &= ~1;
            Finish();
            break;
        case STEP_OPEN:
            if(status != RFL::RFLErrcode_Success) {
                FailFile("opening");
                break;
            }
            step = STEP_WRITE;
            RFLiSaveDatabaseAsync(nullptr);
            break;
        case STEP_WRITE:
            if(status != RFL::RFLErrcode_Success) {
                FailFile("writing");
                break;
            }
            step = STEP_CLOSE;
            RFLiCloseAsync(RFL::FILETYPE_DATABASE, nullptr);
            break;
        case STEP_CLOSE:
            if(status != RFL::RFLErrcode_Success) {
                FailFile("closing");
                break;
            }
            Finish();
            break;
    }
    return result;
}

}//namespace MiiList
}//namespace Pulsar
