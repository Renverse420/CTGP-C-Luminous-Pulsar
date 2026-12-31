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
A change in the settings counts from the next file the game loads: the next menu, race or song. What the game loads only once, at its start (the fonts, the sound bank,
the Mii parts, the HOME menu), is exchanged when the next menu or race begins (StartFiles, since 2026-12-30; before that the settings asked for a new start of the game).
Only what is seen at a start anyway waits for the next one: the boot screen, the save's banner.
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
s32 GetEntryNumFor(const char* path, u32 mode); //what the lookup gives with that setting
s32 GetOwnEntry(const char* path); //the player's file that the setting gives as it is now, -1 for none
void Refuse(s32 entry); //a file of the player's that is no good: from now on it isn't there
bool IsOwnSoundArchive(); //the sound bank that is open (revo_kart.brsar) is the player's
s32 GetSoundArchiveEntry(); //its file, -1 before the game opens it
void NoteSoundArchiveAgain(); //it was closed: the next one looked up is the one that is opened

}//namespace MyStuff

bool IsPlayersTitle(); //the title menu on the screen has the player's and the game's archives, not the pack's (IO/Misc.cpp)
}//namespace Pulsar
#endif
