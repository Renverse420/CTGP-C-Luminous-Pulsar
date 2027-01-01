#ifndef _PULSAR_OTT_
#define _PULSAR_OTT_
#include <kamek.hpp>

namespace Pages {
class SELECTStageMgr;
}

namespace Pulsar {
namespace OTT {

//Combo Change After Vote (the host's SETTINGHOST_RADIO_OTTCHANGECOMBO): once the vote's roulette has stopped, everyone picks a character and a vehicle for
//the track that won, with 10 seconds on the clock; the race starts for all together when the last one is done. Where this console is in that:
enum VoteState {
    COMBO_NONE, //the vote, or a race without it
    COMBO_SELECTION, //on the character, vehicle and drift pages
    COMBO_SELECTED, //done: waits until everyone else is
    WAITING_FOR_START, //everyone is done: waits for the host's word
    HOST_START, //the host only: it has given it, and waits until the others are on their way
    SELECT_READY, //on to the race
    COMBO_LEFT //on its way there
};

struct Mgr {
    Mgr() : hideNames(false) {}
    void Reset() {
        voteState = COMBO_NONE;
        aidsInRace = 0;
    }
    u32 voteState;
    bool hideNames;
    u32 aidsInRace;
};

//This vote has it, as its host's packets say: known from the vote's first page on (the game waits for everyone's packets before that)
bool IsComboOffered();

//The drift page's click, one or two players on this console: if it was the last page after the vote, the new combos go out to the others. False: it's the
//usual one before the track select
bool OnComboPicked();
void BeforeVotePageUpdate(Pages::SELECTStageMgr* page); //every frame: the page's own update, and where the combos after the vote are
//void AddGhostToVS();

}//namespace OTT
}//namespace Pulsar

#endif
