#ifndef _PUL_ROOMTRAILER_
#define _PUL_ROOMTRAILER_
#include <kamek.hpp>

namespace RKNet {
class Controller;
}

namespace Pulsar {
namespace Network {

/*
12 bytes behind the packets a console sends outside of a race: in a friend room's lobby, at the vote, and while it watches a race (2026-12-31). The race's
own packets have the race's trailer there (RacePacer.hpp), of the same size and with another mark. The game, Retro WFC's code and older betas pass over both.
They say
- how long the way between two consoles is, as the race's do: for who hosts the room when its host is gone (HostSwitch.hpp, whose bits are in flags);
- how long the sender has been at the vote. On Retro WFC the host's console removes whoever hasn't voted 90 seconds after its own vote began, and with
  the 60 seconds everybody has since Beta 178 a console that comes to the vote late could get there: its clock, and the others', are shorter then
  (UI/ExtendedTeamSelect/VoteTeams.cpp);
- that the one who gets it is kicked, right before the host closes the connection (HostSwitch.hpp)
*/
struct RoomTrailerData {
    u16 magic;
    u16 zero;
    u16 stamp;  // ms
    u16 echo;  // the last stamp received from this console, plus the time since then
    u8 flags;  // the first bit: there is an echo; the others: HostSwitch.hpp
    u8 voteSeconds;  // since the sender's vote began, 0: it isn't at a vote. 255 and more: 255
    u8 notice;
    u8 zero2;
};
static const u16 ROOM_TRAILER_MAGIC = 0x5236;
static const u8 ROOM_NOTICE_KICKED = 1;  // RoomTrailerData::notice: the host's

namespace RoomTrailer {

// Network thread
void Add(RKNet::Controller& controller, u32 aid);  // before that console's packet goes out
void Read(u32 aid, const RoomTrailerData& trailer);
void Forget(u32 aid);
float GetOneWay(u32 aid);  // ms, 0: unknown
void SetOneWay(u32 aid, float ms);  // as the race measured it

// Menu thread
void OnVoteBegin();
void OnVoteEnd();
u32 GetHostVoteMs();  // how long the host has been at this vote: this console itself, or as the host said

}  // namespace RoomTrailer
}  // namespace Network
}  // namespace Pulsar
#endif
