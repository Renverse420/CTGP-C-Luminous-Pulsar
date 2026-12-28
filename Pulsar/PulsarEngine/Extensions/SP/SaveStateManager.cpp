#include <Extensions/SP/SaveStateManager.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Kart/KartPlayer.hpp>
#include <MarioKartWii/Kart/KartPhysics.hpp>
#include <MarioKartWii/Kart/KartMovement.hpp>
#include <MarioKartWii/Kart/KartBody.hpp>
#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>

namespace Pulsar {
namespace SP {

//The one manager lives in static memory and is never constructed: a constructor of the code's own statics runs when the loader takes the
//code in, before the game's module is linked, and save writes every field reload reads. Words, so its floats are aligned
static u32 s_managerBuffer[(sizeof(SaveStateManager) + 3) / 4];
SaveStateManager* SaveStateManager::s_instance = nullptr;

SaveStateManager* SaveStateManager::Instance() {
    if(!s_instance) {
        s_instance = reinterpret_cast<SaveStateManager*>(s_managerBuffer);
        s_instance->m_hasSaveState = false;
    }
    return s_instance;
}

void SaveStateManager::reset() {
    m_hasSaveState = false;
}

void SaveStateManager::save() {
    if(SaveTo(m_kartSaveState)) m_hasSaveState = true;
}

bool SaveStateManager::reload() {
    return m_hasSaveState && LoadFrom(m_kartSaveState);
}

bool SaveStateManager::SaveTo(KartSaveState& state) {
    Kart::Manager* kartMgr = Kart::Manager::sInstance;
    Raceinfo* raceInfo = Raceinfo::sInstance;
    if(!kartMgr || kartMgr->playerCount == 0 || !raceInfo || !Item::Manager::sInstance) return false;

    Kart::Player* kartPlayer = kartMgr->GetKartPlayer(0);
    RaceinfoPlayer* riPlayer = raceInfo->players[0];
    if(!kartPlayer || !riPlayer) return false;

    Kart::Physics* physics = kartPlayer->pointers.kartBody->kartPhysicsHolder->physics;
    Kart::Movement* movement = kartPlayer->pointers.kartMovement;
    Item::Player* itemPlayer = &Item::Manager::sInstance->players[0];

    state.save(kartPlayer, physics, movement, itemPlayer, riPlayer);
    return true;
}

bool SaveStateManager::LoadFrom(KartSaveState& state) {
    Kart::Manager* kartMgr = Kart::Manager::sInstance;
    Raceinfo* raceInfo = Raceinfo::sInstance;
    if(!kartMgr || kartMgr->playerCount == 0 || !raceInfo || !Item::Manager::sInstance) return false;

    Kart::Player* kartPlayer = kartMgr->GetKartPlayer(0);
    RaceinfoPlayer* riPlayer = raceInfo->players[0];
    if(!kartPlayer || !riPlayer) return false;

    Kart::Physics* physics = kartPlayer->pointers.kartBody->kartPhysicsHolder->physics;
    Kart::Movement* movement = kartPlayer->pointers.kartMovement;
    Item::Player* itemPlayer = &Item::Manager::sInstance->players[0];

    state.reload(kartPlayer, physics, movement, itemPlayer, riPlayer);
    return true;
}

} // namespace SP
} // namespace Pulsar
