#ifndef _PUL_WIDEHUD_
#define _PUL_WIDEHUD_
#include <kamek.hpp>

namespace Pulsar {
namespace UI {

//how much wider or taller the picture is than the game's own: 1 on a console and in Dolphin. In the native version (WiiCompiled) one of them is more on a
//screen that isn't 16:9
float GetScreenWidthFactor();
float GetScreenHeightFactor();

//how far a part of the race HUD of one player goes up or down from the place its layout gives it
float GetHUDShiftY(float y);

}//namespace UI
}//namespace Pulsar
#endif
