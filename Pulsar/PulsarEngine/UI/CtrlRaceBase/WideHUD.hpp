#ifndef _PUL_WIDEHUD_
#define _PUL_WIDEHUD_
#include <kamek.hpp>

namespace Pulsar {
namespace UI {

//how much wider the picture is than the game's own: 1 on a console and in Dolphin, more in the native version (WiiCompiled) on a screen wider than 16:9
float GetScreenWidthFactor();

}//namespace UI
}//namespace Pulsar
#endif
