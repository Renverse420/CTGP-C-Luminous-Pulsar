#ifndef _PUL_UPDATEINSTALL_
#define _PUL_UPDATEINSTALL_
#include <types.hpp>

/*
An update that the launcher installs (since Beta 128, with a launcher from 0.10.0 on: Launcher::CanInstall).

Started by Riivolution or by Dolphin the game can't write where the pack is, so a downloaded beta's files stay next to its saves and are used on top of
the pack (UpdateState.hpp). The launcher's own program can write the whole SD card before the game runs. So under it the download ends differently:
no State file, but this list, Install.pul, in the same folder. After the restart the launcher checks every stored file, moves the pack's old files into
the folder's Old and the new ones into their places, and starts the game, which now is the new beta itself: nothing runs on top of anything.

The game's part after that: when its menu is reached it says so in Good.pul (Storage's OnFrame), and the launcher makes the install final at its next
start. If that note never comes in three starts, the launcher puts the old files back and leaves Result.pul, which the update window tells the player.

A release for this has more than the files the game can use on top of a pack: the whole CodeR.pul, Version.txt and whatever else changed that only an
install can bring (the Riivolution XML, Loader.pul). announce.ps1 gives those the region 'L', which no disc has, so that every older game skips them,
and writes into the list's spare word the oldest beta that such an install can start from (UpdateClient.cpp).

The launcher has the other half of these declarations: shared/packinstall.h in its source.
*/
#define PUL_PACK_FOLDER "/LumReduxBETA" //the pack's own folder on the card, as its zip and Riivolution's XML have it

namespace Pulsar {
namespace Update {

static const char installFile[] = "Install.pul";
static const char installGoodFile[] = "Good.pul";
static const char installResultFile[] = "Result.pul";
static const char installTrialFile[] = "Trial.pul"; //the launcher's mark: installed, and waiting for Good.pul

struct InstallHeader {
    static const u32 goodMagic = 0x4C555049; //'LUPI'
    static const u32 maxSources = 256;
    static const u32 maxOps = 1024;
    u32 magic;
    u16 version; //1
    u16 zero0;
    u32 zero1[2];
    u8 hash[32]; //0x10 SHA-256 of everything from number to the end of the file
    u32 number; //0x30 the beta these files make of the pack
    u32 base; //0x34 the beta the pack has to be for them
    char name[24]; //0x38
    u16 sourceCount; //0x50
    u16 opCount;
    u32 totalSize; //0x54 header, sources, ops
    u32 zero2[2];
}; //0x60
size_assert(InstallHeader, 0x60);
static const u32 installHashStart = 0x30;

struct InstallSource { //a stored file: its name is the first 12 hex digits of its SHA-256, which is how the launcher checks it
    char name[16];
    u32 size;
    u32 zero[3];
}; //0x20
size_assert(InstallSource, 0x20);

enum InstallOpFlags {
    INSTALL_DELETE = 1, //the target goes
    INSTALL_WHOLE = 2, //the source is this one file and nothing else uses it: the launcher moves it instead of copying
    INSTALL_LAUNCHER = 4 //one of the launcher's own files
};
static const u16 installNoSource = 0xFFFF;

struct InstallOp {
    char target[112]; //path on the card, "/LumReduxBETA/Tracks/282.szs"
    u16 source;
    u16 flags;
    u32 offset; //the part of the source that is the file
    u32 size;
    u32 zero;
}; //0x80
size_assert(InstallOp, 0x80);

struct InstallGood {
    static const u32 goodMagic = 0x4C555047; //'LUPG'
    u32 magic;
    u32 number;
    u32 level; //1 the title screen, 2 the main menu
    u32 zero[5];
}; //0x20 (the launcher reads the first 0x10)
size_assert(InstallGood, 0x20);

enum InstallResult {
    INSTALL_RESULT_NONE,
    INSTALL_RESULT_DAMAGED, //a stored file was missing or wrong: nothing was touched
    INSTALL_RESULT_CARD, //the card could not be written: the pack is as it was
    INSTALL_RESULT_NOSTART //the new beta didn't start in three tries: the old pack is back
};
struct InstallResultNote {
    static const u32 goodMagic = 0x4C555046; //'LUPF'
    u32 magic;
    u32 result;
    u32 number;
    u32 base;
    char name[24];
    u32 zero[6];
}; //0x40 (the launcher writes the first 0x30)
size_assert(InstallResultNote, 0x40);

}//namespace Update
}//namespace Pulsar
#endif
