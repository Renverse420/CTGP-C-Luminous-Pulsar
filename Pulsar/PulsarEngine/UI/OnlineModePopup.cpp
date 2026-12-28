#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <UI/OnlineModePopup.hpp>
#include <UI/UI.hpp>
#include <Network/OnlineMode.hpp>
#include <DirectJoin/DiscordJoin.hpp>
#include <Update/UpdatePage.hpp>

namespace Pulsar {
namespace UI {

OnlineModePopup OnlineModePopup::sInstance;

OnlineModePopup::OnlineModePopup() : mainMenu(nullptr), clickedButton(nullptr), clickedHudSlot(0), choice(-1), isOpen(false), isAskingForTracks(false), isClickedAgain(false), isInvited(false) {
    this->onWifiClickHandler.subject = this;
    this->onWifiClickHandler.ptmf = &OnlineModePopup::OnWifiButtonClick;
    this->onChoiceHandler.subject = this;
    this->onChoiceHandler.ptmf = &OnlineModePopup::OnChoice;
    this->onBackPressHandler.subject = this;
    this->onBackPressHandler.ptmf = &OnlineModePopup::OnBackPress;
}

//the page's own handler (Pages::MainMenu::OnButtonClick) is what SetButtonHandlers gave every button when the page was made
void OnlineModePopup::OnMainMenuActivate(Pages::MainMenu& mainMenu) {
    sInstance.choice = -1;
    sInstance.isOpen = false;
    sInstance.isAskingForTracks = false;
    sInstance.isClickedAgain = false;
    sInstance.isInvited = false;
    if(!Network::IsDirectJoinSupported()) return; //no Direct Join on this disc: nothing to ask, the buttons go online as they always did
    if(SectionMgr::sInstance->curSection->Get<Pages::YesNoPopUp>() == nullptr) return;
    sInstance.mainMenu = &mainMenu;
    if(mainMenu.topMenuWifi1P != nullptr) mainMenu.topMenuWifi1P->SetOnClickHandler(sInstance.onWifiClickHandler, 0);
    if(mainMenu.topMenuWifi2P != nullptr) mainMenu.topMenuWifi2P->SetOnClickHandler(sInstance.onWifiClickHandler, 0);
}

void OnlineModePopup::OnWifiButtonClick(PushButton& button, u32 hudSlotId) {
    Pages::YesNoPopUp* popup = SectionMgr::sInstance->curSection->Get<Pages::YesNoPopUp>();
    if(popup == nullptr || this->mainMenu == nullptr) return;
    this->clickedButton = &button;
    this->clickedHudSlot = hudSlotId;
    this->choice = -1;
    if(!this->isInvited) DirectJoin::DropInvite(); //the player's own click
    this->isAskingForTracks = Update::UpdatePage::OpenBeforeOnline(*this->mainMenu); //new tracks first: everybody in a room needs the same ones
    if(this->isAskingForTracks) return;
    if(this->isInvited) {
        this->isInvited = false;
        this->GoOnline(*this->mainMenu, Network::ONLINEMODE_DIRECTJOIN);
        return;
    }
    popup->Reset();
    popup->SetMessageBoxMsg(BMG_ONLINE_MODE_QUESTION, nullptr);
    popup->PrepareButton(0, BMG_ONLINE_MODE_RWFC, nullptr, 0, this->onChoiceHandler);
    popup->PrepareButton(1, BMG_ONLINE_MODE_DIRECTJOIN, nullptr, 0, this->onChoiceHandler);
    popup->initialButtonIdx = Network::IsDirectJoinPicked() ? 1 : 0; //the mode picked last time
    //set every time: the handler stays on the box, which only this question uses in the main menu's sections
    popup->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    this->isOpen = true;
    this->mainMenu->AddPageLayer(PAGE_VOTERANDOM_MESSAGE_BOX, 0);
}

//Every frame of the main menu: the click that waited for the update window. Not from OnMainMenuResume: the page is still coming back then. And not over a window that the main
//menu has just opened by itself (UpdatePage::OnMainMenuUpdate): the click goes on when that one has closed
void OnlineModePopup::OnMainMenuUpdate(Pages::MainMenu& mainMenu) {
    OnlineModePopup& self = sInstance;
    if(self.mainMenu != &mainMenu || mainMenu.currentState != STATE_ACTIVE || mainMenu.updateState || !ExpSection::IsTopLayer(mainMenu)) return;
    if(self.isClickedAgain) {
        self.isClickedAgain = false;
        self.OnWifiButtonClick(*self.clickedButton, self.clickedHudSlot);
        return;
    }
    static u32 frames = 0;
    if(++frames % 15 != 0 || mainMenu.topMenuWifi1P == nullptr || !DirectJoin::TakeDiscordInvite()) return;
    self.isInvited = true; //as a click on the 1 player button, whose answer is known
    self.OnWifiButtonClick(*mainMenu.topMenuWifi1P, 0);
}

//the box closes after this; the main menu resumes then
void OnlineModePopup::OnChoice(u32 choice, PushButton& button) {
    this->choice = choice;
}

//B: the box closes as after a click (its next page is none, so the main menu under it resumes), with no choice to act on
void OnlineModePopup::OnBackPress(u32 hudSlotId) {
    Pages::YesNoPopUp* popup = SectionMgr::sInstance->curSection->Get<Pages::YesNoPopUp>();
    if(!this->isOpen || popup == nullptr || popup->currentState != STATE_ACTIVE) return;
    this->isOpen = false;
    this->choice = -1;
    popup->EndStateAnimated(1, 0.0f);
}

void OnlineModePopup::GoOnline(Pages::MainMenu& mainMenu, u32 mode) {
    if(!Network::SetOnlineMode(static_cast<Network::OnlineMode>(mode))) {
        //Never online in the other mode than the one picked: the game says so and stays on the main menu
        Pages::MessageBoxTransparent* messageBox = SectionMgr::sInstance->curSection->Get<Pages::MessageBoxTransparent>();
        if(messageBox != nullptr) {
            messageBox->Reset();
            messageBox->SetMessageWindowText(BMG_ONLINE_MODE_FAILED, nullptr);
            mainMenu.AddPageLayer(PAGE_MESSAGE_BOX_TRANSPARENT, 0);
        }
        return;
    }
    mainMenu.OnButtonClick(*this->clickedButton, this->clickedHudSlot); //goes online: the page's own click
}

void OnlineModePopup::OnMainMenuResume(Pages::MainMenu& mainMenu) {
    OnlineModePopup& self = sInstance;
    self.isOpen = false; //the box has closed, whichever way
    if(self.clickedButton == nullptr || self.mainMenu != &mainMenu) return;
    if(self.isAskingForTracks) { //the update window has: with nothing to download the click goes on
        self.isAskingForTracks = false;
        if(Update::UpdatePage::TakeOnlineAnswer()) self.isClickedAgain = true;
        else self.isInvited = false;
        return;
    }
    if(self.choice < 0) return;
    const Network::OnlineMode mode = self.choice == 1 ? Network::ONLINEMODE_DIRECTJOIN : Network::ONLINEMODE_RWFC;
    self.choice = -1;
    self.GoOnline(mainMenu, mode);
}

}//namespace UI
}//namespace Pulsar
