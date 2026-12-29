#ifndef _PUL_RESTART_
#define _PUL_RESTART_
#include <kamek.hpp>
#include <core/egg/mem/ExpHeap.hpp>

/*
Starts the game again from its very beginning, with the pack in it: after a download, so that the player needn't close it (UpdatePage).

The game's own RESET (OS::Restart) ends the game properly, but then it starts the disc's program as it is on the disc: without the pack, which Riivolution or Dolphin put into it when the player started
the game. On a console it also has the Wii load its system software (IOS) again, and Riivolution's modules, which the pack's files come from, are gone. So this takes RESET's first half and does the
rest itself:
1. Prepare reads the disc's program (main.dol), the small table that goes with it (bi2) and the pack's Loader.pul into a free piece of the menu's memory, while the game still runs. If anything
   isn't as expected, nothing has happened yet, and the player is asked to start the game again by hand.
2. Go has the game fade out and end as for a RESET, with Relaunch in place of the second half. It closes every IOS file the game has open, copies the program to its place and puts back what had been done to it:
   the memory patches of the pack's XML (the loader and the two branches to it) and the names of its devices: Riivolution has the game open "/dev/do", its own disc drive, in place of "/dev/di".
   The rest of the memory is empty then, as Dolphin has it at a start, and so are the few places in low memory that the game and the pack write to (all others stay the same while the game runs: compared
   in Dolphin, 2026-12-16).
The program then starts as it did the first time, and the loader finds the new update.

Whether a console really comes back can't be known before it has. So on Riivolution's storage Go leaves a file (Attempt) that the next start takes away again, if it was Go's. When there still is one, the
screen stayed black and the player turned the console off: from then on it is by hand there.

The memory patches of Riivolution/LuminousReduxBETA.xml stand in Restart.cpp once more: a change there needs one here.

Started by the launcher (Launcher.hpp; since Beta 127), none of that would do: the launcher's part of the game's program can't be put back from here. There Prepare reads
the launcher's own program from the SD card instead, Go leaves a note for it, and Relaunch starts it in the game's place: it starts the game again at once, as it did
the first time, and tells the game that this start was a restart. Needs a launcher from 0.9.1 on (it says where its program is); with an older one: by hand.

PrepareLauncher (since Beta 167, the main menu's Luminous Launcher button: UI/LauncherButton) is for the launcher itself: Relaunch starts its program without the note
and the word for a restart, so it stays at its menu, as when the player starts it. That needs nothing of the launcher that runs, so it is there for a pack that
Riivolution started, too: the program then is read from Riivolution's card.
*/
namespace Pulsar {
namespace Update {
class Restart {
public:
    enum State {
        STATE_NONE,
        STATE_READING,
        STATE_READY,
        STATE_GOING, //the menu ends, but the block has to stay as it is: nothing is loaded any more
        STATE_FAILED //not here, or not now: by hand
    };
    static void SetHeap(EGG::ExpHeap* heap) { menuHeap = heap; } //a page of the section, while it loads: its heap, which has to have 3 MB left
    static void Prepare(); //the main thread
    static void PrepareLauncher(); //the same for the launcher's menu, in place of this game
    static State GetState() { return state; }
    static void Release(); //the player doesn't want to, or the menu ends: gives the memory back. Not while it reads
    static void End(); //the menu ends, and the block with it
    static void Go(); //only when it is ready
    static bool IsRestarted() { return isRestarted; } //this start of the game was Go's
    static bool HasFailed(); //an earlier one didn't come back. Any thread

private:
    friend struct RestartStarter;
    static void StartReading(u32 blockSize);
    static void Free();
    static void Read(void*); //on the pack's task thread
    static bool ReadAll();
    static void Relaunch();

    static EGG::ExpHeap* menuHeap;
    static volatile State state;
    static u8* block;
    static bool isRestarted;
};
}//namespace Update
}//namespace Pulsar
#endif
