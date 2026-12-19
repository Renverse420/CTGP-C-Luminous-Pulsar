#ifndef _PUL_DIRECTJOIN_LATEJOIN_
#define _PUL_DIRECTJOIN_LATEJOIN_
#include <kamek.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>

class RacedataScenario;

namespace Pulsar {
namespace Network {
struct PulRH1;  // Network/PacketExpansion.hpp, which has to come after the game's own headers (it leaves 1-byte packing on for them)
}
}

/*
Late join, for friend rooms (the user's asks, 2026-12-11: "make rejoining private rooms possible and spectate the race and come
back in the next race", first made for Direct Join rooms, then "make a version for retro wfc as well"; taken out the same day, and put
back on 2026-12-18: "re add joining friend rooms in private rooms", for both). Not in the pack Direct Join comes from; it lives in this
folder because it started there.

The game can already take a newcomer into a room that is racing: worldwide and regional rooms do it. There, every console of the room
votes on whether newcomers are let in (DWC's "suspend"), each console opens its vote once the countdown of a race is over and closes
it when the race ends, and a newcomer that finds an open room with others in it loads the race as a spectator (the "live view"
sections), then moves to the next vote with everybody. A friend room never opens its vote again once its races have started, and that
is all that keeps it shut. So:

 - every console of a friend room now opens its vote during a race as a public room does (LateJoin.cpp's NetworkTick, which goes by
   the console's own vote where the game goes by what the room reads as: see there), for plain VS races only: not teams, battles, KO
   or Online TT, whose state a newcomer can't pick up;
 - the newcomer joins the room's network as ever, and then goes the public rooms' way instead of into the room's lobby: the game's
   own live view of the race (HandleWaitingPage), then the room's vote (LiveViewEndNextSection). From there it is a member like any
   other.

What the room's start told the others (the host's settings, the race count, the race number) and the newcomer's own points, if it was
there before, reach it in spare bytes of the race headers the racers send anyway (FillRaceHeader, read from the host's): no packet
changes size, and older builds still fit in the same room. The same in both modes since 2026-12-18 (Direct Join had a datagram of its
own for it at first, asked for again and again while joining: one sent to a player the game is already connected to never arrives).
What the others did between the room's start and its first vote, the newcomer's first vote gets from here (ApplyVoteState): the room's
kind, the race number, and the player's character and vehicle (the license's last ones, or Mario on the Standard Kart M).

The points of a player who comes back: the host keeps everyone's (LateJoin.cpp's points table), by profile id, and for a console with
a made-up profile id that was started again, by the player's Mii. They come back with the newcomer's first vote (RestorePoints).

Run in the game on 2026-12-18 (Direct Join rooms of three test consoles, all four discs): .claude/tools/autotest/autopilot_latejoin.cpp.
Retro WFC's side could not be run there.

How a newcomer finds out that it can come in:
 - Direct Join: the host's HELLO_ACK says where the room is (CONTROL_FLAG_IN_GP...), and gives its group id only while a race can be
   joined, and only to a build that says it knows late join (CONTROL_FLAG_LATEJOIN in the HELLO): an older build is told that the room
   isn't open yet, as before the room's start, since it would walk into the race as if into the room. The newcomer waits on the code
   screen, also between the room's start and its first race.
 - Retro WFC: the host says in its friend status when a race that can be joined is under way (PublishHostStatus), and the friend list
   of a console with this code then offers that friend as one with an open room (FriendSearchTypeForList).
*/

namespace Pulsar {
namespace DirectJoin {
namespace LateJoin {

// Host, network thread: where the room is, for a HELLO_ACK's flags (0 in the room itself)
u16 GetHelloFlags();

// Every console, network thread, every pass of RKNet's loop: this console's own vote on newcomers
void NetworkTick();

// Guest, menu thread. Reset: a new search for a room starts, or the session ends
void Reset();
// The room's waiting page, each frame, before the game's own update: true while the late join has the page (the game's update, which
// would open the lobby, is then skipped)
bool HandleWaitingPage(Pages::FriendRoomWaiting& page);

// The first vote after a late join: the points this console had before it left the room's races (PulSELECT.cpp's InitPatch)
void RestorePoints(u16& firstPlayerPoints, u16& secondPlayerPoints);

// Host: a race's points were just added to its players (Race/CommonRace.cpp's UpdatePoints): everyone's total after it is kept, for
// a player who leaves during the vote that follows and comes back
void RecordRaceEnd(const RacedataScenario& scenario);

// A racer's race header on its way to one console of the room (PulRH1.cpp's BeforeRH1SendRacer): the room's state goes into its spare
// bytes, for a newcomer. isExpanded: Pulsar's fields are sent with it
void FillRaceHeader(Network::PulRH1& packet, bool isExpanded, u8 destAid);

}  // namespace LateJoin
}  // namespace DirectJoin
}  // namespace Pulsar
#endif
