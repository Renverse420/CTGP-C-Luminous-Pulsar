#ifndef _PUL_MYSTUFF_
#define _PUL_MYSTUFF_
#include <kamek.hpp>

/*
My Stuff: the player's own files in place of the game's and the pack's, by name, wherever the game has a file of that name. Until Beta 97 it
was an option of the Riivolution XML; now the XML always shows both folders to the game, and the Other page's My Stuff (SETTINGMENU2_SCROLL_MYSTUFF)
picks one:
    From Pack        LumReduxBETA/My Stuff, which the XML puts on the disc as /MyStuffPack
    CTGP             ctgpr/My Stuff, as /MyStuffCTGP
    CTGP Music Only  the same folder, but only for the music (/sound/strm) and the sound bank (/sound/revo_kart.brsar)
A folder the player doesn't have is simply not there. Every path the game or the pack looks up on the disc goes through DVD::ConvertPathToEntryNum,
so that is where a file of the player's takes the place of the one asked for. The pack's own files (/Binaries) and the game's code (/rel) never do.
A change in the settings counts from the next file the game loads: the next menu, race or song. What the game loads only once, at its start
(the sound bank, the fonts, the HOME menu, the Mii parts, the boot screen), changes at the next start: so when the change gives one of them
another file (NeedsRestart), leaving the settings starts the game again, where it can (offline menus: Update/UpdatePage, since 2026-12-18).
The BRSAR patch leaves a sound bank of the player's own alone.
The settings are only read after the boot screen: for it, ReadEarly takes the choice from the settings file itself.
*/
namespace Pulsar {
namespace MyStuff {

u32 GetMode(); //the setting (MenuSetting2MyStuff)
s32 GetEntryNumWithout(const char* path); //the disc's own lookup, without the player's files: for what has to be the pack's
void ReadEarly(); //before the settings are read: the boot screen
bool IsPAL60On(); //the 60 Hz setting (IO/PAL60.cpp), read as early as that
bool IsPAL60GivenUp(); //it is on, but the last start with it got nowhere: off again
bool IsOwnSoundArchive(); //the sound bank the game opened at its start (revo_kart.brsar) is the player's
bool NeedsRestart(); //with the setting as it is now, a file the game loaded only at its start would be another one

}//namespace MyStuff

bool IsPlayersTitle(); //the title menu on the screen has the player's and the game's archives, not the pack's (IO/Misc.cpp)
}//namespace Pulsar
#endif
