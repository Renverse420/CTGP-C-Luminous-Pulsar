#ifndef _PUL_MIILIST_
#define _PUL_MIILIST_
#include <kamek.hpp>
#include <core/rvl/RFL/RFL.hpp>
#include <core/rvl/RFL/Internal/RFLDatabase.hpp>

namespace Pulsar {
namespace MiiList {

/*
The console's own list of Miis (/shared2/menu/FaceLib/RFL_DB.dat, 100 places), which the Mii Channel and all games share; for the Mii creator (asked 2026-12-30: "do you think adding a mii creator ingame is possible").
The game itself only writes it when Miis come into the parade online, but its Mii library (RFL) has everything to save it: the Mii goes into the library's copy of the list, and the library writes that. It writes a copy of the file,
which takes the file's place at the very end, so the list is either as it was or as it should be, also when the power goes. Only a first list is written here, in the same way.
In Dolphin and in the native version (WiiCompiled) the list is a file that a launcher can change while the game runs. So it is read again before every save, into a buffer of its own (SetBuffer) first: a file that can't be read
right now changes nothing.
Everything is asked for once a frame (Update) and nothing waits: the checksum alone takes the library half a second.
*/

enum State { //can a Mii be saved?
    STATE_READY,
    STATE_NONE, //this console has no list yet: the first save makes one
    STATE_BROKEN, //the list can't be read. It isn't touched: a new one would lose all Miis
    STATE_BUSY
};

enum Result {
    RESULT_NONE, //nothing was saved yet
    RESULT_SAVING,
    RESULT_SAVED,
    RESULT_FAILED //the list is as it was
};

State GetState();
bool IsFull();
s32 Find(const RFL::CreateID& id); //its place, -1 for none
/*May this one be changed? On a console only a Mii that was made on it, as on the Mii Channel; the others are copied as new ones. In Dolphin and in the native version every one of the list: it is a file of the player's own there,
whose Miis the launchers change as well, and the two have different addresses, so each of them would take the other's Miis for another console's.*/
bool IsOwn(const RFL::CreateID& id);
void MakeID(RFL::CreateID& id); //of a new Mii: the time and this console's address, and none that the list has
void SetChecksum(RFL::StoreData& mii);
bool IsLauncherTooOld(); //PC launchers before 1.13 put Dolphin's list over the native version's at every start: what is made here would be gone

void SetBuffer(RFL::Database* memory); //in Dolphin and in the native version, 32-byte aligned; nullptr before the memory goes
void Refresh(); //reads the list again, if there is a buffer for that
bool StartSave(const RFL::StoreData& mii); //with an ID that the list has, it takes that one's place. false: it is no good, the list is full or can't be used
Result Update(); //once a frame

}//namespace MiiList
}//namespace Pulsar
#endif
