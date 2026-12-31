#ifndef _PUL_FASTLOADS_
#define _PUL_FASTLOADS_
#include <core/egg/Thread.hpp>

namespace Pulsar {
namespace FastLoads { //shorter loading times, see FastLoads.cpp

bool IsTaskStillThere(EGG::TaskThread* thread); //waits up to a quarter of a second for the thread's tasks; true: they aren't done yet
void CreateKeptReads(); //on a console 5.75 MB of the second memory, once at the game's start
bool HasKeptReads(); //they are there
void ForgetSounds(); //the sound bank is another one now: nothing of the last one is in the heap any more (IO/StartFiles.cpp)

}//namespace FastLoads
}//namespace Pulsar

#endif
