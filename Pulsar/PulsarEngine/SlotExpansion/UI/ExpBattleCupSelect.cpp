#include <kamek.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuBattleStage.hpp>
#include <MarioKartWii/UI/Page/Menu/BattleStageSelect.hpp>
#include <SlotExpansion/UI/ExpBattleCupSelect.hpp>
#include <SlotExpansion/UI/CupIcons.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

using BattleArenas::arenasPerCup;

//The cup icons: the ones of the pack's icon file first (CupIcons.hpp). Else the game's 2 through its picture panes (GetBattleCupIconPaneName), whose pictures are the ones of the
//assets' UIAssets if it has them (tt_wii_icon_128, tt_classic_icon_sphere_128). More cups have no icons of their own: the game's battle mode icons, which
//the menus' archives have for buttons and controls alike
static const char* const otherCupIcons[2] ={ "st_battle_icon_balloon.tpl", "st_battle_icon_coin.tpl" };

static void SetCupIcon(LayoutUIControl& control, u32 cup) {
    static const char* const iconPanes[3] ={ "icon", "icon_light_01", "icon_light_02" };
    for (int i = 0; i < 3; ++i) {
        if (cup < 2) control.SetPicturePane(iconPanes[i], GetBattleCupIconPaneName(cup));
        else ChangeImage(control, iconPanes[i], otherCupIcons[cup % 2]);
    }
    CupIcons::Set(control, CupIcons::firstBattleCup + cup, iconPanes, 3);
}

static void SetCup(LayoutUIControl& control, u32 shownCup) {
    const u32 cup = BattleArenas::GetCupOfShown(shownCup);
    control.SetMessage(BattleArenas::GetCupNameBmgId(cup));
    SetCupIcon(control, cup);
}

//A button's place in the row, relative to the cup control (control/BattleCupSelectNULL "CupSelectCupNULL": (80, 135) in 4:3, (100, 135) in
//16:9, (0, 135) with 3 or 4 players). The game's 2 are at -70 and 70; 3 and 4 are 80 apart as the race cup select's, around the same middle. Between the arrows they
//are as the race cup select's 5 columns, 70 apart at 90% size: a name of the row's first or last cup, up to 121 wide at 100%, then ends before its arrow
static const float arrowX43 = 184.0f, arrowX169 = 171.0f, rowX43WithArrows = -10.0f; //4:3 has less room: 16:9 spreads the places, not the sizes

static bool HasArrows() { return BattleArenas::GetShownCupCount() > ExpBattleCupSelect::cupButtonCount; }
static bool IsWide() { return SystemManager::sInstance->isWideScreen == 1; }
static float GetRowX() { return HasArrows() && !IsWide() ? rowX43WithArrows : 0.0f; }

static void PlaceInCupRow(UIControl& control, u32 column) {
    const u32 count = BattleArenas::GetShownCupCount();
    const u32 columns = count < ExpBattleCupSelect::cupButtonCount ? count : ExpBattleCupSelect::cupButtonCount;
    const float spacing = columns <= 2 ? 140.0f : HasArrows() ? 70.0f : 80.0f;
    PositionAndScale& place = control.positionAndscale[0];
    place.position.x = GetRowX() + spacing * (static_cast<float>(column) - static_cast<float>(columns - 1) / 2.0f);
    place.position.y = 0.0f;
    if (HasArrows()) {
        place.scale.x = 0.9f;
        place.scale.z = 0.9f;
    }
    control.CalcPositions();
}

ExpBattleCupSelect::ExpBattleCupSelect() : firstCup(0) {
    if (BattleArenas::GetShownCupCount() > cupButtonCount) ++this->internControlCount; //the arrows
    this->onRightArrowSelectHandler.subject = this;
    this->onRightArrowSelectHandler.ptmf = &ExpBattleCupSelect::OnRightArrowSelect;
    this->onLeftArrowSelectHandler.subject = this;
    this->onLeftArrowSelectHandler.ptmf = &ExpBattleCupSelect::OnLeftArrowSelect;
}

void ExpBattleCupSelect::OnInit() {
    CupIcons::Load();
    Pages::BattleCupSelect::OnInit();
}

void ExpBattleCupSelect::OnDispose() {
    CupIcons::Release();
    Pages::BattleCupSelect::OnDispose();
}

UIControl* ExpBattleCupSelect::CreateControl(u32 controlId) {
    if (controlId != 2) return Pages::BattleCupSelect::CreateControl(controlId); //0 its cups, 1 its arenas' names
    this->AddControl(this->controlCount++, this->arrows, 0);
    this->arrows.SetRightArrowHandler(this->onRightArrowSelectHandler);
    this->arrows.SetLeftArrowHandler(this->onLeftArrowSelectHandler);
    this->arrows.Load(UI::buttonFolder, "CupsArrowR", "CupsArrowR", "CupsArrowL", "CupsArrowL", 1, 0, false);
    //made for the race cup select's 5 columns of 2 (ExpCupSelect.cpp): at the ends of this page's row (PlaceInCupRow), whose middle is the cup control's place
    const Vec3& row = this->ctrlMenuBattleCupSelectCup.positionAndscale[0].position;
    const float arrowX = IsWide() ? arrowX169 : arrowX43;
    LayoutUIControl* const both[2] ={ &this->arrows.leftArrow, &this->arrows.rightArrow };
    for (int i = 0; i < 2; ++i) {
        both[i]->positionAndscale[0].position.x = row.x + GetRowX() + (i == 0 ? -arrowX : arrowX);
        both[i]->positionAndscale[0].position.y = row.y;
        both[i]->CalcPositions();
    }
    return &this->arrows;
}

PushButton& ExpBattleCupSelect::GetCupButton(CtrlMenuBattleCupSelectCup& cups, u32 idx) {
    return *static_cast<PushButton*>(cups.childrenGroup.controlArray[idx < 2 ? idx : idx + 1]); //child 2 is the control's movie
}

void ExpBattleCupSelect::AddExtraCupButtons(u32 localPlayerBitfield, u32 r8) {
    CtrlMenuBattleCupSelectCup& cups = this->ctrlMenuBattleCupSelectCup;
    for (u32 i = 2; i < cupButtonCount; ++i) { //as CtrlMenuBattleCupSelectCup::Load makes its 2
        PushButton& button = this->extraCupButtons[i - 2];
        cups.AddControl(i + 1, &button);
        button.Load("button", "BattleCupSelectCup", "Button1", localPlayerBitfield, r8, false); //the right cup's: it slides in with it
        button.buttonId = i;
        button.SetOnClickHandler(cups.onCupButtonClickHandler, 0);
        button.SetOnSelectHandler(cups.onCupButtonSelectHandler);
    }
    for (u32 i = 0; i < cupButtonCount; ++i) PlaceInCupRow(GetCupButton(cups, i), i);
}

s32 ExpBattleCupSelect::GetColumn(u32 shownCup) const {
    const u32 count = BattleArenas::GetShownCupCount();
    const u32 column = (shownCup + count - this->firstCup) % count;
    return column < cupButtonCount ? static_cast<s32>(column) : -1;
}

void ExpBattleCupSelect::SetCupButtons() {
    const u32 count = BattleArenas::GetShownCupCount();
    CtrlMenuBattleCupSelectCup& cups = this->ctrlMenuBattleCupSelectCup;
    for (u32 i = 0; i < cupButtonCount; ++i) {
        PushButton& button = GetCupButton(cups, i);
        const bool isUsed = i < count;
        button.isHidden = !isUsed;
        button.manipulator.inaccessible = !isUsed;
        button.SetPlayerBitfield(isUsed ? this->GetPlayerBitfield() : 0); //the pointer only skips a button no player may use
        if (!isUsed) continue;
        const u32 cup = (this->firstCup + i) % count;
        button.buttonId = cup;
        SetCup(button, cup);
    }
}

void ExpBattleCupSelect::OnRightArrowSelect(SheetSelectControl& control, u32 hudSlotId) { this->OnArrowSelect(1); }
void ExpBattleCupSelect::OnLeftArrowSelect(SheetSelectControl& control, u32 hudSlotId) { this->OnArrowSelect(-1); }

//The row moves by one cup, round and round; the names below stay those of the button the cursor is on (OnCupButtonSelect once more)
void ExpBattleCupSelect::OnArrowSelect(s32 direction) {
    const u32 count = BattleArenas::GetShownCupCount();
    CtrlMenuBattleCupSelectCup& cups = this->ctrlMenuBattleCupSelectCup;
    s32 column = this->GetColumn(cups.curCupID);
    if (column < 0) column = 0;
    this->firstCup = (this->firstCup + count + direction) % count;
    this->SetCupButtons();
    cups.OnCupButtonSelect(GetCupButton(cups, column), 0);
}

//CtrlMenuBattleCupSelectCup::Load makes 3 children, its 2 cup buttons and its movie: room for 2 more
kmWrite32(0x807e09c8, 0x38800005); //li r4,3 -> 5, before UIControl::InitControlGroup

//...then, where it adds its movie (child 2), the cup buttons this page adds (children 3 and 4) and all 4 placed. Load keeps the
//localPlayerBitfield and r8 it gives its own buttons' PushButton::Load in r26 and r27
static void AddBattleCupMovieAndExtraCups(CtrlMenuBattleCupSelectCup& cups, u32 childId, UIControl* movie, u32 localPlayerBitfield, u32 r8) {
    cups.AddControl(childId, movie);
    static_cast<ExpBattleCupSelect*>(cups.parentGroup->GetParentPage<Pages::BattleCupSelect>())->AddExtraCupButtons(localPlayerBitfield, r8);
}

asmFunc AddBattleCupMovieAndExtraCupsWrapper() {
    ASM(
        nofralloc;
    mr r6, r26;
    mr r7, r27;
    b AddBattleCupMovieAndExtraCups;
        )
}
kmCall(0x807e0ac4, AddBattleCupMovieAndExtraCupsWrapper);

//CtrlMenuBattleCupSelectCup::InitSelf (807e0b50), the game's for its 2 buttons: the cursor on the page's cup (0 when it is none of
//them), whose arenas the list shows (OnCupButtonSelect)
static void BattleCupsInitSelf(CtrlMenuBattleCupSelectCup& cups) {
    ExpBattleCupSelect* page = static_cast<ExpBattleCupSelect*>(cups.parentGroup->GetParentPage<Pages::BattleCupSelect>());
    if (page->curCupId >= BattleArenas::GetShownCupCount()) page->curCupId = 0;
    if (page->firstCup >= BattleArenas::GetShownCupCount() || page->GetColumn(page->curCupId) < 0) page->firstCup = page->curCupId;
    page->SetCupButtons();
    PushButton& button = ExpBattleCupSelect::GetCupButton(cups, page->GetColumn(page->curCupId));
    page->SelectButton(button);
    cups.OnCupButtonSelect(button, 0);
}
kmBranch(0x807e0b50, BattleCupsInitSelf);

/*
No arena previews, as in the race menus (ExpCupSelect.cpp: the cup select's OnMoviesActivate, the course select's 808404f8): the game's
videos show its own arenas. A menu's video panes are see-through until the page's video is ready (Menu::LoadMovies), when
Menu::OnMoviesActivate fades them in. The cup select's cup movie (the control's child 2) never fades in...
*/
void ExpBattleCupSelect::OnMoviesActivate(u32 r4) {}

//...and the stage select doesn't load its video (the cup's, from a table of the game's 2 at 808d9220), so its stage buttons' previews
//never show either. Its OnDeactivate still closes the movie player, as the race course select's does
kmWrite32(0x8083cd94, 0x60000000); //BattleStageSelect::OnActivate: bl Menu::LoadMovies -> nop

//BattleCupSelect::OnActivate takes the page's cup from the last arena (SectionParams::ArenaIdToCupIdx, BattleArenas::GetCupOfPlace),
//then keeps it only if it is 0 or 1: any
kmWrite32(0x808390c0, 0x2c03007f); //cmpwi r3,1 -> 127

/*
The stage select's 2 cup icons (CtrlMenuBattleStageSelectCup, button variants Button0 and Button1 of control/BattleStageSelectCup) are
the game's 2 cups, made once by its Load. On InitSelf the icon of the page's cup stays and moves aside, the other fades. Here the first of them is the page's cup and the other
the one next to it on the cup select, each named, iconned and placed as that cup's button there (InitSelf runs each time the page comes up); InitSelf then picks the first.
*/
static u32 SetStageCups(const ExpBattleCupSelect& cupPage, CtrlMenuBattleStageSelectCup& stageCups) {
    const u32 count = BattleArenas::GetShownCupCount();
    const u32 cup = cupPage.curCupId < count ? cupPage.curCupId : 0;
    s32 column = cupPage.GetColumn(cup);
    if (column < 0) column = 0;
    const u32 columns = count < ExpBattleCupSelect::cupButtonCount ? count : ExpBattleCupSelect::cupButtonCount;
    const u32 otherColumn = static_cast<u32>(column) + 1 < columns ? column + 1 : column == 0 ? 0 : column - 1;
    for (u32 i = 0; i < 2; ++i) {
        CtrlMenuBattleStageSelectCupSub& icon = stageCups.cupIcons[i];
        const u32 at = i == 0 ? column : otherColumn;
        SetCup(icon, i == 0 ? cup : (cupPage.firstCup + at) % count);
        PlaceInCupRow(icon, at);
        icon.isHidden = i == 1 && otherColumn == static_cast<u32>(column); //a pack with a single cup
    }
    return 0;
}

//CtrlMenuBattleStageSelectCup::InitSelf, where it reads the cup page's curCupId into r27 (r3 is that page, r24 the control)
asmFunc SetStageCupsWrapper() {
    ASM(
        nofralloc;
    stwu r1, -0x10(r1);
    mflr r0;
    stw r0, 0x14(r1);
    mr r4, r24;
    bl SetStageCups;
    mr r27, r3;
    lwz r0, 0x14(r1);
    mtlr r0;
    addi r1, r1, 0x10;
    blr;
        )
}
kmCall(0x807e1464, SetStageCupsWrapper);

//CtrlMenuBattleStageSelectStage::InitSelf gives its 5 buttons the cup's places (BattleArenas::shownPlaces): those without an arena are hidden, and no player may use them, as the
//empty places of a race cup (ExtCourseSelectCourseInitSelf). A cup's arenas come before them
static void HideEmptyStages(CtrlMenuBattleStageSelectStage& stages) {
    const Pages::BattleStageSelect* page = stages.parentGroup->GetParentPage<Pages::BattleStageSelect>();
    for (u32 i = 0; i < arenasPerCup; ++i) {
        PushButton& button = stages.StageButtons[i];
        const bool isEmpty = button.buttonId == static_cast<s32>(BattleArenas::emptyPlace);
        button.isHidden = isEmpty;
        button.manipulator.inaccessible = isEmpty;
        if (isEmpty) button.SetPlayerBitfield(0);
        else if (button.localPlayerBitfield == 0) button.SetPlayerBitfield(page->GetPlayerBitfield());
    }
}
static void BattleStagesInitSelf(CtrlMenuBattleStageSelectStage& stages) {
    stages.CtrlMenuBattleStageSelectStage::InitSelf(); //what the vtable held
    HideEmptyStages(stages);
}
kmWritePointer(0x808d2f18, BattleStagesInitSelf); //CtrlMenuBattleStageSelectStage's vtable (808d2f00), InitSelf

}//namespace UI
}//namespace Pulsar
