#include <kamek.hpp>

/*
Since Beta 159 the pack's project managers add tracks without anybody who tests them in the game first, and everybody has them at once (Tracks/TrackUpdate.hpp). The Track Tool looks at each file,
and these are the two mistakes that the game can live with. Both of them stopped it before.
*/
namespace Pulsar {

//ObjectsMgr's constructor makes a list for the objects that register themselves (GBA Shy Guy Beach's ship and cannon balls, DS Desert Hills' sun and fire snakes, the pylons), but only for the 6
//slots whose tracks have them. On any other slot they wrote to address 0. Now it is there on every slot, empty as long as no such object is. That is
//enough for the sun and the pylons; the ship still needs its own slot, whose manager it follows from its first frame on
kmWrite32(0x8082a528, 0x60000000); //was: no list (bne)

//Those objects' list has 60 places, and nothing looked whether one is left (what came next in the memory was overwritten). Three sets of cones for ghosts are more
//(Gamemodes/OnlineTT.cpp), and a track may have more by itself: 360, and what doesn't fit isn't in the list
struct ManagedObjects {
    void* objects[0x168];
    u32 count;
};
kmWrite32(0x8082a52c, 0x38600000 | sizeof(ManagedObjects)); //li r3, its size
kmWrite32(0x8082a540, 0x90030000 | 0x5a0); //stw r0, count
kmWrite32(0x8082b3c4, 0x80630000 | 0x5a0); //ObjectsMgr::GetManagedObjectsCount: lwz r3, count
static void RegisterManagedObject(u8* objectsMgr, void* object) {
    ManagedObjects* list = *reinterpret_cast<ManagedObjects**>(objectsMgr + 0x58);
    if (list->count < sizeof(list->objects) / sizeof(list->objects[0])) {
        list->objects[list->count] = object;
        ++list->count;
    }
}
kmBranch(0x8082b3a0, RegisterManagedObject); //ObjectsMgr::RegisterManagedObject

//EGG::EffectCreator::CreateEffect reads an effect's flags before anybody asks whether it is there: a crate that breaks on a track without the crates' effect files (Beta 72). Without it: no flags, and
//then the game's own functions give nothing, which their callers know
static const u8 noFlags[2] = { 0, 0 };
asmFunc GetEffectFlags() {
    ASM(
        nofralloc;
    cmpwi r3, 0;
    bne isThere;
    lis r3, noFlags@ha;
    addi r3, r3, noFlags@l;
    addi r3, r3, -150;
isThere:;
    lbz r0, 150(r3);
    blr;
        )
}
kmCall(0x802245e8, GetEffectFlags); //was: lbz r0, 150(r3), and lbz r3, 151(r3) comes next

}//namespace Pulsar
