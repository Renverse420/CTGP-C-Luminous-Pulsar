#ifndef _PUL_UPDATESTATE_
#define _PUL_UPDATESTATE_
#include <types.hpp>

/*
An update the game downloaded for itself (UpdateClient): the files of a newer beta that differ from the pack's. The game can't write where the pack
is (Dolphin shows it to the game as part of the disc), so they are next to its saved files, in the folder below: on the SD card with Riivolution, in the NAND
on Dolphin.
    StateP.pul  this file's State: which files there are, for which pack. Written last: without a good one there is no update. The letter is the disc's region:
                each has its own code, so a player with discs of two regions has two updates
    TryP.pul    a Trial: how far this update has got yet
    others      the files, each named after the first 12 hex digits of its SHA-256, so that a new update never writes over one in use
The loader (loader/update.cpp) reads the State at the start and takes the code from there instead of from the pack, if everything is right: the State and the code
are whole, the files are there, the pack underneath is still the beta the update was made for, and it hasn't kept failing to start. What it decided stands
in the Handoff, with the State, for the code (UpdateStorage), which then takes the other files from there too.

The loader has a copy of these declarations: a change here needs a new Loader.pul, and the packs out there have the old one.
*/
#define PUL_UPDATE_FOLDER "/LumRedux/Update" //under IO::GetCorrectPath's "file" or "/shared2/Pulsar"; /LumRedux is the pack's mod folder

namespace Pulsar {
namespace Update {

struct StoredFile {
    char path[44]; //what it replaces on the disc, "/RaceAssets.szs"
    char stored[16]; //its name in the folder
    u32 size;
}; //0x40

struct State {
    static const u32 goodMagic = 0x4C555053; //'LUPS'
    static const u32 maxFiles = 30;
    static const u32 headerSize = 0x80;

    u32 magic;
    u16 version; //1
    u16 fileCount;
    u8 sha1[20]; //0x8 of everything after it, up to the last file
    u32 number; //0x1C the beta these files make of the pack
    u32 base; //0x20 the beta the pack is without them (Binaries/Version.txt)
    char name[24]; //0x24 "Beta 93"
    char region; //0x3C the code is for one disc: 'P', 'E', 'J' or 'K'
    u8 zero[3];
    StoredFile code; //0x40 its path holds its SHA-1 instead
    StoredFile files[maxFiles]; //0x80
}; //0x800
static const u32 stateHashStart = 0x1C;

enum Reached { //how far the best start of an update has got
    REACHED_NOTHING,
    REACHED_SECTION, //the title screen came up
    REACHED_MAINMENU //so did the main menu, where the game finds the next beta: whatever else is wrong with this one can be repaired. The loader no longer counts
};

struct Trial {
    static const u32 goodMagic = 0x4C555054; //'LUPT'
    static const u32 maxStarts = 3; //without getting anywhere
    static const u32 maxStartsSection = 6; //without getting to the main menu. Somebody can also just have turned the game off at the title screen

    u32 magic;
    u32 state; //the first bytes of its sha1
    u32 starts; //until the main menu is reached
    u32 reached;
    u32 zero[4];
}; //0x20

enum Status {
    STATUS_NONE, //no update for this disc
    STATUS_ACTIVE,
    STATUS_OTHERPACK, //the pack isn't the one it was made for (another beta was put in its place)
    STATUS_DAMAGED,
    STATUS_NOSTART //it has used up its starts (Trial)
};

enum Device {
    DEVICE_NONE, //neither Riivolution nor Dolphin: no update possible
    DEVICE_DOLPHIN,
    DEVICE_RIIVOLUTION,
    DEVICE_SD //the SD card through the launcher's functions (Launcher.hpp), same folder as Riivolution's: only the launcher's own loader says so (loader/update.cpp)
};

//What the loader decided, in memory that neither the game nor anybody else uses (0x800017B0 to D7 are Retro WFC's)
struct Handoff {
    static const u32 goodMagic = 0x4C555048; //'LUPH'; older loaders leave none

    u32 magic;
    u8 status;
    u8 device;
    u16 base; //Binaries/Version.txt's number, 0 without one
    const State* state; //nullptr if there is no readable one
    u32 zero;
};
#define PUL_UPDATE_HANDOFF 0x800017E0

}//namespace Update
}//namespace Pulsar
#endif
