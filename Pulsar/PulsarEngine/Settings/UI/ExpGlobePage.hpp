#ifndef _PUL_GLOBEPAGE_
#define _PUL_GLOBEPAGE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/Globe.hpp>

/*Extends the globe page (it shows the friend room's messages over the globe) with the start message's mode bubble: "MODE: MOGI" and such,
a small red bubble under "Let's start a VS Race!", flashing, with the host's Game Mode, while the globe shows that message.
It is the globe's control and not the friend room's (ExpFroom): a start ends the friend room page (UnkFriendRoomManager::HandleROOMPacket
flags it, FriendRoom::AfterControlUpdate ends it) before the globe has turned to the host and shows the message.
Every globe page is one of these (ExpSection::CreateAndInitPage), so Globe::OnInit's third control is always there
*/
namespace Pulsar {
namespace UI {
class ExpGlobe : public Pages::Globe {
public:
    ExpGlobe();
    void OnInit() override;
    void OnActivate() override;
    void AfterControlUpdate() override;

    //the host's Game Mode on the start message the globe is showing (set with it, ExpFroomMessages.cpp's CorrectRoomStartButton): the
    //BMG of the sub-bubble's text, 0 for none (a normal race, or another message)
    static u32 startModeBmg;

private:
    void UpdateModeBubble();
    LayoutUIControl modeBubble;
    u32 modeBubbleBmg; //the text it was shaped for
    u32 modeBubbleFrame; //frames it has been up, for the flashing
};
}//namespace UI
}//namespace Pulsar
#endif
