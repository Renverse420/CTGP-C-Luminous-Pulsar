#ifndef _PUL_FROOMPAGE_
#define _PUL_FROOMPAGE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/UI/Page/Other/Globe.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/ROOM.hpp>
#include <Settings/UI/SettingsPanel.hpp>
#include <UI/RoomMessages.hpp>

/*Extends FriendRoom to add a settings and a change teams button; contrary to the other two pages where the settings are present,
here they are added as a layer. That is because the FriendRoom still needs to run in the background as it is what checks when players join/leave,
when the host starts a gamemode etc...
Consequently, most controls present on the FriendRoom (whether its own or other Pages') are hidden when these buttons are pressed
to prevent ugly Z-fighting
*/
namespace Pulsar {
namespace UI {
class ExpFroom : public Pages::FriendRoom {
public:
    ExpFroom();
    void OnInit() override;
    void AfterControlUpdate() override;
    void OnResume() override;
    void OnMessageBoxClick(Pages::MessageBoxTransparent* msgPage);
    void OnActivate() override;

private:
    void ExtOnButtonSelect(PushButton& button, u32 hudSlotId);
    void OnSettingsButtonClick(PushButton& button, u32 hudSlotId);
    void OnTeamsButtonClick(PushButton& button, u32 hudSlotId);
    void OnKickButtonClick(PushButton& button, u32 hudSlotId);
    void OnCloseButtonClick(PushButton& button, u32 hudSlotId); //the host's Close (FriendRoom::startButton): the host settings' start check
    PtmfHolder_2A<ExpFroom, void, PushButton&, u32> onSettingsClickHandler;
    PtmfHolder_2A<ExpFroom, void, PushButton&, u32> onTeamsClickHandler;
    PtmfHolder_2A<ExpFroom, void, PushButton&, u32> onKickClickHandler;
    PtmfHolder_2A<ExpFroom, void, PushButton&, u32> onCloseClickHandler;
    PushButton settingsButton;
    PushButton teamsButton;
    PushButton kickButton;
    bool areControlsHidden;

    //"MODE: MOGI" and such (ModeBubble) above the bottom bar's right end, all the time: the host's Game Mode, which changes as the host
    //changes it (hostGameMode for a guest). 0 hides it
    void UpdateModeBubble(u32 bmgId);
    float GetCornerBubbleX(float halfWidth) const; //the center for a bubble in that corner: clear of the Kick label and the screen's sides
    LayoutUIControl modeBubble;
    u32 modeBubbleBmg; //the text it was shaped for
    u32 modeBubbleFrame; //frames it has been up, for the flashing
    float modeBubbleWidth; //on the screen
    float modeBubbleX; //its center on the screen, sliding to where it goes
    bool isModeBubblePlaced; //false while it is hidden: it shows at its place, without sliding there

    //A Direct Join room's room server, "SERVER: CONNECTED" and such (DirectJoin::GetTraversalStatus), the same kind of bubble, right above
    //the mode bubble with its right end over the mode bubble's (in the mode bubble's place while that one is hidden), all the time. 0 hides it
    void UpdateServerBubble(u32 bmgId);
    LayoutUIControl serverBubble;
    u32 serverBubbleBmg;
    u32 serverBubbleFrame; //for the flashing while the mode bubble is hidden; with it, the two flash together
    float serverBubbleWidth;

    //A Direct Join host's room code ("Room Code: 1234-5678-9012") in the middle of the top bar, right above the Mii heads, all the time
    //once the code exists (UpdateRoomCode)
    void UpdateRoomCode(bool hidden);
    LayoutUIControl roomCode;
    LayoutUIControl messagePills[RoomMessages::Bubbles::count]; //who is gone from the room, and who is its host now
    RoomMessages::Bubbles messageBubbles;
    u64 roomCodeShown; //the code its text was made for
    bool isRoomCodeSet; //false until the text is made, and again when the page opens
    //The host's start of a friend room race or battle: since 2026-12-14 the room's Close opens the host settings at once (OnCloseButtonClick),
    //without the game's mode list (VS, Team VS, Balloon Battle, Coin Runners, and on Retro WFC the two worldwide starts). The settings panel
    //comes up with only the host page (SettingsPanel::BeginStartCheck); its Start sends the start (SendHeldStart), its mode from the Battle
    //setting, B goes back to the room. A start from the mode list, if it ever opens, is still held for the check (HoldStart)
    enum StartCheck {
        START_CHECK_NONE,
        START_CHECK_HELD, //the mode list is closing
        START_CHECK_OPENING, //back in the room, or Close pressed: the settings panel comes up next frame
        START_CHECK_OPEN,
        START_CHECK_CONFIRMED, //its Start: the start goes out when the room is back
        START_CHECK_SENDING //HoldStart lets it through
    };
    void SendHeldStart();
    u8 startCheck;
    u8 heldStartMode; //the mode list's button: 0 VS, 1 team VS (never sent now), 2 balloon battle, 3 coin runners
    u32 heldStartPacket;
    bool isTableOpening; //a GP just ended: the room's table (EventTablePage's room mode, RoomTable) opens over the room once it can
public:
    PulPageId topSettingsPage;

    //the host's Game Mode as the host's last ROOM packet had it (PulROOM::liveGameMode, Network/PulROOM.cpp), for a guest's mode bubble
    static u8 hostGameMode;
    static const u8 unknownHostGameMode = 0xFF; //no such packet yet in this room (or the host's build doesn't send it)

    static bool HoldStart(u32 packet); //from SetBroadcastROOMPacket: true if the start waits for the check, and isn't sent
    static bool IsStartHeld(u32 packet); //the start HoldStart just held: the mode list's click doesn't keep it as the host's sent message either
    void EndStartCheck(bool isStarting); //the settings panel's Start (true) or B (false)
};

void SetBroadcastROOMPacket(RKNet::ROOMHandler* handler, u32 packet); //UI/ExtendedTeamSelect/ExtendedTeamSelectMisc.cpp
}//namespace UI
}//namespace Pulsar
#endif