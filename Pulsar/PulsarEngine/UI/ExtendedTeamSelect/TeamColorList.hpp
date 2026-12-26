#ifndef _PUL_TEAMCOLORLIST_
#define _PUL_TEAMCOLORLIST_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <UI/UI.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>

namespace Pulsar {
namespace UI {

/*
    The list of the 15 team colors that a click on a player's arrow opens (2026-12-25, the user: "can you make it so when extended teams is
    enabled and when the host has to pick a color, can they click it to load a color list to easily pick it, on the voting screen too").
    Until then each click on an arrow went on to the next color, up to 14 of them.

    It is a part of the pages that have the arrows (ExtendedTeamSelect; at the vote ExpVR, see VoteTeams.hpp) and not a page over them: with
    the team select opened from the friend room, nine of the ten layers of pages the game has room for are in use.

    While it is open, its page hides everything else but the player's own row, which stands above the keys in the color of the key with the
    cursor. The cursor starts on the player's own color. A key takes that color, Back and B leave the player's as it is.

    A key is the number pad's (NumberPadKeyboard) in another size, its face in the team's color
*/
class TeamColorList {
public:
    static const u32 keyCount = TEAM_COUNT;

    TeamColorList();
    //while the page loads its controls: key idx, as the page's control controlId. onPick gets the key that is clicked (GetTeam)
    UIControl* LoadKey(Page& page, u32 controlId, u32 idx, const PtmfHolder_2A<Page, void, PushButton&, u32>& onPick);
    void Open(ExtendedTeamID team); //the player's own
    void Close();
    bool IsOpen() const { return this->isOpen; }
    void Update(); //each frame while it is open
    ExtendedTeamID GetShownTeam() const; //the one the cursor is on, or else the player's own
    static ExtendedTeamID GetTeam(const PushButton& key);

    //A page's button that the cursor and the pointer can get to, or not: the pointer also finds a hidden one
    static void SetReachable(PushButton& button, bool isReachable);
    //the cursor is on one of a page's 12 arrows
    static bool IsOnArrow(const ControlsManipulatorManager& manager, const PushButton* arrows);
    //The player's row above the keys, or back in its place among the others (home, as LayoutUIControl::positionAndscale[0] had it)
    static void PlaceRow(LayoutUIControl& row, const Vec3& home, bool isAboveKeys);

private:
    void ColorKey(u32 idx);

    PushButton keys[keyCount];
    ExtendedTeamID team;
    bool isOpen;
    u8 framesOpen;
    u8 light[keyCount]; //how bright each key's face is: brighter with the cursor on it
};

}//namespace UI
}//namespace Pulsar

#endif
