#ifndef _PUL_UPDATEPAGE_
#define _PUL_UPDATEPAGE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/UI/Ctrl/MessageWindowControl.hpp>
#include <UI/UI.hpp>
#include <Update/Changelog.hpp>

namespace Pulsar {
namespace Update {

/*
The window that tells the player about a newer beta and downloads it (Client, Storage): the game's large message window with one or two of its popup buttons under it. The main
menu opens it when there is something to say, the license page's button (LicensePage) to ask for the newest beta. What it shows changes in place:
    the check       Cancel, then the news, or OK (this is the newest), or Try Again and Close (no answer)
    the news        Download, Not Now        (only OK if this pack can't download the beta); since Beta 103, when the player missed several betas, what changed
                    in each of them on a page of its own (Client::GetOlder), with two small arrow buttons at the window's sides
    the progress    Cancel
    how it ended    a countdown to the restart (Restart) with Restart Now, which only skips the wait: no Later (2026-12-17, the user's wish), B does nothing;
                    only OK where the game can't restart itself; Try Again and Close if it didn't work
Since 2026-12-18 also over the settings of the offline menus: My Stuff was changed so that a file the game loads only at its start (the sound bank, the
fonts) would be another one (IO/MyStuff's NeedsRestart, SettingsPanel). That window says so in the user's words and has no countdown: Restart Now, or
Restart Later (also B), after which the settings leave as the player wanted; only OK where the game can't start again by itself. Once a game.
It also says when an update didn't start, so that the pack itself is running again (Status in UpdateState.hpp).
Since Beta 112:
    the news        a beta's notes can have several pages of 5 lines (Client::pageLines), turned with the same arrows as the betas'; Download says how much and about how long
                    ("Download (3.4 MB, about 20 s)"), the progress about how long is left. A beta that can't be downloaded in the game and has a link: OK and QR Code, which
                    shows the link's QR code (the room table's encoder, RoomTable::MakeQR) on TeamMii's picture, a layout in UIAssets that every menu has; Back
Since Beta 122:
    the changelog   what changed in every beta (Changelog), in a window as large as the screen lets it be, with Back under it. Up and down scroll, left and right turn a page;
                    the arrows, next to Back here, are for the pointer. The license page's Changelog button opens it without a check. In the window of its Check for Updates, the second button is
                    Changelog whatever the answer was, and B closes the window
Since Beta 159 the news can also be about new tracks (Tracks/TrackUpdate.hpp), alone or with a beta. And the main menu's online buttons open it (UI/OnlineModePopup) when the
player has to download new tracks first: everybody in a room needs the same ones. While the check is still under way, or was long ago, it asks for a moment, then goes on by itself.
*/
class UpdatePage : public Page {
public:
    static const UI::PulPageId id = UI::PULPAGE_UPDATE;
    static void OnMainMenuUpdate(Page& mainMenu); //every frame; opens this page when there is something to say
    static void OpenCheck(Page& page); //over the license page: which beta this is, and whether there is a newer one
    static void OpenChangelog(Page& page, bool isTracksOnly); //over the license page, too: the list alone, of everything or of the track updates (since Beta 169)
    static bool CanOpenMyStuffRestart(); //this section has the page, and the game hasn't been told yet
    static void OpenMyStuffRestart(Page& page); //over the settings: My Stuff needs a new start
    static bool TakeMyStuffAnswer(); //that window ended without a restart (Restart Later, or OK): once
    static bool OpenBeforeOnline(Page& mainMenu); //false: nothing to say, the player can go online
    static bool TakeOnlineAnswer(); //that window ended because there was nothing to download: the player can go online. Once

    UpdatePage();
    PageId GetNextPage() const override { return PAGE_NONE; } //a layer that ends without a next page is taken off, and the main menu resumes
    void OnInit() override;
    void OnDispose() override;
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
        VIEW_NOSPACE,
        VIEW_CHECKING,
        VIEW_NEWEST,
        VIEW_NOCHECK,
        VIEW_RESTART,
        VIEW_RESTARTING,
        VIEW_QR,
        VIEW_CHANGELOG,
        VIEW_INSTALLNOTE, //what the launcher said about an install that didn't happen or was undone (UpdateInstall.hpp)
        VIEW_ONLINECHECK, //before the player goes online: are there new tracks?
        VIEW_NEEDED, //there are: Download, or Back to the main menu
        VIEW_TRACKSNOSTART //a downloaded track update isn't used (Storage::GetFailedTracks)
    };
    void Show(View view);
    void StartCheck();
    void ShowOnline();
    void ShowReady();
    void UpdateRestart();
    void ShowProgress();
    void SetButtons(u32 firstBmg, u32 secondBmg, const Text::Info* info); //0: without it
    void SetText(u32 bmgId, const Text::Info& info);
    void ShowNotes(); //the news' text, of the page shown
    enum PageButtonPlaces {
        PAGEBUTTONS_NONE,
        PAGEBUTTONS_SIDES, //of the window: the news' pages
        PAGEBUTTONS_ROW //up and down, next to Back: the changelog
    };
    void SetPageButtons(PageButtonPlaces places);
    void TurnPage(bool isOlder);
    void ShowQR(bool isShown); //the QR code of the news' link, made the first time
    void LoadBar(u32 firstControl, EGG::Heap* heap); //the download's progress bar: two controls
    void SetBar(u32 done, u32 total);
    void HideBar();
    void FreeQR();
    bool HasChangelogButton() const; //the second button opens the changelog
    void SetChangelogShown(bool isShown);
    void ScrollChangelog();
    void OnButtonClick(PushButton& button, u32 hudSlotId);
    void OnBackPress(u32 hudSlotId);
    void Choose(bool isFirst);
    void Close();

    ControlsManipulatorManager manipulatorManager;
    BlackBackControlForMessage backdrops[2];
    MessageWindowControlScaleFade window;
    PushButtonScaleFade buttons[2];
    PushButtonScaleFade pageButtons[2]; //newer, older: buttonId 2 and 3
    LayoutUIControl qr; //TeamMii's: its picture "chara" gets the code's texture
    LayoutUIControl bar[2]; //the same control twice more, each with a texture made here: the bar's frame, and what fills it
    Changelog changelog;
    PtmfHolder_2A<UpdatePage, void, PushButton&, u32> onButtonClickHandler;
    PtmfHolder_1A<UpdatePage, void, u32> onBackPressHandler;
    View view;
    View changelogFrom; //where its Back goes to
    u32 notePage; //0: the newest beta's
    u32 shownDone; //the progress on the screen
    u32 viewFrames; //since the view came up
    bool isClosing;
    bool isCheck; //the license page opened it
    bool isMyStuff; //the settings opened it, for My Stuff's restart
    bool isOnline; //the main menu's online buttons opened it
    bool isChangelog; //the license page opened the changelog alone
    bool isTrackList; //and only its track updates
    bool hasChangelog; //its files are there, and this is the license page's section
    bool isRestartWanted;
    bool isLeaving; //My Stuff's Restart Later: as soon as the reading is over
    bool hasQRPane;
    bool hasBar;
    u8* qrTexture; //from the network heap, while the QR view is up
    u32 qrTextureSize;
    float windowY; //the window's own place
    static bool isNoStartTold;
    static bool isInstallNoteTold;
    static bool isTracksNoteTold;
    static bool isCheckWanted; //by the one who opens this page now
    static bool isChangelogWanted; //the same
    static bool isTrackListWanted;
    static bool isMyStuffWanted; //the same, for My Stuff
    static bool isOnlineWanted; //the same, for the online buttons
    static bool isGoingOnline;
    static bool isMyStuffTold;
    static bool isMyStuffAnswered;
};

}//namespace Update
}//namespace Pulsar
#endif
