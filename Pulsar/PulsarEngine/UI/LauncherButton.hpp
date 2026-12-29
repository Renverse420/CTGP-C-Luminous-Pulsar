#ifndef _PUL_LAUNCHERBUTTON_
#define _PUL_LAUNCHERBUTTON_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/MainMenu.hpp>

/*The main menu's last button starts the Luminous Launcher since Beta 167 (the user: "can you change the homebrew channel button to Luminous Launcher and make it load
the wii launcher"). It is the game's Mario Kart Channel button, and was the Homebrew Channel's until then. Only consoles show it (UI/MiscUI.cpp). What a click does:
1. the launcher's channel is installed in the Wii Menu: the menu ends as for the game's own channel, and that title starts (Debug::LaunchLauncherChannel)
2. else its program is started from the SD card: Update/Restart reads it while the menu still runs, then the game ends as for a RESET with the program in its place.
   The game restarts the same way after a download, only that the launcher stays at its menu here
3. with neither, or where a restart is known not to come back, the Homebrew Channel as before (Debug::LaunchSoftware)
*/
namespace Pulsar {
namespace UI {
class LauncherButton {
public:
    static void OnMainMenuActivate(Pages::MainMenu& mainMenu); //its button clicks here
    static bool OnMainMenuUpdate(Pages::MainMenu& mainMenu); //every frame. True: it was clicked, and nothing else may come up any more
private:
    LauncherButton();
    void OnClick(PushButton& button, u32 hudSlotId);
    static void Leave(Pages::MainMenu& mainMenu, PushButton& button);
    PtmfHolder_2A<LauncherButton, void, PushButton&, u32> onClickHandler;
    Pages::MainMenu* mainMenu;
    PushButton* clickedButton; //nullptr: not clicked
    bool isLeaving;
    u32 waitedFrames;
    static LauncherButton sInstance;
};
}//namespace UI
}//namespace Pulsar
#endif
