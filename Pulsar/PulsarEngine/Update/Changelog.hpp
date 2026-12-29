#ifndef _PUL_CHANGELOG_
#define _PUL_CHANGELOG_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>

namespace Pulsar {
namespace Update {

/*
What changed in every beta, the newest first, as one list that scrolls (since Beta 122, the user's wish): whatever the player has, not only the betas they missed, which the
window's news has pages for. A view of the window (UpdatePage): the license page's Changelog button opens it, and the window's own when it is there for a check.

The text is the pack's Binaries/Changelog.txt, a plain file that anybody can edit without a build: a line "Beta 121", then one that begins with "- " for each change; # begins a
line that isn't shown. It is on the disc, or in the update in use (Storage gives it out by its path). The lines are broken here, by the widths of the font's letters, as the
Korean disc has another font. All of it is only in memory while the list is open, in the network's heap, which is empty while offline (UpdateClient).
A line on the screen is a control of its own, UIAssets' control/ctrl/ChangelogLine.brctr (packconfig/changelog_assets.py): so a beta's name has its color, and a text box
has at most 512 letters.
Since Beta 159 the track updates are in it too (Tracks/TrackUpdate.hpp), each above the beta that was the newest when it came out. They are in a file of their own,
Binaries/Tracks.txt: a line "#158 2026-12-26" with that beta, then the same lines as here.
Since Beta 169 the license page's Track Updates button opens it with those alone.
*/
class Changelog {
public:
    static const u32 lineCount = 14; //on the screen
    static const u32 controlCount = lineCount + 1; //with the title

    struct Newer { //a beta that isn't installed yet, as the window's news has it
        const char* name;
        const char* text;
    };

    Changelog() : text(nullptr), textSize(0), table(nullptr), tableSize(0), count(0), top(0) {}
    static bool IsAvailable(); //the file, the line's layout and the texts are there: not with a new CodeR.pul alone in an older pack
    void Load(Page& page, u32 firstControl, const LayoutUIControl& window, float depth); //makes them, hidden; depth: more than the window's inside has, which hides them otherwise
    void Open(const Newer* newer, u32 newerCount, bool isTracksOnly); //from the top; the betas that aren't installed yet come first. isTracksOnly: the track updates alone
    void Close(); //hides the lines and gives the memory back
    void Free(); //the memory alone: the lines stay as they are while the window goes
    bool Scroll(s32 lines); //false: it is at that end already
    bool IsLonger() const { return this->count > lineCount; } //than the screen

private:
    enum Kind {
        KIND_BETA,
        KIND_CHANGE,
        KIND_REST //of a change: under its text, not under its "-"
    };
    struct Line {
        u16 start; //in text
        u8 length;
        u8 kind;
    };
    u32 Wrap(Line* to) const; //how many lines the text makes; to: where they go, or nullptr
    u32 GetLineEnd(u32 start, u32 end, u32 kind) const;
    void Show();

    LayoutUIControlScaleFade title; //they come and go with the window
    LayoutUIControlScaleFade lines[lineCount];
    char* text;
    u32 textSize;
    Line* table;
    u32 tableSize;
    u32 count;
    u32 top; //the first line on the screen
};

}//namespace Update
}//namespace Pulsar
#endif
