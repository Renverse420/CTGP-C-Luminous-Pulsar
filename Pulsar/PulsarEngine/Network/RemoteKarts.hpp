#ifndef _PUL_REMOTE_KARTS_
#define _PUL_REMOTE_KARTS_

#include <Network/PacketExpansion.hpp>

namespace Pulsar {
namespace Network {

//A racer's race header on its way to one console of the room (PulRH1.cpp's BeforeRH1SendRacer): how old that console's packets are when
//they get here goes into its spare bytes, so that both know how long the way between them is (RemoteKarts.cpp)
void AddPacketAge(PulRH1& packet, u8 destAid);

//Counts on through every frame of every race (RaceSendRate.cpp: whether the race runs at its pace)
u32 GetRaceFrames();

}//namespace Network
}//namespace Pulsar

#endif
