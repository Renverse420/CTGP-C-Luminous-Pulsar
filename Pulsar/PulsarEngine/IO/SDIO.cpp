#include <kamek.hpp>
#include <PulsarSystem.hpp>
#include <IO/SDIO.hpp>

namespace Pulsar {

//FILE_MODE_READ, _WRITE and _READ_WRITE are 1, 2 and 3; the card's functions count from 0 (as Riivolution's, RiivoIO::GetRiivoMode)
static int GetFlags(u32 mode) { return (mode & 3) != 0 ? (mode & 3) - 1 : Launcher::SD_READ; }

bool SDIO::Open(const char* path, int flags) {
    if(this->isOpen) this->Close(); //a FileStruct in use must not be opened again
    strncpy(this->filePath, path, IOS::ipcMaxPath - 1);
    this->filePath[IOS::ipcMaxPath - 1] = '\0';
    this->isOpen = Launcher::SD().Open(&this->file, path, flags) != -1;
    return this->isOpen;
}

bool SDIO::OpenFile(const char* path, u32 mode) { return this->Open(path, GetFlags(mode)); }

bool SDIO::CreateAndOpen(const char* path, u32 mode) { return this->Open(path, GetFlags(mode) | Launcher::SD_CREATE); } //what is in it stays, as with the others

void SDIO::GetCorrectPath(char* realPath, const char* path) const { snprintf(realPath, IOS::ipcMaxPath, "%s", path); }

bool SDIO::RenameFile(const char* oldPath, const char* newPath) const { return Launcher::SD().Rename(oldPath, newPath) == 0; }

s32 SDIO::GetFileSize() { return this->isOpen ? static_cast<s32>(this->file.size) : -1; }

s32 SDIO::Read(u32 size, void* bufferIn) {
    if(!this->isOpen) return 0;
    return Launcher::SD().Read(Launcher::GetFd(this->file), bufferIn, size);
}

void SDIO::Seek(u32 offset) {
    if(this->isOpen) Launcher::SD().Seek(Launcher::GetFd(this->file), offset, 0);
}

s32 SDIO::Write(u32 length, const void* buffer) {
    if(!this->isOpen) return -1;
    return Launcher::SD().Write(Launcher::GetFd(this->file), buffer, length);
}

s32 SDIO::Overwrite(u32 length, const void* buffer) {
    if(!this->isOpen) return -1;
    this->Seek(0);
    return Launcher::SD().Write(Launcher::GetFd(this->file), buffer, length);
}

void SDIO::Close() {
    if(this->isOpen) Launcher::SD().Close(Launcher::GetFd(this->file));
    this->isOpen = false;
}

//FOLDER
bool SDIO::FolderExists(const char* path) const {
    Launcher::Stat stat;
    if(Launcher::SD().GetStat(path, &stat) != 0) return false;
    return (stat.mode & Launcher::sdTypeMask) == Launcher::sdDirectory;
}

bool SDIO::CreateFolder(const char* path) {
    this->Bind(path);
    const Launcher::SDFunctions& sd = Launcher::SD();
    return sd.MakeFolder(path) == 0 || sd.GetErrno() == Launcher::sdExists;
}

//What reading a folder takes, about 1.7 KB: not on the stack of whichever thread it is
struct FolderWork {
    Launcher::DirStruct dir;
    Launcher::Stat stat;
    char name[Launcher::sdMaxName];
};

//The folder's files, without its folders; names that don't fit an IPCPath are left out
void SDIO::ReadFolder(const char* path) {
    this->Bind(path);
    if(this->isBusy) return;
    const Launcher::SDFunctions& sd = Launcher::SD();
    FolderWork* work = EGG::Heap::alloc<FolderWork>(sizeof(FolderWork), 0x20, this->heap);
    if(work == nullptr) return;
    if(sd.OpenFolder(&work->dir, path) != nullptr) {
        this->isBusy = true;
        IOS::IPCPath* tmpArray = new (this->heap) IOS::IPCPath[maxFileCount];
        u32 count = 0;
        while(tmpArray != nullptr && count < maxFileCount) {
            memset(&work->stat, 0, sizeof(Launcher::Stat));
            work->name[0] = '\0';
            if(sd.NextInFolder(&work->dir, work->name, &work->stat) != 0) break;
            if((work->stat.mode & Launcher::sdTypeMask) == Launcher::sdDirectory) continue;
            if(strlen(work->name) >= IOS::ipcMaxPath) continue;
            strncpy(tmpArray[count], work->name, IOS::ipcMaxPath);
            ++count;
        }
        sd.CloseFolder(&work->dir);
        if(tmpArray != nullptr) {
            IOS::IPCPath* namesArray = new (System::sInstance->heap) IOS::IPCPath[count != 0 ? count : 1];
            if(namesArray != nullptr) {
                memcpy(namesArray, tmpArray, sizeof(IOS::IPCPath) * count);
                this->fileCount = count;
                this->fileNames = namesArray;
            }
            delete[](tmpArray);
        }
    }
    EGG::Heap::free(work, this->heap);
    this->isBusy = false;
}

}//namespace Pulsar
