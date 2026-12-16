#include <IO/SZSFile.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/nw4r/ut/Misc.hpp>

namespace Pulsar {

namespace {

const u32 yaz0Magic = 0x59617A30; //Yaz0
const u32 yaz0HeaderSize = 0x10;
const u32 u8Magic = 0x55AA382D;
const u32 windowSize = 0x1000; //farthest a Yaz0 copy reaches back
const u32 chunkSize = 0x4000; //disc read size, a multiple of 0x20
const u32 maxFolderDepth = 16;

struct U8Header {
    u32 magic;
    u32 rootNodeOffset;
    u32 fstSize; //nodes + names
    u32 dataOffset;
};

struct U8Node {
    u32 typeAndName; //type in the top byte (1 = folder), offset of the name in the names after the nodes in the rest
    u32 dataOffset; //folder: index of the parent
    u32 size; //folder: index of the first node after its contents
};

//Decompresses a Yaz0 file on the disc front to back, keeping only the last windowSize bytes it produced
class Yaz0DiscStream {
public:
    Yaz0DiscStream(DVD::FileInfo& file, u8* chunk, u8* window) : file(file), chunk(chunk), window(window), in(chunk), inEnd(chunk),
        readOffset(0), outPos(0), outSize(0), copyLeft(0), copyDistance(0), groupBits(0), groupLeft(0) {}

    bool Init() {
        if(!this->Refill() || static_cast<u32>(this->inEnd - this->in) < yaz0HeaderSize) return false;
        const u32* header = reinterpret_cast<const u32*>(this->in);
        if(header[0] != yaz0Magic) return false;
        this->outSize = header[1];
        this->in += yaz0HeaderSize;
        return true;
    }
    u32 GetPosition() const { return this->outPos; }
    u32 GetSize() const { return this->outSize; }

    //The next length bytes of the decompressed file, copied to dest or dropped if dest is nullptr
    bool Read(void* dest, u32 length) {
        if(length > this->outSize - this->outPos) return false;
        u8* out = static_cast<u8*>(dest);
        for(u32 i = 0; i < length; ++i) {
            u8 byte;
            if(!this->NextByte(byte)) return false;
            if(out != nullptr) out[i] = byte;
        }
        return true;
    }

private:
    bool Refill() {
        const u32 fileLength = this->file.length;
        if(this->readOffset >= fileLength) return false;
        u32 length = fileLength - this->readOffset;
        if(length > chunkSize) length = chunkSize;
        //disc reads are whole 0x20 blocks: the last one goes up to 0x1F bytes past the end of the file, which the disc functions allow
        const s32 ret = DVD::ReadPrio(&this->file, this->chunk, nw4r::ut::RoundUp(length, 0x20), this->readOffset, 2);
        if(ret < static_cast<s32>(length)) return false;
        this->in = this->chunk;
        this->inEnd = this->chunk + length;
        this->readOffset += length;
        return true;
    }

    bool NextInputByte(u8& byte) {
        if(this->in == this->inEnd && !this->Refill()) return false;
        byte = *this->in++;
        return true;
    }

    bool NextByte(u8& byte) {
        if(this->copyLeft == 0) {
            if(this->groupLeft == 0) { //every 8 chunks start with a byte whose bits, from the top, say literal (1) or copy (0)
                if(!this->NextInputByte(this->groupBits)) return false;
                this->groupLeft = 8;
            }
            --this->groupLeft;
            const bool isLiteral = (this->groupBits & 0x80) != 0;
            this->groupBits <<= 1;
            if(isLiteral) {
                if(!this->NextInputByte(byte)) return false;
                this->Output(byte);
                return true;
            }
            u8 first, second;
            if(!this->NextInputByte(first) || !this->NextInputByte(second)) return false;
            u32 count = first >> 4;
            if(count == 0) {
                u8 third;
                if(!this->NextInputByte(third)) return false;
                count = third + 0x12;
            }
            else count += 2;
            this->copyDistance = ((first & 0xF) << 8 | second) + 1;
            if(this->copyDistance > this->outPos) return false; //reaches back past the start
            this->copyLeft = count;
        }
        --this->copyLeft;
        byte = this->window[(this->outPos - this->copyDistance) & (windowSize - 1)];
        this->Output(byte);
        return true;
    }

    void Output(u8 byte) {
        this->window[this->outPos & (windowSize - 1)] = byte;
        ++this->outPos;
    }

    DVD::FileInfo& file;
    u8* const chunk;
    u8* const window;
    const u8* in;
    const u8* inEnd;
    u32 readOffset; //of the next chunk in the compressed file
    u32 outPos; //decompressed bytes produced so far
    u32 outSize;
    u32 copyLeft;
    u32 copyDistance;
    u8 groupBits;
    u8 groupLeft;
};

char ToLower(char c) { return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c; }

//Whether the name at nameOffset is the length characters at component, case ignored
bool NameIs(const char* names, u32 namesSize, u32 nameOffset, const char* component, u32 length) {
    if(nameOffset >= namesSize || namesSize - nameOffset <= length) return false; //no room for the name and its terminator
    const char* name = names + nameOffset;
    for(u32 i = 0; i < length; ++i) if(ToLower(name[i]) != ToLower(component[i])) return false;
    return name[length] == '\0';
}

//Index of the node at path among nodes [first, end), -1 if there is none
s32 FindNode(const U8Node* nodes, u32 first, u32 end, const char* names, u32 namesSize, const char* path, u32 depth) {
    if(depth > maxFolderDepth) return -1;
    u32 length = 0;
    while(path[length] != '\0' && path[length] != '/') ++length;
    const bool isLast = path[length] == '\0';
    for(u32 i = first; i < end;) {
        const U8Node& node = nodes[i];
        const u32 nameOffset = node.typeAndName & 0xFFFFFF;
        if((node.typeAndName >> 24) == 1) {
            const u32 next = node.size;
            if(next <= i || next > end) return -1; //broken table
            if(NameIs(names, namesSize, nameOffset, ".", 1)) {
                const s32 ret = FindNode(nodes, i + 1, next, names, namesSize, path, depth + 1);
                if(ret >= 0) return ret;
            }
            else if(!isLast && NameIs(names, namesSize, nameOffset, path, length)) {
                return FindNode(nodes, i + 1, next, names, namesSize, path + length + 1, depth + 1);
            }
            i = next;
        }
        else {
            if(isLast && NameIs(names, namesSize, nameOffset, path, length)) return i;
            ++i;
        }
    }
    return -1;
}

void* ReadArchiveFile(Yaz0DiscStream& stream, const char* filePath, EGG::Heap* destHeap, EGG::Heap* workHeap, u32* fileSize) {
    U8Header header;
    if(!stream.Init() || !stream.Read(&header, sizeof(U8Header))) return nullptr;
    if(header.magic != u8Magic || header.rootNodeOffset < sizeof(U8Header) || header.fstSize < sizeof(U8Node) || header.fstSize > stream.GetSize()) return nullptr;
    if(!stream.Read(nullptr, header.rootNodeOffset - sizeof(U8Header))) return nullptr;

    u8* fst = EGG::Heap::alloc<u8>(header.fstSize, -0x20, workHeap);
    if(fst == nullptr) return nullptr;
    void* file = nullptr;
    if(stream.Read(fst, header.fstSize)) {
        const U8Node* nodes = reinterpret_cast<const U8Node*>(fst);
        const u32 nodeCount = nodes[0].size; //the root folder ends after the last node
        if((nodes[0].typeAndName >> 24) == 1 && nodeCount > 0 && nodeCount <= header.fstSize / sizeof(U8Node)) {
            const u32 namesOffset = nodeCount * sizeof(U8Node);
            const s32 idx = FindNode(nodes, 1, nodeCount, reinterpret_cast<const char*>(fst + namesOffset), header.fstSize - namesOffset, filePath, 0);
            if(idx >= 0) {
                const u32 offset = nodes[idx].dataOffset;
                const u32 size = nodes[idx].size;
                //the stream only goes forward: the data has to come after the file table, as it does in any U8 archive
                if(offset >= stream.GetPosition() && size > 0 && stream.Read(nullptr, offset - stream.GetPosition())
                    && size <= stream.GetSize() - stream.GetPosition()) {
                    file = EGG::Heap::alloc(size, 0x20, destHeap);
                    if(file != nullptr) {
                        if(stream.Read(file, size)) *fileSize = size;
                        else {
                            EGG::Heap::free(file, destHeap);
                            file = nullptr;
                        }
                    }
                }
            }
        }
    }
    EGG::Heap::free(fst, workHeap);
    return file;
}

}//namespace

void* LoadFileFromDiscSZS(const char* szsPath, const char* filePath, EGG::Heap* destHeap, EGG::Heap* workHeap, u32* fileSize) {
    DVD::FileInfo fileInfo;
    if(!DVD::Open(szsPath, &fileInfo)) return nullptr;
    void* file = nullptr;
    u8* const chunk = EGG::Heap::alloc<u8>(chunkSize, -0x20, workHeap);
    u8* const window = EGG::Heap::alloc<u8>(windowSize, -0x20, workHeap);
    if(chunk != nullptr && window != nullptr) {
        Yaz0DiscStream stream(fileInfo, chunk, window);
        file = ReadArchiveFile(stream, filePath, destHeap, workHeap, fileSize);
    }
    if(window != nullptr) EGG::Heap::free(window, workHeap);
    if(chunk != nullptr) EGG::Heap::free(chunk, workHeap);
    DVD::Close(&fileInfo);
    return file;
}

}//namespace Pulsar
