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
    The CT order setting (Alphabetical, Retros Only, CTs Only, Random), as a popup over the cup select: L+R (GameCube, Classic
    Controller) or - (Wii Remote) opens it (ExpCupSelect). The game's popup look: its dark backdrop and its wide popup buttons, with
    the page's title and bottom bar, and the menus' top bar. A picks an order, which the cups behind take at once; B or Back closes it
*/
class CTOrderPopup : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_CTORDER;
    static const int orderCount = 4;

    CTOrderPopup(bool hasMenuObiTop); //the section has the menus' top bar (TopMenuOverlay), which the popup then shows again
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
    void OnOrderClick(PushButton& button, u32 hudSlotId);
    void OnOrderSelect(PushButton& button, u32 hudSlotId);
    void OnOrderDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackPress(u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void Close(u32 animDirection, float delay);

    BlackBackControlForMessage backdrop; //the game's popup backdrop, which fades in and out with the page
    PushButton orders[orderCount]; //buttonId: the place in the row, Settings::Params::GetRadioOption gives the order
    CTOrderPopupObiTop obiTop; //a control only when hasObiTop
    PtmfHolder_2A<CTOrderPopup, void, PushButton&, u32> onBackButtonClickHandler;
    bool isClosing;
    bool hasObiTop;
};

}//namespace UI
}//namespace Pulsar
#endif
