#include <Extensions/SP/KartSaveState.hpp>
#include <MarioKartWii/Kart/KartBody.hpp>
#include <MarioKartWii/Kart/KartStatus.hpp>
#include <include/c_string.h>

namespace Pulsar {
namespace SP {

void KartSaveState::save(Kart::Player* kartPlayer, Kart::Physics* physics, Kart::Movement* movement, Item::Player* itemPlayer, RaceinfoPlayer* riPlayer) {
    // Preserve standard physics momentum and rotation
    m_position = physics->position;
    m_speed0 = physics->speed0;
    m_speed1Adj = physics->speed1Adj;
    m_speed2 = physics->speed2;
    m_speed3 = physics->speed3;
    m_speed = physics->speed;
    m_rotVec0 = physics->rotVec0;
    m_rotVec1 = physics->rotVec1;
    m_rotVec2 = physics->rotVec2;
    m_mainRot = physics->mainRot;
    m_fullRot = physics->fullRot;
    m_specialRot = physics->specialRot; 

    // Preserve Master PhysicsHolder Nodes
    Kart::PhysicsHolder* ph = kartPlayer->pointers.kartBody->kartPhysicsHolder;
    m_phPosition = ph->position;
    m_phSpeed = ph->speed;
    m_phTransforMtx = ph->transforMtx;
    for (int i = 0; i < 6; i++) {
        m_phQuats[i] = ph->unknown_0x24[i];
    }

    // Capture Exact Boost State
    m_engineSpeed = movement->engineSpeed;
    m_boostState.mtFrames = movement->boost.mtFrames;
    m_boostState.starFrames = movement->boost.starFrames;
    m_boostState.mushroomBoostPanelFrames = movement->boost.mushroomBoostPanelFrames;
    m_boostState.bulletFrames = movement->boost.bulletFrames;
    m_boostState.trickZipperFrames = movement->boost.trickZipperFrames;
    m_boostState.megaFrames = movement->boost.megaFrames;
    m_boostState.types = movement->boost.types;
    m_boostState.multiplier = movement->boost.multiplier;
    m_boostState.acceleration = movement->boost.acceleration;
    m_boostState.speedLimit = movement->boost.speedLimit;
    m_boostState.zipperBoost = movement->zipperBoost;

    // Capture Offroad Invincibility and Item Timers
    m_itemTimers.offroadInvincibilityFrames = movement->offroadInvincibilityFrames;
    m_itemTimers.mushroomBoost2 = movement->mushroomBoost2;
    m_itemTimers.starTimer = movement->starTimer;
    m_itemTimers.shockTimer = movement->shockTimer;
    m_itemTimers.blooperCharacterInk = movement->blooperCharacterInk;
    m_itemTimers.inked = movement->inked;
    m_itemTimers.crushTimer = movement->crushTimer;
    m_itemTimers.megaTimer = movement->megaTimer;

    // Capture Drift & Hops
    m_mtCharge = movement->mtCharge;
    m_smtCharge = movement->smtCharge;
    m_driftState = movement->driftState;
    m_hopFrame = movement->hopFrame;
    m_flooorCollisionCount = movement->flooorCollisionCount;

    // Capture Exact Trick Variables
    if (movement->trick) {
        m_trickState.nextTimer = movement->trick->nextTimer;
        m_trickState.angle = movement->trick->angle;
        m_trickState.angleDiff = movement->trick->angleDiff;
        m_trickState.rotDir = movement->trick->rotDir;
        m_trickState.cooldown = movement->trick->cooldown;
        m_trickState.rot = movement->trick->rot;
    }

    // Capture Exact Wheelie Variables
    if (kartPlayer->values->isBike) {
        Kart::MovementBike* bikeMove = reinterpret_cast<Kart::MovementBike*>(movement);
        m_bikeState.wheelieRot = bikeMove->wheelieRot;
        m_bikeState.wheelieTimer = bikeMove->wheelieTimer;
        m_bikeState.wheelietimer2 = bikeMove->wheelietimer2;
        m_bikeState.wheelieCooldown = bikeMove->wheelieCooldown;
        m_bikeState.field_0x2AC = bikeMove->field_0x2AC; 
    }

    // Capture Exact Engine State Machine Flags
    Kart::Status* status = kartPlayer->pointers.kartStatus;
    if (status) {
        m_statusBits.bitfield0 = status->bitfield0;
        m_statusBits.bitfield1 = status->bitfield1;
        m_statusBits.bitfield2 = status->bitfield2;
        m_statusBits.bitfield3 = status->bitfield3;
        m_statusBits.bitfield4 = status->bitfield4;
    }

    // Checkpoints & Laps
    m_currentLap = riPlayer->currentLap;
    m_checkpoint = riPlayer->checkpoint;
    m_currentKCP = riPlayer->currentKCP;
    m_raceCompletion = riPlayer->raceCompletion;

    // Save Wheel Coordinates
    for (u8 i = 0; i < kartPlayer->values->wheelCount0; i++) {
        m_wheelPhysics[i].m_position = kartPlayer->pointers.wheels[i]->wheelPhysics->position;
        m_wheelPhysics[i].m_lastPos = kartPlayer->pointers.wheels[i]->wheelPhysics->lastPos;
        m_wheelPhysics[i].m_lastPosDiff = kartPlayer->pointers.wheels[i]->wheelPhysics->lastPosDiff;
    }

    // Items
    m_inventory = itemPlayer->inventory;

    // Capture Exact Camera Variables
    if (kartPlayer->pointers.camera) {
        m_camForwards = kartPlayer->pointers.camera->forwards;
    }
}

void KartSaveState::reload(Kart::Player* kartPlayer, Kart::Physics* physics, Kart::Movement* movement, Item::Player* itemPlayer, RaceinfoPlayer* riPlayer) {
    // Restore standard physics momentum and rotation
    physics->position = m_position;
    physics->speed0 = m_speed0;
    physics->speed1Adj = m_speed1Adj;
    physics->speed2 = m_speed2;
    physics->speed3 = m_speed3;
    physics->speed = m_speed;
    physics->rotVec0 = m_rotVec0;
    physics->rotVec1 = m_rotVec1;
    physics->rotVec2 = m_rotVec2;
    physics->mainRot = m_mainRot;
    physics->fullRot = m_fullRot;
    physics->specialRot = m_specialRot; 

    // Restore Master PhysicsHolder Nodes
    Kart::PhysicsHolder* ph = kartPlayer->pointers.kartBody->kartPhysicsHolder;
    ph->position = m_phPosition;
    ph->speed = m_phSpeed;
    ph->transforMtx = m_phTransforMtx;
    for (int i = 0; i < 6; i++) {
        ph->unknown_0x24[i] = m_phQuats[i];
    }

    // Restore Exact Boost State
    movement->engineSpeed = m_engineSpeed;
    movement->boost.mtFrames = m_boostState.mtFrames;
    movement->boost.starFrames = m_boostState.starFrames;
    movement->boost.mushroomBoostPanelFrames = m_boostState.mushroomBoostPanelFrames;
    movement->boost.bulletFrames = m_boostState.bulletFrames;
    movement->boost.trickZipperFrames = m_boostState.trickZipperFrames;
    movement->boost.megaFrames = m_boostState.megaFrames;
    movement->boost.types = m_boostState.types;
    movement->boost.multiplier = m_boostState.multiplier;
    movement->boost.acceleration = m_boostState.acceleration;
    movement->boost.speedLimit = m_boostState.speedLimit;
    movement->zipperBoost = m_boostState.zipperBoost;

    // Restore Offroad Invincibility and Item Timers
    movement->offroadInvincibilityFrames = m_itemTimers.offroadInvincibilityFrames;
    movement->mushroomBoost2 = m_itemTimers.mushroomBoost2;
    movement->starTimer = m_itemTimers.starTimer;
    movement->shockTimer = m_itemTimers.shockTimer;
    movement->blooperCharacterInk = m_itemTimers.blooperCharacterInk;
    movement->inked = m_itemTimers.inked;
    movement->crushTimer = m_itemTimers.crushTimer;
    movement->megaTimer = m_itemTimers.megaTimer;
    
    // Restore Drift & Hops
    movement->mtCharge = m_mtCharge;
    movement->smtCharge = m_smtCharge;
    movement->driftState = m_driftState;
    movement->hopFrame = m_hopFrame;
    movement->flooorCollisionCount = m_flooorCollisionCount;

    // Restore Exact Trick Variables
    if (movement->trick) {
        movement->trick->nextTimer = m_trickState.nextTimer;
        movement->trick->angle = m_trickState.angle;
        movement->trick->angleDiff = m_trickState.angleDiff;
        movement->trick->rotDir = m_trickState.rotDir;
        movement->trick->cooldown = m_trickState.cooldown;
        movement->trick->rot = m_trickState.rot;
    }

    // Restore Exact Wheelie Variables
    if (kartPlayer->values->isBike) {
        Kart::MovementBike* bikeMove = reinterpret_cast<Kart::MovementBike*>(movement);
        bikeMove->wheelieRot = m_bikeState.wheelieRot;
        bikeMove->wheelieTimer = m_bikeState.wheelieTimer;
        bikeMove->wheelietimer2 = m_bikeState.wheelietimer2;
        bikeMove->wheelieCooldown = m_bikeState.wheelieCooldown;
        bikeMove->field_0x2AC = m_bikeState.field_0x2AC;
    }

    // Restore Exact Engine State Machine Flags
    Kart::Status* status = kartPlayer->pointers.kartStatus;
    if (status) {
        status->bitfield0 = m_statusBits.bitfield0;
        status->bitfield1 = m_statusBits.bitfield1;
        status->bitfield2 = m_statusBits.bitfield2;
        status->bitfield3 = m_statusBits.bitfield3;
        status->bitfield4 = m_statusBits.bitfield4;
    }

    // Checkpoints & Laps
    riPlayer->currentLap = m_currentLap;
    riPlayer->checkpoint = m_checkpoint;
    riPlayer->currentKCP = m_currentKCP;
    riPlayer->raceCompletion = m_raceCompletion;

    // Restore Wheel Coordinates
    for (u8 i = 0; i < kartPlayer->values->wheelCount0; i++) {
        kartPlayer->pointers.wheels[i]->wheelPhysics->position = m_wheelPhysics[i].m_position;
        kartPlayer->pointers.wheels[i]->wheelPhysics->lastPos = m_wheelPhysics[i].m_lastPos;
        kartPlayer->pointers.wheels[i]->wheelPhysics->lastPosDiff = m_wheelPhysics[i].m_lastPosDiff;
    }

    // Items
    itemPlayer->inventory = m_inventory;

    // Restore Exact Camera and instantly kill panning interpolation
    if (kartPlayer->pointers.camera) {
        kartPlayer->pointers.camera->forwards = m_camForwards;
        kartPlayer->pointers.camera->FlushPrevValues();
    }
}

} // namespace SP
} // namespace Pulsar