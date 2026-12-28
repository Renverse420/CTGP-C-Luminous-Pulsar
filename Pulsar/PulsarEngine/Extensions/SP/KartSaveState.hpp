#pragma once

#include <kamek.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Kart/KartPlayer.hpp>
#include <MarioKartWii/Kart/KartPhysics.hpp>
#include <MarioKartWii/Kart/KartMovement.hpp>
#include <MarioKartWii/Kart/KartWheel.hpp>
#include <MarioKartWii/Item/ItemPlayer.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/Kart/KartStatus.hpp>
#include <MarioKartWii/3D/Camera/RaceCamera.hpp>

namespace Pulsar {
namespace SP {

struct PODKartBoost {
    s16 mtFrames;
    s16 starFrames;
    s16 mushroomBoostPanelFrames;
    s16 bulletFrames;
    s16 trickZipperFrames;
    s16 megaFrames;
    u16 types;
    float multiplier;
    float acceleration;
    float speedLimit;
    s16 zipperBoost;
};

struct PODItemTimers {
    s16 offroadInvincibilityFrames;
    s16 mushroomBoost2;
    s16 starTimer;
    s16 shockTimer;
    s16 blooperCharacterInk;
    bool inked;
    s16 crushTimer;
    s16 megaTimer;
};

struct PODKartTrick {
    s16 nextTimer;
    float rotDir;
    float angle;
    float angleDiff;
    s16 cooldown;
    Quat rot;
};

struct PODKartWheelie {
    float wheelieRot;
    u32 wheelieTimer;
    u16 wheelietimer2;
    u16 wheelieCooldown;
    u8 field_0x2AC;
};

struct PODKartStatusBits {
    u32 bitfield0;
    u32 bitfield1;
    u32 bitfield2;
    u32 bitfield3;
    u32 bitfield4;
};

struct MinifiedWheelPhysics {
    Vec3 m_position;
    Vec3 m_lastPos;
    Vec3 m_lastPosDiff;
};

class KartSaveState {
public:
    //no constructor: the one KartSaveState is in SaveStateManager's raw memory, and save writes every field reload reads (a constructor
    //would also call Item::PlayerInventory's, which the pack's symbols don't have)

    void save(Kart::Player* kartPlayer, Kart::Physics* physics, Kart::Movement* movement, Item::Player* itemPlayer, RaceinfoPlayer* riPlayer);
    void reload(Kart::Player* kartPlayer, Kart::Physics* physics, Kart::Movement* movement, Item::Player* itemPlayer, RaceinfoPlayer* riPlayer);

private:
    // Standard Physics Fields
    Vec3 m_position;
    Vec3 m_speed0;
    Vec3 m_speed1Adj;
    Vec3 m_speed2;
    Vec3 m_speed3;
    Vec3 m_speed;
    Vec3 m_rotVec0;
    Vec3 m_rotVec1;
    Vec3 m_rotVec2;
    Quat m_mainRot;
    Quat m_fullRot;
    Quat m_specialRot; 

    // Master PhysicsHolder Node Fields
    Vec3 m_phPosition;
    Vec3 m_phSpeed;
    Mtx34 m_phTransforMtx;
    Quat m_phQuats[6];

    // State Machine Memory
    float m_engineSpeed;
    PODKartBoost m_boostState;
    PODItemTimers m_itemTimers;
    PODKartTrick m_trickState;
    PODKartWheelie m_bikeState;
    PODKartStatusBits m_statusBits;

    u16 m_mtCharge;
    u16 m_smtCharge;
    u16 m_driftState;
    int m_hopFrame;
    s16 m_flooorCollisionCount;

    // Raceinfo fields
    u16 m_currentLap;
    u16 m_checkpoint;
    u8 m_currentKCP;
    u8 m_maxKCP; //the last key checkpoint reached: without it the line doesn't count a lap once the kart is back before it
    u8 m_respawn;
    float m_raceCompletion;
    float m_raceCompletionMax;
    float m_firstKcpLapCompletion;
    float m_nextCheckpointLapCompletion;
    float m_nextCheckpointLapCompletionMax;

    // Tire Suspension Physics
    MinifiedWheelPhysics m_wheelPhysics[4];

    // Native Item Snapshot
    Item::PlayerInventory m_inventory;

    // Exact Camera State
    GameCamValues m_camForwards;
};

} // namespace SP
} // namespace Pulsar