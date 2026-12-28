#include <SlotExpansion/UI/CupOrganizer.hpp>
#include <SlotExpansion/UI/CTOrderPopup.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/CustomLayout.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuText.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>

namespace Pulsar {
namespace UI {

enum OrganizerButtonId { //the back button has -100
    BUTTON_SLOT = 0, //+ place
    BUTTON_ROW = 10, //+ row
    BUTTON_CUP_PREVIOUS = 30, //the arrows, in this order
    BUTTON_CUP_NEXT,
    BUTTON_LIST_PREVIOUS,
    BUTTON_LIST_NEXT
};

static const SoundIDs SOUND_ID_TAKEN_OUT = static_cast<SoundIDs>(0x18); //the number pads' Delete
static const u32 framesBeforeSave = 120;
static const u32 trackNameChars = 48; //the longest name has 34

//Places in the 608 x 456 the menus' positions count in, which 16:9 spreads sideways while the controls keep their shape
static const float cupX = -148.0f;
static const float listX = 148.0f;
static const float iconY = 98.0f;
static const float slotTopY = 43.0f;
static const float slotSpacing = 32.0f;
static const float slotScale = 0.72f;
static const float rowTopY = 119.0f;
static const float rowSpacing = 28.5f;
static const float rowScale = 0.72f;
static const float arrowScale = 0.42f;
static const float cupArrowDistance = 78.0f;
static const float helpTopY = -93.0f;
static const float helpSpacing = 18.0f;
static const float helpScale = 0.44f;

const GX::ColorS10 CupOrganizer::noFill ={ 0, 0, 0, 0 };
static const GX::ColorS10 usedFill ={ 26, 36, 140, 255 }; //a track that is in a cup
static const GX::ColorS10 targetFill ={ 190, 88, 0, 255 }; //the place the list's track goes to
const GX::ColorS10 CupOrganizer::arrowFill ={ 150, 24, 28, 255 };

bool CupOrganizer::IsSection(SectionId id) {
    return (id >= SECTION_SINGLE_P_FROM_MENU && id <= SECTION_SINGLE_P_CHAN_RACE_GHOST) || id == SECTION_LOCAL_MULTIPLAYER;
}

CupOrganizer::CupOrganizer() : cup(0), slot(0), top(0), row(0), isInList(false), isPopupUp(false), isClosing(false), isChanged(false),
framesToSave(0) {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = slotCount + rowCount + arrowCount + 1 + helpCount;
    extraControlNumber = 0;
    extraControlype = 0; //no models (Menu::OnInit)
    curMovieCount = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_ORGANIZER_TITLE;
    nextPageId = PAGE_CUP_SELECT;
    prevPageId = PAGE_CUP_SELECT;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    controlCount = 0;
    for(u32 i = 0; i < helpCount; ++i) helpBmgs[i] = 0;
    for(u32 i = 0; i < 3; ++i) wereBarsHidden[i] = false;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &CupOrganizer::OnButtonClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &CupOrganizer::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &CupOrganizer::OnButtonDeselect;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &CupOrganizer::OnBackButtonClick;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &CupOrganizer::OnBackPress;
    onStartPressHandler.subject = this;
    onStartPressHandler.ptmf = &CupOrganizer::OnPlusPress;
    onSwitchPressHandler.subject = this;
    onSwitchPressHandler.ptmf = &CupOrganizer::OnSwitchPress;
    onDirectionPressHandler.subject = this;
    onDirectionPressHandler.ptmf = &CupOrganizer::OnDirectionPress;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(START_PRESS, this->onStartPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(SWITCH_PRESS, this->onSwitchPressHandler, false, false);
    for(int action = UP_PRESS; action <= RIGHT_PRESS; ++action) {
        this->controlsManipulatorManager.SetGlobalHandler(static_cast<Action>(action), this->onDirectionPressHandler, false, false);
    }
}

void CupOrganizer::OnInit() {
    Menu::OnInit();
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);
}

static void Place(UIControl& control, float x, float y, float scale) {
    PositionAndScale& place = control.positionAndscale[0];
    place.position.x = x;
    place.position.y = y;
    place.position.z = 0.0f;
    place.scale.x = scale;
    place.scale.z = scale;
    control.CalcPositions();
}

//The inside of a place's or a row's button, black_base: the course select shows it clear too (on its own it is a checker pattern). None of the
//button's animations touches it
void CupOrganizer::SetFill(PushButton& button, const GX::ColorS10& color) {
    nw4r::lyt::Pane* pane = button.layout.GetPaneByName("black_base");
    if(pane == nullptr) return;
    nw4r::lyt::Material* material = pane->GetMaterial();
    material->tevColours[0] = color;
    material->tevColours[1] = color;
}

UIControl* CupOrganizer::CreateExternalControl(u32 id) {
    return nullptr;
}

UIControl* CupOrganizer::CreateControl(u32 id) {
    TextBoxChars chars(trackNameChars);
    if(id < slotCount + rowCount) {
        const bool isSlot = id < slotCount;
        const u32 idx = isSlot ? id : id - slotCount;
        PushButton& button = isSlot ? this->slots[idx] : this->rows[idx];
        this->AddControl(this->controlCount++, button, 0);
        button.Load(UI::buttonFolder, "CourseSelectCourse", "Button0", this->activePlayerBitfield, 0, false);
        button.buttonId = (isSlot ? BUTTON_SLOT : BUTTON_ROW) + idx;
        this->SetButtonHandlers(button);
        if(isSlot) Place(button, cupX, slotTopY - slotSpacing * static_cast<float>(idx), slotScale);
        else Place(button, listX, rowTopY - rowSpacing * static_cast<float>(idx), rowScale);
        SetFill(button, noFill);
        return &button;
    }
    id -= slotCount + rowCount;
    if(id < arrowCount) {
        PushButton& arrow = this->arrows[id];
        const bool isNext = (id & 1) != 0;
        this->AddControl(this->controlCount++, arrow, 0);
        if(id < 2) { //the cup's: the cup select's arrows
            const char* ctrName = isNext ? "CupsArrowR" : "CupsArrowL";
            arrow.Load(UI::buttonFolder, ctrName, ctrName, this->activePlayerBitfield, 0, false);
            Place(arrow, cupX + (isNext ? cupArrowDistance : -cupArrowDistance), iconY, arrowScale);
        }
        else { //the list's, at the user's request: a button like the tracks' above and under them, a row apart, with a triangle, red inside
            arrow.Load(UI::buttonFolder, "CourseSelectCourse", "Button0", this->activePlayerBitfield, 0, false);
            const float listEndY = rowTopY - rowSpacing * static_cast<float>(rowCount - 1);
            Place(arrow, listX, isNext ? listEndY - rowSpacing : rowTopY + rowSpacing, rowScale);
            SetFill(arrow, arrowFill);
            arrow.SetMessage(isNext ? BMG_ORGANIZER_DOWN : BMG_ORGANIZER_UP);
        }
        arrow.buttonId = BUTTON_CUP_PREVIOUS + id;
        this->SetButtonHandlers(arrow);
        return &arrow;
    }
    id -= arrowCount;
    if(id == 0) { //the course select's big cup icon with its number, without its frame and its stripe
        const char* anims[] ={ "Loop", "Loop", nullptr, "Fuchi", "fuchi_off", nullptr, "SelectIn", "SelectStop", nullptr,
            "OK", "OKStop", nullptr, nullptr };
        this->AddControl(this->controlCount++, this->cupIcon, 0);
        ControlLoader loader(&this->cupIcon);
        loader.Load(UI::buttonFolder, "PULrseSelectCup", "Button0", anims);
        for(u32 group = 0; group < 4; ++group) this->cupIcon.animator.GetAnimationGroupById(group).PlayAnimationAtFrame(0, 0.0f);
        this->cupIcon.SetPaneVisibility("check_null", false);
        Place(this->cupIcon, cupX, iconY, 1.0f);
        return &this->cupIcon;
    }
    --id;
    if(id < helpCount) {
        LayoutUIControl& line = this->help[id];
        this->AddControl(this->controlCount++, line, 0);
        ControlLoader loader(&line);
        loader.Load(UI::controlFolder, "PULInstruction", "RandomCup", nullptr); //the cup select's hints' look
        const char* const textPanes[2] ={ "close", "close_sha" };
        for(u32 i = 0; i < 2; ++i) { //wider boxes, as ExpCupSelect's: the game squeezes a longer line into them
            nw4r::lyt::Pane* pane = line.layout.GetPaneByName(textPanes[i]);
            if(pane != nullptr) pane->size.x = 600.0f;
        }
        Place(line, cupX, helpTopY - helpSpacing * static_cast<float>(id), helpScale);
        return &line;
    }
    return nullptr;
}

void CupOrganizer::SetButtonHandlers(PushButton& button) {
    if(button.buttonId == -100) button.SetOnClickHandler(this->onBackButtonClickHandler, 0); //Menu's back button
    else button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

int CupOrganizer::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int CupOrganizer::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& CupOrganizer::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

//On the cup the cup select was on if it showed these cups, else on the first one
void CupOrganizer::OnActivate() {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const u8 layout = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_MENU, SETTINGMENU_RADIO_LAYOUT);
    this->cup = 0;
    if(layout == MENUSETTING_LAYOUT_CUSTOM && !CupsConfig::IsRegCup(cupsConfig->lastSelectedCup)) {
        const u32 shown = cupsConfig->lastSelectedCup - PULSARCUPID_FIRSTCT;
        if(shown < this->GetShownCupCount()) this->cup = shown;
    }
    this->slot = 0;
    this->top = 0;
    this->row = 0;
    this->isInList = false;
    this->isPopupUp = false;
    this->isClosing = false;
    this->isChanged = false;
    this->framesToSave = 0;
    this->nextPageId = PAGE_CUP_SELECT;
    this->ShowCup();
    this->ShowList();
    this->ShowHelp();
    //Menu::OnActivate can put the cursor on the back button (a page without extern controls), so the cursor is set after it
    MenuInteractable::OnActivate();
    this->slots[0].SelectInitial(0);
}

//---------------- what it shows ----------------

s32 CupOrganizer::GetListCount() const {
    return CupsConfig::sInstance->GetAlphabeticalCount();
}

s32 CupOrganizer::GetShownRowCount() const { //a small pack can have fewer tracks than the list has rows
    const s32 count = this->GetListCount();
    return count < static_cast<s32>(rowCount) ? count : static_cast<s32>(rowCount);
}

u32 CupOrganizer::GetShownCupCount() const {
    const u32 count = CustomLayout::GetUsedCupCount() + 1;
    return count < CustomLayout::GetCupCount() ? count : CustomLayout::GetCupCount();
}

void CupOrganizer::ShowCup() {
    ExpCupSelect::UpdateCupData(static_cast<PulsarCupId>(this->cup + PULSARCUPID_FIRSTCT), this->cupIcon, true);
    for(u32 i = 0; i < slotCount; ++i) {
        const u16 track = CustomLayout::GetTrack(this->cup * 4 + i);
        this->slots[i].SetMessage(track == CupsConfig::emptyPlace ? BMG_ORGANIZER_EMPTY : BMG_TRACKS + track);
    }
    this->ShowSlotColors();
    for(u32 i = 0; i < 2; ++i) this->arrows[i].isHidden = this->GetShownCupCount() <= 1;
    u32 usedCups = 0;
    for(u32 i = 0; i < CustomLayout::GetCupCount(); ++i) if(!CustomLayout::IsCupEmpty(i)) ++usedCups;
    Text::Info info;
    info.intToPass[0] = CustomLayout::GetTrackCount();
    info.intToPass[1] = usedCups;
    this->bottomText->SetMessage(BMG_ORGANIZER_COUNT, &info);
}

void CupOrganizer::ShowSlotColors() {
    for(u32 i = 0; i < slotCount; ++i) SetFill(this->slots[i], this->isInList && i == this->slot ? targetFill : noFill);
}

void CupOrganizer::ShowList() {
    const s32 count = this->GetListCount();
    for(u32 i = 0; i < rowCount; ++i) {
        PushButton& button = this->rows[i];
        const s32 idx = this->top + i;
        button.isHidden = idx >= count;
        if(idx >= count) continue;
        const u16 track = CupsConfig::sInstance->GetAlphabeticalTrack(idx);
        button.SetMessage(BMG_TRACKS + track);
        SetFill(button, CustomLayout::HasTrack(track) ? usedFill : noFill);
    }
    for(u32 i = 2; i < arrowCount; ++i) this->arrows[i].isHidden = count <= static_cast<s32>(rowCount);
}

//What the buttons do where the cursor is, by player 1's controller: X and START on a GameCube controller, - and + on the others, and L and R
//on the two that have them (a GameCube controller, a Classic Controller)
void CupOrganizer::ShowHelp() {
    const Input::RealControllerHolder* controller = GetMenuController();
    if(controller == nullptr) return; //the texts stay
    const bool isGCN = controller->curController->GetType() == GCN;
    const bool isOwnLast = this->isInList ? HasLAndR(*controller) : isGCN;
    const u32 base = this->isInList ? BMG_ORGANIZER_HELP_LIST : BMG_ORGANIZER_HELP_CUP;
    const u32 bmgs[helpCount] ={ base, base + (isGCN ? 1 : 2), base + 3, base + (isOwnLast ? 4 : 5) };
    for(u32 i = 0; i < helpCount; ++i) {
        if(this->helpBmgs[i] == bmgs[i]) continue;
        this->helpBmgs[i] = bmgs[i];
        this->help[i].SetMessage(bmgs[i]);
    }
}

//---------------- the cursor ----------------

bool CupOrganizer::HasPointer() const {
    return this->controlsManipulatorManager.holders[0].info.isPointerActive;
}

s32 CupOrganizer::GetCursorSlot() const {
    const ControlManipulator* current = this->controlsManipulatorManager.holders[0].curManipulator;
    for(u32 i = 0; i < slotCount; ++i) if(current == &this->slots[i].manipulator) return i;
    return -1;
}

s32 CupOrganizer::GetCursorRow() const {
    const ControlManipulator* current = this->controlsManipulatorManager.holders[0].curManipulator;
    for(u32 i = 0; i < rowCount; ++i) if(current == &this->rows[i].manipulator) return i;
    return -1;
}

void CupOrganizer::MoveCursor(PushButton& button) {
    if(!this->HasPointer()) button.Select(0);
}

//a direction that is held: at once, again after a third of a second, and faster after a second and a half
bool CupOrganizer::IsRepeated(s32 framesHeld, s32 slow, s32 fast) {
    if(framesHeld <= 0) return framesHeld == 0;
    if(framesHeld < 20) return false;
    return framesHeld < 90 ? (framesHeld - 20) % slow == 0 : framesHeld % fast == 0;
}

void CupOrganizer::HandleDirections() {
    const u32* const held = this->controlsManipulatorManager.holders[0].info.pressTimes; //in frames, -1 for an action that isn't pressed
    const s32 up = held[UP_PRESS];
    const s32 down = held[DOWN_PRESS];
    const s32 left = held[LEFT_PRESS];
    const s32 right = held[RIGHT_PRESS];
    if(this->isInList) {
        if(IsRepeated(up, 4, 2)) this->MoveInList(-1);
        else if(IsRepeated(down, 4, 2)) this->MoveInList(1);
        else if(IsRepeated(left, 8, 4)) this->TurnPage(-1);
        else if(IsRepeated(right, 8, 4)) this->TurnPage(1);
    }
    else {
        if(IsRepeated(up, 15, 15)) this->MoveInCup(-1);
        else if(IsRepeated(down, 15, 15)) this->MoveInCup(1);
        else if(IsRepeated(left, 8, 4)) this->ChangeCup(-1);
        else if(IsRepeated(right, 8, 4)) this->ChangeCup(1);
    }
}

//L and R, which the menus' actions don't have: another letter in the list, 10 cups further on the cup
void CupOrganizer::HandleShoulders() {
    const Input::RealControllerHolder* controller = GetMenuController();
    if(controller == nullptr || !HasLAndR(*controller)) return;
    const bool isGCN = controller->curController->GetType() == GCN;
    const u16 left = isGCN ? static_cast<u16>(PAD::PAD_BUTTON_L) : static_cast<u16>(WPAD::WPAD_CL_TRIGGER_L);
    const u16 right = isGCN ? static_cast<u16>(PAD::PAD_BUTTON_R) : static_cast<u16>(WPAD::WPAD_CL_TRIGGER_R);
    const u16 pressed = controller->inputStates[0].buttonRaw & ~controller->inputStates[1].buttonRaw;
    s32 direction = 0;
    if((pressed & left) != 0) direction = -1;
    else if((pressed & right) != 0) direction = 1;
    if(direction == 0) return;
    if(this->isInList) this->GoToLetter(direction);
    else this->ChangeCup(direction * 10);
}

//the 4 places, then the back button, round and round
void CupOrganizer::MoveInCup(s32 direction) {
    const s32 stops = slotCount + 1;
    s32 idx = this->GetCursorSlot();
    if(idx < 0) {
        const bool isOnBack = this->controlsManipulatorManager.holders[0].curManipulator == &this->backButton.manipulator;
        idx = isOnBack ? static_cast<s32>(slotCount) : static_cast<s32>(this->slot) - direction; //from an arrow or the list: to the last place
    }
    idx = (idx + direction + stops) % stops;
    if(idx == static_cast<s32>(slotCount)) {
        this->backButton.Select(0);
        return;
    }
    this->slot = idx;
    this->slots[idx].Select(0);
}

void CupOrganizer::ChangeCup(s32 direction) {
    const s32 count = this->GetShownCupCount();
    if(count <= 1) return;
    const s32 current = this->cup;
    s32 next = current + direction;
    if(direction > 1 || direction < -1) { //several cups: to the first or the last one before it goes round
        if(next < 0) next = current == 0 ? count - 1 : 0;
        else if(next >= count) next = current == count - 1 ? 0 : count - 1;
    }
    this->cup = (next + count) % count;
    this->ShowCup();
    this->PlaySound(direction > 0 ? SOUND_ID_RIGHT_ARROW_PRESS : SOUND_ID_LEFT_ARROW_PRESS, -1);
}

void CupOrganizer::ShowListFrom(s32 newTop, u32 newRow) {
    const bool isScrolled = newTop != this->top;
    this->top = newTop;
    this->row = newRow;
    if(isScrolled) this->ShowList();
    PushButton& button = this->rows[newRow];
    if(this->controlsManipulatorManager.holders[0].curManipulator != &button.manipulator) button.Select(0); //plays its sound
    else this->PlaySound(SOUND_ID_BUTTON_SELECT, -1);
}

void CupOrganizer::MoveInList(s32 direction) {
    const s32 count = this->GetListCount();
    const s32 shown = this->GetShownRowCount();
    if(count == 0) return;
    const s32 cursorRow = this->GetCursorRow();
    s32 idx = this->top + this->row; //from an arrow or the back button: to the last row
    if(cursorRow >= 0) idx = this->top + cursorRow + direction;
    idx = (idx + count) % count;
    s32 newTop = this->top;
    if(idx < newTop) newTop = idx;
    else if(idx >= newTop + shown) newTop = idx - shown + 1;
    this->ShowListFrom(newTop, idx - newTop);
}

//a page further; on the first or last page to its end, then round
void CupOrganizer::TurnPage(s32 direction) {
    const s32 shown = this->GetShownRowCount();
    const s32 lastTop = this->GetListCount() - shown;
    if(shown == 0) return;
    const s32 lastRow = shown - 1;
    s32 newTop = this->top + direction * static_cast<s32>(rowCount);
    s32 newRow = this->row;
    if(newTop < 0) {
        newTop = 0;
        if(this->top == 0) {
            if(newRow == 0) {
                newTop = lastTop;
                newRow = lastRow;
            }
            else newRow = 0;
        }
    }
    else if(newTop > lastTop) {
        newTop = lastTop;
        if(this->top == lastTop) {
            if(newRow == lastRow) {
                newTop = 0;
                newRow = 0;
            }
            else newRow = lastRow;
        }
    }
    this->ShowListFrom(newTop, newRow);
}

//a name's first letter, after the escapes before it (0x1A, then the escape's size in bytes); anything but A to Z counts as one letter
wchar_t CupOrganizer::GetLetter(u16 track) {
    const wchar_t* name = GetCustomMsg(BMG_TRACKS + track);
    if(name == nullptr) return L'#';
    while(*name == 0x1A) {
        const u8 size = reinterpret_cast<const u8*>(name)[2];
        if(size < 4 || (size & 1) != 0) return L'#'; //not an escape the game reads either
        name = reinterpret_cast<const wchar_t*>(reinterpret_cast<const u8*>(name) + size);
    }
    wchar_t letter = *name;
    if(letter >= L'a' && letter <= L'z') letter -= L'a' - L'A';
    return letter >= L'A' && letter <= L'Z' ? letter : L'#';
}

static wchar_t GetListLetter(s32 idx) { return CupOrganizer::GetLetter(CupsConfig::sInstance->GetAlphabeticalTrack(idx)); }

//forward to the next letter's first track, back to this letter's, then to the one's before; round and round
void CupOrganizer::GoToLetter(s32 direction) {
    const s32 count = this->GetListCount();
    if(count == 0) return;
    s32 idx = this->top + this->row;
    if(direction > 0) {
        const wchar_t letter = GetListLetter(idx);
        while(idx < count && GetListLetter(idx) == letter) ++idx;
        if(idx == count) idx = 0;
    }
    else {
        if(idx == 0) idx = count - 1;
        else if(GetListLetter(idx - 1) != GetListLetter(idx)) --idx;
        const wchar_t letter = GetListLetter(idx);
        while(idx > 0 && GetListLetter(idx - 1) == letter) --idx;
    }
    const s32 lastTop = count - this->GetShownRowCount();
    const s32 newTop = idx < lastTop ? idx : lastTop;
    this->ShowListFrom(newTop, idx - newTop);
}

//The list, for the place's track: on the one it has, or where it was
void CupOrganizer::GoToList() {
    const s32 shown = this->GetShownRowCount();
    if(shown == 0) return;
    this->isInList = true;
    this->ShowSlotColors();
    this->ShowHelp();
    const u16 track = CustomLayout::GetTrack(this->GetPlace());
    if(track != CupsConfig::emptyPlace && !this->HasPointer()) {
        const s32 count = this->GetListCount();
        s32 idx = 0;
        while(idx < count - 1 && CupsConfig::sInstance->GetAlphabeticalTrack(idx) != track) ++idx;
        if(idx < this->top || idx >= this->top + shown) { //not shown yet: in the middle
            s32 newTop = idx - shown / 2;
            if(newTop > count - shown) newTop = count - shown;
            if(newTop < 0) newTop = 0;
            this->top = newTop;
            this->ShowList();
        }
        this->row = idx - this->top;
    }
    this->MoveCursor(this->rows[this->row]);
}

void CupOrganizer::GoToCup() {
    this->isInList = false;
    this->ShowSlotColors();
    this->ShowHelp();
    this->MoveCursor(this->slots[this->slot]);
}

//---------------- the changes ----------------

void CupOrganizer::MarkChanged() {
    this->isChanged = true;
    this->framesToSave = framesBeforeSave;
    this->ShowCup();
    this->ShowList();
}

void CupOrganizer::PutTrack(u32 idx) {
    const u32 place = this->GetPlace();
    bool isDone = CustomLayout::GetTrack(place) != CupsConfig::emptyPlace; //one was replaced
    CustomLayout::SetTrack(place, CupsConfig::sInstance->GetAlphabeticalTrack(idx));
    if(!isDone) { //on to the cup's next empty place, also from the last one to the first, or to the next cup if it is an empty one
        u32 next = 1;
        while(next < slotCount && CustomLayout::GetTrack(this->cup * 4 + (this->slot + next) % slotCount) != CupsConfig::emptyPlace) ++next;
        if(next < slotCount) this->slot = (this->slot + next) % slotCount;
        else if(this->cup + 1 < CustomLayout::GetCupCount() && CustomLayout::IsCupEmpty(this->cup + 1)) {
            ++this->cup;
            this->slot = 0;
        }
        else isDone = true;
    }
    this->MarkChanged();
    if(isDone) this->GoToCup();
}

void CupOrganizer::OnLayoutChanged() {
    this->cup = 0;
    this->MarkChanged();
}

//X, Z or -: the place or the track the cursor is on
void CupOrganizer::OnSwitchPress(u32 hudSlotId) {
    if(this->isClosing) return;
    const s32 cursorSlot = this->GetCursorSlot();
    const s32 cursorRow = this->GetCursorRow();
    bool isTakenOut = false;
    if(cursorSlot >= 0) {
        this->slot = cursorSlot;
        isTakenOut = CustomLayout::GetTrack(this->GetPlace()) != CupsConfig::emptyPlace;
        if(isTakenOut) CustomLayout::SetTrack(this->GetPlace(), CupsConfig::emptyPlace);
    }
    else if(cursorRow >= 0) isTakenOut = CustomLayout::RemoveTrack(CupsConfig::sInstance->GetAlphabeticalTrack(this->top + cursorRow));
    if(!isTakenOut) return;
    this->PlaySound(SOUND_ID_TAKEN_OUT, -1);
    this->MarkChanged();
}

//START or +
void CupOrganizer::OnPlusPress(u32 hudSlotId) {
    if(this->isClosing) return;
    if(this->isInList) this->GoToLetter(1);
    else {
        CTOrderPopup* popup = ExpSection::GetSection()->GetPulPage<CTOrderPopup>();
        if(popup == nullptr) return;
        popup->SetPurpose(CTOrderPopup::PURPOSE_COPY);
        this->AddPageLayer(static_cast<PageId>(CTOrderPopup::id), 0);
    }
}

void CupOrganizer::SetPopupUp(bool isUp) {
    this->isPopupUp = isUp;
    LayoutUIControl* const bars[3] ={ this->titleText, this->bottomText, &this->backButton };
    for(int i = 0; i < 3; ++i) {
        if(isUp) this->wereBarsHidden[i] = bars[i]->isHidden;
        bars[i]->isHidden = isUp || this->wereBarsHidden[i];
    }
}

//---------------- the buttons ----------------

void CupOrganizer::OnButtonClick(PushButton& button, u32 hudSlotId) {
    if(this->isClosing) return;
    const s32 id = button.buttonId;
    if(id < BUTTON_ROW) {
        this->slot = id - BUTTON_SLOT;
        this->GoToList();
    }
    else if(id < BUTTON_CUP_PREVIOUS) {
        if(id - BUTTON_ROW >= this->GetShownRowCount()) return; //the pointer finds hidden buttons too
        this->row = id - BUTTON_ROW;
        this->PutTrack(this->top + this->row);
    }
    else if(id == BUTTON_CUP_PREVIOUS) this->ChangeCup(-1);
    else if(id == BUTTON_CUP_NEXT) this->ChangeCup(1);
    else { //the list's arrows: a page, and the cursor stays on the arrow
        const s32 page = rowCount;
        const s32 lastTop = this->GetListCount() - this->GetShownRowCount();
        s32 newTop = this->top + (id == BUTTON_LIST_NEXT ? page : -page);
        if(newTop < 0) newTop = this->top == 0 ? lastTop : 0;
        else if(newTop > lastTop) newTop = this->top == lastTop ? 0 : lastTop;
        this->top = newTop;
        this->ShowList();
    }
}

void CupOrganizer::OnBackPress(u32 hudSlotId) {
    if(this->isClosing) return;
    this->PlaySound(SOUND_ID_BACK_PRESS, -1);
    this->Back(0.0f);
}

void CupOrganizer::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    if(!this->isClosing) this->Back(button.GetAnimationFrameSize());
}

void CupOrganizer::Back(float delay) {
    if(this->isInList) this->GoToCup();
    else this->Close(delay);
}

//The cup select shows these cups from now on if they were changed, from the one that was shown here (their gaps are closed first)
void CupOrganizer::Close(float delay) {
    this->isClosing = true;
    const u32 shownCup = CustomLayout::Tidy(this->cup);
    if(this->isChanged) CustomLayout::Save();
    this->framesToSave = 0;
    const Settings::Type type = Settings::SETTINGSTYPE_MENU;
    const u8 layout = Settings::Mgr::Get().GetSettingValue(type, SETTINGMENU_RADIO_LAYOUT);
    if(this->isChanged || layout == MENUSETTING_LAYOUT_CUSTOM) {
        const bool isEmpty = CustomLayout::GetTrackCount() == 0;
        const u32 newCup = isEmpty ? 0 : shownCup;
        Settings::Mgr::ChangeSetting(type, SETTINGMENU_RADIO_LAYOUT, isEmpty ? MENUSETTING_LAYOUT_ALPHABETICAL : MENUSETTING_LAYOUT_CUSTOM);
        CupsConfig* cupsConfig = CupsConfig::sInstance;
        cupsConfig->lastSelectedCup = static_cast<PulsarCupId>(newCup + PULSARCUPID_FIRSTCT);
        cupsConfig->lastSelectedCupButtonIdx = newCup < CupsConfig::cupButtonCount ? newCup : newCup & 1; //the first ones at their usual place
        cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(cupsConfig->lastSelectedCup, 0));
    }
    this->nextPageId = PAGE_CUP_SELECT;
    this->EndStateAnimated(1, delay);
}

void CupOrganizer::AfterControlUpdate() {
    if(this->framesToSave > 0 && --this->framesToSave == 0) CustomLayout::Save();
    if(this->currentState != STATE_ACTIVE || this->isClosing || this->isPopupUp || !ExpSection::IsTopLayer(*this)) return;
    this->ShowHelp(); //the player can change controllers
    this->HandleDirections();
    this->HandleShoulders();
}

}//namespace UI
}//namespace Pulsar
