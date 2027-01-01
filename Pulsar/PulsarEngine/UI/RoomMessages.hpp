#ifndef _PUL_ROOMMESSAGES_
#define _PUL_ROOMMESSAGES_
#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>

namespace Pulsar {
namespace UI {

/*Who is gone from an online room, in a small bubble (2026-12-31, the user: "make a small bubble message pop up mid race saying This person disconnected
and if they were the host it'll say who the new host is and it'll also say it on the voting screen after that race ended"): "Toad disconnected", and in a
friend room whose host that was, "New host: Daisy" under it (Network/HostSwitch.hpp). In the race it comes at once (CtrlRaceRoomMessage), once more at the
next vote (ExpSELECTStageMgr, on all of its pages), or in the lobby when that was a Grand Prix's last race, and there and at the vote also when it happens
then. The network thread notes it with the name, which the game forgets a moment later, and each page that shows it reads on from where it began.
The bubble is the mode bubble's (Settings/UI/ModeBubble.hpp), as wide as its text. In the race it is small and lets the race through, under the item box (the user,
the same day: "decrease the size of the bubble for those messages and put them underneath the item box and add a bit of opacity as well ... less distracting")*/
namespace RoomMessages {

//Network thread
void OnConsoleLost(u8 aid, bool isGoodbye); //right before the game forgets who that was. A goodbye: that console closed the connection itself
void OnNextHost(u8 aid); //a friend room's host is gone, and this console is the next one: right before OnConsoleLost for the lost one
void OnOtherHost(u8 aid); //it is this one after all
void OnOutOfRoom();

//Menu thread
void OnRaceShown(); //what was said during the last race has been said again

//The bubbles of a page: two of its controls, one above the other, or only one (the messages then come one after the other)
class Bubbles {
public:
    static const u32 count = 2;
    enum Look {
        LOOK_MENU, //x is the bubble's middle
        LOOK_RACE //x is where it begins, and what is behind it shows through
    };
    static void Load(LayoutUIControl& pill, const char* folder, const char* name); //hidden
    //y: the upper one's middle. A longer text than most makes its bubble smaller. The messages since the last race was loaded, if they haven't been said again yet
    void Init(LayoutUIControl* upper, LayoutUIControl* lower, Look look, float x, float y, float scale, float maxWidth);
    void Move(float x, float y);
    bool IsBusy() const; //there is something to show
    void Update(bool isHidden); //each frame. While they are hidden, no time goes by for them
private:
    struct Pill {
        LayoutUIControl* control; //nullptr: this page has only one
        u32 frame; //since it came, 0: nothing in it
        float width;
        float scale;
    };
    void Show(Pill& pill, u32 message);
    void Place(u32 index);
    Pill pills[count];
    Look look;
    float x;
    float y;
    float scale;
    float maxWidth;
    u32 next; //the next message to show
};

}//namespace RoomMessages

//The page under all of a vote's pages, with the clock. Its bubble is drawn with it, between the page's title and the clock: every other place is taken in a full room
class ExpSELECTStageMgr : public Pages::SELECTStageMgr {
public:
    void OnInit() override;
    void BeforeControlUpdate() override;
    void AfterControlUpdate() override;
    void OnDeactivate() override;
private:
    LayoutUIControl pill;
    RoomMessages::Bubbles bubbles;
};

}//namespace UI
}//namespace Pulsar
#endif
