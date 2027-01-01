#ifndef _PUL_DIRECTJOIN_LASTROOM_
#define _PUL_DIRECTJOIN_LASTROOM_
#include <kamek.hpp>

namespace Pages {
class FriendRoomWaiting;
}
namespace DWC {
struct MatchControl;
}

namespace Pulsar {
namespace DirectJoin {

/*
The friend room this console was in last (2026-12-31, the user: "allow anyone who dced including previous host to rejoin the room when they have re connected
online"). A room goes on when somebody drops out of it, its host too (Network/HostSwitch.hpp), and has a number that everybody in it knows (DWC's group id).
It is kept here, and in a small file in the pack's save folder, as the game may have crashed or been closed, until the player leaves the room on purpose.
Who goes online again within a quarter of an hour, the same way as before, is asked whether to go back:
 - Direct Connection: before its first question (DirectJoinUI.cpp). The room server says where the room's host is by now (LiveRoom.cpp), and the join is any
   other's from there. A console that was only cut off for a while hears from the server that the others went on without it, and is asked in its empty lobby;
 - Retro WFC: on the online main menu (Settings/UI/ExpWFCMainPage.cpp). The game can look a room up by its number there: it joins a friend's worldwide that way.
   So the room's host needn't be a friend. A console that only lost the other players for a while, not its login, sits alone in its own lobby then: Retro WFC's
   list says whether another console hosts that very room by now (Network/ServerList.hpp), and it is asked there.
What the player had there comes back as for any late joiner (LateJoin.hpp)
*/
namespace LastRoom {

enum Mode { MODE_NOWHERE, MODE_RETRO_WFC, MODE_DIRECT };

// Network thread (Network/HostSwitch.cpp)
void Note(u32 room, u32 ownPid);  // in this room right now, with others
void OnConsoleLost(u32 left, bool isGoodbye);  // so many are left in it, this console included. A goodbye: that console closed the connection itself, else this one's may have been cut
void OnOutOfRoom();
void OnNoRoom();  // each pass, neither in a friend room nor on the way into one
void LookForOthers(u32 room, u32 ownPid);  // each pass, alone in the room

// Menu thread
void Save();  // writes what was noted, but not every time (each section's load, and the lobby)
void Leave();  // the player leaves this room for good: only right before the game leaves it, and not when this console was cut off from the others
void Forget();  // the player doesn't want to go back
u32 Get(Mode mode);  // the room to go back to, 0: none
u32 GetOthersRoom();  // Retro WFC: this console's room goes on without it, 0: not that it knows
void Stay();  // it doesn't go back there from its lobby
void GoBackNext(u32 room);  // Retro WFC: out of its lobby, and from the online main menu into that room at once
bool IsGoingBackNext();
u32 TakeGoBackNext();

// Retro WFC: the next join of a friend's room is this one instead (DirectMatch.cpp's GuestConnectToRoom, network thread)
void GoBack(u32 room);
u32 TakeGoingBack();
// Network thread, each pass while this console is on its way in. A room at its vote lets nobody in until the next race starts: it is waited for, as Retro WFC's list
// says that it is there and closed. DWC would end the search with an error
void OnJoining(DWC::MatchControl& mc);
void OnRefused();  // the room was open, and its host said no
bool IsJoining();  // that way, on Retro WFC
bool MayWait();  // not for ever
bool IsGoingBack();  // the same, and already before the network thread has begun with it
void UpdateWaitingPage(Pages::FriendRoomWaiting& page);  // menu thread: says what it waits for, and B is the way out
void ShowSearching(Pages::FriendRoomWaiting& page);

u32 GetOwnPid();  // Direct Connection: the profile id this console had in that room, 0: unknown

}  // namespace LastRoom
}  // namespace DirectJoin
}  // namespace Pulsar
#endif
