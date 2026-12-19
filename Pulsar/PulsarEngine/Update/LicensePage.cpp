#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <UI/UI.hpp>
#include <Update/UpdateClient.hpp>
#include <Update/UpdatePage.hpp>
#include <Update/LicensePage.hpp>

namespace Pulsar {
namespace Update {

using namespace UI;

kmWrite32(0x805eac34, 0x60000000); //Pages::LicenseSelect::OnInit makes room for its 7 controls: ExpLicenseSelect does it, for one more

ExpLicenseSelect::ExpLicenseSelect() {
    this->onUpdateClickHandler.subject = this;
    this->onUpdateClickHandler.ptmf = &ExpLicenseSelect::OnUpdateClick;
}

void ExpLicenseSelect::OnInit() {
    //every start of the game comes by here: without the button's files (a new CodeR.pul alone in an older pack) the page stays as it was
    const bool hasFiles = ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "button/ctrl/PULUpdate.brctr") != nullptr;
    this->InitControlGroup(hasFiles ? 8 : 7);
    LicenseSelect::OnInit();
    if(!hasFiles) return;
    this->AddControl(7, this->updateButton, 0);
    TextBoxChars chars(64);
    this->updateButton.Load(buttonFolder, "PULUpdate", "Update", 1, 0, false);
    this->updateButton.buttonId = 7;
    this->updateButton.SetOnClickHandler(this->onUpdateClickHandler, 0);

    wchar_t ownName[Client::nameMax + 1];
    const bool isKnown = Client::GetOwnName(ownName);
    Text::Info info;
    info.strings[1] = ownName;
    if(isKnown) this->updateButton.SetMessage(BMG_UPDATE_BUTTON, &info);
    this->updateButton.isHidden = !isKnown; //nothing to compare with the newest beta: a pack without its Version.txt
    this->updateButton.manipulator.inaccessible = !isKnown;
    this->controlManipulatorManager.distanceFunc = &ExpLicenseSelect::CalcDistance;
}

//The page's own rule (no wrapping), but up and down between the two corner buttons the cursor stops at the licenses, which aren't in line with them
int ExpLicenseSelect::CalcDistance(const ControlManipulator& subject, const ControlManipulator& other, Directions direction) {
    const ExpLicenseSelect* page = ExpSection::GetSection()->Get<ExpLicenseSelect>();
    const ControlManipulator* settings = &page->optionsButton.manipulator;
    const ControlManipulator* update = &page->updateButton.manipulator;
    if((&subject == settings && &other == update) || (&subject == update && &other == settings)) return -1;
    return subject.CalcDistanceNoWrapping(other, direction);
}

void ExpLicenseSelect::OnUpdateClick(PushButton& button, u32 hudSlotId) {
    if(this->currentState != STATE_ACTIVE || this->updateState) return;
    UpdatePage::OpenCheck(*this);
}

}//namespace Update
}//namespace Pulsar
