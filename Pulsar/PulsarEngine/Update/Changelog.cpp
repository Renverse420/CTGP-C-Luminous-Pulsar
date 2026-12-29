#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/UI/Text/FontMgr.hpp>
#include <UI/UI.hpp>
#include <Update/Changelog.hpp>
#include <Update/UpdateStorage.hpp>
#include <Tracks/TrackUpdate.hpp>

extern "C" void* RKNetSOAlloc(u32 id, s32 size); //80658418, 0x20-aligned: the network heap (UpdateClient.cpp)
extern "C" void RKNetSOFree(u32 id, void* block, s32 size); //80658498

namespace Pulsar {
namespace Update {

static const char filePath[] = "/Binaries/Changelog.txt";
static const char notInstalled[] = " (not installed yet)";
static const wchar_t tracksTitle[] = L"Track Updates";
static const char noTracks[] = "- There hasn't been a track update yet.\n";
static const char unreadTracks[] = "- The list couldn't be read.\n";
static const u32 fileMax = 0x8000; //Line's start has 16 bits; the file has 10 KB for its first 110 betas
static const u32 tracksMax = 0x4000; //the track updates'; what doesn't fit are the oldest ones' lines
static const u32 newerMax = 0x3000; //10 betas or track updates of 600 letters at most (Client::maxOlder)
static const u32 lineChars = 90; //in one line at most
//The inside of the window as UpdatePage makes it for the list, in units of a 4:3 screen, which a wide one has more of
static const float titleY = 159.0f;
static const float titleSizeX = 30.0f;
static const float titleSizeY = 36.4f;
static const float firstLineY = 125.0f;
static const float lineSpacing = 19.3f;
static const float lineWidth43 = 490.0f;
static const float lineWidth169 = 598.0f;
static const u32 betaColor = 0x9AD0FFFF;
static const u32 changeColor = 0xFFFFFFFF;

bool Changelog::IsAvailable() {
    return ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "control/ctrl/ChangelogLine.brctr") != nullptr && UI::GetCustomMsg(UI::BMG_UPDATE_CHANGELOG) != nullptr
        && DVD::ConvertPathToEntryNum(filePath) >= 0;
}

static nw4r::lyt::TextBox* GetTextBox(const LayoutUIControl& line) {
    return static_cast<nw4r::lyt::TextBox*>(line.layout.GetPaneByName("text"));
}

void Changelog::Load(Page& page, u32 firstControl, const LayoutUIControl& window, float depth) {
    UI::TextBoxChars chars(lineChars);
    for(u32 i = 0; i < controlCount; ++i) {
        LayoutUIControl& line = i < lineCount ? this->lines[i] : this->title;
        page.AddControl(firstControl + i, line, 0);
        ControlLoader loader(&line);
        loader.Load(UI::controlFolder, "ChangelogLine", "ChangelogLine", nullptr);
        line.drawPriority = -400.0f; //over the window
        line.positionAndscale[0].position.y = i < lineCount ? firstLineY - lineSpacing * static_cast<float>(i) : titleY;
        line.positionAndscale[0].position.z = depth;
        line.CalcPositions();
        line.isHidden = true;
        GetTextBox(line)->size.x = SystemManager::sInstance->isWideScreen == 1 ? lineWidth169 : lineWidth43;
    }

    //the title: not a text of the window's, which is stretched for the list, but as they look
    nw4r::lyt::TextBox* box = GetTextBox(this->title);
    box->alignment = 4; //centered
    box->fontSizeX = titleSizeX;
    box->fontSizeY = titleSizeY;
    box->size.z = titleSizeY + 4.0f; //a lower box squeezes its letters
    const nw4r::lyt::TextBox* model = GetTextBox(window);
    if(model != nullptr) for(u32 i = 0; i < 2; ++i) {
        box->color1[i] = model->color1[i];
        box->GetMaterial()->tevColours[i] = model->GetMaterial()->tevColours[i];
    }
    this->title.SetTextBoxMessage("text", UI::BMG_UPDATE_CHANGELOG);
}

//A newer beta's notes in the file's form: its lines are broken for the window's news, so one that doesn't begin with a "-" goes on with the one before
static u32 AddNewer(char* to, const Changelog::Newer& beta) {
    u32 length = 0;
    for(const char* from = beta.name; *from != '\0'; ++from) to[length++] = *from;
    for(const char* from = notInstalled; *from != '\0'; ++from) to[length++] = *from;
    bool isFirst = true;
    for(const char* from = beta.text; *from != '\0'; ) {
        if(*from != '-' && !isFirst) to[length++] = ' ';
        else {
            to[length++] = '\n';
            if(*from != '-') {
                to[length++] = '-';
                to[length++] = ' ';
            }
        }
        isFirst = false;
        while(*from != '\0' && *from != '\n') to[length++] = *from++;
        while(*from == '\n') ++from;
    }
    to[length++] = '\n';
    return length;
}

//A text file of the pack in a block of the network's heap (size bytes), nullptr without one
static char* ReadTextFile(const char* path, u32 max, u32& length, u32& size) {
    DVD::FileInfo info;
    const s32 entry = DVD::ConvertPathToEntryNum(path);
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return nullptr;
    length = info.length < max ? info.length : max;
    size = (length + 31) & ~31;
    char* text = static_cast<char*>(length == 0 ? nullptr : RKNetSOAlloc(0, size));
    if(text != nullptr && DVD::ReadPrio(&info, text, size, 0, 2) < 0) {
        RKNetSOFree(0, text, size);
        text = nullptr;
    }
    DVD::Close(&info);
    return text;
}

static u32 GetLineLength(const char* text, u32 length, u32 at) { //with its end
    u32 end = at;
    while(end < length && text[end] != '\n') ++end;
    return (end < length ? end + 1 : length) - at;
}

//The number at a line's end: "Beta 158", "v5 Beta 46"; 0 without one
static u32 GetLastNumber(const char* line, u32 length) {
    while(length != 0 && (line[length - 1] < '0' || line[length - 1] > '9')) {
        if(line[length - 1] > ' ') return 0; //another word
        --length;
    }
    u32 start = length;
    while(start != 0 && line[start - 1] >= '0' && line[start - 1] <= '9') --start;
    u32 number = 0;
    for(; start < length; ++start) number = number * 10 + line[start] - '0';
    return number;
}

//The betas' list with the track updates between them, each above the beta its "#158 2026-12-26" names. Returns where the text ends
static u32 Merge(char* to, const char* betas, u32 betasLength, const char* tracks, u32 tracksLength) {
    u32 made = 0, track = 0;
    while(track < tracksLength && tracks[track] != '#') track += GetLineLength(tracks, tracksLength, track); //the revision's line
    for(u32 at = 0; at < betasLength;) {
        const u32 line = GetLineLength(betas, betasLength, at);
        const char first = betas[at];
        const u32 beta = first == '-' || first == '#' || first <= ' ' ? 0 : GetLastNumber(betas + at, line);
        while(beta != 0 && track < tracksLength) {
            u32 number = 0;
            for(u32 i = track + 1; i < tracksLength && tracks[i] >= '0' && tracks[i] <= '9'; ++i) number = number * 10 + tracks[i] - '0';
            if(number < beta) break;
            do {
                const u32 length = GetLineLength(tracks, tracksLength, track);
                memcpy(to + made, tracks + track, length);
                made += length;
                track += length;
            } while(track < tracksLength && tracks[track] != '#');
            if(to[made - 1] != '\n') to[made++] = '\n';
        }
        memcpy(to + made, betas + at, line);
        made += line;
        at += line;
    }
    return made;
}

void Changelog::Open(const Newer* newer, u32 newerCount, bool isTracksOnly) {
    this->Close();
    this->title.isHidden = false;
    if(isTracksOnly) {
        Text::Info info;
        info.strings[0] = const_cast<wchar_t*>(tracksTitle);
        this->title.SetTextBoxMessage("text", UI::BMG_TEXT, &info);
    }
    else this->title.SetTextBoxMessage("text", UI::BMG_UPDATE_CHANGELOG);
    u32 newerSize = 0;
    for(u32 i = 0; i < newerCount; ++i) {
        const u32 size = strlen(newer[i].name) + strlen(newer[i].text) * 2 + 64; //at most: a "\n- " instead of a "\n"
        if(newerSize + size > newerMax) newerCount = i;
        else newerSize += size;
    }
    newerSize = (newerSize + 31) & ~31;

    u32 length = 0, betasSize = 0, tracksLength = 0, tracksSize = 0;
    char* betas = nullptr;
    if(!isTracksOnly) {
        betas = ReadTextFile(filePath, fileMax, length, betasSize);
        if(betas == nullptr) return;
    }
    char* tracks = ReadTextFile(Tracks::revisionFile, isTracksOnly ? fileMax : tracksMax, tracksLength, tracksSize);
    if(tracks == nullptr) tracksLength = 0;
    this->textSize = newerSize + ((length + tracksLength + sizeof(noTracks) + 31) & ~31);
    this->text = static_cast<char*>(RKNetSOAlloc(0, this->textSize));
    if(this->text != nullptr) {
        memset(this->text, '\n', this->textSize);
        u32 at = 0;
        for(u32 i = 0; i < newerCount; ++i) at += AddNewer(this->text + at, newer[i]);
        if(!isTracksOnly) length = Merge(this->text + newerSize, betas, length, tracks, tracksLength);
        else { //all of them, whatever betas they came with
            u32 first = 0;
            while(first < tracksLength && tracks[first] != '#') first += GetLineLength(tracks, tracksLength, first); //the revision's line
            length = tracksLength - first;
            if(length != 0) memcpy(this->text, tracks + first, length);
            else {
                const char* const line = Storage::GetTrackRevision() == 0 ? noTracks : unreadTracks;
                length = strlen(line);
                memcpy(this->text, line, length);
            }
        }
    }
    if(betas != nullptr) RKNetSOFree(0, betas, betasSize);
    if(tracks != nullptr) RKNetSOFree(0, tracks, tracksSize);
    if(this->text == nullptr) return;
    for(u32 i = 0; i < this->textSize; ++i) { //no letter of the font: an editor's mark at the file's start, tabs, \r
        char& letter = this->text[i];
        if(letter != '\n' && (letter < ' ' || letter > '~')) letter = ' ';
    }

    const u32 lineTotal = this->Wrap(nullptr);
    this->tableSize = (lineTotal * sizeof(Line) + 31) & ~31;
    if(lineTotal != 0) this->table = static_cast<Line*>(RKNetSOAlloc(0, this->tableSize));
    if(this->table == nullptr) {
        this->Free();
        return;
    }
    this->count = this->Wrap(this->table);
    OS::Report("Pulsar: changelog: %d bytes, %d lines, %d newer betas\n", length, this->count, newerCount);
    this->Show();
}

void Changelog::Close() {
    for(u32 i = 0; i < lineCount; ++i) this->lines[i].isHidden = true;
    this->title.isHidden = true;
    this->Free();
}

void Changelog::Free() {
    if(this->text != nullptr) RKNetSOFree(0, this->text, this->textSize);
    if(this->table != nullptr) RKNetSOFree(0, this->table, this->tableSize);
    this->text = nullptr;
    this->table = nullptr;
    this->count = 0;
    this->top = 0;
}

//Where a line that begins at start ends: at the last space that leaves it in the text box, or in the middle of a word that is longer than that
u32 Changelog::GetLineEnd(u32 start, u32 end, u32 kind) const {
    const nw4r::lyt::TextBox* box = GetTextBox(this->lines[0]);
    const nw4r::ut::Font* font = Text::FontMgr::sInstance->fonts[Text::KART_KANJI_FONT];
    const float scale = box->fontSizeX / static_cast<float>(font->GetWidth());
    const float indent = kind == KIND_REST ? static_cast<float>(font->GetCharWidth('-') + font->GetCharWidth(' ')) * scale : 0.0f;
    float left = box->size.x - indent;
    u32 space = start;
    for(u32 i = start; i < end; ++i) {
        if(this->text[i] == ' ') space = i;
        left -= static_cast<float>(font->GetCharWidth(this->text[i])) * scale;
        if(left >= 0.0f && i - start < lineChars) continue;
        if(space > start) return space;
        return i > start ? i : start + 1;
    }
    return end;
}

u32 Changelog::Wrap(Line* to) const {
    u32 lineTotal = 0;
    for(u32 next = 0; next < this->textSize; ) {
        u32 start = next, end = next;
        while(end < this->textSize && this->text[end] != '\n') ++end;
        next = end + 1;
        while(end > start && this->text[end - 1] == ' ') --end;
        while(start < end && this->text[start] == ' ') ++start;
        if(start == end || this->text[start] == '#') continue;
        u32 kind = this->text[start] == '-' ? KIND_CHANGE : KIND_BETA;
        while(start < end) {
            const u32 lineEnd = this->GetLineEnd(start, end, kind);
            if(to != nullptr) {
                Line& line = to[lineTotal];
                line.start = static_cast<u16>(start);
                line.length = static_cast<u8>(lineEnd - start);
                line.kind = static_cast<u8>(kind);
            }
            ++lineTotal;
            if(kind == KIND_CHANGE) kind = KIND_REST;
            start = lineEnd;
            while(start < end && this->text[start] == ' ') ++start;
        }
    }
    return lineTotal;
}

void Changelog::Show() {
    const nw4r::ut::Font* font = Text::FontMgr::sInstance->fonts[Text::KART_KANJI_FONT];
    for(u32 i = 0; i < lineCount; ++i) {
        LayoutUIControl& control = this->lines[i];
        const u32 idx = this->top + i;
        control.isHidden = idx >= this->count;
        if(control.isHidden) continue;
        const Line& line = this->table[idx];
        wchar_t letters[lineChars + 1];
        for(u32 k = 0; k < line.length; ++k) letters[k] = static_cast<u8>(this->text[line.start + k]);
        letters[line.length] = 0;
        Text::Info info;
        info.strings[0] = letters;
        control.SetTextBoxMessage("text", UI::BMG_TEXT, &info);
        nw4r::lyt::TextBox* box = GetTextBox(control);
        const u32 color = line.kind == KIND_BETA ? betaColor : changeColor;
        box->color1[0] = color;
        box->color1[1] = color;
        box->trans.x = line.kind != KIND_REST ? 0.0f
            : static_cast<float>(font->GetCharWidth('-') + font->GetCharWidth(' ')) * box->fontSizeX / static_cast<float>(font->GetWidth());
    }
}

bool Changelog::Scroll(s32 by) {
    const s32 last = this->IsLonger() ? this->count - lineCount : 0;
    s32 to = static_cast<s32>(this->top) + by;
    if(to > last) to = last;
    if(to < 0) to = 0;
    if(to == static_cast<s32>(this->top)) return false;
    this->top = to;
    this->Show();
    return true;
}

}//namespace Update
}//namespace Pulsar
