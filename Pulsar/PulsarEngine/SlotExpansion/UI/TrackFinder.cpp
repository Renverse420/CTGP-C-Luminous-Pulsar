#include <SlotExpansion/UI/TrackFinder.hpp>
#include <SlotExpansion/UI/CupOrganizer.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuText.hpp>
#include <MarioKartWii/UI/Page/Menu/CupSelect.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>

namespace Pulsar {
namespace UI {

static const s32 arrowId = 50; //+ 0 the page before, + 1 the next one; the tracks have 0 to 17, the back button -100
static const u32 trackNameChars = 48; //the longest name has 34
static const float closeBeforeVoteEnd = 1.5f; //seconds, as the CT Layout popup

//as the cup organizer's list
static const float columnX = 148.0f;
static const float rowTopY = 119.0f;
static const float rowSpacing = 28.5f;
static const float rowScale = 0.72f;

static ExpCupSelect* GetCupSelect() {
    return static_cast<ExpCupSelect*>(SectionMgr::sInstance->curSection->Get<Pages::CupSelect>());
}

TrackFinder::TrackFinder() : tracks(nullptr), trackCount(0), top(0), current(0), bottomBmg(0), isClosing(false) {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = buttonCount + arrowCount;
    extraControlNumber = 0;
    extraControlype = 0; //no models (Menu::OnInit)
    curMovieCount = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_FINDER_TITLE;
    nextPageId = PAGE_NONE; //a layer that ends without a next page is taken off, and the page below resumes
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    controlCount = 0;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &TrackFinder::OnButtonClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &TrackFinder::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &TrackFinder::OnButtonDeselect;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &TrackFinder::OnBackButtonClick;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &TrackFinder::OnBackPress;
    onStartPressHandler.subject = this;
    onStartPressHandler.ptmf = &TrackFinder::OnPlusPress;
    onDirectionPressHandler.subject = this;
    onDirectionPressHandler.ptmf = &TrackFinder::OnDirectionPress;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(START_PRESS, this->onStartPressHandler, false, false);
    for(int action = UP_PRESS; action <= RIGHT_PRESS; ++action) {
        this->controlsManipulatorManager.SetGlobalHandler(static_cast<Action>(action), this->onDirectionPressHandler, false, false);
    }
}

void TrackFinder::OnInit() {
    Menu::OnInit();
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);
    this->tracks = new u16[CupsConfig::sInstance->GetAlphabeticalCount() + 1];
}

void TrackFinder::OnDispose() {
    delete[] this->tracks;
    this->tracks = nullptr;
    MenuInteractable::OnDispose();
}

UIControl* TrackFinder::CreateExternalControl(u32 id) {
    return nullptr;
}

UIControl* TrackFinder::CreateControl(u32 id) {
    if(id >= buttonCount + arrowCount) return nullptr;
    TextBoxChars chars(trackNameChars);
    const bool isArrow = id >= buttonCount;
    PushButton& button = isArrow ? this->arrows[id - buttonCount] : this->buttons[id];
    this->AddControl(this->controlCount++, button, 0);
    button.Load(UI::buttonFolder, "CourseSelectCourse", "Button0", this->activePlayerBitfield, 0, false);
    PositionAndScale& place = button.positionAndscale[0];
    if(isArrow) { //in the middle above and under the columns, a row apart
        const bool isNext = id == buttonCount + 1;
        button.buttonId = arrowId + (isNext ? 1 : 0);
        place.position.x = 0.0f;
        place.position.y = isNext ? rowTopY - rowSpacing * static_cast<float>(rowCount) : rowTopY + rowSpacing;
        CupOrganizer::SetFill(button, CupOrganizer::arrowFill);
        button.SetMessage(isNext ? BMG_ORGANIZER_DOWN : BMG_ORGANIZER_UP);
    }
    else {
        button.buttonId = id;
        place.position.x = id < rowCount ? -columnX : columnX;
        place.position.y = rowTopY - rowSpacing * static_cast<float>(id % rowCount);
        CupOrganizer::SetFill(button, CupOrganizer::noFill);
    }
    place.position.z = 0.0f;
    place.scale.x = rowScale;
    place.scale.z = rowScale;
    button.CalcPositions();
    this->SetButtonHandlers(button);
    return &button;
}

void TrackFinder::SetButtonHandlers(PushButton& button) {
    if(button.buttonId == -100) button.SetOnClickHandler(this->onBackButtonClickHandler, 0); //Menu's back button
    else button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

int TrackFinder::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int TrackFinder::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& TrackFinder::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

//The tracks the CT Layout's cups show: all of them, or only the retros, or the player's own cups'. On the one the cup select was last left with
void TrackFinder::OnActivate() {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const PulsarId selected = cupsConfig->GetSelected();
    this->trackCount = 0;
    this->current = 0;
    if(this->tracks != nullptr) for(u32 i = 0; i < cupsConfig->GetAlphabeticalCount(); ++i) {
        const u16 track = cupsConfig->GetAlphabeticalTrack(i);
        if(cupsConfig->FindShownPlace(track) < 0) continue;
        if(!CupsConfig::IsReg(selected) && track == selected - PULSARID_FIRSTCT) this->current = this->trackCount;
        this->tracks[this->trackCount++] = track;
    }
    this->isClosing = false;
    this->nextPageId = PAGE_NONE;
    this->bottomBmg = 0;
    this->ShowPage(this->current / buttonCount * buttonCount);
    this->ShowBottomText();
    ExpCupSelect* cupSelect = GetCupSelect();
    if(cupSelect != nullptr) cupSelect->SetFinderUp(true);
    //Menu::OnActivate can put the cursor on the back button (a page without extern controls), so the cursor is set after it
    MenuInteractable::OnActivate();
    if(this->trackCount != 0) this->buttons[this->current - this->top].SelectInitial(0);
}

void TrackFinder::OnDeactivate() {
    ExpCupSelect* cupSelect = GetCupSelect();
    if(cupSelect != nullptr) cupSelect->SetFinderUp(false);
    MenuInteractable::OnDeactivate();
}

//---------------- what it shows ----------------

void TrackFinder::ShowPage(s32 top) {
    this->top = top;
    for(s32 i = 0; i < buttonCount; ++i) {
        PushButton& button = this->buttons[i];
        const bool isShown = top + i < this->trackCount;
        button.isHidden = !isShown;
        button.manipulator.inaccessible = !isShown;
        if(isShown) button.SetMessage(BMG_TRACKS + this->tracks[top + i]);
    }
    for(u32 i = 0; i < arrowCount; ++i) this->arrows[i].isHidden = this->trackCount <= buttonCount;
}

void TrackFinder::ShowBottomText() { //the letters' buttons, by player 1's controller, who can change it
    const Input::RealControllerHolder* controller = GetMenuController();
    const u32 bmg = controller == nullptr || HasLAndR(*controller) ? BMG_FINDER_BOTTOM : BMG_FINDER_BOTTOM_WIIMOTE;
    if(bmg == this->bottomBmg) return;
    this->bottomBmg = bmg;
    this->bottomText->SetMessage(bmg);
}

//---------------- the cursor ----------------

void TrackFinder::GoTo(s32 track) {
    if(this->trackCount == 0) return;
    this->current = track;
    const s32 newTop = track / buttonCount * buttonCount;
    if(newTop != this->top) this->ShowPage(newTop);
    PushButton& button = this->buttons[track - newTop];
    if(this->controlsManipulatorManager.holders[0].curManipulator != &button.manipulator) button.Select(0); //plays its sound
    else this->PlaySound(SOUND_ID_BUTTON_SELECT, -1);
}

//up and down 1, left and right a column; past an end to it first, then round
void TrackFinder::Move(s32 distance) {
    if(this->trackCount == 0) return;
    const ControlManipulator* cursor = this->controlsManipulatorManager.holders[0].curManipulator;
    bool isOnTrack = false;
    for(s32 i = 0; i < buttonCount; ++i) if(cursor == &this->buttons[i].manipulator) {
        this->current = this->top + i;
        isOnTrack = true;
    }
    if(!isOnTrack || this->current >= this->trackCount) { //from an arrow or the back button: to the track the cursor was on last, on this page
        s32 track = this->current;
        if(track < this->top || track >= this->top + buttonCount) track = this->top;
        this->GoTo(track < this->trackCount ? track : this->trackCount - 1);
        return;
    }
    const s32 last = this->trackCount - 1;
    s32 track = this->current + distance;
    if(track < 0) track = this->current == 0 || distance == -1 ? last : 0;
    else if(track > last) track = this->current == last || distance == 1 ? 0 : last;
    this->GoTo(track);
}

void TrackFinder::GoToLetter(s32 direction) {
    if(this->trackCount == 0) return;
    s32 track = this->current;
    if(direction > 0) { //the next letter's first track
        const wchar_t letter = CupOrganizer::GetLetter(this->tracks[track]);
        while(track < this->trackCount && CupOrganizer::GetLetter(this->tracks[track]) == letter) ++track;
        if(track == this->trackCount) track = 0;
    }
    else { //this letter's, then the one's before
        if(track == 0) track = this->trackCount - 1;
        else if(CupOrganizer::GetLetter(this->tracks[track - 1]) != CupOrganizer::GetLetter(this->tracks[track])) --track;
        const wchar_t letter = CupOrganizer::GetLetter(this->tracks[track]);
        while(track > 0 && CupOrganizer::GetLetter(this->tracks[track - 1]) == letter) --track;
    }
    this->GoTo(track);
}

void TrackFinder::HandleDirections() {
    const u32* const held = this->controlsManipulatorManager.holders[0].info.pressTimes; //in frames, -1 for an action that isn't pressed
    if(CupOrganizer::IsRepeated(held[UP_PRESS], 4, 2)) this->Move(-1);
    else if(CupOrganizer::IsRepeated(held[DOWN_PRESS], 4, 2)) this->Move(1);
    else if(CupOrganizer::IsRepeated(held[LEFT_PRESS], 8, 4)) this->Move(-rowCount);
    else if(CupOrganizer::IsRepeated(held[RIGHT_PRESS], 8, 4)) this->Move(rowCount);
}

void TrackFinder::HandleShoulders() { //L and R, which the menus' actions don't have
    const Input::RealControllerHolder* controller = GetMenuController();
    if(controller == nullptr || !HasLAndR(*controller)) return;
    const bool isGCN = controller->curController->GetType() == GCN;
    const u16 left = isGCN ? static_cast<u16>(PAD::PAD_BUTTON_L) : static_cast<u16>(WPAD::WPAD_CL_TRIGGER_L);
    const u16 right = isGCN ? static_cast<u16>(PAD::PAD_BUTTON_R) : static_cast<u16>(WPAD::WPAD_CL_TRIGGER_R);
    const u16 pressed = controller->inputStates[0].buttonRaw & ~controller->inputStates[1].buttonRaw;
    if((pressed & left) != 0) this->GoToLetter(-1);
    else if((pressed & right) != 0) this->GoToLetter(1);
}

void TrackFinder::OnPlusPress(u32 hudSlotId) { //START or +
    if(!this->isClosing) this->GoToLetter(1);
}

//---------------- the buttons ----------------

void TrackFinder::OnButtonClick(PushButton& button, u32 hudSlotId) {
    if(this->isClosing) return;
    if(button.buttonId >= arrowId) { //a page, and the cursor stays on the arrow
        const s32 lastTop = (this->trackCount - 1) / buttonCount * buttonCount;
        s32 newTop = this->top + (button.buttonId == arrowId ? -buttonCount : buttonCount);
        if(newTop < 0) newTop = lastTop;
        else if(newTop > lastTop) newTop = 0;
        this->ShowPage(newTop);
        this->current = newTop;
        return;
    }
    const s32 track = this->top + button.buttonId;
    if(track < 0 || track >= this->trackCount) return; //the pointer finds hidden buttons too
    ExpCupSelect* cupSelect = GetCupSelect();
    if(cupSelect != nullptr) cupSelect->ShowTrack(this->tracks[track]);
    this->Close(0, button.GetAnimationFrameSize());
}

void TrackFinder::OnBackPress(u32 hudSlotId) {
    if(this->isClosing) return;
    this->PlaySound(SOUND_ID_BACK_PRESS, -1);
    this->Close(1, 0.0f);
}

void TrackFinder::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->Close(1, button.GetAnimationFrameSize());
}

void TrackFinder::Close(u32 animDirection, float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    this->nextPageId = PAGE_NONE;
    this->EndStateAnimated(animDirection, delay);
}

//Online the cup select below handles the vote timer's end, which can't happen under this page
void TrackFinder::BeforeControlUpdate() {
    const Pages::SELECTStageMgr* selectStageMgr = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    if(selectStageMgr != nullptr && this->currentState == STATE_ACTIVE && selectStageMgr->countdown.countdown <= closeBeforeVoteEnd) this->Close(1, 0.0f);
}

void TrackFinder::AfterControlUpdate() {
    if(this->currentState != STATE_ACTIVE || this->isClosing || !ExpSection::IsTopLayer(*this)) return;
    this->ShowBottomText();
    this->HandleDirections();
    this->HandleShoulders();
}

}//namespace UI
}//namespace Pulsar
