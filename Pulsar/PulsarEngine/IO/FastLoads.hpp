#ifndef _PUL_FASTLOADS_
#define _PUL_FASTLOADS_
#include <core/egg/Thread.hpp>

namespace Pulsar {
namespace FastLoads { //shorter loading times, see FastLoads.cpp

bool IsTaskStillThere(EGG::TaskThread* thread); //waits up to a quarter of a second for the thread's tasks; true: they aren't done yet
void CreateKeptReads(); //on a console 640 KB of the second memory, once at the game's start

}//namespace FastLoads
}//namespace Pulsar

#endif
