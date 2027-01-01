#include <Settings/UI/NumberPadPage.hpp>
#include <Settings/UI/SettingsPanel.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <Dolphin/DolphinIOS.hpp>

namespace Pulsar {
namespace UI {

//the sounds the game's pad plays for a digit and for Delete (Pages::RegisterFriend::OnDigitClick and OnBackSpaceClick)
static const SoundIDs SOUND_ID_NUMBERPAD_DIGIT = static_cast<SoundIDs>(0x17);
static const SoundIDs SOUND_ID_NUMBERPAD_DELETE = static_cast<SoundIDs>(0x18);
static const u32 maxDigitsValue = 999; //the most maxDigits digits hold

NumberPad::NumberPad() : onPickHandler(nullptr), value(0), maxValue(maxDigitsValue), returnPageId(PAGE_NONE), tableBottomBmg(0),
    bottomName(nullptr), bottomNumber(0), isShowingOldValue(false) {
    externControlCount = KEY_COUNT;
    internControlCount = 1; //the box
    hasBackButton = true;
    extraControlNumber = 0;
    extraControlype = 0; //no models (Menu::OnInit)
    curMovieCount = 0; //no movies (Menu::OnActivate)
    controlSources = 2;
    titleBmg = 0;
    nextPageId = PAGE_NONE;
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    controlCount = 0;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &NumberPad::OnKeyClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &NumberPad::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &NumberPad::OnButtonDeselect;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &NumberPad::OnBackPress;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &NumberPad::OnBackButtonClick;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
}

void NumberPad::Prepare(u32 titleBmg, u32 value, u32 maxValue, u32 returnPageId, const PtmfHolderBase_1A<void, u32>& onPick) {
    this->titleBmg = titleBmg;
    this->maxValue = maxValue < maxDigitsValue ? maxValue : maxDigitsValue;
    this->value = value < this->maxValue ? value : this->maxValue;
    this->returnPageId = returnPageId;
    this->onPickHandler = &onPick;
    this->tableBottomBmg = 0;
}

void NumberPad::SetTableBottom(u32 bmgId, const wchar_t* name, u32 number) {
    this->tableBottomBmg = bmgId;
    this->bottomName = name;
    this->bottomNumber = number;
}

UIControl* NumberPad::CreateExternalControl(u32 id) {
    TextBoxChars chars(16); //a digit, "OK", "Delete": not the usual 147 characters a text box (UI.hpp)
    PushButton& key = this->keys[id];
    this->AddControl(this->controlCount++, key, 0);
    char variant[0x10];
    if(id == KEY_BACKSPACE) snprintf(variant, sizeof(variant), "KeyBackSpace");
    else if(id == KEY_OK) snprintf(variant, sizeof(variant), "OK");
    else snprintf(variant, sizeof(variant), "Key%d", id);
    key.Load(UI::buttonFolder, "NumberPadKeyboard", variant, this->activePlayerBitfield, 0, false);
    if(id < KEY_BACKSPACE) {
        Text::Info info;
        info.intToPass[0] = id;
        key.SetMessage(BMG_DIGIT, &info);
    }
    return &key;
}

UIControl* NumberPad::CreateControl(u32 id) {
    if(id != 0) return nullptr;
    TextBoxChars chars(16); //the box's digits
    this->AddControl(this->controlCount++, this->valueBox, 0);
    //letter i stands on the box layout's pane text_n_<i>: UIAssets' copy of the layout puts 0 to maxDigits in the middle and hides the dashes
    this->valueBox.Load(maxDigits, UI::buttonFolder, "NumberPadEditBox", "EditBox", "NumberPadEditBoxLetter", "Letter",
        this->activePlayerBitfield, false, false);
    return &this->valueBox;
}

void NumberPad::SetButtonHandlers(PushButton& button) {
    if(button.buttonId == -100) button.SetOnClickHandler(this->onBackButtonClickHandler, 0); //Menu's back button
    else button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

void NumberPad::OnActivate() {
    this->valueBox.RemoveAllDigits();
    u32 unit = 1;
    while(unit * 10 <= this->value) unit *= 10;
    for(; unit > 0; unit /= 10) this->valueBox.AddDigit(this->value / unit % 10);
    this->isShowingOldValue = true;

    Text::Info info;
    info.intToPass[0] = this->maxValue;
    if(this->tableBottomBmg != 0) {
        info.intToPass[1] = this->bottomNumber;
        info.strings[0] = const_cast<wchar_t*>(this->bottomName);
    }
    this->bottomText->SetMessage(this->tableBottomBmg != 0 ? this->tableBottomBmg : BMG_NUMBERPAD_BOTTOM, &info);
    MenuInteractable::OnActivate(); //shows titleBmg; can enable every key and select key 0 (Menu::OnControlsInitialized)
    this->keys[1].SelectInitial(0); //where the game's pad starts
    this->UpdateOkKey();
}

//the value typed so far isn't taken, as with B; the settings page it goes back to then closes too
void NumberPad::BeforeControlUpdate() {
    if(SettingsPanel::IsVoteTimeUp()) this->GoBack(0.0f);
    else if(this->tableBottomBmg != 0 && this->currentState == STATE_ACTIVE && EventTablePage::IsRoomClosing()) {
        this->returnPageId = PAGE_NONE; //the room only goes on with its own page on top
        this->GoBack(0.0f);
    }
    else if(this->currentState == STATE_ACTIVE) this->HandleTypedDigits();
}

//the computer's own keyboard, in the PC version (Keyboard::HandleTypedText)
void NumberPad::HandleTypedDigits() {
    u16 typed[16];
    if(!Dolphin::TakeTypedText(Dolphin::TYPED_DIGITS, typed, sizeof(typed) / sizeof(typed[0]))) return;
    for(const u16* at = typed; *at != 0; ++at) {
        if(*at >= '0' && *at <= '9') this->TypeDigit(*at - '0');
        else if(*at == Dolphin::TYPED_DELETE) this->OnKeyClick(this->keys[KEY_BACKSPACE], 0);
        else if(*at == Dolphin::TYPED_OK && !this->IsEmpty()) {
            this->OnKeyClick(this->keys[KEY_OK], 0);
            return; //the page is closing
        }
        else if(*at == Dolphin::TYPED_BACK) {
            this->GoBack(0.0f);
            return;
        }
    }
}

int NumberPad::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int NumberPad::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& NumberPad::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

bool NumberPad::IsEmpty() const {
    return static_cast<s32>(this->valueBox.digits[0].curDigit) < 0;
}

//the box's digits, from the first one: a letter without a digit holds -1
u32 NumberPad::GetTypedValue() const {
    u32 typed = 0;
    for(u32 i = 0; i < maxDigits; ++i) {
        const s32 digit = static_cast<s32>(this->valueBox.digits[i].curDigit);
        if(digit < 0) break;
        typed = typed * 10 + digit;
    }
    return typed;
}

//OK only takes the cursor when there is a value to confirm, as in the game's pad (whose OK waits for every digit)
void NumberPad::UpdateOkKey() {
    this->keys[KEY_OK].SetPlayerBitfield(this->IsEmpty() ? 0 : this->activePlayerBitfield);
}

void NumberPad::TypeDigit(u32 digit) {
    if(this->isShowingOldValue) {
        this->valueBox.RemoveAllDigits();
        this->isShowingOldValue = false;
    }
    if(this->valueBox.HasFullDigits()) return;
    this->valueBox.AddDigit(digit); //at the box's cursor
    if(this->GetTypedValue() > this->maxValue) { //past the highest value: the digit isn't taken
        this->valueBox.RemoveDigit(); //the one before the cursor, which AddDigit moved past the new digit
        this->UpdateOkKey();
        return;
    }
    this->PlaySound(SOUND_ID_NUMBERPAD_DIGIT, -1);
    this->UpdateOkKey();
    if(this->valueBox.HasFullDigits()) this->keys[KEY_OK].Select(0); //on to OK once the box is full, like the game's pad
}

void NumberPad::OnKeyClick(PushButton& key, u32 hudSlotId) {
    const s32 id = key.buttonId;
    if(id == KEY_OK) {
        if(this->IsEmpty()) return;
        if(this->onPickHandler != nullptr) (*this->onPickHandler)(this->GetTypedValue());
        this->GoBack(key.GetAnimationFrameSize());
    }
    else if(id == KEY_BACKSPACE) {
        this->isShowingOldValue = false;
        this->valueBox.RemoveDigit();
        this->PlaySound(SOUND_ID_NUMBERPAD_DELETE, -1);
        this->UpdateOkKey();
    }
    else if(id >= 0 && id < KEY_BACKSPACE) this->TypeDigit(id);
}

void NumberPad::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->GoBack(button.GetAnimationFrameSize());
}

void NumberPad::OnBackPress(u32 hudSlotId) {
    this->GoBack(0.0f);
}

void NumberPad::GoBack(float delay) {
    this->nextPageId = static_cast<PageId>(this->returnPageId);
    this->EndStateAnimated(1, delay);
}

}//namespace UI
}//namespace Pulsar
