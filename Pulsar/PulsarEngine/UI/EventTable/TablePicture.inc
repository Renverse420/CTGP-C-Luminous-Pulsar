//The room table's picture (RoomTable::StartPicture's job), included by RoomTable.cpp. The CPU draws it line by line in the job's own
//memory, with the game's font (its glyph sheets are in main memory), and each line goes straight into a PNG file: filtered (PNG filters
//None, Sub, Up or Paeth, whichever is smallest), compressed with deflate's fixed codes (literals, and runs of the same byte as matches at
//distance 1: the table's flat colors make long runs), in IDAT chunks of chunkCapacity bytes.

namespace Picture {

static const u32 maxRows = RoomTable::maxPlayers + 6; //the players, then up to 6 teams
static const u32 maxColumns = RoomTable::maxGPs;

struct Row {
    wchar_t rank[8];
    wchar_t name[RoomTable::maxNameLength + 2]; //a player's or a team's
    wchar_t cells[maxColumns][8];
    wchar_t total[8];
    u8 color[3]; //Extended Teams' team color
    bool hasColor;
    bool isLocal;
    bool isTeam;
    u8 padding[2];
};

struct Data {
    wchar_t title[40];
    wchar_t date[24];
    wchar_t headers[maxColumns][8];
    wchar_t totalHeader[16];
    u32 columns;
    u32 playerRows;
    u32 teamRows;
    Row rows[maxRows];
};

//---------------- the layout, in pixels ----------------

static const s32 margin = 24;
static const s32 titleHeight = 76;
static const s32 headerHeight = 36;
static const s32 rowHeight = 42;
static const s32 rowGap = 4;
static const s32 sectionGap = 18; //between the players and the teams' header
static const s32 bottomMargin = 22;
static const s32 rankWidth = 84;
static const s32 nameWidth = 300;
static const s32 columnWidth = 100;
static const s32 totalWidth = 124;

//text heights (the font's ascent and descent), colors 0xRRGGBB, as the in-game table: rank yellow, names white, points light blue
static const u32 titleSize = 38;
static const u32 dateSize = 24;
static const u32 headerSize = 24;
static const u32 rankSize = 30;
static const u32 nameSize = 30;
static const u32 pointsSize = 28;
static const u32 totalSize = 32;
static const u32 rankColor = 0xFFFF39;
static const u32 nameColor = 0xFFFFFF;
static const u32 pointsColor = 0xA2C9FC;
static const u32 dateColor = 0xB4C3E0;
static const u32 backgroundTop = 0x14284E;
static const u32 backgroundBottom = 0x060D1E;

struct Rect {
    s32 x0, y0, x1, y1;
    u32 left; //its color at x0 and x1 (a horizontal gradient)
    u32 right;
    u32 alpha; //0 to 256
};

struct Text {
    const wchar_t* string;
    float startX; //the pen's start
    float top; //the font's cell's top
    float scaleX;
    float scaleY;
    s32 y0, y1; //the rows it covers
    u32 color;
};

static const u32 maxRects = 4 * maxRows + 8;
static const u32 maxTexts = (4 + maxColumns) * maxRows + 8;

struct Layout {
    u32 width;
    u32 height;
    u32 rectCount;
    u32 textCount;
    Rect rects[maxRects];
    Text texts[maxTexts];
};

static u32 Length(const wchar_t* s) {
    u32 n = 0;
    while(s[n] != 0) ++n;
    return n;
}

static void AddRect(Layout& layout, s32 x0, s32 y0, s32 x1, s32 y1, u32 left, u32 right, u32 alpha) {
    if(layout.rectCount >= maxRects) return;
    Rect& r = layout.rects[layout.rectCount++];
    r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = y1;
    r.left = left; r.right = right;
    r.alpha = alpha;
}

//A text in the box [left, right), its line's middle at centerY, size pixels tall (ascent and descent), centered unless align is 0 (left)
//or 2 (right); squeezed sideways if it's wider than the box, as the game does
static void AddText(Layout& layout, const nw4r::ut::Font& font, const wchar_t* string, s32 left, s32 right, s32 centerY, u32 size,
    u32 color, u32 align) {
    if(layout.textCount >= maxTexts || string == nullptr || string[0] == 0) return;
    const s32 ascent = font.GetAscent();
    const s32 descent = font.GetDescent();
    const s32 lineHeight = ascent + descent > 0 ? ascent + descent : font.GetHeight();
    if(lineHeight <= 0) return;
    const float scale = static_cast<float>(size) / lineHeight;
    s32 units = 0;
    for(const wchar_t* c = string; *c != 0; ++c) units += font.GetCharWidth(*c);
    if(units <= 0) return;
    float scaleX = scale;
    const float boxWidth = static_cast<float>(right - left);
    if(units * scaleX > boxWidth) scaleX = boxWidth / units;
    const float width = units * scaleX;
    Text& t = layout.texts[layout.textCount++];
    t.string = string;
    t.startX = align == 0 ? left : align == 2 ? right - width : left + (boxWidth - width) / 2.0f;
    const float baseline = centerY - (ascent + descent) * scale / 2.0f + ascent * scale;
    t.top = baseline - font.GetBaselinePos() * scale;
    t.scaleX = scaleX;
    t.scaleY = scale;
    t.y0 = static_cast<s32>(t.top) - 1;
    t.y1 = static_cast<s32>(t.top + font.GetCellHeight() * scale) + 2;
    t.color = color;
}

static void MakeLayout(const Data& data, const nw4r::ut::Font& font, Layout& layout) {
    const u32 columns = data.columns;
    layout.width = margin * 2 + rankWidth + nameWidth + columns * columnWidth + totalWidth;
    layout.rectCount = 0;
    layout.textCount = 0;
    const s32 width = layout.width;
    const s32 rankX = margin;
    const s32 nameX = rankX + rankWidth;
    const s32 firstColumnX = nameX + nameWidth;
    const s32 totalX = firstColumnX + columns * columnWidth;

    //the title bar: the title at the left, the date at the right, a line under them
    AddRect(layout, 0, 0, width, titleHeight, 0x000000, 0x000000, 110);
    AddRect(layout, 0, titleHeight - 3, width, titleHeight, 0xFF6400, 0xFFB400, 256);
    AddText(layout, font, data.title, margin, width - margin - 230, titleHeight / 2 - 1, titleSize, 0xFFFFFF, 0);
    AddText(layout, font, data.date, width - margin - 230, width - margin, titleHeight / 2 - 1, dateSize, dateColor, 2);

    s32 y = titleHeight + 16;
    for(u32 section = 0; section < 2; ++section) {
        const u32 first = section == 0 ? 0 : data.playerRows;
        const u32 count = section == 0 ? data.playerRows : data.teamRows;
        if(count == 0) continue;
        if(section == 1) y += sectionGap;
        //the header: each column's GP and "Total", on a dark plate
        AddRect(layout, margin - 6, y, width - margin + 6, y + headerHeight, 0x000000, 0x000000, 120);
        for(u32 c = 0; c < columns; ++c) {
            AddText(layout, font, data.headers[c], firstColumnX + c * columnWidth, firstColumnX + (c + 1) * columnWidth,
                y + headerHeight / 2, headerSize, 0xFFFFFF, 1);
        }
        AddText(layout, font, data.totalHeader, totalX, totalX + totalWidth, y + headerHeight / 2, headerSize, 0xFFFFFF, 1);
        y += headerHeight + rowGap;
        for(u32 i = 0; i < count; ++i) {
            const Row& row = data.rows[first + i];
            const s32 x0 = margin - 6;
            const s32 x1 = width - margin + 6;
            if(row.isLocal) { //this console's: orange, as the race results' own row, in a black border
                AddRect(layout, x0 - 2, y - 2, x1 + 2, y + rowHeight + 2, 0x000000, 0x000000, 256);
                u32 dark = 0xFF6400;
                u32 light = 0xFFB400;
                if(row.hasColor) {
                    dark = (row.color[0] * 7 / 10) << 16 | (row.color[1] * 7 / 10) << 8 | (row.color[2] * 7 / 10);
                    light = (row.color[0] + (255 - row.color[0]) / 4) << 16 | (row.color[1] + (255 - row.color[1]) / 4) << 8
                        | (row.color[2] + (255 - row.color[2]) / 4);
                }
                AddRect(layout, x0, y, x1, y + rowHeight, dark, light, 236);
            }
            else if(row.hasColor) { //a team's color: a player's lighter, a team's own row stronger
                const u32 color = row.color[0] << 16 | row.color[1] << 8 | row.color[2];
                AddRect(layout, x0, y, x1, y + rowHeight, color, color, row.isTeam ? 200 : 120);
            }
            else AddRect(layout, x0, y, x1, y + rowHeight, 0xFFFFFF, 0xFFFFFF, 34); //the white glass
            AddRect(layout, x0, y, x1, y + 1, 0xFFFFFF, 0xFFFFFF, 90); //the white line along the top
            const s32 center = y + rowHeight / 2;
            AddText(layout, font, row.rank, rankX, rankX + rankWidth, center, rankSize, rankColor, 1);
            AddText(layout, font, row.name, nameX + 6, nameX + nameWidth - 6, center, nameSize, nameColor, 1);
            for(u32 c = 0; c < columns; ++c) {
                AddText(layout, font, row.cells[c], firstColumnX + c * columnWidth, firstColumnX + (c + 1) * columnWidth, center,
                    pointsSize, pointsColor, 1);
            }
            AddText(layout, font, row.total, totalX, totalX + totalWidth, center, totalSize, pointsColor, 1);
            y += rowHeight + rowGap;
        }
    }
    layout.height = y - rowGap + bottomMargin;
}

//---------------- the font's texels ----------------

//A glyph sheet's texel: its coverage (alpha) and its fill (intensity: the font's outline is dark, its fill light), 0 to 255
static void Texel(const nw4r::ut::Glyph& glyph, s32 x, s32 y, u32& alpha, u32& fill) {
    const u8* sheet = static_cast<const u8*>(glyph.texture);
    const u32 width = glyph.texWidth;
    switch(glyph.exFormat) {
        case GX::GX_TF_I4: {
            const u8 b = sheet[((y >> 3) * (width >> 3) + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];
            alpha = ((x & 1) != 0 ? b & 0xF : b >> 4) * 17;
            fill = 255;
            return;
        }
        case GX::GX_TF_I8: {
            alpha = sheet[((y >> 2) * (width >> 3) + (x >> 3)) * 32 + (y & 3) * 8 + (x & 7)];
            fill = 255;
            return;
        }
        case GX::GX_TF_IA4: {
            const u8 b = sheet[((y >> 2) * (width >> 3) + (x >> 3)) * 32 + (y & 3) * 8 + (x & 7)];
            alpha = (b >> 4) * 17;
            fill = (b & 0xF) * 17;
            return;
        }
        case GX::GX_TF_IA8: {
            const u8* p = sheet + ((y >> 2) * (width >> 2) + (x >> 2)) * 32 + ((y & 3) * 4 + (x & 3)) * 2;
            alpha = p[0];
            fill = p[1];
            return;
        }
        default:
            alpha = 0;
            fill = 0;
    }
}

//One line of a text, blended over row (RGB, width pixels)
static void DrawTextLine(const Text& text, const nw4r::ut::Font& font, s32 y, u8* row, u32 width) {
    nw4r::ut::Glyph glyph;
    float pen = text.startX;
    const float v = (y + 0.5f - text.top) / text.scaleY - 0.5f; //the row in the glyph's cell
    const s32 cellHeight = font.GetCellHeight();
    const s32 vy = static_cast<s32>(v < 0.0f ? v - 1.0f : v);
    const float fy = v - vy;
    if(vy + 1 < 0 || vy >= cellHeight) return;
    const u32 r = text.color >> 16 & 0xFF;
    const u32 g = text.color >> 8 & 0xFF;
    const u32 b = text.color & 0xFF;
    for(const wchar_t* c = text.string; *c != 0; ++c) {
        font.GetGlyph(&glyph, *c);
        const float left = pen + glyph.widths.leftWith * text.scaleX;
        pen += glyph.widths.charWidth * text.scaleX;
        const s32 glyphWidth = glyph.widths.glyphWidth;
        if(glyphWidth <= 0 || glyph.texture == nullptr) continue;
        s32 x0 = static_cast<s32>(left) - 1;
        s32 x1 = static_cast<s32>(left + glyphWidth * text.scaleX) + 2;
        if(x0 < 0) x0 = 0;
        if(x1 > static_cast<s32>(width)) x1 = width;
        for(s32 x = x0; x < x1; ++x) {
            const float u = (x + 0.5f - left) / text.scaleX - 0.5f;
            const s32 ux = static_cast<s32>(u < 0.0f ? u - 1.0f : u);
            const float fx = u - ux;
            //bilinear, the coverage weighting the fill; texels outside the glyph's cell are empty
            float coverage = 0.0f;
            float filled = 0.0f;
            for(s32 k = 0; k < 4; ++k) {
                const s32 tx = ux + (k & 1);
                const s32 ty = vy + (k >> 1);
                if(tx < 0 || tx >= glyphWidth || ty < 0 || ty >= cellHeight) continue;
                const float weight = ((k & 1) != 0 ? fx : 1.0f - fx) * ((k >> 1) != 0 ? fy : 1.0f - fy);
                if(weight <= 0.0f) continue;
                u32 alpha;
                u32 fill;
                Texel(glyph, glyph.cellX + tx, glyph.cellY + ty, alpha, fill);
                coverage += weight * alpha;
                filled += weight * alpha * fill;
            }
            if(coverage <= 0.5f) continue;
            const u32 a = static_cast<u32>(coverage); //0 to 255
            const u32 f = static_cast<u32>(filled / 255.0f); //0 to 255: the fill color's share, the rest is the black outline's
            u8* p = row + x * 3;
            p[0] = static_cast<u8>((p[0] * (255 - a) + r * f) / 255);
            p[1] = static_cast<u8>((p[1] * (255 - a) + g * f) / 255);
            p[2] = static_cast<u8>((p[2] * (255 - a) + b * f) / 255);
        }
    }
}

static u32 Mix(u32 a, u32 b, s32 t, s32 range, u32 shift) {
    const s32 ca = a >> shift & 0xFF;
    const s32 cb = b >> shift & 0xFF;
    return static_cast<u32>(ca + (cb - ca) * t / (range > 0 ? range : 1));
}

static void DrawRow(const Layout& layout, const nw4r::ut::Font& font, s32 y, u8* row) {
    const u32 width = layout.width;
    const u32 bg = Mix(backgroundTop, backgroundBottom, y, layout.height, 16) << 16 | Mix(backgroundTop, backgroundBottom, y, layout.height, 8) << 8
        | Mix(backgroundTop, backgroundBottom, y, layout.height, 0);
    for(u32 x = 0; x < width; ++x) {
        row[x * 3] = bg >> 16;
        row[x * 3 + 1] = bg >> 8 & 0xFF;
        row[x * 3 + 2] = bg & 0xFF;
    }
    for(u32 i = 0; i < layout.rectCount; ++i) {
        const Rect& rect = layout.rects[i];
        if(y < rect.y0 || y >= rect.y1) continue;
        s32 x0 = rect.x0 < 0 ? 0 : rect.x0;
        s32 x1 = rect.x1 > static_cast<s32>(width) ? width : rect.x1;
        const s32 span = rect.x1 - rect.x0 - 1;
        const u32 keep = 256 - rect.alpha;
        if(rect.left == rect.right) { //one color: its share is the same all along
            const u32 r = (rect.left >> 16 & 0xFF) * rect.alpha;
            const u32 g = (rect.left >> 8 & 0xFF) * rect.alpha;
            const u32 b = (rect.left & 0xFF) * rect.alpha;
            for(s32 x = x0; x < x1; ++x) {
                u8* p = row + x * 3;
                p[0] = static_cast<u8>((p[0] * keep + r) >> 8);
                p[1] = static_cast<u8>((p[1] * keep + g) >> 8);
                p[2] = static_cast<u8>((p[2] * keep + b) >> 8);
            }
            continue;
        }
        for(s32 x = x0; x < x1; ++x) {
            const s32 t = x - rect.x0;
            u8* p = row + x * 3;
            for(u32 c = 0; c < 3; ++c) {
                const u32 color = Mix(rect.left, rect.right, t, span, 16 - c * 8);
                p[c] = static_cast<u8>((p[c] * keep + color * rect.alpha) >> 8);
            }
        }
    }
    for(u32 i = 0; i < layout.textCount; ++i) {
        const Text& text = layout.texts[i];
        if(y < text.y0 || y >= text.y1) continue;
        DrawTextLine(text, font, y, row, width);
    }
}

//---------------- the PNG file ----------------

static const u32 crcNibbles[16] ={ 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };

static u32 Crc(const u8* data, u32 length) {
    u32 crc = 0xFFFFFFFF;
    for(u32 i = 0; i < length; ++i) {
        crc ^= data[i];
        crc = (crc >> 4) ^ crcNibbles[crc & 0xF];
        crc = (crc >> 4) ^ crcNibbles[crc & 0xF];
    }
    return ~crc;
}

static void PutU32(u8* p, u32 value) {
    p[0] = value >> 24;
    p[1] = value >> 16 & 0xFF;
    p[2] = value >> 8 & 0xFF;
    p[3] = value & 0xFF;
}

static const u16 lengthBase[29] ={ 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const u8 lengthExtra[29] ={ 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };

class PngWriter {
public:
    PngWriter(IO& io, u8* chunk, u32 capacity) : io(io), chunk(chunk), capacity(capacity), used(0), written(0), bits(0), bitCount(0),
        adlerA(1), adlerB(0), previous(-1), run(0), failed(false) {}

    //the signature and the header chunk, then the start of the zlib stream (its header, one deflate block with fixed codes)
    void Begin(u32 width, u32 height) {
        static const u8 signature[8] ={ 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
        u8* p = this->chunk;
        for(u32 i = 0; i < 8; ++i) p[i] = signature[i];
        PutU32(p + 8, 13);
        p[12] = 'I'; p[13] = 'H'; p[14] = 'D'; p[15] = 'R';
        PutU32(p + 16, width);
        PutU32(p + 20, height);
        p[24] = 8; //bits per channel
        p[25] = 2; //RGB
        p[26] = 0; p[27] = 0; p[28] = 0;
        PutU32(p + 29, Crc(p + 12, 17));
        this->Write(p, 33);
        this->Byte(0x78); //zlib: deflate, 32K window
        this->Byte(0x01);
        this->Put(1, 1); //the last block
        this->Put(1, 2); //fixed codes
    }

    //a line: its filter byte and its bytes
    void Line(const u8* data, u32 length) {
        for(u32 i = 0; i < length; ++i) {
            const u8 b = data[i];
            this->adlerA += b;
            if(this->adlerA >= 65521) this->adlerA -= 65521;
            this->adlerB += this->adlerA;
            if(this->adlerB >= 65521) this->adlerB -= 65521;
            if(static_cast<s32>(b) == this->previous) {
                if(++this->run == 258) {
                    this->Match(258);
                    this->run = 0;
                }
                continue;
            }
            this->FlushRun();
            this->Symbol(b);
            this->previous = b;
        }
    }

    //oldSize: the size of the file this one is written over (0: a new file). Every byte of it gets written: chunks of zeros that no program
    //reads (a private type, "flLr") fill up what this picture leaves of a longer one, so that its end isn't the old one's
    bool End(u32 oldSize) {
        this->FlushRun();
        this->Symbol(256); //the block's end
        if(this->bitCount > 0) this->Put(0, 8 - this->bitCount);
        this->Byte(this->adlerB >> 8);
        this->Byte(this->adlerB & 0xFF);
        this->Byte(this->adlerA >> 8);
        this->Byte(this->adlerA & 0xFF);
        this->FlushChunk();
        u8* p = this->chunk;
        while(!this->failed && this->written + 12 < oldSize) {
            u32 zeros = oldSize - this->written - 12; //up to the last chunk, less this one's own 12 bytes
            zeros = zeros > 12 ? zeros - 12 : 0;
            if(zeros > this->capacity) zeros = this->capacity;
            PutU32(p, zeros);
            p[4] = 'f'; p[5] = 'l'; p[6] = 'L'; p[7] = 'r';
            for(u32 i = 0; i < zeros; ++i) p[8 + i] = 0;
            PutU32(p + 8 + zeros, Crc(p + 4, zeros + 4));
            this->Write(p, zeros + 12);
        }
        PutU32(p, 0);
        p[4] = 'I'; p[5] = 'E'; p[6] = 'N'; p[7] = 'D';
        PutU32(p + 8, Crc(p + 4, 4));
        this->Write(p, 12);
        return !this->failed;
    }

private:
    void Write(const u8* data, u32 length) {
        if(this->failed) return;
        if(this->io.Write(length, data) != static_cast<s32>(length)) this->failed = true;
        this->written += length;
    }

    //the stream's bytes go after the chunk's length and type; a full chunk is written with its CRC
    void Byte(u32 b) {
        this->chunk[8 + this->used++] = static_cast<u8>(b);
        if(this->used == this->capacity) this->FlushChunk();
    }

    void FlushChunk() {
        if(this->used == 0) return;
        u8* p = this->chunk;
        PutU32(p, this->used);
        p[4] = 'I'; p[5] = 'D'; p[6] = 'A'; p[7] = 'T';
        PutU32(p + 8 + this->used, Crc(p + 4, this->used + 4));
        this->Write(p, this->used + 12);
        this->used = 0;
    }

    void Put(u32 value, u32 count) { //deflate's bits go from the lowest of each byte up
        this->bits |= value << this->bitCount;
        this->bitCount += count;
        while(this->bitCount >= 8) {
            this->Byte(this->bits & 0xFF);
            this->bits >>= 8;
            this->bitCount -= 8;
        }
    }

    void PutCode(u32 code, u32 length) { //Huffman codes go from their highest bit
        u32 reversed = 0;
        for(u32 i = 0; i < length; ++i) reversed |= (code >> i & 1) << (length - 1 - i);
        this->Put(reversed, length);
    }

    void Symbol(u32 symbol) { //deflate's fixed literal/length codes
        if(symbol < 144) this->PutCode(0x30 + symbol, 8);
        else if(symbol < 256) this->PutCode(0x190 + symbol - 144, 9);
        else if(symbol < 280) this->PutCode(symbol - 256, 7);
        else this->PutCode(0xC0 + symbol - 280, 8);
    }

    void Match(u32 length) { //length bytes, copies of the one before (distance 1)
        u32 code = 28;
        while(lengthBase[code] > length) --code;
        this->Symbol(257 + code);
        if(lengthExtra[code] > 0) this->Put(length - lengthBase[code], lengthExtra[code]);
        this->PutCode(0, 5); //distance code 0: 1
    }

    void FlushRun() {
        if(this->run >= 3) this->Match(this->run);
        else for(u32 i = 0; i < this->run; ++i) this->Symbol(this->previous);
        this->run = 0;
    }

    IO& io;
    u8* chunk; //8 + capacity + 4 bytes, 32 aligned
    u32 capacity;
    u32 used;
    u32 written; //bytes of the file so far
    u32 bits;
    u32 bitCount;
    u32 adlerA;
    u32 adlerB;
    s32 previous; //the last byte of the stream, -1 before the first
    u32 run; //copies of it not written yet
    bool failed;
};

static u32 Paeth(u32 a, u32 b, u32 c) {
    const s32 p = static_cast<s32>(a + b) - static_cast<s32>(c);
    const s32 pa = p > static_cast<s32>(a) ? p - a : a - p;
    const s32 pb = p > static_cast<s32>(b) ? p - b : b - p;
    const s32 pc = p > static_cast<s32>(c) ? p - c : c - p;
    if(pa <= pb && pa <= pc) return a;
    if(pb <= pc) return b;
    return c;
}

//The line's PNG filter: the one whose bytes, as signed numbers, add up to the least
static void Filter(const u8* line, const u8* above, u32 length, u8* out) {
    u32 best = 0xFFFFFFFF;
    u32 bestType = 0;
    for(u32 type = 0; type < 5; ++type) {
        if(type == 3) continue; //Average: rarely the best here
        u32 sum = 0;
        for(u32 i = 0; i < length && sum < best; ++i) {
            const u32 a = i >= 3 ? line[i - 3] : 0;
            const u32 b = above[i];
            const u32 c = i >= 3 ? above[i - 3] : 0;
            u8 value = line[i];
            if(type == 1) value -= a;
            else if(type == 2) value -= b;
            else if(type == 4) value -= Paeth(a, b, c);
            sum += value < 128 ? value : 256 - value;
        }
        if(sum < best) {
            best = sum;
            bestType = type;
        }
    }
    out[0] = bestType;
    for(u32 i = 0; i < length; ++i) {
        const u32 a = i >= 3 ? line[i - 3] : 0;
        const u32 b = above[i];
        const u32 c = i >= 3 ? above[i - 3] : 0;
        u8 value = line[i];
        if(bestType == 1) value -= a;
        else if(bestType == 2) value -= b;
        else if(bestType == 4) value -= Paeth(a, b, c);
        out[1 + i] = value;
    }
}

static const u32 maxWidth = margin * 2 + rankWidth + nameWidth + maxColumns * columnWidth + totalWidth;
static const u32 chunkCapacity = 16 * 1024;
//The job's memory: the layout, three lines (this one, the one above, the filtered one) and the chunk
static const u32 workSize = (sizeof(Layout) + 31 & ~31) + (maxWidth * 3 + 31 & ~31) * 2 + (maxWidth * 3 + 1 + 31 & ~31)
    + (chunkCapacity + 12 + 31 & ~31);

//Draws data into an open file, over the oldSize bytes it has; false if a write failed
static bool Save(const Data& data, const nw4r::ut::Font& font, IO& io, u8* work, u32 oldSize) {
    Layout& layout = *reinterpret_cast<Layout*>(work);
    u8* line = work + (sizeof(Layout) + 31 & ~31);
    u8* above = line + (maxWidth * 3 + 31 & ~31);
    u8* filtered = above + (maxWidth * 3 + 31 & ~31);
    u8* chunk = filtered + (maxWidth * 3 + 1 + 31 & ~31);
    MakeLayout(data, font, layout);
    const u32 length = layout.width * 3;
    for(u32 i = 0; i < length; ++i) above[i] = 0;
    PngWriter png(io, chunk, chunkCapacity);
    png.Begin(layout.width, layout.height);
    for(u32 y = 0; y < layout.height; ++y) {
        DrawRow(layout, font, y, line);
        Filter(line, above, length, filtered);
        png.Line(filtered, length + 1);
        u8* swap = above;
        above = line;
        line = swap;
    }
    return png.End(oldSize);
}

}//namespace Picture
