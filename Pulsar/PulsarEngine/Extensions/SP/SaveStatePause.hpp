#pragma once

#include <kamek.hpp>

//Only this declaration, so files that include Network/PacketExpansion.hpp (which leaves 1-byte packing on) can include it after that one
namespace Pages { class RaceMenu; }

namespace Pulsar {
namespace SP {

//UI::RaceMenuExtraControls (CommonUI.cpp) asks first: the time trial pause menu with the save state buttons gets one more control, the line
//under the buttons that says the item wheel's button (SaveStatePause.cpp); false: not that menu, the caller sets the controls up
bool InitPauseHelp(Pages::RaceMenu& page, u32 gameControlCount);

} // namespace SP
} // namespace Pulsar
