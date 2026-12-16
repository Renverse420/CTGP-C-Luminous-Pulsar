#include <SlotExpansion/UI/CTOrderPopup.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <SlotExpansion/CupsConfig.hpp>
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
static const float orderButtonY[CTOrderPopup::orderCount] ={ 105.0f, 35.0f, -35.0f, -105.0f }; //70 apart, as the game's popup buttons
static const float closeBeforeVoteEnd = 1.5f; //seconds: online, the vote timer has to end with the cup select up (BeforeControlUpdate)

static u32 GetOrderNameBmg(u8 order) { return BMG_RADIO_SETTINGS + ((orderRow + 1) << 4) + order; }
static u32 GetOrderDescriptionBmg(u8 order) { return BMG_RADIO_SETTINGS + ((orderRow + 1) << 8) + order; }
static u8 GetCurrentOrder() { return Settings::Mgr::Get().GetSettingValue(static_cast<Settings::Type>(orderPage), orderRow); }

static ExpCupSelect* GetCupSelect() {
    return static_cast<ExpCupSelect*>(SectionMgr::sInstance->curSection->Get<Pages::CupSelect>());
}

CTOrderPopup::CTOrderPopup(bool hasMenuObiTop) : isClosing(false), hasObiTop(hasMenuObiTop) {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = 1 + orderCount + hasMenuObiTop; //the backdrop, the orders, the top bar; Menu::OnInit adds its own after them
    extraControlNumber = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_RADIO_SETTINGS + orderRow; //"CT Layout"
    nextPageId = PAGE_NONE; //a layer that ends without a next page is taken off, and the cup select below resumes (Section::UpdateLayers)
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
    if(id <= orderCount) {
        PushButton& button = this->orders[id - 1];
        this->AddControl(this->controlCount++, button, 0);
        button.Load("message_window", "YesNoButton", "Option0Popup", this->activePlayerBitfield, 0, false);
        button.buttonId = id - 1;
        button.SetOnClickHandler(this->onButtonClickHandler, 0);
        button.SetOnSelectHandler(this->onButtonSelectHandler);
        button.SetOnDeselectHandler(this->onButtonDeselectHandler);
        button.positionAndscale[0].position.y = orderButtonY[id - 1];
        button.CalcPositions();
        return &button;
    }
    if(id == orderCount + 1) { //only counted when the section has the menus' top bar (hasObiTop), so its archive has the brctr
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

void CTOrderPopup::OnActivate() {
    this->isClosing = false;
    this->nextPageId = PAGE_NONE;
    this->prevPageId = PAGE_NONE;
    for(int i = 0; i < orderCount; ++i) {
        this->orders[i].SetMessage(GetOrderNameBmg(Settings::Params::GetRadioOption(orderPage, orderRow, i)));
    }
    ExpCupSelect* cupSelect = GetCupSelect();
    if(cupSelect != nullptr) cupSelect->SetCTOrderPopupUp(true);
    if(this->hasObiTop) { //only while the overlay shows its own
        const Page* overlay = SectionMgr::sInstance->curSection->pages[PAGE_TOP_MENU_OVERLAY];
        this->obiTop.isHidden = overlay == nullptr || overlay->currentState != STATE_ACTIVE;
    }
    //Menu::OnActivate calls OnControlsInitialized when the page opens, which puts the cursor on the back button (a page without extern
    //controls: SelectExternObject(-100)), so the cursor is set after it
    MenuInteractable::OnActivate();
    this->orders[0].SelectInitial(0); //the cursor starts on the top order
    this->bottomText->SetMessage(GetOrderDescriptionBmg(Settings::Params::GetRadioOption(orderPage, orderRow, 0)));
}

void CTOrderPopup::OnDeactivate() {
    ExpCupSelect* cupSelect = GetCupSelect();
    if(cupSelect != nullptr) cupSelect->SetCTOrderPopupUp(false);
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

//the description of the order the cursor is on, in the bottom bar (the back button gets these handlers too: Menu::OnInit)
void CTOrderPopup::OnOrderSelect(PushButton& button, u32 hudSlotId) {
    if(&button < &this->orders[0] || &button >= &this->orders[orderCount]) return;
    this->bottomText->SetMessage(GetOrderDescriptionBmg(Settings::Params::GetRadioOption(orderPage, orderRow, button.buttonId)));
}

//A new order is saved, and the cups behind show it from its first cup (ExpCupSelect::ShowNewLayout)
void CTOrderPopup::OnOrderClick(PushButton& button, u32 hudSlotId) {
    if(this->isClosing || &button < &this->orders[0] || &button >= &this->orders[orderCount]) return;
    const u8 order = Settings::Params::GetRadioOption(orderPage, orderRow, button.buttonId);
    if(order != GetCurrentOrder()) {
        Settings::Mgr::ChangeSetting(static_cast<Settings::Type>(orderPage), orderRow, order); //runs CupsConfig::SetLayout and saves
        CupsConfig* cupsConfig = CupsConfig::sInstance;
        cupsConfig->lastSelectedCup = PULSARCUPID_FIRSTCT;
        cupsConfig->lastSelectedCupButtonIdx = 0;
        cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(PULSARCUPID_FIRSTCT, 0));
        ExpCupSelect* cupSelect = GetCupSelect();
        if(cupSelect != nullptr) cupSelect->ShowNewLayout();
    }
    this->Close(0, button.GetAnimationFrameSize());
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
