#include <core/rvl/OS/OS.hpp>
#include <Debug/Debug.hpp>
#include <Launcher.hpp>

namespace Pulsar {
namespace Launcher {

//The launcher's two marks: Retro Rewind's signature, which its launcher writes too, and the block that only the pack mode writes.
//Without Riivolution's or the launcher's doing, this is the end of the disc's file table: names, never these numbers
static const u32* const signature = reinterpret_cast<const u32*>(0x817ffff8);
static const u32 goodSignature = 0xDEADBEEF;
static const Block* const block = reinterpret_cast<const Block*>(0x817fffc0);

//runtime-ext's entries (base.ld): each a call of the real function
typedef s32 (*ConvertFunction)(const char* path);
typedef BOOL (*FastOpenFunction)(s32 entryNum, DVD::FileInfo* info);
static const ConvertFunction launcherConvert = reinterpret_cast<ConvertFunction>(0x81782e60);
static const FastOpenFunction launcherFastOpen = reinterpret_cast<FastOpenFunction>(0x81782ee0);

bool IsThere() { return *signature == goodSignature && block->magic == Block::goodMagic; }
const Block& GetBlock() { return *block; }
bool CanInstall() { return IsThere() && (block->features & Block::featureInstall) != 0; }
bool CanUpdateItself() { return CanInstall() && (block->features & Block::featureSelf) != 0; }
u32 GetVersion() { return IsThere() ? block->launcherVersion : 0; }
s32 GetFreeKb() { return IsThere() && (block->features & Block::featureFree) != 0 ? SD().GetFreeKb() : -1; }

void Check() {
    if(block->version == Block::knownVersion) return;
    char message[0x100];
    snprintf(message, sizeof(message), "This launcher and this beta of the pack don't fit together\n(launcher %d, pack %d).\n\nPut the newest launcher and the newest pack on the SD card.",
        block->version, Block::knownVersion);
    Debug::FatalError(message);
}

s32 ConvertPathToEntryNum(const char* path) { return launcherConvert(path); }
BOOL FastOpen(s32 entryNum, DVD::FileInfo* info) { return launcherFastOpen(entryNum, info); }

s32 ReadFile(const char* path, void* buffer, u32 size) {
    FileStruct file;
    const SDFunctions& sd = SD();
    if(sd.Open(&file, path, SD_READ) == -1) return -1;
    const s32 read = sd.Read(GetFd(file), buffer, size);
    sd.Close(GetFd(file));
    return read;
}

}//namespace Launcher
}//namespace Pulsar
