#include <core/System/SystemManager.hpp>
#include <core/rvl/DWC/DWCAccount.hpp>
#include <core/rvl/RFL/RFL.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/nw4r/lyt/Picture.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <Settings/Settings.hpp>
#include <UI/UI.hpp>
#include <Update/UpdateClient.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/Changelog.hpp>
#include <Update/UpdatePage.hpp>
#include <Update/LicensePage.hpp>

namespace Pulsar {
namespace Update {

using namespace UI;

kmWrite32(0x805eac34, 0x60000000); //Pages::LicenseSelect::OnInit makes room for its 7 controls: ExpLicenseSelect does it, for more

enum ControlIds { //the page's controls by their place, and the buttons by their id
    CONTROL_TITLE,
    CONTROL_LICENSE0, //to 4: OnLicenseButtonClick goes by them
    CONTROL_SETTINGS = 5,
    CONTROL_BACK,
    CONTROL_UPDATE,
    CONTROL_CHANGELOG,
    CONTROL_TRACKS,
    CONTROL_COUNT
};
static const u32 licenseCount = 4;
static const u32 textMax = 32; //letters in the longest of the page's own texts, with the end

ExpLicenseSelect::ExpLicenseSelect() : hasColumns(false), hasTrophies(false) {
    this->onUpdateClickHandler.subject = this;
    this->onUpdateClickHandler.ptmf = &ExpLicenseSelect::OnUpdateClick;
    this->onChangelogClickHandler.subject = this;
    this->onChangelogClickHandler.ptmf = &ExpLicenseSelect::OnChangelogClick;
    this->onTracksClickHandler.subject = this;
    this->onTracksClickHandler.ptmf = &ExpLicenseSelect::OnTracksClick;
}

static bool HasUIFile(const char* path) { return ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, path) != nullptr; }

//Letters of the font as the game's texts have them; to has room for max of them with the end
static void Widen(wchar_t* to, const char* from, u32 max) {
    u32 i = 0;
    for(; i + 1 < max && from[i] != '\0'; ++i) to[i] = static_cast<u8>(from[i]);
    to[i] = 0;
}

static void SetPlainText(LayoutUIControl& control, const char* pane, const char* text) {
    wchar_t letters[textMax];
    Widen(letters, text, textMax);
    Text::Info info;
    info.strings[0] = letters;
    control.SetTextBoxMessage(pane, BMG_TEXT, &info);
}

//---------------- two columns (since Beta 169) ----------------

static const char licenseLayout[] = "PULLicense";
static const char licenseLayout43[] = "PULLicense43";
static const char buttonLayout[] = "PULLicenseBtn";
static const char buttonLayout43[] = "PULLicenseBtn43";
static const char licenseFile[] = "button/ctrl/PULLicense.brctr";
static const char* const buttonPictures[] = { "tt_license_btn_0.tpl", "tt_license_btn_1.tpl", "tt_license_btn_2.tpl", "tt_license_btn_3.tpl" }; //from the top
static const float textAloneY = 0.0f; //a button's text, and where it is with a smaller line under it
static const float textOverY = 9.0f;
static const float noCodeY = 5.0f; //a license without a friend code: its name and numbers come so much nearer to each other

static void SetPaneY(LayoutUIControl& control, const char* name, float y) {
    nw4r::lyt::Pane* pane = control.layout.GetPaneByName(name);
    if(pane != nullptr) pane->trans.y = y;
}

void ExpLicenseSelect::FillLicense(u32 idx) {
    LicenseButton& button = this->licenseButtons[idx];
    RKSYS::Mgr* rksys = RKSYS::Mgr::sInstance;
    const RKSYS::RKPD& saved = rksys->rawRKSYS->core.licenses[idx];
    const bool isUsed = saved.magic == 'RKPD';
    button.SetPaneVisibility("player_null", isUsed);
    button.SetPaneVisibility("new", !isUsed);
    if(!isUsed) {
        this->miiGroup.DeleteMii(idx);
        button.SetTextBoxMessage("new", BMG_LICENSE_NEW);
        return;
    }
    RKSYS::LicenseMgr& license = rksys->licenses[idx];
    this->miiGroup.LoadStoreMii(idx, &license.createID);
    button.SetMiiPane("mii", this->miiGroup, idx, 0);
    Text::Info info;
    info.miis[0] = this->miiGroup.GetMii(idx);
    info.strings[0] = license.miiName; //what the save remembers of a Mii that isn't on this console any more
    button.SetTextBoxMessage("player", info.miis[0] != nullptr ? BMG_MII_NAME : BMG_TEXT, &info);

    const u64 friendCode = DWC::CreateFriendKey(&saved.dwcUserData); //0 for a license that never went online
    if(friendCode != 0) {
        info.intToPass[0] = static_cast<u32>(friendCode / 100000000);
        info.intToPass[1] = static_cast<u32>(friendCode / 10000 % 10000);
        info.intToPass[2] = static_cast<u32>(friendCode % 10000);
        button.SetTextBoxMessage("l_number", BMG_FRIEND_CODE, &info);
    }
    else button.ResetTextBoxMessage("l_number");
    SetPaneY(button, "name_move", friendCode != 0 ? 0.0f : -noCodeY); //both are at 0 in the layout, or not there where each text has a field
    SetPaneY(button, "numbers_move", friendCode != 0 ? 0.0f : noCodeY);

    char number[16];
    SetPlainText(button, "vr_label", "VR");
    snprintf(number, sizeof(number), "%d", license.vr.points);
    SetPlainText(button, "vr", number);
    SetPlainText(button, "br_label", "BR");
    snprintf(number, sizeof(number), "%d", license.br.points);
    SetPlainText(button, "br", number);
    button.SetPaneVisibility("trophy_icon", false); //AfterControlUpdate, once they are counted
    button.ResetTextBoxMessage("trophy");
}

void ExpLicenseSelect::InitButton(PushButton& button, u32 row, s32 id, const PtmfHolder_2A<Page, void, PushButton&, u32>& handler, u32 bmgId, const char* label, const wchar_t* under) {
    char variant[16];
    snprintf(variant, sizeof(variant), "Button%d", row);
    this->AddControl(id, button, 0);
    button.Load(buttonFolder, SystemManager::sInstance->isWideScreen == 1 ? buttonLayout : buttonLayout43, variant, 1, 0, false);
    button.buttonId = id;
    button.SetOnClickHandler(handler, 0);
    if(label != nullptr) SetPlainText(button, "text", label);
    else button.SetTextBoxMessage("text", bmgId);
    if(under != nullptr) {
        Text::Info info;
        info.strings[0] = const_cast<wchar_t*>(under);
        button.SetTextBoxMessage("sub", BMG_TEXT, &info);
    }
    SetPaneY(button, "text", under != nullptr ? textOverY : textAloneY);
    ChangeImage(button, "icon", buttonPictures[row]);
}

void ExpLicenseSelect::InitColumns() {
    this->miiGroup.Init(licenseCount, 1, nullptr);
    this->controlManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlManipulatorManager);
    this->controlManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    this->controlManipulatorManager.distanceFunc = &ExpLicenseSelect::CalcDistanceInColumns;

    wchar_t ownName[Client::nameMax + 1];
    const bool isKnown = Client::GetOwnName(ownName);
    const bool hasChangelog = Changelog::IsAvailable();
    this->InitControlGroup(CONTROL_COUNT);
    this->AddControl(CONTROL_TITLE, this->titleText, 0);
    this->titleText.Load(false);
    this->titleText.SetMessage(BMG_LICENSE_TITLE);
    {
        TextBoxChars chars(textMax);
        const wchar_t* const noText = nullptr;
        const char* layout = SystemManager::sInstance->isWideScreen == 1 ? licenseLayout : licenseLayout43;
        for(u32 i = 0; i < licenseCount; ++i) {
            LicenseButton& button = this->licenseButtons[i];
            char variant[16];
            snprintf(variant, sizeof(variant), "License%d", i);
            this->AddControl(CONTROL_LICENSE0 + i, button, 0);
            button.Load(buttonFolder, layout, variant, 1, 0, false);
            button.buttonId = CONTROL_LICENSE0 + i;
            button.SetOnClickHandler(this->onLicenseButtonClickHandler, 0);
            this->FillLicense(i);
        }
        this->InitButton(this->optionsButton, 0, CONTROL_SETTINGS, this->onOptionsButtonClickHandler, BMG_LICENSE_SETTINGS, nullptr, nullptr);
        this->InitButton(this->changelogButton, 1, CONTROL_CHANGELOG, this->onChangelogClickHandler, BMG_UPDATE_CHANGELOG, nullptr, nullptr);
        this->InitButton(this->updateButton, 2, CONTROL_UPDATE, this->onUpdateClickHandler, 0, "Check for Updates", isKnown ? ownName : noText);
        char tracks[textMax];
        wchar_t lastTracks[textMax];
        const u32 trackRevision = Storage::GetTrackRevision();
        snprintf(tracks, sizeof(tracks), "Track Update %d", trackRevision);
        Widen(lastTracks, tracks, textMax);
        this->InitButton(this->tracksButton, 3, CONTROL_TRACKS, this->onTracksClickHandler, 0, "Track Updates", trackRevision != 0 ? lastTracks : noText);
    }
    PushButton* const updating[3] = { &this->changelogButton, &this->updateButton, &this->tracksButton }; //nothing to show, or to compare with the newest beta: a pack without its texts
    for(u32 i = 0; i < 3; ++i) {
        const bool isShown = i == 1 ? isKnown : hasChangelog;
        updating[i]->isHidden = !isShown;
        updating[i]->manipulator.inaccessible = !isShown;
        updating[i]->SetPlayerBitfield(isShown ? 1 : 0); //the pointer only skips a button no player may use
    }
    this->AddControl(CONTROL_BACK, this->backButton, 0);
    this->backButton.Load(buttonFolder, "Back", "ButtonBack", 1, 0, true);
    this->backButton.buttonId = CONTROL_BACK;
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);

    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const u32 lastLicense = sectionMgr->sectionParams->licenseNum;
    if(sectionMgr->curSection->sectionId == SECTION_MAIN_MENU_FROM_LICENSE) this->optionsButton.SelectInitial(0);
    else this->licenseButtons[lastLicense < licenseCount ? lastLicense : 0].SelectInitial(0);
}

//The trophies are read at the start of the game, beside everything else: their number comes once it is known. The pack counts them for all licenses together
void ExpLicenseSelect::AfterControlUpdate() {
    if(!this->hasColumns || this->hasTrophies || !Settings::Mgr::Get().HasCountedTrophies()) return;
    this->hasTrophies = true;
    const Settings::Mgr& settings = Settings::Mgr::Get();
    u32 count = 0, total = 0;
    for(u32 mode = 0; mode < 4; ++mode) {
        count += settings.GetTrophyCount(static_cast<TTMode>(mode));
        total += settings.GetTotalTrophyCount(static_cast<TTMode>(mode));
    }
    if(total == 0) return;
    char number[16];
    snprintf(number, sizeof(number), "%d/%d", count, total);
    for(u32 i = 0; i < licenseCount; ++i) {
        this->licenseButtons[i].SetPaneVisibility("trophy_icon", true); //an empty one shows none of its parts
        SetPlainText(this->licenseButtons[i], "trophy", number);
    }
}

static const s32 columnRight = 0x10; //a place: the row from the top, with this for the right column
static const s32 rowDistance = 16; //the game takes controls whose distances differ by less than 3 for equally near, and of those the highest one

s32 ExpLicenseSelect::GetPlace(const ControlManipulator& manipulator) const {
    for(u32 i = 0; i < licenseCount; ++i) if(&manipulator == &this->licenseButtons[i].manipulator) return i;
    if(&manipulator == &this->optionsButton.manipulator) return columnRight;
    if(&manipulator == &this->changelogButton.manipulator) return columnRight + 1;
    if(&manipulator == &this->updateButton.manipulator) return columnRight + 2;
    if(&manipulator == &this->tracksButton.manipulator) return columnRight + 3;
    return licenseCount; //Back, under the licenses. The D-pad never goes there, as on the game's own page, but the pointer can be on it when the D-pad is pressed
}

//Up and down stay in a column, left and right go to the nearest row of the other one. -1: not in that direction
int ExpLicenseSelect::CalcDistanceInColumns(const ControlManipulator& subject, const ControlManipulator& other, Directions direction) {
    const ExpLicenseSelect* page = ExpSection::GetSection()->Get<ExpLicenseSelect>();
    const s32 from = page->GetPlace(subject), to = page->GetPlace(other);
    const bool isSame = (from & columnRight) == (to & columnRight);
    const s32 down = (to & 0xF) - (from & 0xF);
    const bool isDown = (direction & DIRECTION_DOWN) != 0;
    if(isDown || (direction & DIRECTION_UP) != 0) { //also with left or right in it: a stick in its corner, two keys at once
        const s32 rows = isDown ? down : -down;
        return isSame && rows > 0 ? rows * rowDistance : -1;
    }
    if(isSame || (direction == DIRECTION_RIGHT) != ((to & columnRight) != 0)) return -1;
    return (1 + (down < 0 ? -down : down)) * rowDistance;
}

//---------------- the page as it was before ----------------

static const char changelogPicture[] = "tt_open_icon_change_000.tpl";
//The bottom bar has room between Back and Check for Updates, in 4:3 just enough with smaller letters; above that one are the licenses
static const float changelogX43 = -5.0f;
static const float changelogX169 = 36.0f;

void ExpLicenseSelect::OnInit() {
    this->hasTrophies = false;
    this->hasColumns = HasUIFile(licenseFile); //not with a Title.szs of the player's own (My Stuff): what the pack adds to that one leaves these files out
    if(this->hasColumns) {
        this->InitColumns();
        return;
    }
    //every start of the game comes by here: without the button's files (a new CodeR.pul alone in an older pack) the page stays as it was
    const bool hasFiles = HasUIFile("button/ctrl/PULUpdate.brctr");
    const bool hasChangelog = hasFiles && HasUIFile("button/timg/tt_open_icon_change_000.tpl") && Changelog::IsAvailable();
    this->InitControlGroup(7 + (hasFiles ? 1 : 0) + (hasChangelog ? 1 : 0));
    LicenseSelect::OnInit();
    if(!hasFiles) return;
    this->AddControl(CONTROL_UPDATE, this->updateButton, 0);
    TextBoxChars chars(64);
    this->updateButton.Load(buttonFolder, "PULUpdate", "Update", 1, 0, false);
    this->updateButton.buttonId = CONTROL_UPDATE;
    this->updateButton.SetOnClickHandler(this->onUpdateClickHandler, 0);

    wchar_t ownName[Client::nameMax + 32];
    const bool isKnown = Client::GetOwnName(ownName);
    Text::Info info;
    info.strings[1] = ownName;
    const u32 trackRevision = Storage::GetTrackRevision();
    if(isKnown && trackRevision != 0) { //"Beta 159, Track Update 3", in smaller letters
        char tracks[textMax];
        snprintf(tracks, sizeof(tracks), ", Track Update %d", trackRevision);
        wchar_t* end = ownName;
        while(*end != 0) ++end;
        Widen(end, tracks, sizeof(tracks));
    }
    if(isKnown) this->updateButton.SetMessage(trackRevision != 0 ? BMG_UPDATE_BUTTON_TRACKS : BMG_UPDATE_BUTTON, &info);
    this->updateButton.isHidden = !isKnown; //nothing to compare with the newest beta: a pack without its Version.txt
    this->updateButton.manipulator.inaccessible = !isKnown;
    this->controlManipulatorManager.distanceFunc = &ExpLicenseSelect::CalcDistance;
    if(!hasChangelog) return;

    PushButton& button = this->changelogButton;
    this->AddControl(CONTROL_CHANGELOG, button, 0);
    button.Load(buttonFolder, "PULUpdate", "Update", 1, 0, false);
    button.buttonId = CONTROL_CHANGELOG;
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
    if(!this->IsLeaving()) UpdatePage::OpenCheck(*this);
}

void ExpLicenseSelect::OnChangelogClick(PushButton& button, u32 hudSlotId) {
    if(!this->IsLeaving()) UpdatePage::OpenChangelog(*this, false);
}

void ExpLicenseSelect::OnTracksClick(PushButton& button, u32 hudSlotId) {
    if(!this->IsLeaving()) UpdatePage::OpenChangelog(*this, true);
}

}//namespace Update
}//namespace Pulsar
