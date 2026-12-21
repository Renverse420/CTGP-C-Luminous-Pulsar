#ifndef _PUL_RACE_SEND_RATE_
#define _PUL_RACE_SEND_RATE_

#include <kamek.hpp>

namespace Pulsar {
namespace Network {

//How far this console's network loop is from keeping up with the packets of this race: 0 it does, 1 half as many packets, 2 a quarter
u32 GetLoopSlowness();
//The same of another console, as it says (both by way of the spare bytes RemoteKarts.cpp uses)
void SetConsoleSlowness(u8 aid, u32 slowness);

}//namespace Network
}//namespace Pulsar

#endif
