#ifndef _PUL_VRATING_
#define _PUL_VRATING_
#include <kamek.hpp>

/*
Where the extended VR and BR (Network/Rating/PlayerRating.hpp) are kept: the pack's own file, LUMRating.pul, in its folder next to
Settings.pul (Dolphin: shared2/Pulsar/LumRedux; a Wii: LumRedux on the SD card). One entry per online profile (the license's friend code's
profile id). Ported from Retro Rewind's IO/RRRating (rr-pulsar, GPLv3), whose format it keeps (its version 2 file: 'RRRT', then 100
entries of 3 u32), so either file works under the other's name.
- The betas from 2026-12-12 to Beta 30 used Retro Rewind's own file, /RRRating/RRRating.pul, for both packs. When LUMRating.pul is made
  on a console where the pack was played before, it starts as a copy of that one, so nobody loses the VR won in those betas. Retro
  Rewind's file is only read for that, never written, and never opened again: the two packs' VR are separate from then on.
- Anybody else's starts from the save file's VR and BR. Those are read again only for a profile the file doesn't have, and never
  written again.
*/
namespace Pulsar {
class IO;

namespace Network {
namespace VRating {

const u32 maxRating = 1000000;

void Init(IO& io, const char* modFolder); //System::InitIO: io is the file's own (IO::CreateSeparate)

}//namespace VRating
}//namespace Network
}//namespace Pulsar

#endif
