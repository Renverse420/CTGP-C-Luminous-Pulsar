#ifndef _PUL_MIIPARTS_
#define _PUL_MIIPARTS_
#include <kamek.hpp>
#include <core/rvl/RFL/RFL.hpp>

namespace Pulsar {
namespace MiiParts {

//Everything about a Mii that the creator can change, and what it may be: the numbers as they lie in its data (http://wiibrew.org/wiki/Mii_data), the ranges the game's Mii library allows (RFLiCheckValidInfo)
enum Value {
    FACE_TYPE, FACE_COLOR, FACE_FEATURE,
    HAIR_TYPE, HAIR_COLOR, HAIR_FLIP,
    BROW_TYPE, BROW_COLOR, BROW_SIZE, BROW_ROTATION, BROW_Y, BROW_X,
    EYE_TYPE, EYE_COLOR, EYE_SIZE, EYE_ROTATION, EYE_Y, EYE_X,
    NOSE_TYPE, NOSE_SIZE, NOSE_Y,
    MOUTH_TYPE, MOUTH_COLOR, MOUTH_SIZE, MOUTH_Y,
    MUSTACHE_TYPE, BEARD_TYPE, BEARD_COLOR, MUSTACHE_SIZE, MUSTACHE_Y, //one color for both
    GLASSES_TYPE, GLASSES_COLOR, GLASSES_SIZE, GLASSES_Y,
    MOLE_TYPE, MOLE_SIZE, MOLE_Y, MOLE_X,
    SEX, FAVORITE_COLOR, HEIGHT, BUILD,
    VALUE_COUNT
};

u32 GetMin(Value value);
u32 GetMax(Value value);
u32 Get(const RFL::StoreData& mii, Value value);
//within its range. A new kind of eyes or eyebrows keeps the angle that is seen: each has an angle of its own under the Mii's
void Set(RFL::StoreData& mii, Value value, u32 number);

void MakeNew(RFL::StoreData& mii); //the Mii Channel's first one, without a name and an ID
void MakeRandom(RFL::StoreData& mii); //another face and favorite color, as the game itself makes them for its crowds; the sex, the body, the name and everything else stay

}//namespace MiiParts
}//namespace Pulsar
#endif
