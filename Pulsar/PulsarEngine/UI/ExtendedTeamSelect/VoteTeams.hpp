#ifndef _PUL_VOTETEAMS_
#define _PUL_VOTETEAMS_
#include <kamek.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>

namespace Pulsar {
namespace Network {
struct PulSELECT; //Network/PacketExpansion.hpp, which has to come after the game's own headers
}

namespace UI {

/*
    Extended Teams: the teams can be changed at the vote after someone came into the room during the race (2026-12-22, the user: "can you
    make it so when extended teams on and someone joins mid race it lets the host re assign the teams on the voting screen and add 30
    seconds more to the voting screen only when that happens").

    The newcomer has a team by then, the smallest one or the one it had before (DirectJoin/LateJoin.cpp). At the vote that follows, and at
    no other, the host's list of players (ExpVR) has the team select's arrows with their list of colors (TeamColorList.hpp), and every
    console shows the teams as the host changes them. The clock had 30 seconds more at such a vote until Beta 177; since Beta 178 every
    vote has these 60 seconds (2026-12-31, the user: "make 60 seconds on the voting screen the new default"). It is one clock per console,
    for the whole vote.

    The others hear of it from the host's own packets of the vote, which name everyone's team in bits that nobody reads in such a room
    (FillPacket). A packet has the same size as ever, so an older build in the room goes on as it did: its own 30 seconds, and the new teams once
    the race runs, from the host's race headers (LateJoin.cpp's teams' pages). The packet that lets a guest's vote begin already says so:
    a guest knows before its clock starts and before it lists the players.

    Not in a knockout: whoever came in during one only watches until it's over.
*/
namespace VoteTeams {

void OnVoteStart(); //a vote's pages are being made (ExpVR::OnInit): the host sees whether someone came in, the others wait for its word
bool AreOpen(); //the teams can be changed at this vote
bool CanChange(); //and it's this console that changes them: the host's
bool IsNewcomer(u32 playerId); //for the host: this player came in during the race

ExtendedTeamID GetTeam(u32 playerId); //of a player of this vote
void SetTeam(u32 playerId, ExtendedTeamID team); //the host's pick

//The host, for each packet it sends (Network/PulSELECT.cpp): true if the copy is to go instead, with the teams in it
bool FillPacket(Network::PulSELECT& copy, const Network::PulSELECT& packet, u8 destAid);
//A guest, for each packet that arrives, before anything else reads it. own: what this console sends
void ReadPacket(Network::PulSELECT& packet, u8 aid, const Network::PulSELECT& own);

} //namespace VoteTeams
} //namespace UI
} //namespace Pulsar

#endif
