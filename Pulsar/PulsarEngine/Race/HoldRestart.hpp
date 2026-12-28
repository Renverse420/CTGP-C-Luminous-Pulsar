#ifndef _PUL_HOLDRESTART_
#define _PUL_HOLDRESTART_
#include <kamek.hpp>

namespace Pulsar {
namespace Race {

//Hold to Restart, a setting: in a time trial the names button does two things, a tap shows or hides the names and holding it restarts the run
bool IsHoldRestartOn(); //now: the setting, a time trial the local player drives, not over the line yet
bool CountHoldRestart(bool isHeld); //each race frame: is the button down. true once for a tap, when it is let go

}//namespace Race
}//namespace Pulsar
#endif
