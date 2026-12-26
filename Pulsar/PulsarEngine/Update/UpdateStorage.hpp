#ifndef _PUL_UPDATESTORAGE_
#define _PUL_UPDATESTORAGE_
#include <kamek.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <Update/UpdateState.hpp>
#include <Tracks/TrackUpdate.hpp>

/*
The folder of the update the game downloads for itself, and the update in use (UpdateState.hpp has the whole picture).

While one is in use, the game and the pack get its files in place of the disc's: every file on the disc is opened by DVD::FastOpen and read by
DVD::ReadAbsAsyncPrio, so those two places are enough, and the code that loads archives, texts and tracks knows nothing of it. Their hooks are only
written then: without an update, the game's disc code is the game's own.
Since Beta 102 an update can also have files the disc doesn't (a new track, ghost or song) and take files away (a ghost that was removed): those go by their
path, through DVD::ConvertPathToEntryNum (IO/MyStuff.cpp asks FindPath), with entry numbers that only this knows, which DVD::FastOpen's start then opens.
The small files come in one bundle file (announce.ps1 makes it), so that a batch of ghosts doesn't use up the 30 files of an update (UpdateState.hpp). Since Beta 112 an update can
have several bundles, any file under /~update/, also with big files: those that each beta brought, so that an update can have many more files than 30.

Since Beta 159 a track update (Tracks/TrackUpdate.hpp) is served the same way, on top of both: its files go over a downloaded beta's and the pack's. They are in a folder of
their own, which the names here that begin with '@' mean.
*/
namespace Pulsar {
namespace Update {

//A bundle of files (announce.ps1 makes them): this header, its entries, then each file at its offset, 0x20-aligned, with zeros between them. Big-endian, as
//the console. From Beta 102 to 111 one, of the small files; since Beta 112 several, also with big ones: those of the files that each beta brought, 64 MB at most (placeSize)
struct BundleHeader {
    static const u32 goodMagic = 0x4C555042; //'LUPB'
    u32 magic;
    u32 version; //1
    u32 count;
    u32 zero[5];
}; //0x20
struct BundleEntry {
    char path[0x50]; //on the disc: "/Experts/380_150.rkg" (in a bundle of the launcher's files, region 'L': on the card, "/LumReduxBETA/Binaries/CodeR.pul")
    u32 offset; //in the bundle
    u32 size;
    u32 flags; //1: gone
    u32 zero;
}; //0x60
static const char bundleFolder[] = "/~update/"; //a bundle's place in a release's list and in the State, no path of a disc: bundle.pul (Beta 102 to 111), b<beta>.pul...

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

    //An update that the launcher installs into the pack's folder (UpdateInstall.hpp)
    static bool CanInstall(); //the launcher is one that does, and this folder is on its card
    static bool CanUpdateLauncher(); //an install may bring the launcher's own files, which then starts itself anew
    static u32 GetLauncherVersion(); //as Launcher::GetVersion
    static s32 GetFreeKb(); //the card's free space; -1: nobody can tell (Riivolution, Dolphin, an older launcher)
    static bool WriteInstall(const void* list, u32 size); //the finished list: the launcher takes it at the next start
    static u32 GetInstallResult(char* name, u32 nameSize); //what the launcher said about the last install (an InstallResult, 0: nothing) and the beta's name
    static void ForgetInstallResult(); //said once

    //---- the track update in use (Tracks/TrackUpdate.hpp)
    static u32 GetPackRevision(); //the one whose tracks are in the pack's folder, 0: none
    static u32 GetTrackRevision(); //the one that is played: the downloaded one's, or the pack's
    static u32 GetTrackFingerprint(); //of the tracks that are played, 0: the ones from before all track updates
    static const char* GetFailedTracks(); //the name of a downloaded one that didn't start or is damaged, so that the tracks from before it are played; nullptr: none
    static bool MakeTracksFolder();
    static bool IsTrackFileInUse(const u8* sha256, u32 size); //the track update in use has this file: it is whole, or was when it came
    static bool NoteTracks(const Tracks::State& state); //before the first of its files is downloaded: which ones they are, so that they can go again if this never ends
    static bool UseTracks(const Tracks::State& state, void* buffer); //its files are all there: from the next start on. buffer: room for as much as the state
    static bool ForgetTracks(); //the ones that GetFailedTracks says. True: they run, but a file of them is lost, and the next check offers them again
    static u32 GetFailedRevision(); //one that was downloaded and didn't start on this console, 0: none. It is offered again, but nobody needs it for going online
    static void CleanUpTracks(const volatile bool& isStopped); //the files that no track update needs any more; once a start, on the check's thread. isStopped: the player goes online
    static void GetTrackFileName(char* to, const u8* sha256); //16 characters: a track update's file in the folder

    static void Forget(); //the update that didn't start
    static void SetMainMenuReached(); //the update in use is good (Reached)
    static void LogStart(u32 running); //once per start of the game, usually on the check's thread: a line in the folder's Log.txt, where there has been a download
};
}//namespace Update
}//namespace Pulsar
#endif
