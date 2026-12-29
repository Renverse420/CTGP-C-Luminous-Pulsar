#include <core/nw4r/ut/Misc.hpp>
#include <core/System/SystemManager.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <MarioKartWii/UI/Page/Menu/CourseSelect.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuText.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <SlotExpansion/UI/CupIcons.hpp>
#include <SlotExpansion/UI/CTOrderPopup.hpp>
#include <SlotExpansion/UI/CupOrganizer.hpp>
#include <SlotExpansion/UI/TrackFinder.hpp>
#include <MarioKartWii/UI/Layout/ControlGroup.hpp>
#include <UI/UI.hpp>
#include <UI/SelectStage/VariantSelect.hpp>
#include <MarioKartWii/System/random.hpp>
#include <Settings/Settings.hpp>




//Create
namespace Pulsar {
namespace UI {

//With more players the hints stay beside the cups, where their lines would run under the left arrow: a little smaller. 4:3 has no room for them there
static const float hintScaleMulti = 0.8f;
static const float ctOrderHintWidth = 370.0f; //the CT order hint's text box (the layout's is 250): see CreateControl

ExpCupSelect::ExpCupSelect() {
    internControlCount += 4; //CupSelect's ctor gives 2 (its OnInit adds its backdrop, id 2, in some sections): the arrows, the random hint, the CT order hint, the finder's
    onRightArrowSelectHandler.subject = this;
    onRightArrowSelectHandler.ptmf = &ExpCupSelect::OnRightArrowSelect;
    onLeftArrowSelectHandler.subject = this;
    onLeftArrowSelectHandler.ptmf = &ExpCupSelect::OnLeftArrowSelect;
    onStartPressHandler.subject = this;
    onStartPressHandler.subject = this;
    onStartPressHandler.ptmf = &ExpCupSelect::OnStartPress;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &ExpCupSelect::OnBackPress;
    onSwitchPressHandler.subject = this;
    onSwitchPressHandler.ptmf = &ExpCupSelect::OnSwitchPress;
    randomizedId = PULSARID_NONE;
    ctOrderHintBmg = 0;
    ctOrderHintRandomX = 0.0f;
    ctOrderHintRandomY = 0.0f;
    isCTOrderPopupUp = false;
    hasNewLayout = false;
    isOrganizerWanted = false;
    isFinderWanted = false;
    isFinderUp = false;
    foundRow = -1;
    for (int i = 0; i < 3; ++i) wereBarsHidden[i] = false;
    this->controlsManipulatorManager.SetGlobalHandler(START_PRESS, onStartPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(SWITCH_PRESS, onSwitchPressHandler, false, false);

    CupsConfig* cupsConfig = CupsConfig::sInstance;
    cupsConfig->ToggleCTs(System::sInstance->IsContext(PULSAR_CT));
    this->UpdateArrows();
}

void ExpCupSelect::OnInit() {
    CupIcons::Load();
    Pages::CupSelect::OnInit();
}

void ExpCupSelect::OnDispose() {
    CupIcons::Release();
    Pages::CupSelect::OnDispose();
}

void ExpCupSelect::OnActivate() {
    this->randomizedId = PULSARID_NONE;
    this->hasNewLayout = false; //InitSelf (ExtCupSelectCupInitSelf) puts the cursor on lastSelectedCup
    this->isOrganizerWanted = false;
    this->isFinderWanted = false;
    this->foundRow = -1;
    //random makes them inaccessible; InitSelf (SetCupButtons) skips the ones past the cup count again
    for (u32 i = 0; i < cupButtonCount; ++i) GetCupButton(this->ctrlMenuCupSelectCup, i).manipulator.inaccessible = false;
    this->UpdateArrows(); //the CT order can have changed the cup count
    Pages::CupSelect::OnActivate();
    //what the last pages changed (the drift, the rules) is saved now, while a cup is being picked: the game does it once the menu is left, and
    //the next screen doesn't begin to load before it is done (0.2 seconds)
    SectionMgr::sInstance->rksysRequester->RequestSaveLicenseIfNewContent();
}

//Hidden, and skipped by the cursor, when all the cups fit on the page (a CT order with 10 cups or fewer, or a small pack)
void ExpCupSelect::UpdateArrows() {
    const bool hasArrows = CupsConfig::sInstance->GetTotalCupCount() > static_cast<int>(cupButtonCount);
    this->arrows.leftArrow.isHidden = !hasArrows;
    this->arrows.leftArrow.manipulator.inaccessible = !hasArrows;
    this->arrows.rightArrow.isHidden = !hasArrows;
    this->arrows.rightArrow.manipulator.inaccessible = !hasArrows;
}

//With 1 player, centered under the character. The model renderer draws it into the model control's 256x256 picture (model_set_p, at
//the center of its parent pane model_null), which the control places with its rest position (positionAndscale[1];
//ExtCourseSelectCupInitSelf moves it) and the renderer's table, set on model_null by NoteModelControl::InitSelf and SetPositionAnim:
//(-200, 60) at scale 1 in 4:3, (-160, 60) at scale 1.2 in 16:9 (ModelRendererValuesHolder::Init, the same for every character). The
//wheels are about 106 units under the picture's center at scale 1, so 121 is just under them, and the track finder's hint fits in above the bottom bar.
//With more players the characters are stacked or in quarters: the hint stays a line under the random hint
void ExpCupSelect::PlaceCTOrderHint() {
    float x = this->ctOrderHintRandomX;
    float y = this->ctOrderHintRandomY;
    if (this->extraControlNumber == 1 && this->modelPosition != nullptr) {
        const NoteModelControl& model = this->modelPosition[0];
        const nw4r::lyt::Pane* modelNull = model.layout.GetPaneByName("model_null");
        if (modelNull != nullptr) {
            const PositionAndScale& rest = model.positionAndscale[1]; //without the page's slide in and out ([2])
            x = rest.position.x + modelNull->trans.x * rest.scale.x;
            y = rest.position.y + modelNull->trans.y * rest.scale.z - 121.0f * modelNull->scale.z * rest.scale.z;
        }
    }
    PositionAndScale& place = this->ctOrderHint.positionAndscale[0];
    //Its text box stays on the screen, which is 608 units wide in control positions in 4:3 and 16:9: 16:9 spreads the positions over
    //its 832 wide screen while each control keeps its own aspect. It only matters in 4:3, where the character is nearer the edge
    const float spread = SystemManager::sInstance->isWideScreen == 1 ? 832.0f / 608.0f : 1.0f;
    const float halfWidth = (ctOrderHintWidth * place.scale.x / 2.0f + 6.0f) / spread;
    if (x < -304.0f + halfWidth) x = -304.0f + halfWidth;
    else if (x > 304.0f - halfWidth) x = 304.0f - halfWidth;
    if (place.position.x != x || place.position.y != y) {
        place.position.x = x;
        place.position.y = y;
        this->ctOrderHint.CalcPositions();
    }
    PositionAndScale& finderPlace = this->finderHint.positionAndscale[0];
    const float finderY = y - 29.0f * place.scale.x;
    if (finderPlace.position.x != x || finderPlace.position.y != finderY) {
        finderPlace.position.x = x;
        finderPlace.position.y = finderY;
        this->finderHint.CalcPositions();
    }
}

const Input::RealControllerHolder* GetMenuController() {
    const Input::RealControllerHolder* holder = SectionMgr::sInstance->pad.padInfos[0].controllerHolder;
    if (holder == nullptr || holder->curController == nullptr) return nullptr;
    return holder;
}

bool HasLAndR(const Input::RealControllerHolder& holder) {
    const ControllerType type = holder.curController->GetType();
    return type == CLASSIC || type == GCN;
}

//L+R, or - on a Wii Remote. Input::State's buttonRaw is the controller's own: PAD for the GameCube controller (GCNController::UpdateImpl
//also sets L and R from the analog triggers), WPAD_CL for the Classic Controller, WPAD for the Wii Remote
static bool IsCTOrderPressed() {
    const Input::RealControllerHolder* holder = GetMenuController();
    if (holder == nullptr) return false;
    const u16 held = holder->inputStates[0].buttonRaw;
    const u16 pressed = held & ~holder->inputStates[1].buttonRaw;
    u16 buttons;
    switch (holder->curController->GetType()) {
        case CLASSIC:
            buttons = WPAD::WPAD_CL_TRIGGER_L | WPAD::WPAD_CL_TRIGGER_R;
            break;
        case GCN:
            buttons = PAD::PAD_BUTTON_L | PAD::PAD_BUTTON_R;
            break;
        default:
            buttons = WPAD::WPAD_BUTTON_MINUS;
    }
    return (held & buttons) == buttons && (pressed & buttons) != 0; //all held, one of them just now
}

void ExpCupSelect::SetCTOrderPopupUp(bool isUp) {
    this->isCTOrderPopupUp = isUp;
    LayoutUIControl* const bars[3] ={ this->titleText, this->bottomText, &this->backButton };
    for (int i = 0; i < 3; ++i) {
        if (bars[i] == nullptr) continue;
        if (isUp) {
            this->wereBarsHidden[i] = bars[i]->isHidden;
            bars[i]->isHidden = true;
        }
        else bars[i]->isHidden = this->wereBarsHidden[i];
    }
    if (isUp) { //AfterControlUpdate shows them again once the popup is gone
        this->randomControl.isHidden = true;
        this->ctOrderHint.isHidden = true;
        this->finderHint.isHidden = true;
    }
}

void ExpCupSelect::SetFinderUp(bool isUp) {
    if (isUp == this->isFinderUp) return;
    this->isFinderUp = isUp;
    const ControlGroup& group = this->controlGroup;
    for (u32 i = 0; i < group.controlCount && i < maxHiddenCount; ++i) {
        UIControl* control = group.controlArray[i];
        if (control == nullptr) continue;
        if (isUp) this->wereControlsHidden[i] = control->isHidden;
        control->isHidden = isUp || this->wereControlsHidden[i];
    }
}

void ExpCupSelect::ShowTrack(u16 track) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    const s32 place = cupsConfig->FindShownPlace(track);
    if (place < 0) return;
    const u32 cup = place / 4;
    cupsConfig->lastSelectedCup = static_cast<PulsarCupId>(cup + PULSARCUPID_FIRSTCT);
    cupsConfig->lastSelectedCupButtonIdx = cup < cupButtonCount ? cup : cup & 1; //the first ones at their usual place, as the organizer
    cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(cupsConfig->lastSelectedCup, place % 4));
    this->ShowNewLayout();
    this->foundRow = place % 4;
}

//Like ExtCupSelectCupInitSelf and OnArrowSelect: the cups from lastSelectedCup at its place, and its tracks in the list. They change
//behind the popup; the cursor goes to that cup once the popup is gone (AfterControlUpdate)
void ExpCupSelect::ShowNewLayout() {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    CtrlMenuCupSelectCup& cups = this->ctrlMenuCupSelectCup;
    cups.curCupID = cupsConfig->lastSelectedCup;
    SetCupButtons(cups, this->GetPlayerBitfield());
    this->ctrlMenuCupSelectCourse.UpdateTrackList(cups.curCupID);
    this->UpdateArrows();
    this->hasNewLayout = true;
}


/*
    To the cup organizer and back, the characters go out and come in with the page, as to the ghost list: the game leaves them where they are
    for any other page (NoteModelControl::SetAnimationType), which then shows them too
*/
void ExpCupSelect::SlideModels() {
    if (this->nextPageId != static_cast<PageId>(CupOrganizer::id)) return;
    for (u32 i = 0; i < this->extraControlNumber; ++i) this->modelPosition[i].animationType = 1;
}

void ExpCupSelect::BeforeEntranceAnimations() {
    CupSelect::BeforeEntranceAnimations();
    if (this->animationDirection == 1) this->SlideModels(); //back from it: nextPageId is still where the page went last
}

void ExpCupSelect::BeforeExitAnimations() {
    CupSelect::BeforeExitAnimations();
    if (this->animationDirection == 0) this->SlideModels();
}

//Patch distance func to remove horizontal wrapping
static void CupSelectDistanceFunc(ControlsManipulatorManager* manipulator, u32 type) {
    if (CupsConfig::sInstance->GetCtsTrackCount() != 0) type = 1;
    manipulator->SetDistanceFunc(type);
}
kmCall(0x80841248, CupSelectDistanceFunc);

//The cup buttons in 5 columns, relative to ctrlMenuCupSelectCup (control/CupSelectNULL "CupSelectCupNULL": (80, 110) in 4:3, (100, 110)
//in 16:9). UIAssets' PULSelectCup.brctr (the game's CupSelectCup, renamed by the kmWrite24 in ExpansionUIMisc.cpp) has 4 columns 80 apart
//from -160; 5 fit between the arrows (CupsArrowL/R) 70 apart at 90% size, around the same middle (-40): in 4:3 a button's black border is
//then 67 wide and about 4 units from the arrows, in 16:9 (wider apart) about 6
static const float cupColumnX0 = -180.0f;
static const float cupColumnSpacing = 70.0f;
static const float cupRowY = 33.0f; //top row, the bottom one at -33
static const float cupButtonScale = 0.9f;

void ExpCupSelect::PlaceInCupGrid(UIControl& control, u32 idx) {
    PositionAndScale& place = control.positionAndscale[0];
    place.position.x = cupColumnX0 + cupColumnSpacing * static_cast<float>(idx / 2);
    place.position.y = (idx & 1) == 0 ? cupRowY : -cupRowY;
    place.scale.x = cupButtonScale;
    place.scale.z = cupButtonScale;
    control.CalcPositions();
}

//The brctr's variants also set when a button slides in and out with the page: Button0-3 (the left 2 columns) at once, Button4-7 (the right 2)
//a little later (delay 2). Its last column's variants, top and bottom, give the 5th the right half's delay; their positions are replaced anyway
const char* ExpCupSelect::GetExtraCupVariant(u32 idx) {
    return (idx & 1) == 0 ? "Button6" : "Button7";
}

PushButton& ExpCupSelect::GetCupButton(CtrlMenuCupSelectCup& cups, u32 idx) {
    return *static_cast<PushButton*>(cups.childrenGroup.controlArray[idx < 8 ? idx : idx + 1]); //child 8 is the control's movie
}

void ExpCupSelect::SetCupButtons(CtrlMenuCupSelectCup& cups, u32 playerBitfield) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    const u32 cupCount = static_cast<u32>(cupsConfig->GetTotalCupCount());
    if (cupsConfig->lastSelectedCupButtonIdx >= cupButtonCount || cupsConfig->lastSelectedCupButtonIdx >= cupCount) cupsConfig->lastSelectedCupButtonIdx = 0;
    for (u32 i = 0; i < cupButtonCount; ++i) {
        PushButton& button = GetCupButton(cups, i);
        const s32 offset = static_cast<s32>(i) - static_cast<s32>(cupsConfig->lastSelectedCupButtonIdx);
        const PulsarCupId id = cupsConfig->GetNextCupId(cupsConfig->lastSelectedCup, offset);
        button.buttonId = id;
        UpdateCupData(id, button);
        //with fewer cups than buttons the cup list would come round again: no player may use the extra ones, which the pointer check skips
        const bool isUsed = i < cupCount;
        button.isHidden = !isUsed;
        button.manipulator.inaccessible = !isUsed;
        button.SetPlayerBitfield(isUsed ? playerBitfield : 0);
        button.manipulator.enabledHudSlotsBitfield = button.localPlayerBitfield; //right away, when the page is already up (ShowNewLayout)
    }
}

void ExpCupSelect::AddExtraCupButtons(u32 localPlayerBitfield, u32 r8) {
    CtrlMenuCupSelectCup& cups = this->ctrlMenuCupSelectCup;
    for (u32 i = 8; i < cupButtonCount; ++i) { //as CtrlMenuCupSelectCup::Load makes its 8; their cups, texts and icons come in InitSelf
        PushButton& button = this->extraCupButtons[i - 8];
        cups.AddControl(i + 1, &button); //child 8 is the movie
        button.Load("button", "PULSelectCup", GetExtraCupVariant(i), localPlayerBitfield, r8, false); //placed below
        button.buttonId = i;
        button.SetOnClickHandler(cups.onCupButtonClickHandler, 0);
        button.SetOnSelectHandler(cups.onCupButtonSelectHandler);
    }
    for (u32 i = 0; i < cupButtonCount; ++i) PlaceInCupGrid(GetCupButton(cups, i), i);
}

//CtrlMenuCupSelectCup::Load makes 9 children, its 8 cup buttons and its movie: room for 2 more
static void InitCupChildren(UIControl* cups, u32 count) {
    cups->InitControlGroup(count + ExpCupSelect::cupButtonCount - 8);
}
kmCall(0x807e5700, InitCupChildren);

//...then, where it adds its movie (child 8), the cup buttons this page adds (children 9 and 10) and all 10 placed. Load keeps the
//localPlayerBitfield and r8 it gives its own buttons' PushButton::Load in r26 and r27
void AddCupMovieAndExtraCups(CtrlMenuCupSelectCup& cups, u32 childId, UIControl* movie, u32 localPlayerBitfield, u32 r8) {
    cups.AddControl(childId, movie);
    static_cast<ExpCupSelect*>(cups.parentGroup->GetParentPage<Pages::CupSelect>())->AddExtraCupButtons(localPlayerBitfield, r8);
}

asmFunc AddCupMovieAndExtraCupsWrapper() {
    ASM(
        nofralloc;
    mr r6, r26;
    mr r7, r27;
    b AddCupMovieAndExtraCups;
        )
}
kmCall(0x807e57f8, AddCupMovieAndExtraCupsWrapper);

//SheetSelect
UIControl* ExpCupSelect::CreateControl(u32 controlId) {
    if (controlId == 2) {
        this->AddControl(2, this->arrows, 0);
        arrows.SetRightArrowHandler(this->onRightArrowSelectHandler);
        arrows.SetLeftArrowHandler(this->onLeftArrowSelectHandler);
        const char* rightArrow = "CupsArrowR";
        const char* leftArrow = "CupsArrowL";
        arrows.Load(UI::buttonFolder, rightArrow, rightArrow, leftArrow, leftArrow, 1, 0, false);
        ++this->controlCount;
        return &this->arrows;
    }
    else if (controlId == 3) {
        this->AddControl(3, this->randomControl, 0);
        ControlLoader loader(&this->randomControl);
        loader.Load(UI::controlFolder, "PULInstruction", "RandomCup", nullptr);
        this->randomControl.SetMessage(BMG_RANDOM_CUP);
        return &this->randomControl;
    }
    //CupSelect::CreateControl only has ids 0-2, and 2 (its backdrop) is the arrows here
    else if (controlId == 4) {
        this->AddControl(4, this->ctOrderHint, 0);
        ControlLoader loader(&this->ctOrderHint);
        loader.Load(UI::controlFolder, "PULInstruction", "RandomCup", nullptr); //the random hint's look
        //"Press L+R for CT Layout" is about 350 units long and the layout's text boxes (close and its shadow close_sha) 250, which the
        //game squeezes a longer line into: wider boxes, still centered on the control
        const char* const textPanes[2] ={ "close", "close_sha" };
        for (int i = 0; i < 2; ++i) {
            nw4r::lyt::Pane* pane = this->ctOrderHint.layout.GetPaneByName(textPanes[i]);
            if (pane != nullptr) pane->size.x = ctOrderHintWidth;
        }
        PositionAndScale& place = this->ctOrderHint.positionAndscale[0];
        place.position.y -= 42.0f * place.scale.x; //about a line of its text at the variant's scale (0.6 in 4:3, 0.7 in 16:9)
        this->ctOrderHintRandomX = place.position.x;
        this->ctOrderHintRandomY = place.position.y;
        if (SectionMgr::sInstance->sectionParams->localPlayerCount > 1) {
            place.scale.x *= hintScaleMulti;
            place.scale.z *= hintScaleMulti;
        }
        this->ctOrderHint.CalcPositions();
        this->ctOrderHint.isHidden = true; //AfterControlUpdate shows it, with the text for the controller, and places it
        return &this->ctOrderHint;
    }
    else if (controlId == 5) {
        this->AddControl(5, this->finderHint, 0);
        ControlLoader loader(&this->finderHint);
        loader.Load(UI::controlFolder, "PULInstruction", "RandomCup", nullptr);
        const char* const textPanes[2] ={ "close", "close_sha" };
        for (int i = 0; i < 2; ++i) {
            nw4r::lyt::Pane* pane = this->finderHint.layout.GetPaneByName(textPanes[i]);
            if (pane != nullptr) pane->size.x = ctOrderHintWidth;
        }
        this->finderHint.SetMessage(BMG_FINDER_HINT);
        if (SectionMgr::sInstance->sectionParams->localPlayerCount > 1) {
            PositionAndScale& place = this->finderHint.positionAndscale[0]; //PlaceCTOrderHint places it under the other one
            place.scale.x *= hintScaleMulti;
            place.scale.z *= hintScaleMulti;
        }
        this->finderHint.isHidden = true;
        return &this->finderHint;
    }
    else return CupSelect::CreateControl(controlId);
}

void ExpCupSelect::OnRightArrowSelect(SheetSelectControl& control, u32 hudSlotId) {
    this->OnArrowSelect(2);
}

void ExpCupSelect::OnLeftArrowSelect(SheetSelectControl& control, u32 hudSlotId) {
    this->OnArrowSelect(-2);
}

void ExpCupSelect::OnArrowSelect(s32 direction) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    CtrlMenuCupSelectCup& cups = this->ctrlMenuCupSelectCup;
    cups.curCupID = cupsConfig->GetNextCupId(static_cast<PulsarCupId>(cups.curCupID), direction);
    this->ctrlMenuCupSelectCourse.UpdateTrackList(cups.curCupID);
    for (u32 i = 0; i < cupButtonCount; ++i) { //the arrows only show with more cups than buttons: every button is in use
        PushButton& button = GetCupButton(cups, i);
        const PulsarCupId nextId = cupsConfig->GetNextCupId(static_cast<PulsarCupId>(button.buttonId), direction);
        button.buttonId = nextId;
        this->UpdateCupData(nextId, button);
    }
}

bool ExpCupSelect::CanOpenLayer() const {
    return this->currentState == STATE_ACTIVE && ExpSection::IsTopLayer(*this) && this->randomizedId == PULSARID_NONE && !this->isOrganizerWanted && !this->isFinderWanted
        && !this->hasNewLayout && CupsConfig::sInstance->GetCtsTrackCount() != 0;
}

//X or Z (GameCube), X, ZR or - (Classic Controller). A Wii Remote's - is this too, which opens the CT Layout popup, and that has a button for the finder
void ExpCupSelect::OnSwitchPress(u32 hudSlotId) {
    const Input::RealControllerHolder* controller = GetMenuController();
    if (controller != nullptr && HasLAndR(*controller) && this->CanOpenLayer()) this->isFinderWanted = true;
}

void ExpCupSelect::OnStartPress(u32 hudSlotId) {
    const GameMode gamemode = Racedata::sInstance->menusScenario.settings.gamemode;
    const bool isValid = gamemode == MODE_TIME_TRIAL || gamemode == MODE_VS_RACE;
    if (isValid && this->randomizedId == -1) {
        this->randomizedId = CupsConfig::sInstance->RandomizeShownPosition(); //a place in the cups shown: AfterControlUpdate goes to its cup
        for (u32 i = 0; i < cupButtonCount; ++i) GetCupButton(this->ctrlMenuCupSelectCup, i).manipulator.inaccessible = true;
        this->arrows.leftArrow.manipulator.inaccessible = true;
        this->arrows.rightArrow.manipulator.inaccessible = true;
        this->backButton.Select(0);
    }
}

void ExpCupSelect::AfterControlUpdate() {
    CupSelect::AfterControlUpdate();
    if (this->isCTOrderPopupUp || this->isFinderUp) { //under the CT order popup, the hints stay hidden with the bars (SetCTOrderPopupUp)
        this->randomControl.isHidden = true;
        this->ctOrderHint.isHidden = true;
        this->finderHint.isHidden = true;
        //the characters show themselves again in every frame
        const ControlGroup& group = this->controlGroup;
        if (this->isFinderUp) for (u32 i = 0; i < group.controlCount && i < maxHiddenCount; ++i) if (group.controlArray[i] != nullptr) group.controlArray[i]->isHidden = true;
        return;
    }
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    const GameMode gamemode = Racedata::sInstance->menusScenario.settings.gamemode;
    const bool isValid = gamemode == MODE_TIME_TRIAL || gamemode == MODE_VS_RACE;
    if (!isValid) {
        this->randomControl.isHidden = true;
    }
    else {
        this->randomControl.isHidden = false;
        CtrlMenuCupSelectCup& cups = this->ctrlMenuCupSelectCup;
        if (this->randomizedId != PULSARID_NONE) {
            SheetSelectControl::SheetSelectButton* arrow;
            const u32 subtraHend = !cupsConfig->HasRegs() * 8;
            const u32 randomizedCupButtonIdx = CupsConfig::ConvertCup_PulsarIdToIdx(CupsConfig::ConvertCup_PulsarTrackToCup(this->randomizedId)) - subtraHend;
            const u32 button0Idx = CupsConfig::ConvertCup_PulsarIdToIdx(static_cast<PulsarCupId>(GetCupButton(cups, 0).buttonId)) - subtraHend;
            const u32 lastButtonIdx = CupsConfig::ConvertCup_PulsarIdToIdx(static_cast<PulsarCupId>(GetCupButton(cups, cupButtonCount - 1).buttonId)) - subtraHend;
            const u32 cupCount = cupsConfig->GetTotalCupCount();

            bool isCurOnScreen = false;
            for (u32 i = 0; i < cupButtonCount; ++i) {
                u32 cupIdx = (button0Idx + i) % cupCount;
                if (cupIdx == randomizedCupButtonIdx) isCurOnScreen = true;
            }
            u32 low = nw4r::ut::Abs<s32>(randomizedCupButtonIdx - button0Idx);
            low = nw4r::ut::Min(low, cupCount - low);
            u32 high = nw4r::ut::Abs<s32>(randomizedCupButtonIdx - lastButtonIdx);
            high = nw4r::ut::Min(high, cupCount - high);
            if (!isCurOnScreen) {
                if (high <= low) arrow = &this->arrows.rightArrow;
                else arrow = &this->arrows.leftArrow;
                arrow->HandleScroll(0, -1);
            }
            else {
                //its button: button i has the cup i after button 0's, round the list
                const u32 finalButtonIdx = (randomizedCupButtonIdx + cupCount - button0Idx) % cupCount;
                PushButton& cupButton = GetCupButton(cups, finalButtonIdx);
                cupButton.Select(0);
                cupButton.HandleClick(0, 0);
                Pages::CourseSelect* coursePage = SectionMgr::sInstance->curSection->Get<Pages::CourseSelect>();
                CourseButton& courseButton = coursePage->CtrlMenuCourseSelectCourse.courseButtons[this->randomizedId % 4];
                cupsConfig->SaveSelectedCourse(courseButton);
                //and a random variant, which the variant page starts its cursor on, as this one is on the track: the main track or
                //one of the variants the page lists (it remembers a track's last pick, and starts on it)
                const PulsarId randomTrack = cupsConfig->GetSelected();
                if (randomTrack != PULSARID_NONE && !CupsConfig::IsReg(randomTrack) && cupsConfig->GetTrack(randomTrack).variantCount > 0) {
                    u32 choices = cupsConfig->GetTrack(randomTrack).variantCount + 1;
                    if (choices > VariantSelect::maxButtons) choices = VariantSelect::maxButtons;
                    Random random;
                    cupsConfig->SetLastSelectedVariant(randomTrack, static_cast<u8>(random.NextLimited(choices)));
                }
                courseButton.Select(0);
                //coursePage->CtrlMenuCourseSelectCourse.courseButtons[this->randomizedId % 4].HandleClick(0, -1);
                this->randomizedId = PULSARID_NONE;
                for (u32 i = 0; i < cupButtonCount; ++i) GetCupButton(cups, i).manipulator.inaccessible = i >= cupCount; //past the cups: hidden
                this->arrows.leftArrow.manipulator.inaccessible = cupsConfig->GetCtsTrackCount() == 0; //keep the arrows inaccessible if there are no cts
                this->arrows.rightArrow.manipulator.inaccessible = cupsConfig->GetCtsTrackCount() == 0; //keep the arrows inaccessible if there are no cts

            }

        }
    }

    //The CT order popup's hint, with CTs (not in battles): L+R, or - for a Wii Remote, which has no L and R
    const Input::RealControllerHolder* controller = GetMenuController();
    const bool hasCTs = cupsConfig->GetCtsTrackCount() != 0;
    this->ctOrderHint.isHidden = !hasCTs || controller == nullptr || (this->extraControlNumber > 1 && SystemManager::sInstance->isWideScreen != 1);
    if (!this->ctOrderHint.isHidden) {
        this->PlaceCTOrderHint();
        const u32 hintBmg = HasLAndR(*controller) ? BMG_CT_ORDER_HINT : BMG_CT_ORDER_HINT_WIIMOTE;
        if (hintBmg != this->ctOrderHintBmg) { //the player can change controllers
            this->ctOrderHint.SetMessage(hintBmg);
            this->ctOrderHintBmg = hintBmg;
        }
    }
    this->finderHint.isHidden = this->ctOrderHint.isHidden || !HasLAndR(*controller);

    //The CT order popup: only from this page when it is the one up and idle, and with CTs (not in battles)
    if (this->currentState != STATE_ACTIVE || !ExpSection::IsTopLayer(*this) || this->randomizedId != PULSARID_NONE) return;
    if (this->isOrganizerWanted) { //the popup is gone after its Edit Custom
        this->isOrganizerWanted = false;
        this->nextPageId = static_cast<PageId>(CupOrganizer::id);
        this->EndStateAnimated(0, 0.0f);
    }
    else if (this->isFinderWanted) { //X, or the popup is gone after its Find a Track
        this->isFinderWanted = false;
        if (ExpSection::GetSection()->GetPulPage<TrackFinder>() != nullptr) this->AddPageLayer(static_cast<PageId>(TrackFinder::id), 0);
    }
    else if (this->hasNewLayout) { //the popup is gone after a new order: the cursor on its first cup, which the track list shows
        this->hasNewLayout = false;
        PushButton& cupButton = GetCupButton(this->ctrlMenuCupSelectCup, cupsConfig->lastSelectedCupButtonIdx);
        cupButton.Select(0);
        if (this->foundRow >= 0) { //the finder's track: on to its page, as random goes there
            cupButton.HandleClick(0, 0);
            Pages::CourseSelect* coursePage = SectionMgr::sInstance->curSection->Get<Pages::CourseSelect>();
            CourseButton& courseButton = coursePage->CtrlMenuCourseSelectCourse.courseButtons[this->foundRow];
            cupsConfig->SaveSelectedCourse(courseButton);
            courseButton.Select(0);
            this->foundRow = -1;
        }
    }
    else if (cupsConfig->GetCtsTrackCount() != 0 && IsCTOrderPressed()) {
        CTOrderPopup* popup = ExpSection::GetSection()->GetPulPage<CTOrderPopup>();
        if (popup == nullptr) return;
        popup->SetPurpose(CTOrderPopup::PURPOSE_PICK);
        this->AddPageLayer(static_cast<PageId>(CTOrderPopup::id), 0);
    }
}

void ExpCupSelect::OnBackPress(u32 hudSlotId) {
    this->randomizedId = PULSARID_NONE;
    CupSelect::OnBackPress(hudSlotId);
}

//Disable movies
void ExpCupSelect::OnMoviesActivate(u32 r4) {}

kmWrite32(0x808404f8, 0x60000000);

//brlyt TPL stuff
const char* regCupNames[8] ={ "kinoko", "koura", "flower", "banana", "star", "konoha", "oukan", "thunder" };



//How many cup icons the pack's menus have: UIAssets' button/timg/icon_000.tpl, 001 and so on (Luminous Redux 144, CTGP Classic 100). Looked up once
static u32 GetIconCount(const LayoutUIControl& control) {
    static u32 count = 0;
    if(count != 0) return count;
    u32 low = 0, high = 1000; //the first one that isn't there is one of these
    while(low < high) {
        const u32 middle = (low + high) / 2;
        char name[0x10];
        snprintf(name, sizeof(name), "icon_%03d.tpl", middle);
        if(control.layout.resources->multiArcResourceAccessor.GetResource(lyt::res::RESOURCETYPE_TEXTURE, name) != nullptr) low = middle + 1;
        else high = middle;
    }
    count = low; //0: a control without them, the next one is asked again
    return low != 0 ? low : 1;
}

void ExpCupSelect::UpdateCupData(PulsarCupId pulsarCupId, LayoutUIControl& control, bool isPlayers) {
    u32 bmgId;
    char tplName[0x20];
    const u32 realCupId = isPlayers ? CupsConfig::ConvertCup_PulsarIdToRealId(pulsarCupId) : CupsConfig::sInstance->GetCupNumber(pulsarCupId);
    if (CupsConfig::IsRegCup(pulsarCupId)) {
        snprintf(tplName, 0x20, "tt_cup_icon_%s_00.tpl", &cupTPLs[realCupId][8]);
        bmgId = BMG_REGCUPS;
    }
    else {
        //one of the pack's menus for each CT cup; a cup past them gets an earlier one, unless it has its own (CupIcons)
        snprintf(tplName, 0x20, "icon_%03d.tpl", realCupId % GetIconCount(control));
        bmgId = BMG_CUPS;
    }
    control.SetMessage(bmgId + realCupId);
    ChangeImage(control, "icon", tplName);
    ChangeImage(control, "icon_light_01", tplName);
    ChangeImage(control, "icon_light_02", tplName);
    static const char* const iconPanes[3] ={ "icon", "icon_light_01", "icon_light_02" };
    if (!CupsConfig::IsRegCup(pulsarCupId)) CupIcons::Set(control, realCupId, iconPanes, 3); //a changed one, or a new cup's: they have a file of their own
}



}//namespace UI
}//namespace Pulsar