#ifndef _PUL_CTORDERPOPUP_
#define _PUL_CTORDERPOPUP_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/UI/Ctrl/MessageWindowControl.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

//The menus' top bar (TopMenuOverlay's bg/MenuObiTop) again, in front of the popup's backdrop, which darkens the overlay's own (the
//game's StartRace popup has its own top bar too). It fades in and out with the page rather than sliding sideways as a plain control
class CTOrderPopupObiTop : public LayoutUIControl {
public:
    void SetPositionAnim(PositionAndScale& positionAndScale, float curFrame) override;
};

/*
    The CT order setting (Alphabetical, Retros Only, CTs Only, Random, Custom), as a popup over the cup select: L+R (GameCube, Classic
    Controller) or - (Wii Remote) opens it (ExpCupSelect). The game's popup look: its dark backdrop and its wide popup buttons, with
    the page's title and bottom bar, and the menus' top bar. A picks an order, which the cups behind take at once; B or Back closes it.

    Under them a sixth button opens the track finder (TrackFinder).
    Custom is the player's own cups (CustomLayout). In the offline menus a seventh button opens the cup organizer (CupOrganizer), and so does
    Custom while there are none. The organizer opens this popup too, for a layout to start from: the pack's four, then Close Gaps and Clear All
*/
class CTOrderPopup : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_CTORDER;
    static const int buttonCount = 7;

    enum Purpose {
        PURPOSE_PICK, //over the cup select: the cups it shows
        PURPOSE_COPY //over the cup organizer: what its cups start from
    };

    CTOrderPopup(bool hasMenuObiTop); //the section has the menus' top bar (TopMenuOverlay), which the popup then shows again
    void SetPurpose(Purpose purpose) { this->purpose = purpose; } //before it is opened
    void OnInit() override;
    void OnActivate() override;
    void OnDeactivate() override;
    void BeforeControlUpdate() override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

private:
    //what a button does: an order (MenuSettingLayout), or one of these
    enum Choice {
        CHOICE_FIND = 0x10, //the track finder
        CHOICE_EDIT, //the organizer
        CHOICE_CLOSEGAPS,
        CHOICE_CLEAR,
        CHOICE_NONE //hidden
    };
    u32 GetChoice(int button) const;
    static u32 GetNameBmg(u32 choice);
    u32 GetDescriptionBmg(u32 choice) const;

    void OnOrderClick(PushButton& button, u32 hudSlotId);
    void OnOrderSelect(PushButton& button, u32 hudSlotId);
    void OnOrderDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackPress(u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void SetUp(bool isUp); //the page under it hides its title, bottom bar and back button while the popup is up
    void PlaceButtons();
    void Pick(u32 order);
    void ChangeCustomLayout(u32 choice);
    void Close(u32 animDirection, float delay);

    BlackBackControlForMessage backdrop; //the game's popup backdrop, which fades in and out with the page
    PushButton buttons[buttonCount]; //buttonId: its place from the top (GetChoice)
    CTOrderPopupObiTop obiTop; //a control only when hasObiTop
    PtmfHolder_2A<CTOrderPopup, void, PushButton&, u32> onBackButtonClickHandler;
    Purpose purpose;
    bool isClosing;
    bool hasObiTop;
};

}//namespace UI
}//namespace Pulsar
#endif
