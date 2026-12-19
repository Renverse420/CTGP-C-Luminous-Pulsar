#include <kamek.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/UI/Ctrl/Menu/CtrlMenuBattleStage.hpp>
#include <SlotExpansion/UI/ExpBattleCupSelect.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

//The cup names: the game's texts 0x2489 + cup ("Wii Stages", "Retro Stages"), which the assets' Config.bmg has for the 2 more cups
//too (0x248b, 0x248c). GetBattleCupBMGId (80833704), which the game's 2 cup controls call for their own 2, only knows those 2
static u32 GetCupBmgId(u32 cup) { return BMG_BATTLE_CUPS + cup; }

//The cup icons: the game's 2 through its picture panes (GetBattleCupIconPaneName), the icons of the assets' UIAssets
//(tt_wii_icon_128, tt_classic_icon_sphere_128). The 2 more cups have no icons of their own: the game's battle mode icons, which
//the menus' archives have for buttons and controls alike
static const char* const extraCupIcons[ExpBattleCupSelect::cupButtonCount - 2] ={ "st_battle_icon_balloon.tpl", "st_battle_icon_coin.tpl" };

static void SetCupIcon(LayoutUIControl& control, u32 cup) {
    static const char* const iconPanes[3] ={ "icon", "icon_light_01", "icon_light_02" };
    for (int i = 0; i < 3; ++i) {
        if (cup < 2) control.SetPicturePane(iconPanes[i], GetBattleCupIconPaneName(cup));
        else ChangeImage(control, iconPanes[i], extraCupIcons[cup - 2]);
    }
}

//A cup's place in the row, relative to the cup control (control/BattleCupSelectNULL "CupSelectCupNULL": (80, 135) in 4:3, (100, 135) in
//16:9, (0, 135) with 3 or 4 players). The game's 2 were at -70 and 70; 4 are 80 apart as the race cup select's, around the same middle
static const float cupColumnX0 = -120.0f;
static const float cupColumnSpacing = 80.0f;

static void PlaceInCupRow(UIControl& control, u32 cup) {
    PositionAndScale& place = control.positionAndscale[0];
    place.position.x = cupColumnX0 + cupColumnSpacing * static_cast<float>(cup);
    place.position.y = 0.0f;
    control.CalcPositions();
}

PushButton& ExpBattleCupSelect::GetCupButton(CtrlMenuBattleCupSelectCup& cups, u32 idx) {
    return *static_cast<PushButton*>(cups.childrenGroup.controlArray[idx < 2 ? idx : idx + 1]); //child 2 is the control's movie
}

void ExpBattleCupSelect::AddExtraCupButtons(u32 localPlayerBitfield, u32 r8) {
    CtrlMenuBattleCupSelectCup& cups = this->ctrlMenuBattleCupSelectCup;
    for (u32 cup = 2; cup < cupButtonCount; ++cup) { //as CtrlMenuBattleCupSelectCup::Load makes its 2
        PushButton& button = this->extraCupButtons[cup - 2];
        cups.AddControl(cup + 1, &button);
        button.Load("button", "BattleCupSelectCup", "Button1", localPlayerBitfield, r8, false); //the right cup's: it slides in with it
        button.buttonId = cup;
        button.SetMessage(GetCupBmgId(cup));
        SetCupIcon(button, cup);
        button.SetOnClickHandler(cups.onCupButtonClickHandler, 0);
        button.SetOnSelectHandler(cups.onCupButtonSelectHandler);
    }
    for (u32 cup = 0; cup < cupButtonCount; ++cup) PlaceInCupRow(GetCupButton(cups, cup), cup);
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
    Pages::BattleCupSelect* page = cups.parentGroup->GetParentPage<Pages::BattleCupSelect>();
    if (page->curCupId >= ExpBattleCupSelect::cupButtonCount) page->curCupId = 0;
    for (u32 cup = 0; cup < ExpBattleCupSelect::cupButtonCount; ++cup) {
        PushButton& button = ExpBattleCupSelect::GetCupButton(cups, cup);
        if (static_cast<u32>(button.buttonId) != page->curCupId) continue;
        page->SelectButton(button);
        cups.OnCupButtonSelect(button, 0);
    }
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
//then keeps it only if it is 0 or 1
kmWrite32(0x808390c0, 0x2c030003); //cmpwi r3,1 -> 3

/*
The stage select's 2 cup icons (CtrlMenuBattleStageSelectCup, button variants Button0 and Button1 of control/BattleStageSelectCup) are
the game's 2 cups, made once by its Load. On InitSelf the icon of the page's cup stays and moves aside, the other fades. With 4 cups
they are the pair of the page's cup, 1 and 2 or 3 and 4, each named, iconned and placed as that cup's button on the cup select
(InitSelf runs each time the page comes up); InitSelf then picks between them with curCupId & 1.
*/
static u32 SetStageCups(const Pages::BattleCupSelect& cupPage, CtrlMenuBattleStageSelectCup& stageCups) {
    u32 cup = cupPage.curCupId;
    if (cup >= ExpBattleCupSelect::cupButtonCount) cup = 0;
    const u32 firstCup = cup & ~1;
    for (u32 i = 0; i < 2; ++i) {
        CtrlMenuBattleStageSelectCupSub& icon = stageCups.cupIcons[i];
        icon.SetMessage(GetCupBmgId(firstCup + i));
        SetCupIcon(icon, firstCup + i);
        PlaceInCupRow(icon, firstCup + i);
    }
    return cup & 1;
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

}//namespace UI
}//namespace Pulsar
