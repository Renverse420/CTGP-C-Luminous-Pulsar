#ifndef _PUL_PERMANENT_
#define _PUL_PERMANENT_
#include <kamek.hpp>

namespace Pulsar {

/*Variables that are too large for static memory, which counts against what the game's start has room for (IO/StartMemory.cpp): a block of the second memory for good, made
when the pack starts (System::CreateSystem), all zeros and on a 32-byte boundary. A static's own alignment is lost when the code is loaded, and what goes to the system
(IOS) needs it. Before the pack starts there is nothing behind it: not for what the game's first files need
    struct Buffers { u8 send[1536]; };
    static Permanent<Buffers> buffers;      buffers->send, sizeof(buffers->send)*/
class PermanentBlock {
public:
    static void CreateAll();
protected:
    PermanentBlock(u32 size) : block(nullptr), size(size), next(first) { first = this; }
    void* block;
private:
    u32 size;
    PermanentBlock* next;
    static PermanentBlock* first;
};

template<class T>
class Permanent : public PermanentBlock { //no constructors of T's are called
public:
    Permanent() : PermanentBlock(sizeof(T)) {}
    T* operator->() const { return static_cast<T*>(this->block); }
};

}//namespace Pulsar
#endif
