#ifndef _PUL_UPDATESTORAGE_
#define _PUL_UPDATESTORAGE_
#include <kamek.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <Update/UpdateState.hpp>

/*
The folder of the update the game downloads for itself, and the update in use (UpdateState.hpp has the whole picture).

While one is in use, the game and the pack get its files in place of the disc's: every file on the disc is opened by DVD::FastOpen and read by
DVD::ReadAbsAsyncPrio, so those two places are enough, and the code that loads archives, texts and tracks knows nothing of it. Their hooks are only
written then: without an update, the game's disc code is the game's own.
Since Beta 102 an update can also have files the disc doesn't (a new track, ghost or song) and take files away (a ghost that was removed): those go by their
path, through DVD::ConvertPathToEntryNum (IO/MyStuff.cpp asks FindPath), with entry numbers that only this knows, which DVD::FastOpen's start then opens.
The small files come in one bundle file (announce.ps1 makes it), so that a batch of ghosts doesn't use up the 30 files of an update (UpdateState.hpp). Since Beta 112 an update can
have several bundles, any file under /~update/, also with big files: those that each beta brought, so that an update can have many more files than 30.
*/
namespace Pulsar {
namespace Update {
class Storage {
public:
    static bool IsPossible(); //the loader knows updates, the pack has a version, and there is a place to write to
    static const State* GetActive(); //the update in use, nullptr without one
    static const Handoff* GetHandoff(); //nullptr: an older loader
    static u32 GetPackVersion() { const Handoff* handoff = GetHandoff(); return handoff == nullptr ? 0 : handoff->base; } //without the update
    //DVD::ConvertPathToEntryNum, any thread: true if the update in use has this path as a new file (entryNum: one only the update's DVD::FastOpen knows) or
    //has taken it away (-1). False: the disc's lookup decides
    static bool FindPath(const char* path, s32& entryNum);

    //The folder's files. Any thread
    static bool MakeFolder();
    static s32 Open(const char* name, bool isWriting); //a file descriptor for Read... below (not IOS's own: on the launcher's SD card it is none of IOS's), negative if there is none
    static s32 Create(const char* name); //opens it for writing too; one that is there stays as it is
    static void Delete(const char* name);
    static s32 Read(s32 fd, void* buffer, u32 size); //as IOS::Read, ::Write, ::Seek and ::Close
    static s32 Write(s32 fd, const void* buffer, u32 size);
    static s32 Seek(s32 fd, s32 offset, IOS::SeekType from);
    static s32 Close(s32 fd);
    static bool IsOnCard(); //a real SD card (Riivolution's or the launcher's), not Dolphin's folder on the PC
    static bool ReadWhole(const char* name, void* buffer, u32 size); //0x20-aligned; false if it is shorter
    static bool WriteWhole(const char* name, const void* buffer, u32 size);

    //For the download, on its thread
    static void Note(const char* name); //before its file is made: CleanUp deletes only what was noted
    static void Note(const char* const* names, u32 count); //several at once
    static bool Use(const State& state, State& buffer); //its files are all there: the loader takes it from the next start on
    static void CleanUp(); //deletes the files that no update has any more

    static void Forget(); //the update that didn't start
    static void SetMainMenuReached(); //the update in use is good (Reached)
    static void LogStart(u32 running); //once per start of the game, usually on the check's thread: a line in the folder's Log.txt, where there has been a download
};
}//namespace Update
}//namespace Pulsar
#endif
