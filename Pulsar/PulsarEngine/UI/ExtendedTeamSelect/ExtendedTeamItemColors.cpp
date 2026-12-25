#include <kamek.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/egg/Effect/Effect.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <MarioKartWii/3D/Model/ModelDirector.hpp>
#include <MarioKartWii/Effect/EffectMgr.hpp>
#include <MarioKartWii/Item/Obj/ItemObj.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>

namespace Pulsar {
namespace UI {

/*
    Fake item boxes and the explosions of bombs and blue shells in the owner's team color, in Extended Teams battles (2026-12-25, the user:
    "for extended teams battle, the fake item box needs to match the teams colors and also the explosion effects for bomb and blue shell").
    The game has a red and a blue look for its own two teams: a fake box's texture and question mark, a bomb's and a blue shell's glowing
    ball, a bomb's smoke, fire and sparks (a blue shell's are the same for everyone). An Extended Teams battle has none of the game's teams
    (ExtendedTeamBattle.cpp), so everything had the look of an item nobody's team owns. Here:
    - the ball ("bombCore", a model with a color animation) and the fake box (a texture pattern and a color animation) play copies of the
      game's red ones in the team's color, as the item rings do: made for the teams in play while the race loads (its heap takes no
      allocations later), and an item's animation objects are pointed at them when it explodes or appears;
    - the smoke, fire and sparks are the game's own effects, whose particles are tinted as they are drawn: nothing is copied. The effect
      library calls a function of the effect's before each of its emitters emits (Effect::callBack), the ones its particles start too: it
      marks that emitter's particles with their team, in the field for the kind of simple light they get (0 none, 1 and 2 the library's).
      The library's function that applies the light to a particle's two color pairs, only called for particles that have one, does nothing
      for a kind it doesn't know: the tint is done there.
    A color's gray part (its least channel) stays gray and the rest takes the team's color, so a blue shell's dark smoke stays that and the
    bright middle stays bright. The red and blue teams have the game's own looks, but for a blue shell's smoke and sparks, tinted for them too.
    Every console shows every item by its owner's team, which all consoles know alike. Outside these battles everything is the game's.
*/
static const u32 animationResOffset = 0x2c; //AnmObjMatClrRes and AnmObjTexPatRes: the CLR0 or PAT0 they play
static const u32 animationCopyMax = 0x2000; //a copied animation with the rest of its file, whose names it uses: 0x6b4 bytes for the ball

static void GetRange(const u8* color, u32& least, u32& most) {
    least = most = color[0];
    for(int c = 1; c < 3; ++c) {
        if(color[c] < least) least = color[c];
        if(color[c] > most) most = color[c];
    }
}

//The team's color as the team screens show it, without half of its own gray: explosions are layers of light on top of each other, and
//diamond, lavender and pink all ended up white
static void GetItemColor(u32 team, u8 color[3]) {
    ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(team), color[0], color[1], color[2]);
    u32 least, most;
    GetRange(color, least, most);
    const u32 gray = least / 2;
    if(gray != 0) for(int c = 0; c < 3; ++c) color[c] = static_cast<u8>((color[c] - gray) * most / (most - gray));
}

//a color (R, G, B) with its color part in the team's color, and the less gray the more color it has (the game's reds have some for a warm
//light, which made an orange team's explosions yellow)
static void TintColor(u8* color, const u8 team[3]) {
    u32 least, most;
    GetRange(color, least, most);
    const u32 amount = most - least;
    if(amount == 0) return;
    const u32 gray = least - least * amount / most * 3 / 5;
    for(int c = 0; c < 3; ++c) color[c] = static_cast<u8>(gray + ((most - gray) * team[c] + 127) / 255);
}

//the team of an item's owner, TEAM_COUNT for none
static ExtendedTeamID GetItemTeam(const Item::Obj& item) {
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager == nullptr || item.playerUsedItemId >= 12 || !ExtendedTeamManager::IsBattleActivated()) return TEAM_COUNT;
    return manager->GetPlayerTeam(item.playerUsedItemId);
}
//a blue shell that fell out of a player who was hit is nobody's, as in the game's own team battles, which look at the same bit of its state
static ExtendedTeamID GetShellTeam(const Item::Obj& shell) {
    return (shell.bitfield78 & 0x8000) != 0 ? TEAM_COUNT : GetItemTeam(shell);
}

static s32 ReadOffset(const u8* p) { return *reinterpret_cast<const s32*>(p); }

/*
    THE COPIES
*/
struct AnimationColors { //one of the game's animations, as this race's first item linked it, and the teams' copies (none for the red team)
    const u8* game;
    u8* teams[TEAM_COUNT];
};
static AnimationColors ballColors; //bombCore.brres: bombCoreRed1, the red team's ball
static AnimationColors boxColors; //itemBoxNiseRtpa.brres: its CLR0, the question mark
static AnimationColors boxPatterns; //its PAT0, the box: frame 0 the red texture, 1 the blue one

//Racedata::InitRace (ExtendedTeamSelectMisc.cpp): a new race; the last one's copies went with its heap
void ForgetItemColors() {
    memset(&ballColors, 0, sizeof(ballColors));
    memset(&boxColors, 0, sizeof(boxColors));
    memset(&boxPatterns, 0, sizeof(boxPatterns));
}

static const u8*& AnimationOf(nw4r::g3d::AnmObj* obj) {
    return *reinterpret_cast<const u8**>(reinterpret_cast<u8*>(obj) + animationResOffset);
}

static const u8* GetAnimation(const ModelTransformator* transformator, u32 anm, const char* kind) {
    if(transformator == nullptr) return nullptr;
    nw4r::g3d::AnmObj* obj = transformator->GetAnmObjByIdx(anm);
    if(obj == nullptr) return nullptr;
    const u8* animation = AnimationOf(obj);
    if(animation == nullptr || memcmp(animation, kind, 4) != 0) return nullptr;
    return animation;
}

//an item's animation object on its team's copy, or back on the game's own: only ever from one to the other
static void PointAnimation(const ModelTransformator* transformator, u32 anm, const AnimationColors& colors, ExtendedTeamID team) {
    if(colors.game == nullptr || transformator == nullptr) return;
    nw4r::g3d::AnmObj* obj = transformator->GetAnmObjByIdx(anm);
    if(obj == nullptr) return;
    const u8*& playing = AnimationOf(obj);
    bool isOurs = playing == colors.game;
    for(u32 t = 0; t < TEAM_COUNT && !isOurs; ++t) isOurs = colors.teams[t] != nullptr && playing == colors.teams[t];
    if(isOurs) playing = team < TEAM_COUNT && colors.teams[team] != nullptr ? colors.teams[team] : colors.game;
}

static u8* AllocWhileLoading(u32 size) {
    const GameScene* scene = GameScene::GetCurrent();
    if(scene == nullptr) return nullptr;
    return EGG::Heap::alloc<u8>(size, 0x20, scene->structsHeaps.heaps[1]);
}

//an animation and what follows it in its file, whose names are at its end
static u8* CopyAnimation(const u8* animation) {
    const u8* file = animation + ReadOffset(animation + 0xc);
    if(memcmp(file, "bres", 4) != 0) return nullptr;
    const u32 size = static_cast<u32>(file + ReadOffset(file + 8) - animation);
    if(size < static_cast<u32>(ReadOffset(animation + 4)) || size > animationCopyMax) return nullptr;
    u8* copy = AllocWhileLoading(size);
    if(copy == nullptr) return nullptr;
    memcpy(copy, animation, size);
    *reinterpret_cast<s32*>(copy + 0xc) = static_cast<s32>(file - copy); //its file is still the game's
    return copy;
}

//every color of a CLR0 (RecolorRing in ExtendedTeamBattle.cpp has its layout): constant ones, and one a frame. Alpha stays
static void TintAnimation(u8* clr, const u8 team[3]) {
    const u32 frames = *reinterpret_cast<const u16*>(clr + 0x20) + 1;
    u8* group = clr + ReadOffset(clr + 0x10);
    const u32 count = static_cast<u32>(ReadOffset(group + 4));
    for(u32 m = 1; m <= count; ++m) {
        u8* material = group + ReadOffset(group + 8 + m * 16 + 12);
        const u32 flags = static_cast<u32>(ReadOffset(material + 4));
        u8* target = material + 8;
        for(u32 t = 0; t < 11; ++t) {
            const u32 bits = (flags >> (t * 2)) & 3;
            if((bits & 1) == 0) continue;
            if((bits & 2) != 0) TintColor(target + 4, team);
            else for(u32 f = 0; f < frames; ++f) TintColor(target + 4 + ReadOffset(target + 4) + f * 4, team);
            target += 8;
        }
    }
}

//the teams of the race that is loading
static void GetTeamsInPlay(bool (&inPlay)[TEAM_COUNT]) {
    for(u32 t = 0; t < TEAM_COUNT; ++t) inPlay[t] = false;
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager == nullptr) return;
    const u32 playerCount = Racedata::sInstance->racesScenario.playerCount;
    for(u32 i = 0; i < playerCount && i < 12; ++i) {
        const ExtendedTeamID team = manager->GetPlayerTeam(i);
        if(team < TEAM_COUNT) inPlay[team] = true;
    }
}

/*
    THE BALL of an exploding bomb (Item::ObjBomb, its model at +0x1d4) and blue shell (Item::ObjKouraTogezo, +0x330): bombCore.brres with 5
    animations each, 0 its growing (CHR0), 1 its texture's movement (SRT0), then three of its colors (CLR0): with no team, the red and the
    blue team's. The bomb has the blue team's before the red one's
*/
static const u32 bombBallBlue = 3;
static const u32 bombBallRed = 4;
static const u32 shellBallRed = 3;
static const u32 shellBallBlue = 4;

static void MakeBallColors(const ModelDirector& ball, u32 redAnm) {
    if(!ExtendedTeamManager::IsBattleActivated()) return;
    const u8* red = GetAnimation(ball.modelTransformator, redAnm, "CLR0");
    if(red == nullptr || red == ballColors.game) return; //once a race: every bomb and blue shell links the same file's
    ballColors.game = red;
    bool inPlay[TEAM_COUNT];
    GetTeamsInPlay(inPlay);
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        ballColors.teams[t] = nullptr;
        if(!inPlay[t] || t == TEAM_RED || t == TEAM_BLUE) continue;
        u8* copy = CopyAnimation(red);
        if(copy == nullptr) { OS::Report("Extended Teams: no explosion color for team %d\n", t); continue; }
        u8 color[3];
        GetItemColor(t, color);
        TintAnimation(copy, color);
        ballColors.teams[t] = copy;
    }
}

//the two InitSelf's last link of an animation to the ball
static void LinkBombBall(ModelDirector& ball, u32 id, nw4r::g3d::ResFile& brres, const char* name, AnmType type, bool hasBlend, const char* brasd,
    ArchiveSource source, u8 playerId) {
    ball.LinkAnimation(id, brres, name, type, hasBlend, brasd, source, playerId);
    MakeBallColors(ball, bombBallRed);
}
kmCall(0x807a5320, LinkBombBall);
static void LinkShellBall(ModelDirector& ball, u32 id, nw4r::g3d::ResFile& brres, const char* name, AnmType type, bool hasBlend, const char* brasd,
    ArchiveSource source, u8 playerId) {
    ball.LinkAnimation(id, brres, name, type, hasBlend, brasd, source, playerId);
    MakeBallColors(ball, shellBallRed);
}
kmCall(0x807ac188, LinkShellBall);

//The explosion's start plays the ball's color: the owner's team's in an Extended Teams battle
static void PlayBall(ModelTransformator& transformator, u32 anm, float frame, float rate, ExtendedTeamID team, u32 redAnm, u32 blueAnm) {
    if(team == TEAM_BLUE) anm = blueAnm;
    else if(team == TEAM_RED || (team < TEAM_COUNT && ballColors.teams[team] != nullptr)) {
        anm = redAnm;
        PointAnimation(&transformator, redAnm, ballColors, team);
    }
    transformator.PlayAnmNoBlend(anm, frame, rate);
}
static void PlayBombBall(ModelTransformator& transformator, u32 anm, const Item::Obj& bomb, float frame, float rate) {
    PlayBall(transformator, anm, frame, rate, GetItemTeam(bomb), bombBallRed, bombBallBlue);
}
static void PlayShellBall(ModelTransformator& transformator, u32 anm, const Item::Obj& shell, float frame, float rate) {
    PlayBall(transformator, anm, frame, rate, GetShellTeam(shell), shellBallRed, shellBallBlue);
}
//ModelTransformator::PlayAnmNoBlend's calls, r29 the bomb and r30 the shell
asmFunc PlayBombBallCall() {
    ASM(
        nofralloc;
        mr r5, r29;
        b PlayBombBall;
    )
}
kmCall(0x807a46c0, PlayBombBallCall);
asmFunc PlayShellBallCall() {
    ASM(
        nofralloc;
        mr r5, r30;
        b PlayShellBall;
    )
}
kmCall(0x807ae2c8, PlayShellBallCall);

/*
    THE SMOKE, FIRE AND SPARKS (Race/Common.szs' RKRace.breff): rk_bombHei, or rk_bombRed and rk_bombBlue for the game's teams, and rk_haneKoura
    for a blue shell; with an S at the end, the simpler ones for two screens and more. Each is an emitter whose one particle starts 3 or 4 others
*/
static const u8 teamLight = 0x40; //the kind of light of a team's particles: this and the team
static const u32 teamMarkShift = 24; //in nw4r::ef::Effect's flags, which has nothing up there

//Effect::callBack's first: an emitter of the effect is about to emit into this particle manager, for the first time or again
static void MarkTeamParticles(nw4r::ef::Emitter* emitter, nw4r::ef::ParticleManager* particles, int*, u32*, float (*)[6], u16*, float*,
    nw4r::math::MTX34*) {
    particles->modifier.light.type = static_cast<u8>(emitter->effectMgr->flags >> teamMarkShift);
}

//Effects::Mgr::CreateOneTimeEffect, which makes the effect, lets it go and has the library play it to its end, with its team in between
static void CreateTeamEffect(const char* name, const Vec3& position, float scale, ExtendedTeamID team) {
    u32 buffer[sizeof(EGG::Effect) / 4];
    EGG::Effect* effect = new(buffer) EGG::Effect(name, 0);
    effect->Create();
    nw4r::ef::Effect* played = static_cast<nw4r::ef::Effect*>(effect->effectHandle.GetPtr());
    if(played != nullptr) {
        played->flags |= static_cast<u32>(teamLight + team) << teamMarkShift;
        played->callBack.mPrevEmission = &MarkTeamParticles;
    }
    effect->SetPos(reinterpret_cast<const EGG::Vector3f&>(position));
    Vec3 scales(scale, scale, scale);
    effect->SetScale(reinterpret_cast<const EGG::Vector3f&>(scales));
    effect->Update();
}

//The two OnKill, as the item explodes: the bomb's effect (type 0 with no team, 1 the red one, 2 the blue one), then the blue shell's
static void CreateBombEffect(Effects::Items& items, const Vec3& position, u32 type, const Item::Obj& bomb, float scale) {
    const ExtendedTeamID team = GetItemTeam(bomb);
    if(team == TEAM_RED) type = 1;
    else if(team == TEAM_BLUE) type = 2;
    else if(team < TEAM_COUNT) {
        if(!items.isDisabled) CreateTeamEffect(items.moreThan2Screens ? "rk_bombRedS" : "rk_bombRed", position, scale, team);
        return;
    }
    items.CreateBombHeiEffect(position, type, scale);
}
static void CreateShellEffect(Effects::Items& items, const Vec3& position, const Item::Obj& shell) {
    const ExtendedTeamID team = GetShellTeam(shell);
    if(team >= TEAM_COUNT) items.CreateHaneKouraEffect(position);
    else if(!items.isDisabled) CreateTeamEffect(items.moreThan2Screens ? "rk_haneKouraS" : "rk_haneKoura", position, 1.0f, team);
}
//r31 is the item in both
asmFunc CreateBombEffectCall() {
    ASM(
        nofralloc;
        mr r6, r31;
        b CreateBombEffect;
    )
}
kmCall(0x807a60c0, CreateBombEffectCall);
asmFunc CreateShellEffectCall() {
    ASM(
        nofralloc;
        mr r5, r31;
        b CreateShellEffect;
    )
}
kmCall(0x807ae53c, CreateShellEffectCall);

//nw4r::ef::ParticleManager::Draw_ModifyColor, a particle about to be drawn: r3 its manager, r5 and r6 two of its colors. Its way out for a
//light it doesn't know (0x80035544, "b 0x80035914"); its return address is saved by then
static void TintParticle(const nw4r::ef::ParticleManager* particles, u8* color, u8* otherColor) {
    const u32 team = static_cast<u32>(particles->modifier.light.type) - teamLight;
    if(team >= TEAM_COUNT) return;
    u8 teamColor[3];
    GetItemColor(team, teamColor);
    TintColor(color, teamColor);
    TintColor(otherColor, teamColor);
}
asmFunc TintParticleCall() {
    ASM(
        nofralloc;
        mr r4, r5;
        mr r5, r6;
        bl TintParticle;
        blr;
    )
}
kmBranch(0x80035544, TintParticleCall);
kmPatchExitPoint(TintParticleCall, 0x80035914);

/*
    THE FAKE ITEM BOX (Item::ObjFIB, itemBoxNiseRtpa.brres): its animations are 0 the box's texture (PAT0, frame 0 a dark red gradient, 1 a blue
    one), 1 the textures' movement (SRT0), 2 the question mark's colors (CLR0, the same frames). ObjFIB::SpawnModel puts both on frame 1 for
    the game's blue team and on 0 for anyone else: a team's copies have the team's look on frame 0
*/
static const u32 boxPatternAnm = 0;
static const u32 boxColorAnm = 2;
static const u32 formatRGB565 = 4;

static u16 PackRGB565(const u8* color) {
    return static_cast<u16>((color[0] >> 3) << 11 | (color[1] >> 2) << 5 | color[2] >> 3);
}

//The red texture in the team's color, as bright as the blue one: its strongest red (165 of 255) becomes the color itself, its black middle a
//fifth of it (the blue one's middle is a dark blue). With its smaller sizes, which follow it
static const u32 boxDarkest = 56;
static u8* MakeBoxTexture(const u8* red, const u8 team[3]) {
    if(red == nullptr || memcmp(red, "TEX0", 4) != 0 || static_cast<u32>(ReadOffset(red + 0x20)) != formatRGB565) return nullptr;
    const u32 size = static_cast<u32>(ReadOffset(red + 4));
    const u32 start = static_cast<u32>(ReadOffset(red + 0x10));
    if(size > 0x4000 || start >= size) return nullptr;
    u8* copy = AllocWhileLoading(size);
    if(copy == nullptr) return nullptr;
    memcpy(copy, red, size);
    *reinterpret_cast<s32*>(copy + 0xc) += static_cast<s32>(red - copy); //its file and its name are still the game's
    *reinterpret_cast<s32*>(copy + 0x14) += static_cast<s32>(red - copy);
    u16* pixels = reinterpret_cast<u16*>(copy + start);
    const u32 count = (size - start) / 2;
    u32 most = 1;
    for(u32 i = 0; i < count; ++i) if((pixels[i] >> 11) > most) most = pixels[i] >> 11;
    for(u32 i = 0; i < count; ++i) {
        const u32 amount = boxDarkest + (pixels[i] >> 11) * (255 - boxDarkest) / most;
        const u8 color[3] ={ static_cast<u8>(amount * team[0] / 255), static_cast<u8>(amount * team[1] / 255), static_cast<u8>(amount * team[2] / 255) };
        pixels[i] = PackRGB565(color);
    }
    OS::DCFlushRange(copy, size);
    return copy;
}

//a PAT0's textures, which the library looked up as it loaded the file
static const u8** GetPatternTextures(const u8* pattern) {
    return reinterpret_cast<const u8**>(const_cast<u8*>(pattern) + ReadOffset(pattern + 0x1c));
}

static void MakeBoxColors(const ModelTransformator& transformator) {
    if(!ExtendedTeamManager::IsBattleActivated()) return;
    const u8* pattern = GetAnimation(&transformator, boxPatternAnm, "PAT0");
    const u8* colors = GetAnimation(&transformator, boxColorAnm, "CLR0");
    if(pattern == nullptr || colors == nullptr || pattern == boxPatterns.game) return; //once a race
    if(*reinterpret_cast<const u16*>(pattern + 0x34) != 2 || *reinterpret_cast<const u16*>(colors + 0x20) < 2) return; //red and blue
    boxPatterns.game = pattern;
    boxColors.game = colors;
    bool inPlay[TEAM_COUNT];
    GetTeamsInPlay(inPlay);
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        boxPatterns.teams[t] = nullptr;
        boxColors.teams[t] = nullptr;
        if(!inPlay[t] || t == TEAM_RED) continue;
        u8* patternCopy = CopyAnimation(pattern);
        u8* colorCopy = CopyAnimation(colors);
        const u8* texture = nullptr;
        u8 color[3];
        GetItemColor(t, color);
        if(patternCopy != nullptr && colorCopy != nullptr) {
            const u8** textures = GetPatternTextures(pattern);
            texture = t == TEAM_BLUE ? textures[1] : MakeBoxTexture(textures[0], color);
        }
        if(texture == nullptr) { OS::Report("Extended Teams: no fake item box color for team %d\n", t); continue; }
        GetPatternTextures(patternCopy)[0] = texture;
        TintAnimation(colorCopy, color);
        boxPatterns.teams[t] = patternCopy;
        boxColors.teams[t] = colorCopy;
    }
}

//ObjFIB::InitSelf, the last of its three animations started for the first time
static void PlayBoxAnimation(ModelTransformator& transformator, u32 anm, float frame, float rate) {
    transformator.PlayAnmNoBlend(anm, frame, rate);
    MakeBoxColors(transformator);
}
kmCall(0x807a7bac, PlayBoxAnimation);

//ObjFIB::SpawnModel, a box appears (behind a kart, or on the track): its call of Item::Obj's, before it picks the frames
static void SpawnBoxModel(Item::Obj& box) {
    box.Item::Obj::SpawnModel();
    if(boxPatterns.game == nullptr || box.modelDirector == nullptr) return;
    const ExtendedTeamID team = GetItemTeam(box);
    PointAnimation(box.modelDirector->modelTransformator, boxPatternAnm, boxPatterns, team);
    PointAnimation(box.modelDirector->modelTransformator, boxColorAnm, boxColors, team);
}
kmCall(0x807a7f38, SpawnBoxModel);

}  // namespace UI
}  // namespace Pulsar
