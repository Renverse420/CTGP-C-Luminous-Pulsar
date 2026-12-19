#include <kamek.hpp>
#include <PulsarSystem.hpp>
#include <Gamemodes/OnlineTT/OnlineTT.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <DirectJoin/LateJoin.hpp>

namespace Pulsar {
//For hooks which are shared by different things

namespace Race {
//GPVSLeaderboardUpdate::FillRows adds the race's points to the menu scenario's players; the Event Table keeps them (UI/EventTable)
void UpdatePoints(RacedataScenario& scenario) {
    const GameType oldType = scenario.settings.gametype;
    const System* system = System::sInstance;
    Racedata* racedata = Racedata::sInstance;

    if(system->IsContext(PULSAR_MODE_KO) && system->koMgr->isSpectating) scenario.settings.gametype = GAMETYPE_DEFAULT;
    bool hasVSGhost = false;
    if(system->IsContext(PULSAR_MODE_OTT)) {
        if(racedata->racesScenario.players[racedata->racesScenario.playerCount - 1].playerType == PLAYER_GHOST) {
            hasVSGhost = true;
            scenario.players[racedata->racesScenario.playerCount - 1].finishPos = racedata->racesScenario.playerCount;
            racedata->racesScenario.playerCount--;
        }
    }
    scenario.UpdatePoints();
    racedata->menusScenario.settings.gametype = oldType;
    UI::EventTablePage::RecordRace(scenario);
    DirectJoin::LateJoin::RecordRaceEnd(scenario); //the host keeps everyone's points for a player who leaves and comes back
}
kmCall(0x8085c878, UpdatePoints);

//The same for the team leaderboard's (team VS, battles)
static void UpdateTeamPoints(RacedataScenario& scenario) {
    scenario.UpdatePoints();
    UI::EventTablePage::RecordRace(scenario);
    DirectJoin::LateJoin::RecordRaceEnd(scenario);
}
kmCall(0x8085cf64, UpdateTeamPoints);
}//namespace Race
}//namespace Pulsar