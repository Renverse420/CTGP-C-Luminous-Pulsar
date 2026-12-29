#include <UI/LauncherButton.hpp>
#include <UI/UI.hpp>
#include <Update/Restart.hpp>
#include <Update/UpdateClient.hpp>
#include <Debug/Debug.hpp>

namespace Pulsar {
namespace UI {

LauncherButton LauncherButton::sInstance;

LauncherButton::LauncherButton() : mainMenu(nullptr), clickedButton(nullptr), isLeaving(false), waitedFrames(0) {
    this->onClickHandler.subject = this;
    this->onClickHandler.ptmf = &LauncherButton::OnClick;
}

void LauncherButton::OnMainMenuActivate(Pages::MainMenu& mainMenu) {
    sInstance.mainMenu = &mainMenu;
    sInstance.clickedButton = nullptr;
    sInstance.isLeaving = false;
    sInstance.waitedFrames = 0;
    if(mainMenu.topMenuChannel == nullptr) return;
    mainMenu.topMenuChannel->SetOnClickHandler(sInstance.onClickHandler, 0);
    mainMenu.topMenuChannel->SetMessage(BMG_LAUNCHER_OPEN); //the game shows a video in it, and no text
}

//as the game's own click on this button, without its question whether the parental controls allow the internet
void LauncherButton::Leave(Pages::MainMenu& mainMenu, PushButton& button) {
    sInstance.isLeaving = true;
    mainMenu.manipulatorManager->inaccessible = false;
    mainMenu.ResetSectionParamsAndRacedataScenario1(1);
    mainMenu.ChangeSectionById(SECTION_CHANNEL_FROM_MENU, button); //in place of loading that one, LaunchChannelButton (UI/MiscUI.cpp)
}

void LauncherButton::OnClick(PushButton& button, u32 hudSlotId) {
    if(this->mainMenu == nullptr || this->clickedButton != nullptr) return;
    this->clickedButton = &button;
    if(!Debug::HasLauncherChannel()) {
        Update::Restart::PrepareLauncher();
        if(Update::Restart::GetState() != Update::Restart::STATE_FAILED) { //it reads: under a second, in which nothing else can be picked
            this->mainMenu->manipulatorManager->inaccessible = true;
            Update::Client::StopDownload(); //the check for a newer beta, which the main menu starts: it may still wait for the network
            return;
        }
    }
    Leave(*this->mainMenu, button);
}

bool LauncherButton::OnMainMenuUpdate(Pages::MainMenu& mainMenu) {
    LauncherButton& self = sInstance;
    if(self.mainMenu != &mainMenu || self.clickedButton == nullptr) return false;
    if(self.isLeaving) return true;
    const Update::Restart::State state = Update::Restart::GetState();
    if(state == Update::Restart::STATE_READY) {
        static const u32 waitMax = 600; //ten seconds: only while the console looks up the server's name can it not stop at once
        Update::Client::Update();
        if(Update::Client::IsBusy() && ++self.waitedFrames < waitMax) return true;
        Update::Restart::Go(); //fades out, and the launcher comes up
    }
    else if(state != Update::Restart::STATE_READING && state != Update::Restart::STATE_GOING) Leave(mainMenu, *self.clickedButton);
    return true;
}

}//namespace UI
}//namespace Pulsar
