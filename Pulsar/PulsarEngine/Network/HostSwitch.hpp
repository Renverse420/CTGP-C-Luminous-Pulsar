#ifndef _PUL_HOSTSWITCH_
#define _PUL_HOSTSWITCH_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>

namespace RKNet {
class Controller;
}

namespace Pulsar {
namespace Network {

/*
A friend room goes on when its host is gone, on Retro WFC and on Direct Connection (2026-12-31, the user: "add auto host switching if the
host dc's and it auto pick the next best host and allows the room to keep going").

What the game does by itself: its matching layer (DWC) puts another console in a lost host's place in every kind of room. Each console drops
the lost one from its list when nothing has come from it for some 8 seconds, and the first of the list is the host from then on; it asks the
others whether they are with it (the "server down" messages), and a moment later the room takes newcomers again. A worldwide room goes on that
way. A friend room had to end only because the game's own pages ask for console 0, the one that opened it: seven places leave the room when it
is gone or not the host, and three take console 0 for the host. Those are changed here; everything else in the game and in this pack goes by
the host's number, whoever that is.

Who is next: the one that was the longest in the room, says DWC. Here the host says who, all the time, so that everybody has the same answer
before anything happens: first a console with a connection of its own to everyone (one without would lose those it can't reach; when nobody has
that, the one that lacks the fewest), then the one with the shortest way to the others, then the longest in the room. Every console tells the host how it stands. Both go in one byte of the race
packets' trailer (RaceLink.hpp), and outside of races in the one that also measures the ways then (RoomTrailer.hpp). A build without this ignores
them; it can't be the next host, as its own game would give the room up.

Whoever is kicked is told so first: its game would look for a new host otherwise, as if this one had gone. For that player the room is over, as before.

What a new host takes over: the room type and the lobby's Start button, the room's code on Direct Connection (DirectJoin::Mgr::TakeOverRoom),
and what only the host used to keep, which every console keeps now (everyone's points: DirectJoin/LateJoin.cpp). The Grand Prix under way
keeps the settings it was started with: those came with its start, and the few that come with each vote are the last host's then
(PulSELECT.cpp's NoteGPRules). The new host's own count from the next start on.
*/

// The bits of a trailer's flags that are this file's (the first bit is the echo's, RacePacer.hpp). A guest: how it stands. The host: who is next
enum {
    TRAILER_CAN_HOST = 0x02,  // this build can take a room over
    TRAILER_ALL_LINES = 0x04,  // has a connection of its own to every console of the room
    TRAILER_NUMBER_SHIFT = 3,  // 4 bits. A guest: its way to the others, 16 ms each on average, 15: unknown; without TRAILER_ALL_LINES how many it lacks. The host: the next
                               // one's aid + 1, 0: nobody
    TRAILER_NAMES_NEXT = 0x80  // it is the host's
};

namespace HostSwitch {

// Network thread
void NetworkTick();  // every pass of the network's loop
u8 GetTrailerBits();
void OnTrailerBits(u32 aid, u8 bits);
bool TakeKickNotice(u32 aid);  // for a packet that goes to that console now: whether it says that it is kicked
void OnKicked();  // the host says so to this console

// Menu thread
void UpdateLobby(Pages::FriendRoom& room);  // the room's page, each frame: a guest that is the host now gets the host's
void Kick(u32 aid);  // the host, in the lobby
bool IsKicked();  // this console: the room is over for it
bool HasNext();  // the host: another console would take the room over

}  // namespace HostSwitch
}  // namespace Network
}  // namespace Pulsar
#endif
