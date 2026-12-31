#include <kamek.hpp>
#include <core/rvl/RFL/Internal/RFLInternal.hpp>
#include <UI/MiiCreator/MiiParts.hpp>

extern "C" void RFLiMakeRandomFace(RFL::Info* info, RFL::Sex sex, RFL::Age age, RFL::Race race); //800c99b0, for the random Miis among the spectators

#pragma optimize_for_size on //the code counts against what the mod may take at startup

namespace Pulsar {
namespace MiiParts {

struct Place { //in the Mii's data: its first bit, counted from the start, and how many
    u16 bit;
    u8 width;
    u8 min;
    u8 max;
};
static const Place places[VALUE_COUNT] = { //in Value's order
    { 256, 3, 0, 7 }, { 259, 3, 0, 5 }, { 262, 4, 0, 11 },
    { 272, 7, 0, 71 }, { 279, 3, 0, 7 }, { 282, 1, 0, 1 },
    { 288, 5, 0, 23 }, { 304, 3, 0, 7 }, { 307, 4, 0, 8 }, { 293, 5, 0, 11 }, { 311, 5, 3, 18 }, { 316, 4, 0, 12 },
    { 320, 6, 0, 47 }, { 336, 3, 0, 5 }, { 339, 4, 0, 7 }, { 326, 5, 0, 7 }, { 331, 5, 0, 18 }, { 343, 4, 0, 12 },
    { 352, 4, 0, 11 }, { 356, 4, 0, 8 }, { 360, 5, 0, 18 },
    { 368, 5, 0, 23 }, { 373, 2, 0, 2 }, { 375, 4, 0, 8 }, { 379, 5, 0, 18 },
    { 400, 2, 0, 3 }, { 402, 2, 0, 3 }, { 404, 3, 0, 7 }, { 407, 4, 0, 8 }, { 411, 5, 0, 16 },
    { 384, 4, 0, 8 }, { 388, 3, 0, 5 }, { 391, 4, 0, 7 }, { 395, 5, 0, 20 },
    { 416, 1, 0, 1 }, { 417, 4, 0, 8 }, { 421, 5, 0, 30 }, { 426, 5, 0, 16 },
    { 1, 1, 0, 1 }, { 11, 4, 0, 11 }, { 176, 8, 0, 127 }, { 184, 8, 0, 127 }
};
//the angle under each kind's own, of 32 to the circle (RFLi_EYE_ROT_OFFSET, RFLi_EYEBROW_ROT_OFFSET)
static const u8 eyeAngles[48] = {
    29, 28, 28, 28, 29, 28, 28, 28, 29, 28, 28, 28, 28, 29, 29, 28, 28, 28, 29, 29, 28, 29, 28, 29,
    29, 28, 29, 28, 28, 29, 28, 28, 28, 29, 29, 29, 28, 28, 29, 29, 29, 28, 28, 29, 29, 29, 29, 29
};
static const u8 browAngles[24] = { 26, 26, 27, 25, 26, 25, 26, 25, 28, 25, 26, 24, 27, 27, 26, 26, 25, 25, 26, 26, 27, 26, 25, 27 };

u32 GetMin(Value value) { return places[value].min; }
u32 GetMax(Value value) { return places[value].max; }

u32 Get(const RFL::StoreData& mii, Value value) {
    const Place& place = places[value];
    const u8* data = reinterpret_cast<const u8*>(&mii) + place.bit / 8;
    const u32 window = data[0] << 16 | data[1] << 8 | data[2]; //none is longer than 8 bits
    return window >> (24 - place.bit % 8 - place.width) & ((1 << place.width) - 1);
}

static void Write(RFL::StoreData& mii, Value value, s32 number) {
    const Place& place = places[value];
    if(number < place.min) number = place.min;
    if(number > place.max) number = place.max;
    u8* data = reinterpret_cast<u8*>(&mii) + place.bit / 8;
    const u32 shift = 24 - place.bit % 8 - place.width;
    u32 window = data[0] << 16 | data[1] << 8 | data[2];
    window = (window & ~(((1 << place.width) - 1) << shift)) | number << shift;
    data[0] = window >> 16;
    data[1] = window >> 8;
    data[2] = window;
}

void Set(RFL::StoreData& mii, Value value, u32 number) {
    const bool isEye = value == EYE_TYPE;
    if((!isEye && value != BROW_TYPE) || number > GetMax(value)) {
        Write(mii, value, number);
        return;
    }
    const u8* angles = isEye ? eyeAngles : browAngles;
    const Value rotation = isEye ? EYE_ROTATION : BROW_ROTATION;
    const s32 angle = Get(mii, rotation) + angles[Get(mii, value)];
    Write(mii, value, number);
    Write(mii, rotation, angle - angles[number]);
}

void MakeNew(RFL::StoreData& mii) {
    memset(&mii, 0, sizeof(RFL::StoreData));
    static const u8 start[VALUE_COUNT] = {
        0, 0, 0,
        33, 1, 0,
        6, 1, 4, 6, 10, 2,
        2, 0, 4, 4, 12, 2,
        1, 4, 9,
        23, 0, 4, 13,
        0, 0, 0, 4, 10,
        0, 0, 4, 10,
        0, 4, 20, 2,
        0, 0, 64, 64
    };
    for(u32 i = 0; i < VALUE_COUNT; ++i) Write(mii, static_cast<Value>(i), start[i]);
}

void MakeRandom(RFL::StoreData& mii) {
    alignas(8) u8 face[0x100]; //the library's own form of a Mii is a bit shorter
    memset(face, 0, sizeof(face));
    RFL::Info* info = reinterpret_cast<RFL::Info*>(face);
    const bool isGirl = Get(mii, SEX) != 0;
    RFLiMakeRandomFace(info, isGirl ? RFL::RFLSex_Female : RFL::RFLSex_Male, RFL::RFLAge_All, RFL::RFLRace_All);
    RFL::StoreData made;
    memset(&made, 0, sizeof(made));
    RFL::iConvertInfo2Raw(info, &made);
    for(u32 i = 0; i < HEIGHT; ++i) if(i != SEX) Write(mii, static_cast<Value>(i), Get(made, static_cast<Value>(i)));
    if(Get(made, MUSTACHE_TYPE) == 0) { //without one its size and place are 0
        Write(mii, MUSTACHE_SIZE, 4);
        Write(mii, MUSTACHE_Y, 10);
        if(Get(made, BEARD_TYPE) == 0) Write(mii, BEARD_COLOR, Get(made, HAIR_COLOR));
    }
    Write(mii, MOLE_SIZE, 4); //it has none, somewhere on the face
    Write(mii, MOLE_Y, 20);
    Write(mii, MOLE_X, 2);
}

}//namespace MiiParts
}//namespace Pulsar
