#ifndef _SDIO_
#define _SDIO_

#include <kamek.hpp>
#include <IO/IO.hpp>
#include <Launcher.hpp>

namespace Pulsar {

//The SD card when the pack was started by the launcher (Launcher.hpp), through its SD card functions: no Riivolution to ask.
//The same paths as RiivoIO has on a console, so one card serves both ways of starting. After Retro Rewind's SDIO
class SDIO : public IO {

    SDIO(IOType type, EGG::Heap* heap, EGG::TaskThread* taskThread) : IO(type, heap, taskThread), isOpen(false) {
        //IO leaves these as the memory has them: one made after the game's start isn't made of zeros
        isBusy = false;
        fileSize = -1;
        fileCount = 0;
        fileNames = nullptr;
    }

    bool OpenFile(const char* path, u32 mode) override;
    bool CreateAndOpen(const char* path, u32 mode) override;
    void GetCorrectPath(char* realPath, const char* path) const override;
    bool RenameFile(const char* oldPath, const char* newPath) const override;

    bool FolderExists(const char* path) const override;
    bool CreateFolder(const char* path) override;
    void ReadFolder(const char* path) override;

    s32 GetFileSize() override;
    s32 Read(u32 size, void* bufferIn) override;
    void Seek(u32 offset) override;
    s32 Write(u32 length, const void* buffer) override;
    s32 Overwrite(u32 length, const void* buffer) override;
    void Close() override;

    bool Open(const char* path, int flags);

    Launcher::FileStruct file;
    bool isOpen;

    friend IO* IO::CreateInstance(IOType type, EGG::Heap* heap, EGG::TaskThread* const taskThread);
    friend IO* IO::CreateSeparate(IOType type, EGG::Heap* heap, EGG::TaskThread* const taskThread);
};

}//namespace Pulsar

#endif
