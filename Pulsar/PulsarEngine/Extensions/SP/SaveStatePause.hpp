#pragma once

#include <kamek.hpp>

//Only this declaration, so files that include Network/PacketExpansion.hpp (which leaves 1-byte packing on) can include it after that one
namespace Pages { class RaceMenu; }
class LayoutUIControl;

namespace Pulsar {
namespace SP {

//UI::RaceMenuExtraControls (CommonUI.cpp) asks first: the time trial pause menu with the save state buttons gets one more control, the line
//under the buttons that says the item wheel's button (SaveStatePause.cpp); false: not that menu, the caller sets the controls up
//furtherControls: how many the caller adds behind it
bool InitPauseHelp(Pages::RaceMenu& page, u32 gameControlCount, u32 furtherControls);
//another line at the bottom of that menu (photo mode's), hidden while this one shows: in 4:3 there is no room for both
void SetPauseOtherHint(LayoutUIControl* hint);

} // namespace SP
} // namespace Pulsar
