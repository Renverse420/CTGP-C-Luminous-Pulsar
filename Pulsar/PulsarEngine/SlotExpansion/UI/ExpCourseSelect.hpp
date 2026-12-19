#ifndef _PULSARCOURSESELECT_
#define _PULSARCOURSESELECT_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/CourseSelect.hpp>
#include <SlotExpansion/CupsConfig.hpp>

namespace Pulsar {
namespace UI {

/*
    The course select, and VariantSelect, a second one. Its cup strip (ctrlMenuCourseSelectCup) shows the cup select's 10 cups in the same 5
    columns (ExpCupSelect::PlaceInCupGrid), so it has 2 more icons than the game's 8: ExpansionUIMisc.cpp makes room for them in the strip's
    Load (InitCourseCupChildren) and adds them after its last icon (LoadCtrlMenuCourseSelectCupBRCTR). Going back, they return to the grid with
    the game's 8 (StartExtraCupIconsReturn, from the game's back handlers)
*/
class ExpCourseSelect : public Pages::CourseSelect {
public:
    ExpCourseSelect();
    ~ExpCourseSelect() override;
    void AddExtraCupIcons(const char** animNames); //children 8 and 9 of the strip, loaded as its own; then all 10 placed

    CtrlMenuCourseSelectCupSub extraCupIcons[CupsConfig::cupButtonCount - 8];
};

}//namespace UI
}//namespace Pulsar

#endif
