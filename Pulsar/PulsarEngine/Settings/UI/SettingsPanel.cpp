#include <Settings/UI/SettingsPanel.hpp>
#include <Settings/Settings.hpp>
#include <Settings/UI/ExpOptionsPage.hpp>
#include <Settings/UI/ExpFroomPage.hpp>
#include <Settings/UI/ExpWFCMainPage.hpp>
#include <Settings/UI/NumberPadPage.hpp>
#include <IO/MyStuff.hpp>
#include <Update/UpdatePage.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>

namespace Pulsar {
namespace UI {

//every voting screen: the worldwide ones (VS and battle, 1 or 2 players) and the friend room ones
//(in the panel's members, a bare id is SettingsPanel::id, the panel's page id, not the section's)
static bool IsVotingSection() {
    const SectionId id = SectionMgr::sInstance->curSection->sectionId;
    return id == SECTION_P1_WIFI_VS_VOTING || id == SECTION_P1_WIFI_BATTLE_VOTING
        || (id >= SECTION_P2_WIFI_VS_VOTING && id <= SECTION_P2_WIFI_FROOM_COIN_VOTING);
}

//the page a voting screen skips: host (with Extended Teams, Online TT and KO), which the room already started with
static bool IsSkippedWhileVoting(u32 sheetIdx) {
    return sheetIdx == Settings::SETTINGSTYPE_HOST;
}

//the page after sheetIdx (direction 1) or before it (-1) in the order the arrows go through them (Settings::Params::pageOrder), wrapping around
static u32 GetSheetAfter(u32 sheetIdx, s32 direction) {
    const u32 count = Settings::Params::shownPageCount;
    u32 pos = 0;
    while(pos < count - 1 && Settings::Params::pageOrder[pos] != sheetIdx) ++pos;
    return Settings::Params::pageOrder[(pos + direction + count) % count];
}

//Characters a row's text boxes get (UI::TextBoxChars): the longest name, option or value is 26 long
static const u32 rowTextChars = 48;

//SETTINGS PANEL
SettingsPanel::SettingsPanel()
{
    this->SetSheet(Settings::Params::pageOrder[0]); //Page 1: the menu page (index 0) is no longer shown
    this->isStartCheck = false;
    this->sheetBeforeStartCheck = this->sheetIdx;
    externControlCount = 3;

    //only create the rows the fullest sheet needs
    u32 radios = 0;
    u32 scrollers = 0;
    for(int i = 0; i < Settings::Params::pageCount; ++i) {
        if(Settings::Params::radioCount[i] > radios) radios = Settings::Params::radioCount[i];
        if(Settings::Params::scrollerCount[i] > scrollers) scrollers = Settings::Params::scrollerCount[i];
    }
    if(radios > Settings::Params::maxRadioCount) radios = Settings::Params::maxRadioCount;
    if(scrollers > Settings::Params::maxScrollerCount) scrollers = Settings::Params::maxScrollerCount;
    radioControlCount = radios;
    scrollerControlCount = scrollers;
    internControlCount = radios + scrollers;
    //and, of a row, only the option buttons its fullest sheet shows (an option button is a control of its own, about 30 KB of the menu's
    //memory): 18 buttons and not 8 rows of 5
    for(u32 row = 0; row < Settings::Params::maxRadioCount; ++row) {
        u32 options = 0;
        for(u32 page = 0; page < Settings::Params::pageCount; ++page) {
            if(row >= Settings::Params::radioCount[page]) continue; //a page without that row
            const u32 buttons = Settings::Params::buttonsPerPagePerRow[page][row];
            if(buttons > options) options = buttons;
        }
        if(options > Settings::Params::maxButtonsPerRow) options = Settings::Params::maxButtonsPerRow;
        if(options < 2) options = 2; //a row hidden on every page: the least a radio row has
        optionButtonCount[row] = options;
    }
    //RadioButtonControl's ctor leaves this unset but its dtor deletes it, so rows that never get loaded need it null (Load sets it for the others)
    for(int i = 0; i < Settings::Params::maxRadioCount; ++i) radioButtonControls[i].optionButtonsArray = nullptr;
    for(int i = 0; i < Settings::Params::maxScrollerCount; ++i) hudOpenFrames[i] = 0;
    hudShownFrames = 0;
    areHUDRowsShown = false;
    groupRowsSheet = -1;
    for(int i = 0; i < Settings::Params::rowGroupCount; ++i) groupOpenFrames[i] = 0;
    hasBackButton = false;
    nextPageId = static_cast<PageId>(id);
    //titleBmg = BMG_SETTINGS_TITLE;
    activePlayerBitfield = 1;
    movieStartFrame = -1;
    extraControlNumber = 0;
    isLocked = false;
    controlCount = 0;
    nextSection = SECTION_NONE;
    controlSources = 2;

    SectionId id = SectionMgr::sInstance->curSection->sectionId;
    if(id == SECTION_OPTIONS) prevPageId = PAGE_OPTIONS;
    else if((id == SECTION_P1_WIFI) || (id == SECTION_P1_WIFI_FROM_FROOM_RACE) || (id == SECTION_P1_WIFI_FROM_FIND_FRIEND)
        || (id == SECTION_P2_WIFI) || (id == SECTION_P2_WIFI_FROM_FROOM_RACE)) prevPageId = PAGE_WFC_MAIN;
    else if(id >= SECTION_LICENSE_SETTINGS_MENU && id <= SECTION_SINGLE_P_LIST_RACE_GHOST) prevPageId = PAGE_SINGLE_PLAYER_MENU;

    onMessageBoxClickHandler.ptmf = &Menu::ChangeToPrevSection;

    onRadioButtonClickHandler.subject = this;
    onRadioButtonClickHandler.ptmf = &SettingsPanel::OnRadioButtonClick;
    onRadioButtonChangeHandler.subject = this;
    onRadioButtonChangeHandler.ptmf = &SettingsPanel::OnRadioButtonChange;

    onUpDownClickHandler.subject = this;
    onUpDownClickHandler.ptmf = &SettingsPanel::OnUpDownClick;
    onUpDownSelectHandler.subject = this;
    onUpDownSelectHandler.ptmf = &SettingsPanel::OnUpDownSelect;

    onTextChangeHandler.subject = this;
    onTextChangeHandler.ptmf = &SettingsPanel::OnTextChange;
    onScrollerPressHandler.subject = this;
    onScrollerPressHandler.ptmf = &SettingsPanel::OnScrollerPress;
    onNumberPickHandler.subject = this;
    onNumberPickHandler.ptmf = &SettingsPanel::OnNumberPick;
    numberPadScroller = -1;

    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &SettingsPanel::OnExternalButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &Pages::VSSettings::OnButtonDeselect;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &SettingsPanel::OnBackPress;
    onStartPressHandler.subject = this;
    onStartPressHandler.ptmf = &MenuInteractable::HandleStartPress;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &SettingsPanel::OnSaveButtonClick;
    onRightButtonClickHandler.subject = this;
    onRightButtonClickHandler.ptmf = &SettingsPanel::OnRightButtonClick;
    onLeftButtonClickHandler.subject = this;
    onLeftButtonClickHandler.ptmf = &SettingsPanel::OnLeftButtonClick;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(START_PRESS, onStartPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, onBackPressHandler, false, false);
};

SettingsPanel::~SettingsPanel() {
    Settings::Mgr* mgr = Settings::Mgr::sInstance;
    mgr->SetLastSelectedCup(CupsConfig::sInstance->lastSelectedCup);
    mgr->RequestSave();
    //delete[] radioButtonControls;
    //delete[] upDownControls;
    //delete[] textUpDown;
}

void SettingsPanel::OnInit() {
    //radioButtonControls = new RadioButtonControl[this->radioCount];
    //upDownControls = new UpDownControl[this->scrollersCount];
    //textUpDown = new TextUpDownValueControl[this->scrollersCount];

    const Settings::Mgr& settings = Settings::Mgr::Get();
    for(int i = 0; i < Settings::Params::pageCount; ++i) {
        const Settings::Type type = static_cast<Settings::Type>(i);
        //a saved value none of a row's buttons shows now goes to its first button's option (a row that lost options)
        for(int radioIdx = 0; radioIdx < Settings::Params::radioCount[i]; ++radioIdx) {
            this->radioSettings[i][radioIdx] = Settings::Params::GetValidRadioValue(i, radioIdx, settings.GetSettingValue(type, radioIdx));
        }
        for(int scrollerIdx = 0; scrollerIdx < Settings::Params::scrollerCount[i]; ++scrollerIdx) {
            u8 value = settings.GetSettingValue(type, scrollerIdx + Settings::Params::maxRadioCount);
            if(value >= Settings::Params::optionsPerPagePerScroller[i][scrollerIdx]) value = 0;
            this->scrollerSettings[i][scrollerIdx] = value;
        }
    }
    MenuInteractable::OnInit();
    this->SetTransitionSound(0, 0);
};

UIControl* SettingsPanel::CreateExternalControl(u32 id) {
    const char* variant = "SAVE";
    if(id == 1) variant = "RIGHT";
    else if(id == 2) variant = "LEFT";
    PushButton* button = new(PushButton);
    this->AddControl(this->controlCount++, *button, 0);
    TextBoxChars chars(rowTextChars); //"Save", "Start", "Page 3" with an arrow
    button->Load(UI::buttonFolder, "Settings", variant, this->activePlayerBitfield, 0, false);
    return button;
};

static const u32 rowPlayerBitfield = 1; //players that may use a shown row (a hidden one gets none, see ShowRow)

//The game's pointer check doesn't skip hidden or inaccessible rows, and a hidden row stays where it was last drawn: radio row 4 sits where
//scroller 1 goes, so on pages without it, it took the cursor off scroller 1's left arrow. The check does skip rows no player may use,
//and a row's Init, which runs after OnActivate, lets the players of its localPlayerBitfield use it
template<class Row>
static void SetRowUsable(Row& row, bool isUsable) {
    row.manipulator.inaccessible = !isUsable;
    row.localPlayerBitfield = isUsable ? rowPlayerBitfield : 0;
}

template<class Row>
static void ShowRow(Row& row, bool isShown) {
    row.isHidden = !isShown;
    SetRowUsable<Row>(row, isShown); //CodeWarrior only finds it with <Row>
}

//the same while the page is up, after the rows' Init: what ControlManipulator::SetEnabledHudSlots does, the players the pointer check takes
template<class Row>
static void SetRowUsableNow(Row& row, bool isUsable) {
    SetRowUsable<Row>(row, isUsable);
    row.manipulator.enabledHudSlotsBitfield = row.localPlayerBitfield;
}

UIControl* SettingsPanel::CreateControl(u32 id) {
    //A row's texts are a setting's name, an option's or a value's: the longest is 26 characters ("Player and Position Sounds"). A radio
    //row has about 30 text boxes and a scroller row 12: at the usual 147 characters the panel took 2.3 MB of the online menu's memory
    TextBoxChars chars(rowTextChars);
    if(id < this->radioControlCount) {
        RadioButtonControl& radioButtonControl = this->radioButtonControls[id];
        this->AddControl(this->controlCount++, radioButtonControl, 0);

        const u32 options = this->optionButtonCount[id];
        char variant[12];
        char optionVariantNames[Settings::Params::maxButtonsPerRow][12];
        const char* optionVariants[Settings::Params::maxButtonsPerRow + 1];
        snprintf(variant, 12, "Row%d", id < 8 ? id : 7); //the brctrs have 8 rows, which only differ in where they are: PlaceRows sees to that
        for(u32 i = 0; i < options; ++i) {
            snprintf(optionVariantNames[i], 12, "%sOption%d", variant, i);
            optionVariants[i] = optionVariantNames[i];
        }
        optionVariants[options] = nullptr;
        radioButtonControl.Load(options, 0, UI::controlFolder, "RadioBase", variant, "RadioOption", optionVariants, rowPlayerBitfield, 0, 0);
        radioButtonControl.SetOnClickHandler(this->onRadioButtonClickHandler);
        radioButtonControl.SetOnChangeHandler(this->onRadioButtonChangeHandler);
        radioButtonControl.id = id;

    }
    else if(id < this->radioControlCount + this->scrollerControlCount) {
        id -= this->radioControlCount;
        UpDownControl& upDownControl = this->upDownControls[id];
        this->AddControl(this->controlCount, upDownControl, 0);
        ++this->controlCount;

        char variant[12];
        snprintf(variant, 12, "UpDown%d", id);

        upDownControl.Load(7, 0, UI::controlFolder, "UpDownBase", variant, "UpDownR", "Right", "UpDownL",
            "Left", &this->textUpDown[id], rowPlayerBitfield, 0, false, true, true);
        upDownControl.SetOnClickHandler(this->onUpDownClickHandler);
        upDownControl.SetOnSelectHandler(this->onUpDownSelectHandler);
        upDownControl.manipulator.SetAction(FORWARD_PRESS, this->onScrollerPressHandler, false); //which calls HandleClick, see OnScrollerPress
        upDownControl.id = id;

        TextUpDownValueControl& valueControl = this->textUpDown[id];
        valueControl.Load(UI::controlFolder, "UpDownValue", "Value", "UpDownText", "Text");
        valueControl.SetOnTextChangeHandler(this->onTextChangeHandler);

    }
    return nullptr;
}

void SettingsPanel::SetButtonHandlers(PushButton& button) {
    PtmfHolder_2A<MenuInteractable, void, PushButton&, u32>* onClickHandler = &this->onButtonClickHandler;
    if(button.buttonId == 1) onClickHandler = &this->onRightButtonClickHandler;
    else if(button.buttonId == 2) onClickHandler = &this->onLeftButtonClickHandler;
    button.SetOnClickHandler(*onClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

void SettingsPanel::OnActivate() {
    if(this->isStartCheck) this->titleBmg = BMG_START_CHECK_TITLE;
    else this->titleBmg = this->bmgOffset + BMG_SETTINGS_TITLE + this->catIdx;
    this->externControls[0]->SelectInitial(0);
    //no need for any offset here as this is the default "save" bottom msg
    this->bottomText->SetMessage(this->isStartCheck ? BMG_START_CHECK_BOTTOM : BMG_SETTINGS_BOTTOM);
    this->externControls[0]->SetMessage(this->isStartCheck ? BMG_START_CHECK_BUTTON : BMG_SETTINGS_SAVE);

    const u32 radioCount = this->GetRadioCount();
    const u32 scrollerCount = this->GetScrollerCount();

    //Game Mode's worldwide starts are Retro WFC's: a Direct Join room's host settings stop at Battle, and show a saved worldwide as Normal
    //(as Mgr::GetHostGameMode reads it), before the rows' groups look at it
    const u32 gameModeScroller = SETTINGHOST_SCROLL_GAMEMODE - Settings::Params::maxRadioCount;
    const bool noWorldwide = this->sheetIdx == Settings::SETTINGSTYPE_HOST && DirectJoin::Mgr::IsActive();
    if(noWorldwide && this->scrollerSettings[this->sheetIdx][gameModeScroller] >= HOSTGAMEMODE_WORLDWIDE) {
        this->scrollerSettings[this->sheetIdx][gameModeScroller] = HOSTGAMEMODE_NORMAL;
    }

    this->externControls[1]->SetMessage(BMG_SETTINGS_PAGE + this->GetNextBMGOffset(1));
    this->externControls[2]->SetMessage(BMG_SETTINGS_PAGE + this->GetNextBMGOffset(-1));
    for(int i = 0; i < this->radioControlCount; ++i) {
        RadioButtonControl& radio = this->radioButtonControls[i];
        ShowRow(radio, this->IsRadioShown(i));

        if(this->IsRadioOnPage(i)) { //a closed KO row too, for when it opens
            const u32 made = this->optionButtonCount[radio.id]; //the row's option buttons that exist
            u32 shown = Settings::Params::buttonsPerPagePerRow[this->sheetIdx][radio.id];
            if(shown > made) shown = made;
            radio.buttonsCount = shown;
            radio.manipulator.childrenBoundingBoxCount = radio.buttonsCount; //or the pointer check also finds the hidden option buttons
            //a button can show an option with another value than its index (Settings::Params::GetRadioOption)
            const u8 button = Settings::Params::GetRadioButton(this->sheetIdx, radio.id, this->radioSettings[this->sheetIdx][radio.id]);
            radio.chosenButtonId = button;
            radio.selectedButtonId = button;
            u32 bmgCategory = this->bmgOffset + BMG_RADIO_SETTINGS + (this->catIdx << 12);
            radio.SetMessage(radio.id + bmgCategory);

            for(u32 j = 0; j < made; ++j) {
                bool isHidden = false;
                if(j >= shown) isHidden = true;
                radio.optionButtonsArray[j].isHidden = isHidden;
                if(!isHidden) radio.optionButtonsArray[j].SetMessage(GetRadioOptionBmg(radio.id, Settings::Params::GetRadioOption(this->sheetIdx, radio.id, j)) + bmgCategory);
            }
        }
    }
    for(int i = 0; i < this->scrollerControlCount; ++i) {
        UpDownControl& scroller = this->upDownControls[i];
        TextUpDownValueControl& valueControl = this->textUpDown[i];
        bool isDisabled = false;
        if(i >= scrollerCount) isDisabled = true;
        scroller.optionsCount = Settings::Params::optionsPerPagePerScroller[this->sheetIdx][i];
        if(noWorldwide && i == gameModeScroller) scroller.optionsCount = HOSTGAMEMODE_WORLDWIDE; //Normal to Battle
        const bool isShown = this->IsScrollerShown(i); //a hidden HUD color row still gets its value, for when it opens
        ShowRow(scroller, isShown);
        valueControl.isHidden = !isShown;
        if(!isDisabled) {
            scroller.curSelectedOption = this->scrollerSettings[this->sheetIdx][i];
            u32 bmgCategory = this->bmgOffset + BMG_SCROLLER_SETTINGS + (this->catIdx << 12);
            scroller.SetMessage(scroller.id + bmgCategory);
            this->SetScrollerText(*valueControl.activeTextValueControl, scroller.id, scroller.curSelectedOption);
        }

    }
    this->PlaceRows();
    MenuInteractable::OnActivate(); //can select Save again (Menu::OnControlsInitialized)
    //the start check shows the host page alone: no arrows to the other pages (hidden and nobody's, as FriendRoom does with its Start button)
    for(int i = 1; i <= 2; ++i) {
        PushButton& arrow = *this->externControls[i];
        arrow.isHidden = this->isStartCheck;
        arrow.manipulator.inaccessible = this->isStartCheck;
        arrow.SetPlayerBitfield(this->isStartCheck ? 0 : this->activePlayerBitfield);
    }
    //back from the number pad: the cursor goes back to the scroller it edited (each control's Init, after OnActivate, shows the selection)
    if(this->numberPadScroller >= 0) {
        UpDownControl& scroller = this->upDownControls[this->numberPadScroller];
        this->controlsManipulatorManager.SetControlManipulator(0, scroller.manipulator, -1);
        this->bottomText->SetMessage(this->GetScrollerBottomBmg(scroller.id, scroller.curSelectedOption));
        this->numberPadScroller = -1;
    }

    for(int i = 0; i < this->scrollerControlCount; ++i) {
        const bool isShown = this->IsScrollerShown(i);
        ShowRow(this->upDownControls[i], isShown);
        this->textUpDown[i].isHidden = !isShown;
    }

    for(int i = 0; i < this->radioControlCount; ++i) {
        RadioButtonControl& radio = this->radioButtonControls[i];
        ShowRow(radio, this->IsRadioShown(i));
    }
}

const ut::detail::RuntimeTypeInfo* SettingsPanel::GetRuntimeTypeInfo() const {
    return Pages::VSSettings::typeInfo;
}

void SettingsPanel::OnExternalButtonSelect(PushButton& button, u32 r5) {
    u32 bmgId = BMG_SETTINGS_BOTTOM; //default "save"
    const u32 id = button.buttonId;

    if(id == 1) bmgId += 1 + this->GetNextBMGOffset(1);
    else if(id == 2)  bmgId += 1 + this->GetNextBMGOffset(-1);
    else if(this->isStartCheck) bmgId = BMG_START_CHECK_BOTTOM;
    this->bottomText->SetMessage(bmgId);
}

int SettingsPanel::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int SettingsPanel::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& SettingsPanel::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

void SettingsPanel::LoadPrevMenuAndSaveSettings(PushButton& button) {
    //My Stuff changed what the game loads only at its start (the sound bank, the fonts): saved first (the task thread does that before it reads for the
    //restart), then the countdown to a new start over the settings. If that can't be, the window says so, and the next B leaves as always
    if(Update::UpdatePage::CanOpenMyStuffRestart()) {
        this->SaveSettings(true);
        if(MyStuff::NeedsRestart()) {
            Update::UpdatePage::OpenMyStuffRestart(*this);
            return;
        }
    }
    this->LoadPrevPage(button);
    const Section* section = SectionMgr::sInstance->curSection;
    /*if(this->prevPageId == PAGE_OPTIONS) section->Get<ExpOptions>()->topSettingsPage = static_cast<PulPageId>(this->pageId);*/
    if(this->prevPageId == PAGE_WFC_MAIN) section->Get<ExpWFCMain>()->topSettingsPage = static_cast<PulPageId>(this->pageId);
    else if(this->prevPageId == PAGE_FRIEND_ROOM) {
        section->Get<ExpFroom>()->topSettingsPage = static_cast<PulPageId>(this->pageId);
        this->nextPageId = PAGE_NONE; //FriendRoom's OnResume is important
    }
    //else if(this->prevPageId == PAGE_SINGLE_PLAYER_MENU) ExpSinglePlayer::topSettingsPage = static_cast<PulPageId>(this->pageId);
    this->SaveSettings(true);
    this->EndStartCheck();
}

void SettingsPanel::BeginStartCheck() {
    if(!this->isStartCheck) this->sheetBeforeStartCheck = this->sheetIdx;
    this->isStartCheck = true;
    this->SetSheet(Settings::SETTINGSTYPE_HOST); //before OnActivate fills the rows
}

void SettingsPanel::CloseStartCheck(bool isStarting) {
    if(!this->isStartCheck || this->prevPageId != PAGE_FRIEND_ROOM) return;
    ExpFroom* froom = SectionMgr::sInstance->curSection->Get<ExpFroom>();
    if(froom != nullptr) froom->EndStartCheck(isStarting);
}

//the rows keep the host page while they leave: AnimateRowGroups only moves the rows of the page PlaceRows laid out (groupRowsSheet)
void SettingsPanel::EndStartCheck() {
    if(!this->isStartCheck) return;
    this->isStartCheck = false;
    this->SetSheet(this->sheetBeforeStartCheck);
}

//On Save Click/Back Press, is called and updates PulsarSettings
void SettingsPanel::SaveSettings(bool writeFile) {
    const ExpSection* section = ExpSection::GetSection();
    Settings::Mgr* settings = Settings::Mgr::sInstance;

    for(int count = 0; count < Settings::Params::pageCount; ++count) {

        const bool isPulsarPage = count < Settings::Params::pulsarPageCount;
        for(int i = 0; i < Settings::Params::radioCount[count]; ++i) {
            if(Settings::Params::IsRadioHidden(count, i)) continue; //changed elsewhere since OnInit read it (the CT order popup)
            const u8 value = this->radioSettings[count][i];
            if(isPulsarPage) settings->SetSettingValue(static_cast<Settings::Type>(count), i, value);
            else settings->SetUserSettingValue(static_cast<Settings::UserType>(count - Settings::Params::pulsarPageCount), i, value);
        }
        for(int i = 0; i < Settings::Params::scrollerCount[count]; ++i) {
            const u8 value = this->scrollerSettings[count][i];
            if(isPulsarPage) settings->SetSettingValue(static_cast<Settings::Type>(count), i + Settings::Params::maxRadioCount, value);
            else settings->SetUserSettingValue(static_cast<Settings::UserType>(count - Settings::Params::pulsarPageCount), i + Settings::Params::maxRadioCount, value);
        }
    }
    settings->Update();
}

void SettingsPanel::OnBackPress(u32 hudSlotId) {
    this->CloseStartCheck(false); //B: back to the room without starting
    PushButton& okButton = *this->externControls[0];
    okButton.SelectFocus();
    this->LoadPrevMenuAndSaveSettings(okButton);
}

void SettingsPanel::OnSaveButtonClick(PushButton& button, u32 hudSlotId) {
    this->CloseStartCheck(true); //the start check's Start
    this->LoadPrevMenuAndSaveSettings(button);
}

void SettingsPanel::OnRightButtonClick(PushButton& button, u32 hudSlotId) {
    this->OnButtonClick(button, 1);
}

void SettingsPanel::OnLeftButtonClick(PushButton& button, u32 hudSlotId) {
    this->OnButtonClick(button, -1);
}

void SettingsPanel::OnButtonClick(PushButton& button, u32 direction) {
    if(this->isStartCheck) return; //its arrows are hidden: the start check stays on the host page
    this->nextPageId = this->pageId;
    this->SetSheet(this->GetNextSheetIdx(direction));

    this->EndStateAnimated(0, button.GetAnimationFrameSize());
    this->SaveSettings(false);
}

//optionId is the button, which can show an option with another value (Settings::Params::GetRadioOption)
void SettingsPanel::OnRadioButtonClick(RadioButtonControl& radioButtonControl, u32 hudSlotId, u32 optionId) {
    const u8 value = Settings::Params::GetRadioOption(this->sheetIdx, radioButtonControl.id, optionId);
    this->radioSettings[this->sheetIdx][radioButtonControl.id] = value;
    //HUD Colors takes effect at once, like the HUD color scrollers (ApplyScrollerValue): the page's own colors go back to the game's or
    //come back while it is picked
    if(this->sheetIdx == Settings::SETTINGSTYPE_HUDCOLOR) {
        Settings::Mgr::sInstance->SetSettingValue(Settings::SETTINGSTYPE_HUDCOLOR, radioButtonControl.id, value);
    }
}

void SettingsPanel::OnRadioButtonChange(RadioButtonControl& radioButtonControl, u32 hudSlotId, u32 optionId) {
    const u32 option = Settings::Params::GetRadioOption(this->sheetIdx, radioButtonControl.id, optionId);
    this->bottomText->SetMessage(this->bmgOffset + BMG_RADIO_SETTINGS + (this->catIdx << 12) + GetRadioBottomBmg(radioButtonControl.id, option));
}

//Rows 0-7 have their options' texts at (row + 1) << 4, right after the names; the descriptions of rows 6-7 follow at 0x90/0xA0, so row 8 has its
//options at 0xB0 and their descriptions at 0xC0
u32 SettingsPanel::GetRadioOptionBmg(u32 rowIdx, u32 optionId) {
    if(rowIdx < 8) return (rowIdx + 1 << 4) + optionId;
    return 0xB0 + optionId;
}

//Rows 0-5 keep (row + 1) << 8; 7 << 8 is where the scrollers start (BMG_SCROLLER_SETTINGS), so rows 6-7 use 0x90/0xA0, and row 8 0xC0
u32 SettingsPanel::GetRadioBottomBmg(u32 rowIdx, u32 optionId) {
    if(rowIdx < 6) return (rowIdx + 1 << 8) + optionId;
    if(rowIdx < 8) return 0x90 + (rowIdx - 6 << 4) + optionId;
    return 0xC0 + optionId;
}

u32 SettingsPanel::GetRadioCount() const {
    const u32 count = Settings::Params::radioCount[this->sheetIdx];
    return count < this->radioControlCount ? count : this->radioControlCount;
}

//on a voting screen only the pages whose scrollers are about the race show them: Menu & Race (the speedometer) and the HUD colors
u32 SettingsPanel::GetScrollerCount() const {
    if(this->sheetIdx != Settings::SETTINGSTYPE_RACE && this->sheetIdx != Settings::SETTINGSTYPE_HUDCOLOR && IsVotingSection()) return 0;
    const u32 count = Settings::Params::scrollerCount[this->sheetIdx];
    return count < this->scrollerControlCount ? count : this->scrollerControlCount;
}

//a row's place, size (1: the brctr's) and opacity (255: opaque). Its option buttons, arrows and value box follow: CalcPositions gives a
//child its parent's place plus its own offset times the parent's scale, and the parent's scale times its own
static void SetRowPlace(UIControl& row, float y, u8 opacity, float scale = 1.0f) {
    row.positionAndscale[0].position.y = y;
    row.positionAndscale[0].scale.x = scale;
    row.positionAndscale[0].scale.z = scale;
    row.positionAndscale[0].opacity = opacity;
    row.CalcPositions(); //also does the option buttons, arrows and value box
}

//The brctr spaces rows 40 apart from y 140, 6 of them fit above the SAVE button; 7 or 8 rows are squeezed between the title (y 150)
//and SAVE (y -80). More rows (the host page has up to 10) are also made smaller, so they keep the 8-row layout's proportions, and they use a
//little more room, from y 158 to -86: the SAVE and page buttons' top is at y -104, and a smaller row is less tall. Rows are scaled from
//their middle (x 0), so the page stays centered. Returns the slots the rows take
static u32 GetRowSlots(u32 rowCount, float& topRowY, float& spacing, float& scale) {
    const float fullTopY = 150.0f;
    const float fullBottomY = -80.0f;
    const float smallTopY = 158.0f;
    const float smallBottomY = -86.0f;
    scale = 1.0f;
    if(rowCount <= 6) {
        topRowY = 140.0f;
        spacing = 40.0f;
        return 6;
    }
    if(rowCount <= 8) {
        topRowY = fullTopY;
        spacing = (fullTopY - fullBottomY) / (rowCount - 1);
        return rowCount;
    }
    topRowY = smallTopY;
    spacing = (smallTopY - smallBottomY) / (rowCount - 1);
    scale = spacing / ((fullTopY - fullBottomY) / 7.0f); //the 8-row spacing: 0.74 for 11 rows
    return rowCount;
}

//HUD color page (SETTINGSTYPE_HUDCOLOR): a color's Red, Green and Blue rows are under its picker while it is on Custom. Going to Custom,
//the rows below slide down to make room, then Red, Green and Blue fade in one after another; leaving Custom plays that backwards
static const int hudPickerCount = 2;
static const int hudPickers[hudPickerCount] ={ //their scrollers, top one first
    SETTINGHUDCOLOR_SCROLL_TOP - Settings::Params::maxRadioCount, SETTINGHUDCOLOR_SCROLL_BOTTOM - Settings::Params::maxRadioCount
};
static const int hudSlideFrames = 10; //the rows below make room
static const int hudFadeStart = 6; //Red starts fading in when they nearly have
static const int hudFadeStagger = 2; //then Green, then Blue
static const int hudFadeFrames = 6; //each one's fade
static const int hudOpenFrameCount = hudFadeStart + 2 * hudFadeStagger + hudFadeFrames; //16 frames, about a quarter of a second
//Groups of rows (Settings::Params::GetRowGroup, the host page's Player and Position Sounds and KO rows) open the same way, but as the
//whole page gets smaller every row moves, the group's radio the most, so a group's rows only start fading in once the others are in
//place, the first right under its radio; closing plays it backwards
static const int groupFadeStart = hudSlideFrames;
static u8 GetGroupOpenFrameCount(u32 page, u32 group) { //20 frames for 3 rows, 16 for 1
    const u32 size = Settings::Params::GetGroupSize(page, group);
    return static_cast<u8>(groupFadeStart + (size > 0 ? size - 1 : 0) * hudFadeStagger + hudFadeFrames);
}

//radios take the slots from the top and scrollers from the bottom (scroller 0 last); the HUD color page lists its rows from the top
void SettingsPanel::PlaceRows() {
    this->areHUDRowsShown = this->IsHUDColorSheet();
    this->groupRowsSheet = -1;
    if(this->areHUDRowsShown) {
        //the page comes up with its pickers shown or hidden, and each color's Red, Green and Blue rows open or closed
        this->hudShownFrames = this->IsHUDColorOn() ? hudOpenFrameCount : 0;
        for(int i = 0; i < hudPickerCount; ++i) this->hudOpenFrames[hudPickers[i]] = this->IsHUDColorOpen(hudPickers[i]) ? hudOpenFrameCount : 0;
        this->PlaceHUDRows();
        return;
    }
    //the page comes up with its groups of rows already open or closed
    const u32 page = this->sheetIdx;
    this->groupRowsSheet = page;
    for(u32 group = 0; group < Settings::Params::rowGroupCount; ++group) {
        this->groupOpenFrames[group] = this->IsGroupOpen(page, group) ? GetGroupOpenFrameCount(page, group) : 0;
    }
    this->PlaceSheetRows();
}

//a row of the current sheet that is in a layout with the groups in openGroups open: on the page (a scroller past the count isn't, see
//GetScrollerCount) and not in a closed group
bool SettingsPanel::IsRowInLayout(bool isScroller, u32 idx, u32 openGroups) const {
    if(isScroller ? idx >= this->GetScrollerCount() : !this->IsRadioOnPage(idx)) return false;
    u32 place;
    const s32 group = Settings::Params::GetRowGroup(this->sheetIdx, isScroller, idx, place);
    return group < 0 || (openGroups >> group & 1);
}

//The current sheet's layout with the groups of rows in openGroups (bit = group) open and the others closed: the y of each of its radios
//and scrollers, and the rows' scale (GetRowSlots). A page with its own order (Settings::Params::GetRowOrderCount) has its rows from the
//top in that order; otherwise radios take the slots from the top by index, and scrollers from the bottom, scroller 0 last. A hidden row
//leaves no gap; the rows of a closed group get no place
void SettingsPanel::CalcRowLayout(u32 openGroups, float* radioY, float* scrollerY, float& scale) const {
    const u32 page = this->sheetIdx;
    const u32 radioCount = this->GetRadioCount();
    const u32 scrollerCount = this->GetScrollerCount();
    for(u32 i = 0; i < Settings::Params::maxRadioCount; ++i) radioY[i] = 0.0f; //a row the page's order would leave out
    for(u32 i = 0; i < Settings::Params::maxScrollerCount; ++i) scrollerY[i] = 0.0f;
    u32 rowCount = 0;
    for(u32 i = 0; i < radioCount; ++i) if(this->IsRowInLayout(false, i, openGroups)) ++rowCount;
    for(u32 i = 0; i < scrollerCount; ++i) if(this->IsRowInLayout(true, i, openGroups)) ++rowCount;
    float topRowY;
    float spacing;
    const u32 slotCount = GetRowSlots(rowCount, topRowY, spacing, scale);
    const u32 orderCount = Settings::Params::GetRowOrderCount(page);
    if(orderCount > 0) {
        u32 slot = 0;
        for(u32 place = 0; place < orderCount; ++place) {
            const u32 setting = Settings::Params::GetRowAt(page, place);
            const bool isScroller = setting >= Settings::Params::maxRadioCount;
            const u32 idx = isScroller ? setting - Settings::Params::maxRadioCount : setting;
            if(!this->IsRowInLayout(isScroller, idx, openGroups)) continue;
            (isScroller ? scrollerY : radioY)[idx] = topRowY - spacing * slot++;
        }
        return;
    }
    u32 slot = 0;
    for(u32 i = 0; i < radioCount; ++i) {
        if(this->IsRowInLayout(false, i, openGroups)) radioY[i] = topRowY - spacing * slot++;
    }
    u32 bottomSlot = slotCount;
    for(u32 i = 0; i < scrollerCount; ++i) {
        if(this->IsRowInLayout(true, i, openGroups)) scrollerY[i] = topRowY - spacing * --bottomSlot;
    }
}

//Places the current sheet's rows (not the HUD color page's). With groups of rows, a row's place and size mix the layouts of every group
//being open or closed, weighted by how far each has slid open (smoothly: slow at both ends), like the HUD color page's 2 pickers. A group's
//rows sit where they go when their group is open and fade in there once the others have made room. A page without groups has one layout.
//Only the groups sliding (neither shut nor all open) make layouts to mix: one when nothing moves, a few while Game Mode changes
struct RowLayout {
    u32 groups; //bit = group open
    float radioY[Settings::Params::maxRadioCount];
    float scrollerY[Settings::Params::maxScrollerCount];
    float scale;
};
static const u32 rowLayoutCacheSize = 32; //PlaceSheetRows' layouts, made as its rows need them (2.3 KB; the 2^8 of the host page's groups
static RowLayout rowLayouts[rowLayoutCacheSize]; //would take 17 KB)
static u32 rowLayoutCount = 0;

const RowLayout& SettingsPanel::GetRowLayout(u32 groups) const {
    for(u32 i = 0; i < rowLayoutCount; ++i) if(rowLayouts[i].groups == groups) return rowLayouts[i];
    //full (8 groups sliding at once): the last one is made again each time, used before the next is asked for
    RowLayout& layout = rowLayouts[rowLayoutCount < rowLayoutCacheSize ? rowLayoutCount++ : rowLayoutCacheSize - 1];
    layout.groups = groups;
    this->CalcRowLayout(groups, layout.radioY, layout.scrollerY, layout.scale);
    return layout;
}

void SettingsPanel::PlaceSheetRows() {
    rowLayoutCount = 0; //this sheet's, as they are now
    float slide[Settings::Params::rowGroupCount];
    u32 openGroups = 0; //all the way open
    u32 slidingGroups = 0; //on their way
    for(u32 group = 0; group < Settings::Params::rowGroupCount; ++group) {
        float x = static_cast<float>(this->groupOpenFrames[group]) / hudSlideFrames;
        if(x > 1.0f) x = 1.0f;
        slide[group] = x * x * (3.0f - 2.0f * x);
        if(slide[group] >= 1.0f) openGroups |= 1 << group;
        else if(slide[group] > 0.0f) slidingGroups |= 1 << group;
    }
    const u32 page = this->sheetIdx;
    u32 place;
    const u32 rowCount = this->radioControlCount + this->GetScrollerCount();
    for(u32 r = 0; r < rowCount; ++r) {
        const bool isScroller = r >= this->radioControlCount;
        const u32 i = isScroller ? r - this->radioControlCount : r;
        if(!isScroller && !this->IsRadioOnPage(i)) continue;
        const s32 group = Settings::Params::GetRowGroup(page, isScroller, i, place);
        const u32 ownGroup = group >= 0 ? 1 << group : 0; //placed as if its group were open
        float y = 0.0f;
        float scale = 0.0f;
        u32 sliding = slidingGroups; //each mix of the sliding groups open or shut, weighted by how far each is
        while(true) {
            float weight = 1.0f;
            for(u32 g = 0; g < Settings::Params::rowGroupCount; ++g) {
                if(slidingGroups >> g & 1) weight *= (sliding >> g & 1) ? slide[g] : 1.0f - slide[g];
            }
            const RowLayout& layout = this->GetRowLayout(openGroups | sliding | ownGroup);
            y += weight * (isScroller ? layout.scrollerY[i] : layout.radioY[i]);
            scale += weight * layout.scale;
            if(sliding == 0) break;
            sliding = (sliding - 1) & slidingGroups;
        }
        const u8 opacity = group >= 0 ? this->GetGroupRowOpacity(group, place) : 255;
        if(isScroller) { //opaque again: the HUD color page fades some
            UpDownControl& row = this->upDownControls[i];
            SetRowPlace(row, y, opacity, scale);
            if(group >= 0) {
                row.isHidden = opacity == 0;
                this->textUpDown[i].isHidden = opacity == 0;
            }
        }
        else {
            RadioButtonControl& row = this->radioButtonControls[i];
            SetRowPlace(row, y, opacity, scale);
            if(group >= 0) row.isHidden = opacity == 0;
        }
    }
}

//a group's first row starts fading in when the others are in place, then the next ones (groupFadeStart)
u8 SettingsPanel::GetGroupRowOpacity(u32 group, u32 place) const {
    int frames = this->groupOpenFrames[group] - (groupFadeStart + static_cast<int>(place) * hudFadeStagger);
    if(frames < 0) frames = 0;
    else if(frames > hudFadeFrames) frames = hudFadeFrames;
    return static_cast<u8>(255 * frames / hudFadeFrames);
}

//Every frame (BeforeControlUpdate) a group of rows whose radio is on opens by a frame, and one whose radio is off closes. Its rows can be
//used as soon as they start opening, and no longer once they start closing; the cursor is on the radio then. Only while the sheet's rows
//are up: leaving it, sheetIdx already names the next sheet, whose rows OnActivate places
void SettingsPanel::AnimateRowGroups() {
    if(this->groupRowsSheet < 0 || this->groupRowsSheet != static_cast<s32>(this->sheetIdx)) return;
    const u32 page = this->sheetIdx;
    bool hasMoved = false;
    u32 place;
    for(u32 group = 0; group < Settings::Params::rowGroupCount; ++group) {
        if(Settings::Params::GetGroupSetting(page, group) < 0) continue;
        const bool isOpen = this->IsGroupOpen(page, group);
        u8& frames = this->groupOpenFrames[group];
        if(isOpen && frames < GetGroupOpenFrameCount(page, group)) {
            ++frames;
            hasMoved = true;
        }
        else if(!isOpen && frames > 0) {
            --frames;
            hasMoved = true;
        }
        for(u32 i = 0; i < this->radioControlCount; ++i) {
            if(Settings::Params::GetRowGroup(page, false, i, place) != static_cast<s32>(group)) continue;
            RadioButtonControl& row = this->radioButtonControls[i];
            if(row.manipulator.inaccessible == isOpen) SetRowUsableNow(row, isOpen);
        }
        for(u32 i = 0; i < this->GetScrollerCount(); ++i) {
            if(Settings::Params::GetRowGroup(page, true, i, place) != static_cast<s32>(group)) continue;
            UpDownControl& row = this->upDownControls[i];
            if(row.manipulator.inaccessible == isOpen) SetRowUsableNow(row, isOpen);
        }
    }
    if(hasMoved) this->PlaceSheetRows();
}

//Where a HUD color page row goes (a scroller, or -1 for HUD Colors) when the pickers are shown (isOn) and those in openPickers (bit =
//scroller) have their Red, Green and Blue rows open, and the rows' scale: HUD Colors first, then scroller 7 down to 0, so each picker is
//above its rows (SettingsParam.hpp), spread as GetRowSlots says (9 rows with both colors on Custom: a little smaller). A hidden row is
//placed where it goes when shown, so it fades in and out there
static float GetHUDRowY(int scroller, bool isOn, u32 openPickers, float& scale) {
    const u32 page = Settings::SETTINGSTYPE_HUDCOLOR;
    if(scroller >= 0) {
        isOn = true;
        const s32 ownPicker = Settings::Params::GetCustomColorPicker(page, scroller);
        if(ownPicker >= 0) openPickers |= 1 << ownPicker;
    }
    u32 rowCount = 1; //HUD Colors
    u32 rowIdx = 0;
    if(isOn) {
        for(int i = Settings::Params::scrollerCount[page] - 1; i >= 0; --i) {
            const s32 picker = Settings::Params::GetCustomColorPicker(page, i);
            if(picker >= 0 && (openPickers >> picker & 1) == 0) continue;
            if(i == scroller) rowIdx = rowCount;
            ++rowCount;
        }
    }
    float topRowY;
    float spacing;
    GetRowSlots(rowCount, topRowY, spacing, scale);
    return topRowY - spacing * rowIdx;
}

//how far rows have slid after some frames of opening: smoothly, slow at both ends, there after hudSlideFrames
static float GetHUDSlide(int frames) {
    float x = static_cast<float>(frames) / hudSlideFrames;
    if(x > 1.0f) x = 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

//a row fading in: the frames since it started, to its opacity
static u8 GetHUDFadeOpacity(int frames) {
    if(frames < 0) frames = 0;
    else if(frames > hudFadeFrames) frames = hudFadeFrames;
    return static_cast<u8>(255 * frames / hudFadeFrames);
}

//A row's place and scale mix the 8 layouts of the pickers being shown or not and the 2 pickers being open or closed, weighted by how far
//each has slid (GetHUDSlide). The pickers fade in under HUD Colors, Top first; a picker's rows fade in at their places when they have room,
//Red, the closest to it, first
void SettingsPanel::PlaceHUDRows() {
    const float shown = GetHUDSlide(this->hudShownFrames);
    float slide[hudPickerCount];
    for(int i = 0; i < hudPickerCount; ++i) slide[i] = GetHUDSlide(this->hudOpenFrames[hudPickers[i]]);
    const u32 page = Settings::SETTINGSTYPE_HUDCOLOR;
    for(int scroller = -1; scroller < Settings::Params::scrollerCount[page]; ++scroller) { //-1: HUD Colors
        float y = 0.0f;
        float scale = 0.0f;
        for(int layout = 0; layout < 2 << hudPickerCount; ++layout) { //bit i set: hudPickers[i] is open; bit hudPickerCount: they show
            const bool isOn = (layout >> hudPickerCount & 1) != 0;
            float weight = isOn ? shown : 1.0f - shown;
            u32 openPickers = 0;
            for(int i = 0; i < hudPickerCount; ++i) {
                if(layout >> i & 1) {
                    weight *= slide[i];
                    openPickers |= 1 << hudPickers[i];
                }
                else weight *= 1.0f - slide[i];
            }
            if(weight <= 0.0f) continue;
            float layoutScale;
            y += weight * GetHUDRowY(scroller, isOn, openPickers, layoutScale);
            scale += weight * layoutScale;
        }
        if(scroller < 0) {
            SetRowPlace(this->radioButtonControls[SETTINGHUDCOLOR_RADIO_SWITCH], y, 255, scale);
            continue;
        }
        u8 opacity;
        const s32 picker = Settings::Params::GetCustomColorPicker(page, scroller);
        if(picker >= 0) opacity = GetHUDFadeOpacity(this->hudOpenFrames[picker] - (hudFadeStart + (picker - scroller - 1) * hudFadeStagger)); //Red is 1 row under it
        else {
            const int place = scroller == hudPickers[0] ? 0 : 1; //Top, then Bottom
            opacity = GetHUDFadeOpacity(this->hudShownFrames - (hudFadeStart + place * hudFadeStagger));
        }
        UpDownControl& row = this->upDownControls[scroller];
        SetRowPlace(row, y, opacity, scale);
        row.isHidden = opacity == 0;
        this->textUpDown[scroller].isHidden = opacity == 0;
    }
}

//Every frame (BeforeControlUpdate): HUD Colors on shows the pickers by a frame, then a picker on Custom opens its Red, Green and Blue rows
//by a frame; a picker that isn't closes them, and HUD Colors off closes both colors' rows, then hides the pickers. Rows can be used as soon
//as they start showing, and no longer once they start going; the cursor is on the picker, or on HUD Colors, then.
//Only while the rows are the HUD color page's: going to it, the last sheet's rows were moved and shown here as they left
void SettingsPanel::AnimateHUDRows() {
    if(!this->areHUDRowsShown) return;
    const u32 page = Settings::SETTINGSTYPE_HUDCOLOR;
    const bool isOn = this->IsHUDColorOn();
    bool hasMoved = false;
    bool areColorsShut = true;
    for(int i = 0; i < hudPickerCount; ++i) {
        const int picker = hudPickers[i];
        const bool isOpen = this->IsHUDColorOpen(picker) && this->hudShownFrames >= hudOpenFrameCount; //once the pickers are in
        u8& frames = this->hudOpenFrames[picker];
        if(isOpen && frames < hudOpenFrameCount) {
            ++frames;
            hasMoved = true;
        }
        else if(!isOpen && frames > 0) {
            --frames;
            hasMoved = true;
        }
        if(frames > 0) areColorsShut = false;
        for(int scroller = 0; scroller < Settings::Params::scrollerCount[page]; ++scroller) {
            if(Settings::Params::GetCustomColorPicker(page, scroller) != picker) continue;
            UpDownControl& row = this->upDownControls[scroller];
            if(row.manipulator.inaccessible == isOpen) SetRowUsableNow(row, isOpen);
        }
    }
    if(isOn && this->hudShownFrames < hudOpenFrameCount) {
        ++this->hudShownFrames;
        hasMoved = true;
    }
    else if(!isOn && areColorsShut && this->hudShownFrames > 0) { //the pickers go once their colors' rows have
        --this->hudShownFrames;
        hasMoved = true;
    }
    for(int i = 0; i < hudPickerCount; ++i) {
        UpDownControl& row = this->upDownControls[hudPickers[i]];
        if(row.manipulator.inaccessible == isOn) SetRowUsableNow(row, isOn);
    }
    if(hasMoved) this->PlaceHUDRows();
}

bool SettingsPanel::IsHUDColorSheet() const {
    return this->sheetIdx == Settings::SETTINGSTYPE_HUDCOLOR
        && this->GetScrollerCount() == Settings::Params::scrollerCount[Settings::SETTINGSTYPE_HUDCOLOR];
}

//the HUD color page's settings, not sheetIdx's: leaving the page, sheetIdx names the next sheet while the HUD color rows are still up
bool SettingsPanel::IsCustomColor(u32 picker) const {
    const u32 page = Settings::SETTINGSTYPE_HUDCOLOR;
    return this->scrollerSettings[page][picker] == Settings::Params::optionsPerPagePerScroller[page][picker] - 1;
}

//the same: HUD Colors, which the panel reads as Enabled unless it is Disabled (Params::GetValidRadioValue)
bool SettingsPanel::IsHUDColorOn() const {
    return this->radioSettings[Settings::SETTINGSTYPE_HUDCOLOR][SETTINGHUDCOLOR_RADIO_SWITCH] != HUDCOLORS_DISABLED;
}

bool SettingsPanel::IsHUDColorOpen(u32 picker) const {
    return this->IsHUDColorOn() && this->IsCustomColor(picker);
}

bool SettingsPanel::IsRadioOnPage(u32 rowIdx) const {
    return rowIdx < this->GetRadioCount() && !Settings::Params::IsRadioHidden(this->sheetIdx, rowIdx);
}

bool SettingsPanel::IsRadioShown(u32 rowIdx) const {
    u32 place;
    const s32 group = Settings::Params::GetRowGroup(this->sheetIdx, false, rowIdx, place);
    return this->IsRadioOnPage(rowIdx) && (group < 0 || this->IsGroupOpen(this->sheetIdx, group));
}

bool SettingsPanel::IsScrollerShown(u32 scrollerIdx) const {
    if(scrollerIdx >= this->GetScrollerCount()) return false;
    u32 place;
    const s32 group = Settings::Params::GetRowGroup(this->sheetIdx, true, scrollerIdx, place);
    if(group >= 0) return this->IsGroupOpen(this->sheetIdx, group);
    if(this->sheetIdx == Settings::SETTINGSTYPE_HUDCOLOR && !this->IsHUDColorOn()) return false; //only HUD Colors shows
    const s32 picker = Settings::Params::GetCustomColorPicker(this->sheetIdx, scrollerIdx);
    return picker < 0 || this->IsCustomColor(picker);
}

//the group's setting, a radio or a scroller, is on one of the options that open the group (Game Mode on Online TT, or on KO). The page's
//settings, not sheetIdx's (like IsCustomColor). A scroller's value changes as it scrolls, so its groups open and close then
bool SettingsPanel::IsGroupOpen(u32 page, u32 group) const {
    const s32 setting = Settings::Params::GetGroupSetting(page, group);
    if(setting < 0) return false;
    const u8 value = setting < Settings::Params::maxRadioCount ? this->radioSettings[page][setting]
        : this->scrollerSettings[page][setting - Settings::Params::maxRadioCount];
    return Settings::Params::IsGroupOpenOption(page, group, value);
}

//the scroller arrow (0 right, 1 left) the pointer is on or next to: within twice the width and 1.5 times the height of its hit box,
//which the pointer check worked out this frame; -1 for neither
static s32 GetArrowNearPointer(const ControlManipulator& manipulator, const Vec2& pointer) {
    for(u32 i = 0; i < manipulator.childrenBoundingBoxCount; ++i) {
        const ControlBoundingBox& arrow = manipulator.childrenControlsBoundingBoxArray[i];
        float dx = pointer.x - arrow.boundingBoxOrigin.x;
        float dy = pointer.z - arrow.boundingBoxOrigin.y; //a Vec2's second coordinate is z
        if(dx < 0.0f) dx = -dx;
        if(dy < 0.0f) dy = -dy;
        if(dx <= arrow.boundingBoxSize.x * 2.0f && dy <= arrow.boundingBoxSize.z * 1.5f) return i; //half sizes
    }
    return -1;
}

//A on a scroller, in place of the game's UpDownControl::HandleClick, which this then calls. A click the game gave to the row itself
//(child -1, which opens the number pad or goes to Save) counts as a click on an arrow when the pointer is on or next to that arrow:
//players clicking an arrow were getting the number pad
void SettingsPanel::OnScrollerPress(u32 hudSlotId, u32 childId) {
    const ControlManipulatorHolder& holder = this->controlsManipulatorManager.holders[hudSlotId];
    for(int i = 0; i < this->scrollerControlCount; ++i) {
        UpDownControl& scroller = this->upDownControls[i];
        if(holder.curManipulator != &scroller.manipulator) continue;
        s32 child = static_cast<s32>(childId);
        if(child < 0 && holder.info.isPointerActive) child = GetArrowNearPointer(scroller.manipulator, holder.info.pointerPosition);
        scroller.HandleClick(hudSlotId, static_cast<u32>(child));
        return;
    }
}

//A on a scroller, or a click on it outside its arrows: on to Save, or the number pad for a scroller whose options are numbers
void SettingsPanel::OnUpDownClick(UpDownControl& upDownControl, u32 hudSlotId) {
    if(Settings::Params::IsNumberScroller(this->sheetIdx, upDownControl.id)) this->OpenNumberPad(upDownControl);
    else this->externControls[0]->Select(0);
}

void SettingsPanel::OpenNumberPad(const UpDownControl& scroller) {
    NumberPad* pad = ExpSection::GetSection()->GetPulPage<NumberPad>();
    if(pad == nullptr) return; //a section without it, see ExpSection::CreatePulPages
    const u32 labelBmg = this->bmgOffset + BMG_SCROLLER_SETTINGS + (this->catIdx << 12) + scroller.id;
    pad->Prepare(labelBmg, scroller.curSelectedOption, scroller.optionsCount - 1, SettingsPanel::id, this->onNumberPickHandler);
    this->numberPadScroller = scroller.id; //OnActivate puts the cursor back on it
    this->nextPageId = static_cast<PageId>(NumberPad::id);
    this->EndStateAnimated(0, 0.0f);
}

//the number pad's OK, before the panel comes back (OnActivate then shows the value)
void SettingsPanel::OnNumberPick(u32 value) {
    if(this->numberPadScroller < 0) return;
    u8& setting = this->scrollerSettings[this->sheetIdx][this->numberPadScroller];
    if(setting == value) return;
    setting = value;
    this->ApplyScrollerValue(this->numberPadScroller);
    this->UseCustomColor(this->numberPadScroller);
}

//A scroller's value takes effect at once, so the HUD colors change on the page while they are picked; radios wait for SaveSettings,
//which also writes the file
void SettingsPanel::ApplyScrollerValue(u32 scrollerIdx) {
    const u32 page = this->sheetIdx;
    const u8 value = this->scrollerSettings[page][scrollerIdx];
    const u32 setting = scrollerIdx + Settings::Params::maxRadioCount;
    Settings::Mgr* settings = Settings::Mgr::sInstance;
    if(page < Settings::Params::pulsarPageCount) settings->SetSettingValue(static_cast<Settings::Type>(page), setting, value);
    else settings->SetUserSettingValue(static_cast<Settings::UserType>(page - Settings::Params::pulsarPageCount), setting, value);
}

//A changed Red, Green or Blue sets its color's picker to Custom, the picker's last option, so that the change shows on the HUD
//(Params::GetCustomColorPicker). The picker's row shows it now if the page is up, else when OnActivate runs
void SettingsPanel::UseCustomColor(u32 scrollerIdx) {
    const s32 picker = Settings::Params::GetCustomColorPicker(this->sheetIdx, scrollerIdx);
    if(picker < 0) return;
    const u8 custom = Settings::Params::optionsPerPagePerScroller[this->sheetIdx][picker] - 1;
    if(this->scrollerSettings[this->sheetIdx][picker] == custom) return;
    this->scrollerSettings[this->sheetIdx][picker] = custom;
    this->ApplyScrollerValue(picker);
    if(this->currentState == STATE_ACTIVE) {
        UpDownControl& pickerRow = this->upDownControls[picker];
        pickerRow.curSelectedOption = custom;
        pickerRow.text->SetMessage(custom); //OnTextChange shows it
    }
}

//a scroller's value: the text of its option, or the number itself for a scroller whose options are numbers
void SettingsPanel::SetScrollerText(LayoutUIControl& text, u32 scrollerIdx, u32 option) const {
    if(Settings::Params::IsNumberScroller(this->sheetIdx, scrollerIdx)) {
        Text::Info info;
        info.intToPass[0] = option;
        text.SetMessage(BMG_NUMBER_RACE, &info); //just the number
    }
    else text.SetMessage(this->bmgOffset + BMG_SCROLLER_SETTINGS + (this->catIdx << 12) + (scrollerIdx + 1 << 4) + option);
}

//a scroller's description: one per option, or one for every value of a scroller whose options are numbers
u32 SettingsPanel::GetScrollerBottomBmg(u32 scrollerIdx, u32 option) const {
    if(Settings::Params::IsNumberScroller(this->sheetIdx, scrollerIdx)) option = 0;
    return this->bmgOffset + BMG_SCROLLER_SETTINGS + (this->catIdx << 12) + (scrollerIdx + 1 << 8) + option;
}

//the scroller's value changed, or is shown again: every scroller's Init comes here with its value when the page opens. Two of these aren't
//values to save: the 0 every scroller has when the panel is made (Page::Init also runs their Init; it set Speedometer Decimals, the first
//page's scroller 0, back to 0 in every menu), and what a scroller the page doesn't show still has from another page
void SettingsPanel::OnTextChange(TextUpDownValueControl::TextControl& text, u32 optionId) {
    const u32 id = this->GetTextId(text);
    if(this->currentState == STATE_UNLOADED || id >= this->GetScrollerCount()) return;
    u8& setting = this->scrollerSettings[this->sheetIdx][id];
    const bool isChange = setting != optionId;
    setting = optionId;
    this->ApplyScrollerValue(id);

    this->SetScrollerText(text, id, optionId);
    //the description follows the scroller the cursor is on
    if(this->controlsManipulatorManager.holders[0].curManipulator == &this->upDownControls[id].manipulator) {
        this->bottomText->SetMessage(this->GetScrollerBottomBmg(id, optionId));
    }
    if(isChange) this->UseCustomColor(id);
};

void SettingsPanel::OnUpDownSelect(UpDownControl& upDownControl, u32 hudSlotId) {
    this->bottomText->SetMessage(this->GetScrollerBottomBmg(upDownControl.id, upDownControl.curSelectedOption));
}

int SettingsPanel::GetNextSheetIdx(s32 direction) {
    u32 nextIdx = GetSheetAfter(this->sheetIdx, direction);
    if(IsVotingSection()) while(IsSkippedWhileVoting(nextIdx)) nextIdx = GetSheetAfter(nextIdx, direction);
    return nextIdx;
}

//every frame
void SettingsPanel::BeforeControlUpdate() {
    //My Stuff's window (Update/UpdatePage) ended with Restart Later, or with OK where the game can't start again by itself: the settings leave as the
    //player wanted, once the window is gone
    if(this->currentState == STATE_ACTIVE && ExpSection::IsTopLayer(*this) && Update::UpdatePage::TakeMyStuffAnswer()) this->LoadPrevMenuAndSaveSettings(*this->externControls[0]);
    this->AnimateHUDRows();
    this->AnimateRowGroups();
    if(IsVoteTimeUp()) this->OnBackPress(0);
}

bool SettingsPanel::IsVoteTimeUp() {
    if(!IsVotingSection()) return false;
    const Pages::SELECTStageMgr* stage = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    return stage != nullptr && stage->countdown.countdown <= 0.0f;
}

void SettingsPanel::SetSheet(u32 sheetIdx) {
    this->sheetIdx = sheetIdx;
    if(sheetIdx < Settings::Params::pulsarPageCount) {
        this->catIdx = sheetIdx;
        this->bmgOffset = 0;
    }
    else {
        this->catIdx = sheetIdx - Settings::Params::pulsarPageCount; //5 becomes 0 if pulsarPageCount is 5
        this->bmgOffset = BMG_USERSETTINGSOFFSET;
    }
}

int SettingsPanel::GetNextBMGOffset(s32 direction) {
    const u32 nextIdx = this->GetNextSheetIdx(direction);
    if(nextIdx < Settings::Params::pulsarPageCount) return nextIdx;
    else return BMG_USERSETTINGSOFFSET + nextIdx - Settings::Params::pulsarPageCount;
}

}//namespace UI
}//namespace Pulsar



