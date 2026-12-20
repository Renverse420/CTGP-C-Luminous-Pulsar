#ifndef _PUL_LAUNCHER_
#define _PUL_LAUNCHER_
#include <kamek.hpp>
#include <core/rvl/dvd/dvd.hpp>

/*
The pack started without Riivolution, by the launcher: a homebrew program made from the Retro Rewind Team's (github.com/Retro-Rewind-Team/rr-launcher,
built with PACK=luminous). It reads the pack's Riivolution XML itself, loads a small program ("runtime-ext") into the top of the first memory and has the
game's five disc functions begin with a jump into it: there the pack's files come from the SD card, everything else from the disc.

What is different for this code then (and only then: with Riivolution or Dolphin's own patching none of this runs):
    the disc functions   The pack hooks some of them too (My Stuff, a downloaded update). Its hooks then call the launcher's functions at their fixed
                         addresses, in place of the game's second instruction, which now is the middle of the launcher's jump.
    the SD card          There is no Riivolution to ask for files: settings, ghosts and all else go through runtime-ext's SD card functions (IO/SDIO).
    the save             Riivolution redirects the save's folder to the SD card (<savegame> in the XML). The launcher only hands over the folder's
                         name, and the save file is read and written there by this code (IO/SaveOnSD.cpp).
    a restart            Update/Restart can't bring the launcher's part back into the game's program. It starts the launcher's own program instead, which then
                         starts the game as it did the first time (Restart.cpp).

The launcher's source has the other half of every address and struct here: shared/packblock.h, runtime-ext/base.ld, runtime-ext/source/main.c.
*/
namespace Pulsar {
namespace Launcher {

//What the launcher tells the pack, in the last bytes of the first memory
struct Block {
    static const u32 goodMagic = 0x504B4C4E; //'PKLN'
    static const u32 knownVersion = 1; //the launcher raises its own when this code would have to change with it
    u32 magic;
    u32 version;
    const char* saveFolder; //of the XML's <savegame>, its variables filled in: "/riivolution/save/RetroWFC_NoVR/RMCP". nullptr: the console's own save
    u32 flags; //flagRestarted
    //For Update/Restart (a launcher from 0.9.1 on; nullptr before): the launcher's own program on the card, "/apps/LuminousLauncher/boot.dol", and the note
    //to leave there so that it starts the game again at once
    const char* launcherDol;
    const char* restartNote;
    //A launcher from 0.10.0 on (both zero before: the fields were reserved)
    u32 features; //featureInstall...
    u32 launcherVersion; //(major << 16) | (minor << 8) | patch
    static const u32 flagRestarted = 1; //this start was asked for by the game (the note was there)
    static const u32 featureInstall = 1; //it installs an update that the game leaves as an install list (Update/UpdateInstall.hpp)
    static const u32 featureFree = 2; //the SD card functions have a 14th: GetFreeKb
    static const u32 featureSelf = 4; //(a launcher from 0.11.0 on) an install list may name the launcher's own files too: it replaces them and starts itself anew
}; //0x20
size_assert(Block, 0x20);

//runtime-ext's SD card functions (libfat's). A file is a FileStruct of the caller's, and its descriptor is that struct's address
struct FileStruct {
    u32 size; //as it is now, writes included
    u8 unknown[0x4C];
}; //0x50
size_assert(FileStruct, 0x50);
struct DirStruct {
    u8 unknown[836];
};
struct Stat {
    u8 unknown[8];
    u32 mode; //0x8
    u8 unknown2[0x4C];
}; //0x58
size_assert(Stat, 0x58);
enum OpenFlags { //newlib's
    SD_READ = 0,
    SD_WRITE = 1,
    SD_READWRITE = 2,
    SD_CREATE = 0x200,
    SD_TRUNCATE = 0x400
};
static const u32 sdDirectory = 0x4000; //Stat::mode & sdTypeMask
static const u32 sdTypeMask = 0xF000;
static const int sdExists = 17; //GetErrno: the file or folder is there already
static const u32 sdMaxName = 768;

struct SDFunctions {
    int (*Open)(FileStruct* file, const char* path, int flags); //-1: no
    int (*Close)(int fd);
    int (*Read)(int fd, void* buffer, u32 length);
    int (*Write)(int fd, const void* buffer, u32 length);
    int (*Rename)(const char* oldPath, const char* newPath);
    int (*GetStat)(const char* path, Stat* stat);
    int (*MakeFolder)(const char* path);
    DirStruct* (*OpenFolder)(DirStruct* dir, const char* path); //nullptr: no
    int (*NextInFolder)(DirStruct* dir, char* name, Stat* stat); //name: sdMaxName bytes. 0: there was one
    int (*CloseFolder)(DirStruct* dir);
    int (*Seek)(int fd, int position, int from); //from 0: the start
    int (*GetErrno)();
    int (*Delete)(const char* path); //(the pack mode's addition to Retro Rewind's twelve)
    int (*GetFreeKb)(); //only with Block::featureFree: the card's free space in KB, -1 if it can't be told
};

bool IsThere();
const Block& GetBlock(); //only if IsThere
bool CanInstall(); //there, and one that installs what the game downloads
bool CanUpdateItself(); //and one whose installs may bring its own files too
u32 GetVersion(); //(major << 16) | (minor << 8) | patch; 0: not there, or one from before 0.10.0
s32 GetFreeKb(); //the card's free space, -1: not there, an older one, or it can't tell
void Check(); //stops with a message if the launcher is one this code doesn't know
inline const SDFunctions& SD() { return *reinterpret_cast<const SDFunctions*>(0x81782e00); }
inline int GetFd(FileStruct& file) { return reinterpret_cast<int>(&file); }

//The launcher's own DVD::ConvertPathToEntryNum and DVD::FastOpen: its SD card files first, then the game's function
s32 ConvertPathToEntryNum(const char* path);
BOOL FastOpen(s32 entryNum, DVD::FileInfo* info);

//A whole small file, as System::Init isn't there yet for an IO: the bytes read, -1 without the file
s32 ReadFile(const char* path, void* buffer, u32 size);

}//namespace Launcher
}//namespace Pulsar
#endif
