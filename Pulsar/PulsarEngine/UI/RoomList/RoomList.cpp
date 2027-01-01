#include <UI/RoomList/RoomList.hpp>
#include <SlotExpansion/UI/CupOrganizer.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuText.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/lyt/TextBox.hpp>

namespace Pulsar {
namespace UI {

namespace Rooms = Network::WorldwideRooms;

static const char rowLayout[] = "PULRoomRow";
static const char rowLayout43[] = "PULRoomRow43";
static const float rowTopY = 126.0f;
static const float rowSpacing = 41.0f;
static const u32 rowTextChars = 40;
static const u32 leastRooms = 2; //with one, or none, the search begins at once, as it always did

static bool HasFile(const char* path) { return ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, path, nullptr) != nullptr; }
bool RoomList::HasFiles() { return HasFile("button/ctrl/PULRoomRow.brctr") && HasFile("button/ctrl/PULRoomRow43.brctr"); }
bool RoomList::IsAvailable() { return ExpSection::GetSection()->GetPulPage<RoomList>() != nullptr; }

bool RoomList::IsWorthIt(Rooms::Kind kind) { return Rooms::GetAnswer() != 0 && Rooms::GetRoomCount(kind) >= leastRooms && IsAvailable(); }

RoomList::RoomList() : count(0), top(0), current(-1), answer(0), bottomFor(0), isClosing(false) {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = rowCount;
    extraControlNumber = 0;
    extraControlype = 0; //no models (Menu::OnInit)
    curMovieCount = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_TEXT;
    nextPageId = PAGE_GLOBE_SEARCH;
    prevPageId = PAGE_WFC_MODE_SELECT;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    controlCount = 0;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &RoomList::OnButtonClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &RoomList::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &RoomList::OnButtonDeselect;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &RoomList::OnBackButtonClick;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &RoomList::OnBackPress;
    onDirectionPressHandler.subject = this;
    onDirectionPressHandler.ptmf = &RoomList::OnDirectionPress;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    for(int action = UP_PRESS; action <= RIGHT_PRESS; ++action) {
        this->controlsManipulatorManager.SetGlobalHandler(static_cast<Action>(action), this->onDirectionPressHandler, false, false);
    }
}

static void SetText(LayoutUIControl& control, const char* pane, const wchar_t* text) {
    Text::Info info;
    info.strings[0] = const_cast<wchar_t*>(text);
    control.SetTextBoxMessage(pane, BMG_TEXT, &info);
}

void RoomList::OnInit() {
    Menu::OnInit();
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);
}

UIControl* RoomList::CreateExternalControl(u32 id) {
    return nullptr;
}

UIControl* RoomList::CreateControl(u32 id) {
    if(id >= rowCount) return nullptr;
    TextBoxChars chars(rowTextChars);
    PushButton& row = this->rows[id];
    this->AddControl(this->controlCount++, row, 0);
    row.Load(UI::buttonFolder, SystemManager::sInstance->isWideScreen == 1 ? rowLayout : rowLayout43, "Row", this->activePlayerBitfield, 0, false);
    row.buttonId = id;
    row.positionAndscale[0].position.y = rowTopY - rowSpacing * static_cast<float>(id);
    row.CalcPositions();
    this->SetButtonHandlers(row);
    return &row;
}

void RoomList::SetButtonHandlers(PushButton& button) {
    if(button.buttonId == -100) button.SetOnClickHandler(this->onBackButtonClickHandler, 0); //Menu's back button
    else button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

int RoomList::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int RoomList::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& RoomList::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

void RoomList::OnActivate() {
    this->isClosing = false;
    this->current = -1;
    this->top = 0;
    this->count = 0;
    this->answer = 0;
    this->bottomFor = 0xFFFFFFFF;
    this->Refresh();
    if(this->answer == 0) this->ShowRows(); //the last answer has just become too old: the next one is on its way
    MenuInteractable::OnActivate(); //it can put the cursor on the back button, so the cursor is set after it
    static wchar_t title[] = L"Choose a Room";
    Text::Info info;
    info.strings[0] = title;
    this->titleText->SetMessage(BMG_TEXT, &info);
    this->rows[0].SelectInitial(0);
}

//---------------- what it shows ----------------

//The newest list. The cursor stays on its room, wherever it is now; if that one is gone, on the one in its place
void RoomList::Refresh() {
    Rooms::Watch();
    const u32 newest = Rooms::GetAnswer();
    if(newest == this->answer) return;
    const u32 currentId = this->current >= 0 && this->current < this->count ? this->rooms[this->current].id : 0;
    this->answer = newest;
    this->count = newest != 0 ? Rooms::GetRooms(Rooms::GetMode(), this->rooms, Rooms::MAX_ROOMS) : 0;
    const s32 row = this->current - this->top;
    if(this->current >= 0) {
        for(s32 i = 0; i < this->count; ++i) if(this->rooms[i].id == currentId) this->current = i;
        if(this->current >= this->count) this->current = this->count - 1;
        this->top = this->current - row; //the row under the cursor stays where it is, if the list is long enough
    }
    const s32 last = this->count - (rowCount - 1);
    if(this->top > last) this->top = last;
    if(this->top < 0) this->top = 0;
    this->ShowRows();
    if(this->currentState == STATE_ACTIVE && this->GetCursorRow() > 0) {
        const s32 now = this->current < 0 ? 0 : this->current - this->top + 1;
        if(now != this->GetCursorRow()) this->rows[now].Select(0);
    }
}

static void SetNumber(LayoutUIControl& row, const char* pane, const wchar_t* format, u32 first, u32 second) {
    wchar_t text[rowTextChars];
    swprintf(text, rowTextChars, format, first, second);
    SetText(row, pane, text);
}

static void SetColor(LayoutUIControl& row, const char* pane, u32 color) {
    nw4r::lyt::TextBox* text = static_cast<nw4r::lyt::TextBox*>(row.layout.GetPaneByName(pane));
    if(text == nullptr) return;
    for(int i = 0; i < 2; ++i) {
        text->color1[i].r = color >> 16 & 0xFF;
        text->color1[i].g = color >> 8 & 0xFF;
        text->color1[i].b = color & 0xFF;
    }
}

void RoomList::ShowRows() {
    const bool isBattle = Rooms::GetMode() == Rooms::KIND_BATTLE;
    this->bottomFor = 0xFFFFFFFF;
    for(s32 i = 0; i < rowCount; ++i) {
        PushButton& row = this->rows[i];
        const s32 idx = this->top + i - 1;
        const bool isShown = i == 0 || idx < this->count;
        row.isHidden = !isShown;
        row.manipulator.inaccessible = !isShown;
        if(!isShown) continue;
        if(i == 0) {
            SetText(row, "name", L"Any Room");
            SetNumber(row, "state", L"%d players", Rooms::GetPlayers(Rooms::GetMode()), 0);
            row.ResetTextBoxMessage("players");
            row.ResetTextBoxMessage("rating");
            continue;
        }
        const Rooms::Room& room = this->rooms[idx];
        SetText(row, "name", room.name[0] != 0 ? room.name : L"?");
        SetNumber(row, "players", L"%d/12", room.players, 0);
        if(room.rating != 0) SetNumber(row, "rating", isBattle ? L"%d BR" : L"%d VR", room.rating, 0);
        else row.ResetTextBoxMessage("rating");
        const wchar_t* state = L"Waiting";
        u32 color = 0xFFFFFF;
        if(room.isFull) state = L"Full", color = 0xFF8C8C;
        else if(room.IsVoting()) state = L"Voting", color = 0xFFE678;
        else if(room.place == Rooms::PLACE_RACE) state = isBattle ? L"Battling" : L"Racing", color = 0x8CFFA0;
        SetText(row, "state", state);
        SetColor(row, "state", color);
    }
}

void RoomList::ShowBottomText() {
    const s32 row = this->GetCursorRow();
    if(row < 0) return; //it keeps the last one
    const bool isBattle = Rooms::GetMode() == Rooms::KIND_BATTLE;
    const s32 idx = this->top + row - 1;
    u32 about = 1;
    const wchar_t* text = L"The game picks a room for you.";
    if(row > 0 && idx < this->count) {
        const Rooms::Room& room = this->rooms[idx];
        if(room.isFull) about = 2, text = L"It's full. You get in when somebody leaves.";
        else if(room.IsVoting()) about = 3, text = isBattle ? L"They're voting. You get in when the battle starts." : L"They're voting. You get in when the race starts.";
        else if(room.place == Rooms::PLACE_RACE) about = 4, text = isBattle ? L"Watch this battle, and play the next one." : L"Watch this race, and play the next one.";
        else about = 5, text = L"They're waiting for more players.";
    }
    const s32 rest = this->count - (rowCount - 1);
    if(rest > 0 && row == rowCount - 1 && this->top < rest) about += 8; //"more" behind it
    if(about == this->bottomFor) return;
    this->bottomFor = about;
    wchar_t line[80];
    swprintf(line, 80, about > 8 ? L"%ls Down: more rooms" : L"%ls", text);
    Text::Info info;
    info.strings[0] = line;
    this->bottomText->SetMessage(BMG_TEXT, &info); //its own, which makes it appear
}

//---------------- the cursor ----------------

s32 RoomList::GetCursorRow() const {
    const ControlManipulator* cursor = this->controlsManipulatorManager.holders[0].curManipulator;
    for(s32 i = 0; i < rowCount; ++i) if(cursor == &this->rows[i].manipulator) return i;
    return -1;
}

void RoomList::Move(s32 distance) {
    const s32 row = this->GetCursorRow();
    s32 idx = row < 0 ? this->current : this->top + row - 1; //from the back button: to the room it was on last
    if(row == 0) idx = -1;
    if(row >= 0) idx += distance;
    if(idx < -1) idx = this->count - 1; //round
    else if(idx >= this->count) idx = -1;
    this->current = idx;
    const s32 oldTop = this->top;
    if(idx < 0) this->top = 0;
    else if(idx < this->top) this->top = idx;
    else if(idx > this->top + rowCount - 2) this->top = idx - (rowCount - 2);
    if(this->top != oldTop) this->ShowRows();
    PushButton& button = this->rows[idx < 0 ? 0 : idx - this->top + 1];
    if(this->controlsManipulatorManager.holders[0].curManipulator != &button.manipulator) button.Select(0); //plays its sound
    else this->PlaySound(SOUND_ID_BUTTON_SELECT, -1);
}

void RoomList::HandleDirections() {
    const u32* const held = this->controlsManipulatorManager.holders[0].info.pressTimes; //in frames, -1 for an action that isn't pressed
    if(CupOrganizer::IsRepeated(held[UP_PRESS], 4, 2)) this->Move(-1);
    else if(CupOrganizer::IsRepeated(held[DOWN_PRESS], 4, 2)) this->Move(1);
}

void RoomList::AfterControlUpdate() {
    if(this->currentState != STATE_ACTIVE || this->isClosing) return;
    const s32 row = this->GetCursorRow(); //the pointer moves it, too
    if(row >= 0) this->current = this->top + row - 1;
    if(row == 0) this->current = -1;
    this->Refresh();
    this->HandleDirections();
    this->ShowBottomText();
}

//---------------- the buttons ----------------

void RoomList::OnButtonClick(PushButton& button, u32 hudSlotId) {
    if(this->isClosing) return;
    const s32 idx = this->top + button.buttonId - 1;
    if(button.buttonId == 0) Rooms::Pick(nullptr);
    else {
        if(idx < 0 || idx >= this->count) return; //the pointer finds hidden buttons too
        Rooms::Pick(&this->rooms[idx]);
    }
    this->Close(PAGE_GLOBE_SEARCH, 0, button.GetAnimationFrameSize());
}

void RoomList::OnBackPress(u32 hudSlotId) {
    if(this->isClosing) return;
    this->PlaySound(SOUND_ID_BACK_PRESS, -1);
    this->Close(PAGE_WFC_MODE_SELECT, 1, 0.0f);
}

void RoomList::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->Close(PAGE_WFC_MODE_SELECT, 1, button.GetAnimationFrameSize());
}

void RoomList::Close(PageId next, u32 animDirection, float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    this->nextPageId = next;
    this->EndStateAnimated(animDirection, delay);
}

}//namespace UI
}//namespace Pulsar
