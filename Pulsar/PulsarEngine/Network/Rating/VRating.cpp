#include <kamek.hpp>
#include <core/rvl/OS/OSMutex.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <PulsarSystem.hpp>
#include <IO/IO.hpp>
#include <Network/Rating/VRating.hpp>

//Ported from Retro Rewind's IO/RRRating.cpp (github.com/Retro-Rewind-Team/rr-pulsar, GPLv3)
namespace Pulsar {
namespace Network {
namespace VRating {

static char path[IOS::ipcMaxPath]; //LUMRating.pul in the pack's folder (VRating.hpp)
static const char sharedPath[] = "/RRRating/RRRating.pul"; //Retro Rewind's, which the betas up to 30 used
static bool wasPackPlayed = false; //before this start

static const u32 fileMagic = 'RRRT'; //Retro Rewind's format
static const u16 fileVersion = 2;
static const u16 entryCount = 100; //when they are all taken, the one with the lowest VR gives its place

struct Entry {
    u32 pid; //0 for a free one
    u32 vr;
    u32 br;
};
struct File {
    u32 magic;
    u16 version;
    u16 count;
    Entry entries[entryCount];
}; //0x4b8
size_assert(File, 0x4b8);

static IO* file = nullptr;
static OS::Mutex mutex; //the save file is written from its own thread

class Lock {
public:
    Lock() { OS::LockMutex(&mutex); }
    ~Lock() { OS::UnlockMutex(&mutex); }
};

void Init(IO& io, const char* modFolder) {
    OS::InitMutex(&mutex);
    file = &io;
    char settings[IOS::ipcMaxPath];
    snprintf(settings, IOS::ipcMaxPath, "%s/%s", modFolder, "Settings.pul"); //System::InitSettings makes it, after this
    wasPackPlayed = io.OpenFile(settings, FILE_MODE_READ);
    if(wasPackPlayed) io.Close();
    snprintf(path, IOS::ipcMaxPath, "%s/%s", modFolder, "LUMRating.pul");
}

static bool ReadFile(File& dest) { //the file must be open
    return file->Read(sizeof(File), &dest) == sizeof(File) && dest.magic == fileMagic && dest.version == fileVersion
        && dest.count == entryCount;
}

//What the betas up to 30 kept in Retro Rewind's file comes along once, when this pack's file is made, and the shared one is only read. Somebody
//who starts the pack for the first time has nothing of it in there, only Retro Rewind's own VR
static bool ImportSharedFile(File& dest) { //false if there is nothing to bring
    if(!wasPackPlayed || !file->OpenFile(sharedPath, FILE_MODE_READ)) return false;
    const bool isValid = ReadFile(dest);
    file->Close();
    return isValid;
}

static void ImportLicenses(File& dest, const RKSYS::Binary& raw) { //every license that went online, from the save file
    for(int i = 0; i < 4; ++i) {
        const RKSYS::RKPD& license = raw.core.licenses[i];
        const s32 pid = license.dwcUserData.gsProfileId;
        if(license.magic != 'RKPD' || pid <= 0) continue;
        Entry* entry = &dest.entries[i];
        for(int j = 0; j < i; ++j) { //the same profile on 2 licenses: the higher VR
            Entry& other = dest.entries[j];
            if(other.pid == static_cast<u32>(pid)) entry = &other;
        }
        if(entry->pid != 0 && entry->vr >= license.vr) continue;
        entry->pid = pid;
        entry->vr = license.vr;
        entry->br = license.br;
    }
}

static bool CreateFile(const RKSYS::Binary& raw) { //true if the file is there, or made
    alignas(0x20) File made;
    if(file->OpenFile(path, FILE_MODE_READ)) {
        const bool isWhole = file->Read(sizeof(File), &made) == sizeof(File); //not if the console was turned off while it was made
        file->Close();
        if(isWhole) return true;
    }

    if(!ImportSharedFile(made)) { //a license the file doesn't have is added by ReadLicense
        memset(&made, 0, sizeof(File));
        made.magic = fileMagic;
        made.version = fileVersion;
        made.count = entryCount;
        ImportLicenses(made, raw);
    }

    if(!file->CreateAndOpen(path, FILE_MODE_WRITE)) return false;
    const s32 written = file->Write(sizeof(File), &made);
    file->Close();
    return written == sizeof(File);
}

static bool Load(u32 pid, u32& vr, u32& br) {
    if(pid == 0 || !file->OpenFile(path, FILE_MODE_READ)) return false;
    alignas(0x20) File read;
    const bool isValid = ReadFile(read);
    file->Close();
    if(!isValid) return false;
    for(int i = 0; i < entryCount; ++i) {
        const Entry& entry = read.entries[i];
        if(entry.pid == pid) {
            vr = entry.vr;
            br = entry.br;
            return true;
        }
    }
    return false;
}

static bool Store(u32 pid, u32 vr, u32 br) { //only the entry is written, and only when it changes
    if(pid == 0 || !file->OpenFile(path, FILE_MODE_READ_WRITE)) return false;
    alignas(0x20) File read;
    if(!ReadFile(read)) {
        file->Close();
        return false;
    }
    u32 place = 0;
    for(int i = 0; i < entryCount; ++i) {
        const Entry& entry = read.entries[i];
        if(entry.pid == pid) {
            if(entry.vr == vr && entry.br == br) {
                file->Close();
                return true;
            }
            place = i;
            break;
        }
        const Entry& cur = read.entries[place];
        if(cur.pid != 0 && (entry.pid == 0 || entry.vr < cur.vr)) place = i;
    }
    alignas(0x20) Entry changed;
    changed.pid = pid;
    changed.vr = vr;
    changed.br = br;
    file->Seek(reinterpret_cast<u8*>(&read.entries[place]) - reinterpret_cast<u8*>(&read));
    const s32 written = file->Write(sizeof(Entry), &changed);
    file->Close();
    return written == sizeof(Entry);
}

static u32 Limit(u32 points) { return points > maxRating ? maxRating : points; }

//RKSYS::Mgr::ReadLicense, where it reads the license's VR then its BR from the save file
static void ReadLicense(const RKSYS::Binary& raw, RKSYS::LicenseMgr& dest, u32 licenseId) {
    const RKSYS::RKPD& license = raw.core.licenses[licenseId];
    dest.vr.points = license.vr;
    dest.br.points = license.br;
    if(file == nullptr) return;

    Lock lock;
    if(!CreateFile(raw)) return;
    const s32 pid = license.dwcUserData.gsProfileId;
    if(pid > 0 && !Load(pid, dest.vr.points, dest.br.points)) Store(pid, dest.vr.points, dest.br.points);
    dest.vr.points = Limit(dest.vr.points);
    dest.br.points = Limit(dest.br.points);
}
kmWrite32(0x80544f80, 0x7fe4fb78); //mr r4, r31: the license (r3 is the save file, r5 its id)
kmCall(0x80544f84, ReadLicense);
kmWrite32(0x80544f88, 0x48000028); //b 0x80544fb0: past the game's own, to the end of its Rating

//RKSYS::Mgr::WriteLicense, where it writes them: the save file keeps the ones it had
static void WriteLicense(const RKSYS::Binary& raw, const RKSYS::LicenseMgr& src, u32 licenseId) {
    const s32 pid = raw.core.licenses[licenseId].dwcUserData.gsProfileId;
    if(file == nullptr || pid <= 0) return;
    Lock lock;
    if(CreateFile(raw)) Store(pid, Limit(src.vr.points), Limit(src.br.points));
}
kmWrite32(0x8054699c, 0x7fe4fb78); //mr r4, r31
kmCall(0x805469a8, WriteLicense);
kmWrite32(0x805469ac, 0x48000018); //b 0x805469c4

}//namespace VRating
}//namespace Network
}//namespace Pulsar
