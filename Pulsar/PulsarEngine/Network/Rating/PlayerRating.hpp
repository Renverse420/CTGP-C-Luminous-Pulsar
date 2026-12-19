#ifndef _PUL_PLAYERRATING_
#define _PUL_PLAYERRATING_
#include <kamek.hpp>

/*
Extended VR and BR: up to 1,000,000 (VRating::maxRating) instead of 9999, with Retro Rewind's gains and losses. Ported from Retro
Rewind's Network/Rating/PlayerRating.cpp, Network/UI/RoomAverageDisplay.cpp and Network/Matchmaking.cpp (github.com/
Retro-Rewind-Team/rr-pulsar, GPLv3).
- The game's Rating has a u16 and 2 bytes of padding, which PlayerRating.cpp makes its code read and write as one u32: the license,
  the race's players, the race's results.
- LUMRating.pul has the license's (Network/Rating/VRating.hpp), as the save file only has room for a u16.
- The other consoles get the full numbers from the SELECT packet (PulSELECT::vr, br). The USER packet, which the server checks, still
  has a u16, 30000 at most.
- The public room search covers every VR: the game's, a range around the player's, stops at 9999.
Not ported: what needs Retro Rewind's server (VR kept on its side and sent to its leaderboard, the check against its highest VR, the
event multipliers) and the penalty for turning the console off during a race.
*/
namespace Pulsar {
namespace Network {

//aid's VR or BR: this console's license's, or its SELECT packet's; fallback when it sent none (a vanilla size packet, as battles send)
u32 GetPlayerRating(u8 aid, bool isBattle, u32 fallback);
u32 GetLicenseRating(bool isBattle); //this console's license's, at any time (a Direct Connection worldwide's ROSTER while it looks alone)

}//namespace Network
}//namespace Pulsar

#endif
