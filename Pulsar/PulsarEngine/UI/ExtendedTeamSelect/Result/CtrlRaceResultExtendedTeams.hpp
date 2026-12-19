#ifndef __EXTENDEDTEAMS_CTRL_RESULT_HPP
#define __EXTENDEDTEAMS_CTRL_RESULT_HPP

#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceResultTeam.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>

namespace Pulsar {
namespace UI {

class CtrlRaceResultExtendedTeams : public LayoutUIControl {
public:
    void InitSelf() override;
    void OnUpdate() override;
    const char *GetClassName() const override;

    void Load(ExtendedTeamID teamID, int numTeams, int teamIdx);
    bool IsResultAnimDone() const;
    void SetTeamPoint(); //the team's total (textInfo's intToPass[0]) above its players

    ExtendedTeamID teamId;
    CtrlRaceResultTeam::Player players[6];

    LayoutUIControl items[6];
    LayoutUIControl *resultTeamPoint;

    Text::Info textInfo;
    float currentScore;
    u32 teamScore;

    //the total in the game's number font in the team's color, as the battle point counter (2026-12-14): numberFont false, the plain
    //digits tinted in the team's color as before (when there was no memory for the recolored copy). numbers: the race's copy for the
    //team (shared with the point counters), none for red and blue
    TeamNumbers* numbers;
    bool numberFont;
};

}  // namespace UI
}  // namespace Pulsar

#endif