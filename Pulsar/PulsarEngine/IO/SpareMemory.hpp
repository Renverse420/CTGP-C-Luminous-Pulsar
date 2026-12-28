#ifndef _PUL_SPAREMEMORY_
#define _PUL_SPAREMEMORY_
#include <kamek.hpp>
#include <core/egg/mem/Heap.hpp>

namespace Pulsar {

//A place in the first memory (MEM1) for something that stays for good: 0.9 MB which only the game's start needs (SpareMemory.cpp), all zeros. The other heap
//when there isn't enough left of it
EGG::Heap* GetSpareHeap(u32 size, EGG::Heap* otherwise);

}//namespace Pulsar
#endif
