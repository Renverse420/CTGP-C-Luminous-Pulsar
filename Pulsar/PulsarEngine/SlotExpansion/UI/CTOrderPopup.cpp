#include <SlotExpansion/UI/CTOrderPopup.hpp>
#include <SlotExpansion/UI/CupOrganizer.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/CustomLayout.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/UI/Page/Menu/CupSelect.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuText.hpp>

namespace Pulsar {
namespace UI {

//The CT order is still the settings' Menu page radio row 1, which the panel no longer shows (Settings::Params::IsRadioHidden): this
//page uses its value, its button order (Params::GetRadioOption) and its texts (label, option names, descriptions)
static const u32 orderPage = Settings::SETTINGSTYPE_MENU;
static const u32 orderRow = SETTINGMENU_RADIO_LAYOUT;
static const int orderCount = 5;
static const int copyOrderCount = 4; //the orders but Custom, the last one
static const float buttonAreaTop = 140.0f; //between the top and bottom bars
static const float buttonAreaBottom = -146.0f;
static const float buttonHeight = 56.0f; //the game's popup button's
static const float closeBeforeVoteEnd = 1.5f; //seconds: online, the vote timer has to end with the cup select up (BeforeControlUpdate)

static u8 GetCurrentOrder() { return Settings::Mgr::Get().GetSettingValue(static_cast<Settings::Type>(orderPage), orderRow); }

static ExpCupSelect* GetCupSelect() {
    return static_cast<ExpCupSelect*>(SectionMgr::sInstance->curSection->Get<Pages::CupSelect>());
}

static CupOrganizer* GetOrganizer() { //nullptr in the online menus
    return ExpSection::GetSection()->GetPulPage<CupOrganizer>();
}

CTOrderPopup::CTOrderPopup(bool hasMenuObiTop) : purpose(PURPOSE_PICK), isClosing(false), hasObiTop(hasMenuObiTop) {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = 1 + buttonCount + hasMenuObiTop; //the backdrop, the buttons, the top bar; Menu::OnInit adds its own after them
    extraControlNumber = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_RADIO_SETTINGS + orderRow; //"CT Layout"; OnActivate sets it
    nextPageId = PAGE_NONE; //a layer that ends without a next page is taken off, and the page below resumes (Section::UpdateLayers)
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &CTOrderPopup::OnOrderClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &CTOrderPopup::OnOrderSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &CTOrderPopup::OnOrderDeselect;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &CTOrderPopup::OnBackPress;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &CTOrderPopup::OnBackButtonClick;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
}

void CTOrderPopup::OnInit() {
    Menu::OnInit();
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);
    //in front of the backdrop, at the depth the game's popup brctrs give their controls
    LayoutUIControl* bars[4] ={ this->titleText, this->bottomText, &this->backButton, nullptr };
    if(this->hasObiTop) bars[3] = &this->obiTop; //CodeWarrior takes no nullptr in a ?:
    for(int i = 0; i < 4; ++i) {
        if(bars[i] == nullptr) continue;
        bars[i]->positionAndscale[0].position.z = 100.0f;
        bars[i]->CalcPositions();
    }
}

UIControl* CTOrderPopup::CreateControl(u32 id) {
    if(id == 0) {
        this->AddControl(this->controlCount++, this->backdrop, 0);
        this->backdrop.Load("message_window", "BlackBack", "BlackBack"); //as the game's popups (YesNoPopUp): it darkens the cups
        //drawn first on this page: ControlGroup::Draw sorts a page's controls by drawPriority, lowest first (0 by default), and the
        //bottom bar puts itself at -10 every frame (CtrlMenuInstructionText::SetPositionAnim), so it and the title, whose order the sort
        //doesn't keep, were drawn under the backdrop
        this->backdrop.drawPriority = -1000.0f;
        return &this->backdrop;
    }
    if(id <= buttonCount) {
        TextBoxChars chars(32); //the layouts' names, not the usual 147 characters a text box (UI.hpp)
        PushButton& button = this->buttons[id - 1];
        this->AddControl(this->controlCount++, button, 0);
        button.Load("message_window", "YesNoButton", "Option0Popup", this->activePlayerBitfield, 0, false); //OnActivate places it
        button.buttonId = id - 1;
        button.SetOnClickHandler(this->onButtonClickHandler, 0);
        button.SetOnSelectHandler(this->onButtonSelectHandler);
        button.SetOnDeselectHandler(this->onButtonDeselectHandler);
        return &button;
    }
    if(id == buttonCount + 1) { //only counted when the section has the menus' top bar (hasObiTop), so its archive has the brctr
        this->AddControl(this->controlCount++, this->obiTop, 0);
        ControlLoader loader(&this->obiTop);
        loader.Load("bg", "MenuObiTop", "MenuObiTop", nullptr); //as TopMenuOverlay (page 0x5e) loads it, over the overlay's own
        this->obiTop.drawPriority = -50.0f; //after the backdrop (-1000), under the bottom bar (-10) and the title (-1, Menu::OnInit)
        return &this->obiTop;
    }
    return nullptr;
}

void CTOrderPopupObiTop::SetPositionAnim(PositionAndScale& positionAndScale, float curFrame) {
    float fade = curFrame < 0.0f ? -curFrame : curFrame;
    if(fade > 1.0f) fade = 1.0f;
    positionAndScale.opacity = static_cast<u8>(255.0f * (1.0f - fade));
    UIControl::SetPositionAnim(positionAndScale, 0.0f); //no slide; makes positionAndscale[3] from [1] and this, its opacity included
}

UIControl* CTOrderPopup::CreateExternalControl(u32 id) {
    return nullptr;
}

void CTOrderPopup::SetButtonHandlers(PushButton& button) {
    button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

//---------------- the buttons, from the top ----------------

u32 CTOrderPopup::GetChoice(int button) const {
    if(this->purpose == PURPOSE_COPY) {
        if(button < copyOrderCount) return Settings::Params::GetRadioOption(orderPage, orderRow, button);
        if(button == copyOrderCount) return CHOICE_CLOSEGAPS;
        return button == copyOrderCount + 1 ? CHOICE_CLEAR : CHOICE_NONE;
    }
    if(button < orderCount) return Settings::Params::GetRadioOption(orderPage, orderRow, button);
    if(button == orderCount) return CHOICE_FIND;
    return GetOrganizer() != nullptr ? CHOICE_EDIT : CHOICE_NONE;
}

u32 CTOrderPopup::GetNameBmg(u32 choice) {
    switch(choice) {
        case CHOICE_FIND: return BMG_FINDER_OPEN;
        case CHOICE_EDIT: return BMG_ORGANIZER_EDIT;
        case CHOICE_CLOSEGAPS: return BMG_ORGANIZER_CLOSEGAPS;
        case CHOICE_CLEAR: return BMG_ORGANIZER_CLEAR;
        default: return BMG_RADIO_SETTINGS + ((orderRow + 1) << 4) + choice;
    }
}

u32 CTOrderPopup::GetDescriptionBmg(u32 choice) const {
    switch(choice) {
        case CHOICE_FIND: return BMG_FINDER_OPEN_BOTTOM;
        case CHOICE_EDIT: return BMG_ORGANIZER_EDIT_BOTTOM;
        case CHOICE_CLOSEGAPS: return BMG_ORGANIZER_CLOSEGAPS_BOTTOM;
        case CHOICE_CLEAR: return BMG_ORGANIZER_CLEAR_BOTTOM;
    }
    if(this->purpose == PURPOSE_COPY) return BMG_ORGANIZER_COPY_BOTTOM;
    if(choice == MENUSETTING_LAYOUT_CUSTOM && CustomLayout::GetTrackCount() == 0) {
        return GetOrganizer() != nullptr ? BMG_ORGANIZER_NONE_BOTTOM : BMG_ORGANIZER_NONE_ONLINE_BOTTOM;
    }
    return BMG_RADIO_SETTINGS + ((orderRow + 1) << 8) + choice;
}

//Spread over the place between the bars, smaller than the game's popup buttons so that they all fit
void CTOrderPopup::PlaceButtons() {
    int shownCount = 0;
    while(shownCount < buttonCount && this->GetChoice(shownCount) != CHOICE_NONE) ++shownCount;
    const float scale = shownCount > orderCount + 1 ? 0.66f : shownCount > orderCount ? 0.75f : 0.87f;
    const float spacing = (buttonAreaTop - buttonAreaBottom - buttonHeight * scale) / static_cast<float>(shownCount - 1);
    for(int i = 0; i < buttonCount; ++i) {
        PushButton& button = this->buttons[i];
        const bool isShown = i < shownCount;
        button.isHidden = !isShown;
        button.manipulator.inaccessible = !isShown;
        button.SetPlayerBitfield(isShown ? this->activePlayerBitfield : 0); //the pointer only skips a button no player may use
        if(!isShown) continue;
        button.SetMessage(GetNameBmg(this->GetChoice(i)));
        PositionAndScale& place = button.positionAndscale[0];
        place.position.y = buttonAreaTop - buttonHeight * scale / 2.0f - spacing * static_cast<float>(i);
        place.scale.x = scale;
        place.scale.z = scale;
        button.CalcPositions();
    }
}

void CTOrderPopup::SetUp(bool isUp) {
    ExpCupSelect* cupSelect = GetCupSelect();
    CupOrganizer* organizer = GetOrganizer();
    if(this->purpose == PURPOSE_COPY) {
        if(organizer != nullptr) organizer->SetPopupUp(isUp);
    }
    else if(cupSelect != nullptr) cupSelect->SetCTOrderPopupUp(isUp);
}

void CTOrderPopup::OnActivate() {
    this->isClosing = false;
    this->nextPageId = PAGE_NONE;
    this->prevPageId = PAGE_NONE;
    this->titleBmg = this->purpose == PURPOSE_COPY ? BMG_ORGANIZER_COPY_TITLE : BMG_RADIO_SETTINGS + orderRow;
    this->PlaceButtons();
    this->SetUp(true);
    if(this->hasObiTop) { //only while the overlay shows its own
        const Page* overlay = SectionMgr::sInstance->curSection->pages[PAGE_TOP_MENU_OVERLAY];
        this->obiTop.isHidden = overlay == nullptr || overlay->currentState != STATE_ACTIVE;
    }
    //Menu::OnActivate calls OnControlsInitialized when the page opens, which puts the cursor on the back button (a page without extern
    //controls: SelectExternObject(-100)), so the cursor is set after it
    MenuInteractable::OnActivate();
    this->buttons[0].SelectInitial(0); //the cursor starts on the top one
    this->bottomText->SetMessage(this->GetDescriptionBmg(this->GetChoice(0)));
}

void CTOrderPopup::OnDeactivate() {
    this->SetUp(false);
    MenuInteractable::OnDeactivate();
}

//Online the cup select below handles the vote timer's end, which can't happen under this page: it closes a little before
void CTOrderPopup::BeforeControlUpdate() {
    const Pages::SELECTStageMgr* selectStageMgr = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    if(selectStageMgr != nullptr && this->currentState == STATE_ACTIVE && selectStageMgr->countdown.countdown <= closeBeforeVoteEnd) {
        this->Close(1, 0.0f);
    }
}

int CTOrderPopup::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int CTOrderPopup::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& CTOrderPopup::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

//the description of the button the cursor is on, in the bottom bar (the back button gets these handlers too: Menu::OnInit)
void CTOrderPopup::OnOrderSelect(PushButton& button, u32 hudSlotId) {
    if(&button < &this->buttons[0] || &button >= &this->buttons[buttonCount]) return;
    this->bottomText->SetMessage(this->GetDescriptionBmg(this->GetChoice(button.buttonId)));
}

void CTOrderPopup::OnOrderClick(PushButton& button, u32 hudSlotId) {
    if(this->isClosing || &button < &this->buttons[0] || &button >= &this->buttons[buttonCount]) return;
    const u32 choice = this->GetChoice(button.buttonId);
    if(this->purpose == PURPOSE_COPY) this->ChangeCustomLayout(choice);
    else if(choice == CHOICE_FIND) {
        ExpCupSelect* cupSelect = GetCupSelect();
        if(cupSelect != nullptr) cupSelect->OpenTrackFinder();
    }
    else if(choice == CHOICE_EDIT || (choice == MENUSETTING_LAYOUT_CUSTOM && CustomLayout::GetTrackCount() == 0)) {
        if(GetOrganizer() == nullptr) return; //no cups of the player's own and no way to make them here: the bottom bar says so
        ExpCupSelect* cupSelect = GetCupSelect();
        if(cupSelect != nullptr) cupSelect->OpenCupOrganizer();
    }
    else this->Pick(choice);
    this->Close(0, button.GetAnimationFrameSize());
}

//A new order is saved, and the cups behind show it from its first cup (ExpCupSelect::ShowNewLayout)
void CTOrderPopup::Pick(u32 order) {
    if(order == GetCurrentOrder()) return;
    Settings::Mgr::ChangeSetting(static_cast<Settings::Type>(orderPage), orderRow, order); //runs CupsConfig::SetLayout and saves
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    cupsConfig->lastSelectedCup = PULSARCUPID_FIRSTCT;
    cupsConfig->lastSelectedCupButtonIdx = 0;
    cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(PULSARCUPID_FIRSTCT, 0));
    ExpCupSelect* cupSelect = GetCupSelect();
    if(cupSelect != nullptr) cupSelect->ShowNewLayout();
}

//The player's own cups, which the organizer behind shows at once
void CTOrderPopup::ChangeCustomLayout(u32 choice) {
    if(choice == CHOICE_CLOSEGAPS) CustomLayout::CloseGaps();
    else if(choice == CHOICE_CLEAR) CustomLayout::Clear();
    else {
        const u16* places = nullptr;
        const u32 count = CupsConfig::sInstance->GetLayoutPlaces(choice, places);
        CustomLayout::Copy(places, count);
    }
    CupOrganizer* organizer = GetOrganizer();
    if(organizer != nullptr) organizer->OnLayoutChanged();
}

void CTOrderPopup::OnBackPress(u32 hudSlotId) {
    this->Close(1, 0.0f);
}

void CTOrderPopup::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->Close(1, button.GetAnimationFrameSize());
}

void CTOrderPopup::Close(u32 animDirection, float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    this->nextPageId = PAGE_NONE;
    this->EndStateAnimated(animDirection, delay);
}

}//namespace UI
}//namespace Pulsar
