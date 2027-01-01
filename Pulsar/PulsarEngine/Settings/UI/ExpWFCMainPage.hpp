#ifndef _PUL_WFC_
#define _PUL_WFC_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/WFCMenu.hpp>
#include <Settings/UI/SettingsPanel.hpp>
#include <Network/WorldwideRooms.hpp>

//Extends WFCMainMenu to add a settings button, and the question whether to go back to a friend room this console dropped out of
namespace Pulsar {
namespace UI {

class ExpWFCMain : public Pages::WFCMainMenu {
public:
    ExpWFCMain() {
        this->onSettingsClick.subject = this;
        this->onSettingsClick.ptmf = &ExpWFCMain::OnSettingsButtonClick;
        this->onButtonSelectHandler.ptmf = &ExpWFCMain::ExtOnButtonSelect;
        this->onBackChoice.subject = this;
        this->onBackChoice.ptmf = &ExpWFCMain::OnBackChoice;
    }
    void OnInit() override;
    void OnActivate() override;
    void AfterControlUpdate() override;
    void OnResume() override;
private:
    void OnBackChoice(u32 choice, PushButton& button);
    void GoBackToRoom();
    PtmfHolder_2A<ExpWFCMain, void, u32, PushButton&> onBackChoice;
    u32 backRoom; //the one that was asked about, 0: none
    u32 backChoice; //0: go back, 1: no, else: nothing was clicked
    bool isBackAsked;
    void OnSettingsButtonClick(PushButton& PushButton, u32 r5);
    void ExtOnButtonSelect(PushButton& pushButton, u32 hudSlotId);
    PtmfHolder_2A<ExpWFCMain, void, PushButton&, u32> onSettingsClick;
    PushButton settingsButton;
public:
    PulPageId topSettingsPage;
};

class ExpWFCModeSel : public Pages::WFCModeSelect {
public:
    ExpWFCModeSel() : lastClickedButton(0), region(0xA), shownAnswer(0), selectedMode(0) {
        this->onButtonSelectHandler.ptmf = &ExpWFCModeSel::OnModeButtonSelect;
        this->onModeButtonClickHandler.ptmf = &ExpWFCModeSel::OnModeButtonClick;
    }
    void OnInit() override;
    void AfterControlUpdate() override; //how many play the mode the cursor is on
    static void InitButton(ExpWFCModeSel& self);
    static void OnActivatePatch();
    static void ClearModeContexts();
    static Network::WorldwideRooms::Kind GetRoomKind(u32 buttonId);
public:
    void OnModeButtonSelect(PushButton& modeButton, u32 hudSlotId); //8064c718
    void OnModeButtonClick(PushButton& PushButton, u32 r5);

    PushButton ottButton;
    u32 lastClickedButton;
    u32 region;
    u32 shownAnswer; //the list's answer (Network/WorldwideRooms) that the line at the bottom is from, 0: the game's own text
    u32 selectedMode; //the button the cursor is on
    static const u32 ottButtonId = 4;
};
}//namespace UI
}//namespace Pulsar

#endif