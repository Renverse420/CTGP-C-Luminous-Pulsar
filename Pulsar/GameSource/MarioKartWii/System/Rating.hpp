#ifndef _RATING_
#define _RATING_
#include <kamek.hpp>

class Rating {
public:
    Rating(); //805444d0
    virtual ~Rating(); //8052da10 vtable 808b32a0
    void AddPoints(s32 points); //8052d270 clamps to 1-9999, Network/Rating/PlayerRating.cpp to 1-VRating::maxRating
    //the change against one opponent, difference = the opponent's points - this one's, clamped to +-9998
    static float CalcPoints(s32 difference, bool won); //8052d068
    static float EvaluateCurve(float sample); //8052cef8 0 (the opponent 9998 below) to 3 (9998 above)

    u32 points; //the game's is a u16 and 2 bytes of padding: PlayerRating.cpp makes its code use the whole word
}; //0x8
size_assert(Rating, 0x8);
#endif
