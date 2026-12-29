#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <UI/UI.hpp>
#include <Update/UpdateClient.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/Changelog.hpp>
#include <Update/UpdatePage.hpp>
#include <Update/LicensePage.hpp>

namespace Pulsar {
namespace Update {

using namespace UI;

kmWrite32(0x805eac34, 0x60000000); //Pages::LicenseSelect::OnInit makes room for its 7 controls: ExpLicenseSelect does it, for one more

ExpLicenseSelect::ExpLicenseSelect() {
    this->onUpdateClickHandler.subject = this;
    this->onUpdateClickHandler.ptmf = &ExpLicenseSelect::OnUpdateClick;
    this->onChangelogClickHandler.subject = this;
    this->onChangelogClickHandler.ptmf = &ExpLicenseSelect::OnChangelogClick;
}

static const char changelogPicture[] = "tt_open_icon_change_000.tpl";
//The bottom bar has room between Back and Check for Updates, in 4:3 just enough with smaller letters; above that one are the licenses
static const float changelogX43 = -5.0f;
static const float changelogX169 = 36.0f;

void ExpLicenseSelect::OnInit() {
    //every start of the game comes by here: without the button's files (a new CodeR.pul alone in an older pack) the page stays as it was
    const bool hasFiles = ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "button/ctrl/PULUpdate.brctr") != nullptr;
    const bool hasChangelog = hasFiles && ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "button/timg/tt_open_icon_change_000.tpl") != nullptr && Changelog::IsAvailable();
    this->InitControlGroup(7 + (hasFiles ? 1 : 0) + (hasChangelog ? 1 : 0));
    LicenseSelect::OnInit();
    if(!hasFiles) return;
    this->AddControl(7, this->updateButton, 0);
    TextBoxChars chars(64);
    this->updateButton.Load(buttonFolder, "PULUpdate", "Update", 1, 0, false);
    this->updateButton.buttonId = 7;
    this->updateButton.SetOnClickHandler(this->onUpdateClickHandler, 0);

    wchar_t ownName[Client::nameMax + 32];
    const bool isKnown = Client::GetOwnName(ownName);
    Text::Info info;
    info.strings[1] = ownName;
    const u32 trackRevision = Storage::GetTrackRevision();
    if(isKnown && trackRevision != 0) { //"Beta 159, Track Update 3", in smaller letters
        char tracks[32];
        snprintf(tracks, sizeof(tracks), ", Track Update %d", trackRevision);
        wchar_t* end = ownName;
        while(*end != 0) ++end;
        for(u32 i = 0; i < sizeof(tracks); ++i) {
            end[i] = static_cast<u8>(tracks[i]);
            if(tracks[i] == '\0') break;
        }
    }
    if(isKnown) this->updateButton.SetMessage(trackRevision != 0 ? BMG_UPDATE_BUTTON_TRACKS : BMG_UPDATE_BUTTON, &info);
    this->updateButton.isHidden = !isKnown; //nothing to compare with the newest beta: a pack without its Version.txt
    this->updateButton.manipulator.inaccessible = !isKnown;
    this->controlManipulatorManager.distanceFunc = &ExpLicenseSelect::CalcDistance;
    if(!hasChangelog) return;

    PushButton& button = this->changelogButton;
    this->AddControl(8, button, 0);
    button.Load(buttonFolder, "PULUpdate", "Update", 1, 0, false);
    button.buttonId = 8;
    button.SetOnClickHandler(this->onChangelogClickHandler, 0);
    const bool isWide = SystemManager::sInstance->isWideScreen == 1;
    button.SetMessage(isWide ? BMG_UPDATE_CHANGELOG : BMG_UPDATE_CHANGELOG_SMALL);
    ChangeImage(button, "icon", changelogPicture);
    button.positionAndscale[0].position.x = isWide ? changelogX169 : changelogX43;
    button.CalcPositions();
}

//The page's own rule (no wrapping), but up and down between the corner buttons the cursor stops at the licenses, which aren't in line with them
int ExpLicenseSelect::CalcDistance(const ControlManipulator& subject, const ControlManipulator& other, Directions direction) {
    const ExpLicenseSelect* page = ExpSection::GetSection()->Get<ExpLicenseSelect>();
    const ControlManipulator* settings = &page->optionsButton.manipulator;
    const ControlManipulator* update = &page->updateButton.manipulator;
    const ControlManipulator* changelog = &page->changelogButton.manipulator;
    if(&subject == settings && (&other == update || &other == changelog)) return -1;
    if(&other == settings && (&subject == update || &subject == changelog)) return -1;
    return subject.CalcDistanceNoWrapping(other, direction);
}

void ExpLicenseSelect::OnUpdateClick(PushButton& button, u32 hudSlotId) {
    if(this->currentState != STATE_ACTIVE || this->updateState) return;
    UpdatePage::OpenCheck(*this);
}

void ExpLicenseSelect::OnChangelogClick(PushButton& button, u32 hudSlotId) {
    if(this->currentState != STATE_ACTIVE || this->updateState) return;
    UpdatePage::OpenChangelog(*this, false);
}

}//namespace Update
}//namespace Pulsar
