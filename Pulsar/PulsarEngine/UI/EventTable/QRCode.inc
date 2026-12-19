//The QR code of the room table's link (RoomTable::MakeQR), included by RoomTable.cpp (BuildPulsar.bat's list of .cpp files is near its
//length limit). Byte mode, error correction level L, versions 1 to 40, the mask with the lowest penalty, as the standard (ISO/IEC 18004)
//has it; the steps follow Project Nayuki's QR Code generator (MIT License). Nothing here allocates: everything is in the caller's work
//memory (QRWorkSize bytes): the modules and which of them are function patterns, one bit each, then the data codewords and the final
//(interleaved) codewords.

namespace QR {

static const u32 maxSide = 177;
static const u32 gridBytes = (maxSide * maxSide + 7) / 8; //3917
static const u32 maxCodewords = 3706;

//error correction level L, by version (index 0 unused): codewords per block and number of blocks
static const u8 eccPerBlock[41] ={ 0, 7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28, 28, 28, 30, 30, 26, 28,
    30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 };
static const u8 blockCount[41] ={ 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8, 8, 9, 9, 10, 12, 12, 12, 13, 14, 15, 16, 17,
    18, 19, 19, 20, 21, 22, 24, 25 };

struct Grid {
    u8* modules; //1 = dark
    u8* isFunction;
    u32 side;
    bool Get(u32 x, u32 y) const { const u32 i = y * side + x; return (modules[i >> 3] >> (i & 7) & 1) != 0; }
    bool IsFunction(u32 x, u32 y) const { const u32 i = y * side + x; return (isFunction[i >> 3] >> (i & 7) & 1) != 0; }
    void Set(u32 x, u32 y, bool dark) {
        const u32 i = y * side + x;
        if(dark) modules[i >> 3] |= static_cast<u8>(1 << (i & 7));
        else modules[i >> 3] &= static_cast<u8>(~(1 << (i & 7)));
    }
    void SetFunction(s32 x, s32 y, bool dark) {
        if(x < 0 || y < 0 || x >= static_cast<s32>(side) || y >= static_cast<s32>(side)) return;
        this->Set(x, y, dark);
        const u32 i = y * side + x;
        isFunction[i >> 3] |= static_cast<u8>(1 << (i & 7));
    }
};

//count bits of value into buffer at position, the highest first
static void PutBits(u8* buffer, u32& position, u32 value, u32 count) {
    for(s32 i = count - 1; i >= 0; --i) {
        if((value >> i & 1) != 0) buffer[position >> 3] |= static_cast<u8>(0x80 >> (position & 7));
        ++position;
    }
}

static u32 RawDataModules(u32 version) {
    u32 result = (16 * version + 128) * version + 64;
    if(version >= 2) {
        const u32 alignCount = version / 7 + 2;
        result -= (25 * alignCount - 10) * alignCount - 55;
        if(version >= 7) result -= 36;
    }
    return result;
}

static u32 DataCodewords(u32 version) {
    return RawDataModules(version) / 8 - eccPerBlock[version] * blockCount[version];
}

//GF(2^8) with the polynomial x^8 + x^4 + x^3 + x^2 + 1
static u8 Multiply(u8 x, u8 y) {
    u32 z = 0;
    for(s32 i = 7; i >= 0; --i) {
        z = ((z << 1) ^ ((z >> 7) * 0x11D)) & 0xFF;
        z ^= ((y >> i) & 1) * x;
    }
    return static_cast<u8>(z);
}

static void Divisor(u32 degree, u8* result) {
    for(u32 i = 0; i < degree; ++i) result[i] = 0;
    result[degree - 1] = 1;
    u8 root = 1;
    for(u32 i = 0; i < degree; ++i) {
        for(u32 j = 0; j < degree; ++j) {
            result[j] = Multiply(result[j], root);
            if(j + 1 < degree) result[j] ^= result[j + 1];
        }
        root = Multiply(root, 0x02);
    }
}

static void Remainder(const u8* data, u32 length, const u8* divisor, u32 degree, u8* result) {
    for(u32 i = 0; i < degree; ++i) result[i] = 0;
    for(u32 i = 0; i < length; ++i) {
        const u8 factor = data[i] ^ result[0];
        for(u32 j = 0; j + 1 < degree; ++j) result[j] = result[j + 1];
        result[degree - 1] = 0;
        for(u32 j = 0; j < degree; ++j) result[j] ^= Multiply(divisor[j], factor);
    }
}

static void DrawFinder(Grid& grid, s32 x, s32 y) {
    for(s32 dy = -4; dy <= 4; ++dy) {
        for(s32 dx = -4; dx <= 4; ++dx) {
            const s32 ax = dx < 0 ? -dx : dx;
            const s32 ay = dy < 0 ? -dy : dy;
            const s32 dist = ax > ay ? ax : ay;
            grid.SetFunction(x + dx, y + dy, dist != 2 && dist != 4);
        }
    }
}

static void DrawAlignment(Grid& grid, s32 x, s32 y) {
    for(s32 dy = -2; dy <= 2; ++dy) {
        for(s32 dx = -2; dx <= 2; ++dx) {
            const s32 ax = dx < 0 ? -dx : dx;
            const s32 ay = dy < 0 ? -dy : dy;
            grid.SetFunction(x + dx, y + dy, (ax > ay ? ax : ay) != 1);
        }
    }
}

static u32 AlignmentPositions(u32 version, u8* result) {
    if(version == 1) return 0;
    const u32 count = version / 7 + 2;
    const u32 step = (version * 8 + count * 3 + 5) / (count * 4 - 4) * 2;
    u32 pos = version * 4 + 10;
    for(u32 i = count - 1; i >= 1; --i, pos -= step) result[i] = static_cast<u8>(pos);
    result[0] = 6;
    return count;
}

static void DrawFormatBits(Grid& grid, u32 mask) {
    const u32 data = 1 << 3 | mask; //level L's format bits are 01
    u32 rem = data;
    for(u32 i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    const u32 bits = (data << 10 | rem) ^ 0x5412;
    const s32 side = grid.side;
    for(s32 i = 0; i <= 5; ++i) grid.SetFunction(8, i, (bits >> i & 1) != 0);
    grid.SetFunction(8, 7, (bits >> 6 & 1) != 0);
    grid.SetFunction(8, 8, (bits >> 7 & 1) != 0);
    grid.SetFunction(7, 8, (bits >> 8 & 1) != 0);
    for(s32 i = 9; i < 15; ++i) grid.SetFunction(14 - i, 8, (bits >> i & 1) != 0);
    for(s32 i = 0; i < 8; ++i) grid.SetFunction(side - 1 - i, 8, (bits >> i & 1) != 0);
    for(s32 i = 8; i < 15; ++i) grid.SetFunction(8, side - 15 + i, (bits >> i & 1) != 0);
    grid.SetFunction(8, side - 8, true); //always dark
}

static void DrawFunctionPatterns(Grid& grid, u32 version) {
    const s32 side = grid.side;
    for(s32 i = 0; i < side; ++i) { //timing patterns
        grid.SetFunction(6, i, i % 2 == 0);
        grid.SetFunction(i, 6, i % 2 == 0);
    }
    DrawFinder(grid, 3, 3);
    DrawFinder(grid, side - 4, 3);
    DrawFinder(grid, 3, side - 4);
    u8 positions[7];
    const u32 count = AlignmentPositions(version, positions);
    for(u32 i = 0; i < count; ++i) {
        for(u32 j = 0; j < count; ++j) {
            if((i == 0 && j == 0) || (i == 0 && j == count - 1) || (i == count - 1 && j == 0)) continue; //the finders' corners
            DrawAlignment(grid, positions[i], positions[j]);
        }
    }
    DrawFormatBits(grid, 0); //placeholder, for the function bits; the real ones come with the mask
    if(version >= 7) {
        u32 rem = version;
        for(u32 i = 0; i < 12; ++i) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
        const u32 bits = version << 12 | rem;
        for(s32 i = 0; i < 18; ++i) {
            const bool bit = (bits >> i & 1) != 0;
            const s32 a = side - 11 + i % 3;
            const s32 b = i / 3;
            grid.SetFunction(a, b, bit);
            grid.SetFunction(b, a, bit);
        }
    }
}

static void DrawCodewords(Grid& grid, const u8* data, u32 length) {
    const s32 side = grid.side;
    u32 bit = 0;
    for(s32 right = side - 1; right >= 1; right -= 2) {
        if(right == 6) right = 5; //the vertical timing pattern's column is skipped
        for(s32 vert = 0; vert < side; ++vert) {
            for(s32 j = 0; j < 2; ++j) {
                const s32 x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const s32 y = upward ? side - 1 - vert : vert;
                if(grid.IsFunction(x, y)) continue;
                bool dark = false;
                if(bit < length * 8) dark = (data[bit >> 3] >> (7 - (bit & 7)) & 1) != 0;
                grid.Set(x, y, dark); //the remainder bits after the data are light
                ++bit;
            }
        }
    }
}

static void ApplyMask(Grid& grid, u32 mask) {
    const u32 side = grid.side;
    for(u32 y = 0; y < side; ++y) {
        for(u32 x = 0; x < side; ++x) {
            if(grid.IsFunction(x, y)) continue;
            bool invert;
            switch(mask) {
                case 0: invert = (x + y) % 2 == 0; break;
                case 1: invert = y % 2 == 0; break;
                case 2: invert = x % 3 == 0; break;
                case 3: invert = (x + y) % 3 == 0; break;
                case 4: invert = (x / 3 + y / 2) % 2 == 0; break;
                case 5: invert = x * y % 2 + x * y % 3 == 0; break;
                case 6: invert = (x * y % 2 + x * y % 3) % 2 == 0; break;
                default: invert = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
            }
            if(invert) grid.Set(x, y, !grid.Get(x, y));
        }
    }
}

static const s32 penaltyN1 = 3;
static const s32 penaltyN2 = 3;
static const s32 penaltyN3 = 40;
static const s32 penaltyN4 = 10;

static void AddRunHistory(s32 runLength, s32* history, s32 side) {
    if(history[0] == 0) runLength += side; //the light border before the first run
    for(s32 i = 6; i >= 1; --i) history[i] = history[i - 1];
    history[0] = runLength;
}

static s32 CountFinderPatterns(const s32* history) {
    const s32 n = history[1];
    const bool core = n > 0 && history[2] == n && history[3] == n * 3 && history[4] == n && history[5] == n;
    return (core && history[0] >= n * 4 && history[6] >= n ? 1 : 0) + (core && history[6] >= n * 4 && history[0] >= n ? 1 : 0);
}

static s32 TerminateRuns(bool runColor, s32 runLength, s32* history, s32 side) {
    if(runColor) { //a dark run ends
        AddRunHistory(runLength, history, side);
        runLength = 0;
    }
    runLength += side; //the light border after the last run
    AddRunHistory(runLength, history, side);
    return CountFinderPatterns(history);
}

static s32 Penalty(const Grid& grid) {
    const s32 side = grid.side;
    s32 result = 0;
    for(s32 pass = 0; pass < 2; ++pass) { //rows, then columns: runs of the same color and finder-like patterns
        for(s32 a = 0; a < side; ++a) {
            bool runColor = false;
            s32 run = 0;
            s32 history[7] ={ 0, 0, 0, 0, 0, 0, 0 };
            for(s32 b = 0; b < side; ++b) {
                const bool color = pass == 0 ? grid.Get(b, a) : grid.Get(a, b);
                if(color == runColor) {
                    ++run;
                    if(run == 5) result += penaltyN1;
                    else if(run > 5) ++result;
                }
                else {
                    AddRunHistory(run, history, side);
                    if(!runColor) result += CountFinderPatterns(history) * penaltyN3;
                    runColor = color;
                    run = 1;
                }
            }
            result += TerminateRuns(runColor, run, history, side) * penaltyN3;
        }
    }
    for(s32 y = 0; y < side - 1; ++y) { //2x2 blocks of the same color
        for(s32 x = 0; x < side - 1; ++x) {
            const bool color = grid.Get(x, y);
            if(color == grid.Get(x + 1, y) && color == grid.Get(x, y + 1) && color == grid.Get(x + 1, y + 1)) result += penaltyN2;
        }
    }
    s32 dark = 0; //the balance of dark and light
    for(s32 y = 0; y < side; ++y) for(s32 x = 0; x < side; ++x) if(grid.Get(x, y)) ++dark;
    const s32 total = side * side;
    s32 diff = dark * 20 - total * 10;
    if(diff < 0) diff = -diff;
    const s32 k = (diff + total - 1) / total - 1;
    result += k * penaltyN4;
    return result;
}

}//namespace QR

u32 MakeQR(const char* text, u32 length, u8* work) {
    using namespace QR;
    //the smallest version that holds the text: mode (4 bits), length (8 bits up to version 9, 16 after), 8 bits a byte
    u32 version = 1;
    for(; version <= 40; ++version) {
        const u32 countBits = version <= 9 ? 8 : 16;
        if(length >> countBits != 0) continue;
        if(4 + countBits + length * 8 <= DataCodewords(version) * 8) break;
    }
    if(version > 40) return 0;
    const u32 side = version * 4 + 17;
    Grid grid;
    grid.modules = work;
    grid.isFunction = work + gridBytes;
    grid.side = side;
    u8* data = work + gridBytes * 2;
    u8* codewords = data + maxCodewords;
    u8* ecc = codewords + maxCodewords;
    u8* divisor = ecc + 32;
    for(u32 i = 0; i < gridBytes * 2; ++i) work[i] = 0;

    //the data codewords: the segment, its terminator, padding
    const u32 dataCount = DataCodewords(version);
    const u32 capacity = dataCount * 8;
    for(u32 i = 0; i < dataCount; ++i) data[i] = 0;
    u32 bitLength = 0;
    const u32 countBits = version <= 9 ? 8 : 16;
    PutBits(data, bitLength, 4, 4); //byte mode
    PutBits(data, bitLength, length, countBits);
    for(u32 i = 0; i < length; ++i) PutBits(data, bitLength, static_cast<u8>(text[i]), 8);
    u32 terminator = capacity - bitLength;
    if(terminator > 4) terminator = 4;
    bitLength += terminator;
    bitLength = (bitLength + 7) & ~7;
    for(u8 pad = 0xEC; bitLength < capacity; pad ^= 0xEC ^ 0x11) PutBits(data, bitLength, pad, 8);

    //the error correction codewords, block by block, and both interleaved
    const u32 blocks = blockCount[version];
    const u32 eccLength = eccPerBlock[version];
    const u32 rawCodewords = RawDataModules(version) / 8;
    const u32 shortBlocks = blocks - rawCodewords % blocks;
    const u32 shortLength = rawCodewords / blocks; //data and ecc of a short block
    Divisor(eccLength, divisor);
    u32 offset = 0;
    for(u32 b = 0; b < blocks; ++b) {
        const u32 blockData = shortLength - eccLength + (b < shortBlocks ? 0 : 1);
        for(u32 i = 0; i < blockData; ++i) {
            //data byte i of every block comes in turn; a short block has none at the last position
            const u32 before = i < shortLength - eccLength ? i * blocks : (shortLength - eccLength) * blocks + (b - shortBlocks);
            codewords[i < shortLength - eccLength ? before + b : before] = data[offset + i];
        }
        Remainder(data + offset, blockData, divisor, eccLength, ecc);
        for(u32 i = 0; i < eccLength; ++i) codewords[dataCount + i * blocks + b] = ecc[i];
        offset += blockData;
    }

    DrawFunctionPatterns(grid, version);
    DrawCodewords(grid, codewords, rawCodewords);
    s32 bestMask = 0;
    s32 bestPenalty = 0x7FFFFFFF;
    for(u32 mask = 0; mask < 8; ++mask) {
        ApplyMask(grid, mask);
        DrawFormatBits(grid, mask);
        const s32 penalty = Penalty(grid);
        if(penalty < bestPenalty) {
            bestPenalty = penalty;
            bestMask = mask;
        }
        ApplyMask(grid, mask); //XOR: undone
    }
    ApplyMask(grid, bestMask);
    DrawFormatBits(grid, bestMask);
    return side;
}

bool QRModule(const u8* work, u32 side, u32 x, u32 y) {
    const u32 i = y * side + x;
    return (work[i >> 3] >> (i & 7) & 1) != 0;
}

u32 QRSideFor(u32 length) {
    using namespace QR;
    for(u32 version = 1; version <= 40; ++version) {
        const u32 countBits = version <= 9 ? 8 : 16;
        if(length >> countBits != 0) continue;
        if(4 + countBits + length * 8 <= DataCodewords(version) * 8) return version * 4 + 17;
    }
    return 0;
}
