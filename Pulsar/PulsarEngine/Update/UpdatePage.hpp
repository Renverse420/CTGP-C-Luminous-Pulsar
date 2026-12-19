#ifndef _PUL_UPDATEPAGE_
#define _PUL_UPDATEPAGE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/UI/Ctrl/MessageWindowControl.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace Update {

/*
The window over the main menu that tells the player about a newer beta and downloads it (Client, Storage): the game's large message window with one or two of its
popup buttons under it. What it shows changes in place:
    the news        Download, Not Now        (only OK if this pack can't download the beta)
    the progress    Cancel
    how it ended    OK, or Try Again and Close
It also says when an update didn't start, so that the pack itself is running again (Status in UpdateState.hpp).
*/
class UpdatePage : public Page {
public:
    static const UI::PulPageId id = UI::PULPAGE_UPDATE;
    static void OnMainMenuUpdate(Page& mainMenu); //every frame; opens this page when there is something to say

    UpdatePage();
    PageId GetNextPage() const override { return PAGE_NONE; } //a layer that ends without a next page is taken off, and the main menu resumes
    void OnInit() override;
    void OnActivate() override;
    void BeforeEntranceAnimations() override;
    void AfterControlUpdate() override;

private:
    enum View {
        VIEW_NOSTART,
        VIEW_NEWS,
        VIEW_PROGRESS,
        VIEW_DONE,
        VIEW_NOANSWER,
        VIEW_NOSPACE
    };
    void Show(View view);
    void ShowProgress();
    void SetButtons(u32 firstBmg, u32 secondBmg, const Text::Info* info); //0: no second one
    void SetText(u32 bmgId, const Text::Info& info);
    void OnButtonClick(PushButton& button, u32 hudSlotId);
    void OnBackPress(u32 hudSlotId);
    void Choose(bool isFirst);
    void Close();

    ControlsManipulatorManager manipulatorManager;
    BlackBackControlForMessage backdrops[2];
    MessageWindowControlScaleFade window;
    PushButtonScaleFade buttons[2];
    PtmfHolder_2A<UpdatePage, void, PushButton&, u32> onButtonClickHandler;
    PtmfHolder_1A<UpdatePage, void, u32> onBackPressHandler;
    View view;
    u32 shownDone; //the progress on the screen
    bool isClosing;
    static bool isNoStartTold;
};

}//namespace Update
}//namespace Pulsar
#endif
