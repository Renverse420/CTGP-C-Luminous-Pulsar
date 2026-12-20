#ifndef _PUL_LICENSEPAGE_
#define _PUL_LICENSEPAGE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/LicenseSettings.hpp>

namespace Pulsar {
namespace Update {

/*
The license select screen with a second round button, in the corner under its Settings: it says which beta this is, and opens the window that asks whether there is a newer
one (UpdatePage), as often as the player wants. UIAssets' button/ctrl/PULUpdate.brctr (packconfig/updatebtn_assets.ps1).
Since Beta 122 a third one next to it, the same control with another picture (packconfig/changelog_assets.ps1): what changed in every beta (Changelog), without a check.
*/
class ExpLicenseSelect : public Pages::LicenseSelect {
public:
    ExpLicenseSelect();
    void OnInit() override;
private:
    void OnUpdateClick(PushButton& button, u32 hudSlotId);
    void OnChangelogClick(PushButton& button, u32 hudSlotId);
    static int CalcDistance(const ControlManipulator& subject, const ControlManipulator& other, Directions direction);

    PtmfHolder_2A<ExpLicenseSelect, void, PushButton&, u32> onUpdateClickHandler;
    PtmfHolder_2A<ExpLicenseSelect, void, PushButton&, u32> onChangelogClickHandler;
    PushButton updateButton;
    PushButton changelogButton;
};

}//namespace Update
}//namespace Pulsar
#endif
