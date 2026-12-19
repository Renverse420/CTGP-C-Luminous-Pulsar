#ifndef _PULSAR_SZSFILE_
#define _PULSAR_SZSFILE_

#include <kamek.hpp>
#include <core/egg/mem/Heap.hpp>

namespace Pulsar {

//Reads one file out of a Yaz0-compressed U8 archive (.szs) on the disc without decompressing the whole archive:
//the archive is read and decompressed from the start and the output is dropped up to the file's data, so a file stored first costs a few KB of reading.
//filePath is case insensitive; "." folders (wszst puts everything in one) are looked through.
//Returns the file, allocated from destHeap (32-byte aligned), or nullptr if the archive, the file or the memory is missing.
//workHeap holds about 20KB + the archive's file table while reading, all freed before returning.
void* LoadFileFromDiscSZS(const char* szsPath, const char* filePath, EGG::Heap* destHeap, EGG::Heap* workHeap, u32* fileSize);

}//namespace Pulsar

#endif
