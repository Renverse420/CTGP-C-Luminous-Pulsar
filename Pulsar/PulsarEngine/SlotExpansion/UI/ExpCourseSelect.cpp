#include <SlotExpansion/UI/ExpCourseSelect.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

ExpCourseSelect::ExpCourseSelect() {}

ExpCourseSelect::~ExpCourseSelect() {}

//From the strip's Load (LoadCtrlMenuCourseSelectCupBRCTR), right after its 8th icon: the same brctr and animations as its own icons, whose
//cups, texts and pictures ExtCourseSelectCupInitSelf sets
void ExpCourseSelect::AddExtraCupIcons(const char** animNames) {
    CtrlMenuCourseSelectCup& strip = this->ctrlMenuCourseSelectCup;
    for(u32 i = 8; i < CupsConfig::cupButtonCount; ++i) {
        CtrlMenuCourseSelectCupSub& icon = this->extraCupIcons[i - 8];
        strip.AddControl(i, &icon);
        ControlLoader loader(&icon);
        loader.Load(UI::buttonFolder, "PULrseSelectCup", ExpCupSelect::GetExtraCupVariant(i), animNames); //all 10 are placed below
    }
    for(u32 i = 0; i < CupsConfig::cupButtonCount; ++i) ExpCupSelect::PlaceInCupGrid(*strip.childrenGroup.controlArray[i], i);
}

/*
    Going back to the cup select, the strip's icons play their animation backwards (the clicked cup moves back to its place in the grid, the
    others fade back in), then have the page go back (CtrlMenuCourseSelectCupSub::OnUpdate). The game's back handlers, CourseSelect::OnButtonClick
    (the back button) and OnBackPress, start that on its 8 cupIcons, unrolled: the 2 extra icons have to start with them, or a clicked 9th or
    10th cup stays where it went (and an icon that isn't returning keeps turning the page's input back on during the animation)
*/
static void StartExtraCupIconsReturn(Pages::CourseSelect& page) {
    const CtrlMenuCourseSelectCupSub& first = page.ctrlMenuCourseSelectCup.cupIcons[0]; //just set by the game
    ExpCourseSelect& expPage = static_cast<ExpCourseSelect&>(page);
    for(u32 i = 0; i < CupsConfig::cupButtonCount - 8; ++i) {
        CtrlMenuCourseSelectCupSub& icon = expPage.extraCupIcons[i];
        icon.animFrame = first.animFrame;
        icon.isReturning = first.isReturning;
    }
}
kmBranch(0x80840aa8, StartExtraCupIconsReturn); //OnButtonClick's blr, after its 8 icons

static void StartExtraCupIconsReturnAndPlaySound(Pages::CourseSelect& page, SoundIDs soundId, u32 r5) {
    StartExtraCupIconsReturn(page);
    page.PlaySound(soundId, r5);
}
kmBranch(0x80840b14, StartExtraCupIconsReturnAndPlaySound); //OnBackPress's tail call of PlaySound (back sound), after its 8 icons

}//namespace UI
}//namespace Pulsar
