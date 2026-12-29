#ifndef _PUL_LICENSEPAGE_
#define _PUL_LICENSEPAGE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/LicenseSettings.hpp>

namespace Pulsar {
namespace Update {

/*
The license select screen. Since Beta 169 two columns (the user's wish): the four licenses on the left, one above the other, each with its Mii, name, friend code, VR, BR and the pack's trophies; on the right as
many wide buttons: Settings, Changelog (since Beta 122: what changed in every beta), Check for Updates (says which beta this is, and asks for a newer one: UpdatePage) and Track Updates (the list of them alone).
The pack's Title.szs has their layouts, button/ctrl/PULLicense.brctr and PULLicenseBtn.brctr, narrower ones for 4:3 (packconfig/license_page.py).
Without them (a Title.szs of the player's own in My Stuff, or a new CodeR.pul alone in an older pack) it is the game's page as it was before: two by two, Settings in the corner, and
two round buttons at the bottom, UIAssets' button/ctrl/PULUpdate.brctr.
*/
class ExpLicenseSelect : public Pages::LicenseSelect {
public:
    ExpLicenseSelect();
    void OnInit() override;
    void AfterControlUpdate() override;
private:
    void InitColumns();
    void InitButton(PushButton& button, u32 row, s32 id, const PtmfHolder_2A<Page, void, PushButton&, u32>& handler, u32 bmgId, const char* label, const wchar_t* under);
    void FillLicense(u32 idx);
    void OnUpdateClick(PushButton& button, u32 hudSlotId);
    void OnChangelogClick(PushButton& button, u32 hudSlotId);
    void OnTracksClick(PushButton& button, u32 hudSlotId);
    bool IsLeaving() const { return this->currentState != STATE_ACTIVE || this->updateState; }
    s32 GetPlace(const ControlManipulator& manipulator) const; //its column and row
    static int CalcDistance(const ControlManipulator& subject, const ControlManipulator& other, Directions direction); //the page of before
    static int CalcDistanceInColumns(const ControlManipulator& subject, const ControlManipulator& other, Directions direction);

    PtmfHolder_2A<ExpLicenseSelect, void, PushButton&, u32> onUpdateClickHandler;
    PtmfHolder_2A<ExpLicenseSelect, void, PushButton&, u32> onChangelogClickHandler;
    PtmfHolder_2A<ExpLicenseSelect, void, PushButton&, u32> onTracksClickHandler;
    PushButton updateButton;
    PushButton changelogButton;
    PushButton tracksButton;
    bool hasColumns;
    bool hasTrophies; //their numbers are on the licenses
};

}//namespace Update
}//namespace Pulsar
#endif
