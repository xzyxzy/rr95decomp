#include "RETAIL.H"
#include "../src/SPRITEQUAD.H"
#include "../src/TRAFFICVIEW.H"
#include "../src/LIGHTBUILD.H"
#include "../src/HAZARDANIM.H"
#include "../src/RACERVIS.H"
#include "../src/RACEWIRE.H"
#include "../src/RENDERNODE.H"
#include "../src/TEXTURE.H"
#include "../src/TEXTAB.H"
#include "../src/CAMERAFRAME.H"

struct Racer *g_pPlayerRacer, *g_pCopRacer;
struct RacerTable g_apRacers;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
int g_nMaxRacerCount;
DWORD *g_pBikerSheetSentinel;
extern DWORD g_adwRacerShadowChunks[2][2];

int g_nMafStreamCount;
void *g_pMafStreamBank[4];
DWORD g_adwMafBankLock[4], g_dwFrameCounter;
#include <limits.h>
#include "../src/DEPTHTAB.H"
#include "../src/ASSETTAB.H"

extern AssetTableEntry g_aCelAssetTable[15];

DWORD g_adwReciprocalTable[1024];
DWORD *g_pFlatColorTemplate, *g_pDefaultRenderTemplate;
int g_nViewWidth;
void *g_pRenderPoolBase;
void *g_pRoadsideFillCel, *g_pTerrainStripCel;
extern DWORD *g_pRenderPoolFirstEmptySlot, *g_pRenderPoolTailSlot;
void BuildReciprocalDivideTable(void);

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? (type)fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))

// Production definitions whose header prototypes now live in build-time records.
void __fastcall ComputeNodeStepsByReciprocal(struct RenderNode *pSprite, int *pSpan);
void __fastcall FillNodeRectFromSpan(struct RenderNode *pSprite, int *pSpan);
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate);
void __fastcall RotateNodeQuadByAngle(struct RenderNode *pSprite, int *pSpan, POINT *pAnchor, int nAngle);

typedef void (__fastcall *TrigFn)(DWORD, int *, int *);
typedef void (__fastcall *SpanFn)(int *, int *);
typedef void (__fastcall *RotateFn)(int *, int *, int *, int);
typedef DWORD *(__fastcall *SlotFn)(DWORD *);
typedef void (__fastcall *EmitFn)(int *, DWORD *, int, int, int, DWORD, char);
typedef void (__fastcall *LightFn)(BYTE *, int *);

typedef struct Fixture {
    DWORD shapes[4][45], descriptors[4][16], pool[2][3][42], sprite[6];
    int context[64], nextContext[8], clip[8], span[4], anchor[2], out[2];
    BYTE tiles[2][0x164], light[0x164], set[0x114], firstLight[0x114];
    BYTE actor[0x468];
    DWORD bankRoots[4], bankTable[2], bankLeaves[3];
    DWORD cans[0x800], frame[5], angleFlags[9 * 17], celShape[7 + 8 * 7];
    DWORD celHeader[8], celTemplate[32], anchors[8][2];
    int angles[3];
    BYTE bikes[3][0x32c], riders[3][0x208], specs[3][0x80], mounts[0x60];
    DWORD shadowCels[2][7 + 8 * 7], weaponCels[7 + 8 * 7], weaponBanks[36];
    DWORD resource[64], cells[8][8];
    BYTE visibility;
} Fixture;
static Fixture g_work, g_saved;
static BYTE *g_image;
static const char *g_label;
static int g_side, g_case, g_seed, g_flushes, g_switchPool, g_faults, g_emitted, g_clipped;
static DWORD g_result[16], g_savedResult[16], g_submitted[4][126], g_savedSubmitted[4][126];

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Sprite %s case=%d seed=%d side=%d\n", g_label, g_case, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(const void *expected, const void *actual, unsigned size, const char *message)
{
    unsigned i;
    if (!memcmp(expected, actual, size)) return;
    for (i = 0; i < size; ++i) if (((BYTE *)expected)[i] != ((BYTE *)actual)[i]) {
        fprintf(stderr, "Offset 0x%x: retail=%02x C=%02x\n", i, ((BYTE *)expected)[i], ((BYTE *)actual)[i]);
        break;
    }
    Check(0, message);
}

static void Redirect(DWORD rva, void *target)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)target - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

DWORD *__fastcall PoolAlloc(unsigned int size) { (void)size; Fail("Unexpected sprite allocation"); return 0; }
DWORD __fastcall FreeAssetCache(void *p) { (void)p; Fail("Unexpected asset teardown"); return 0; }
BYTE g_bHiResCars;
int ReleaseBikerSpriteData(void) { Fail("Unexpected biker teardown"); return 0; }
// The asset loaders in COURSE.obj and RACERVIS.obj need these; no case loads assets.
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall ComputeRacerViewAngles(struct Entity *pEntity, int *pAngles, struct TileView *pView);
void __fastcall DrawTrafficVehicleSprite(struct Entity *pEntity, struct TileView *pView);
void __fastcall EmitTrackSpriteQuad(struct TileView *pView, struct SpriteState *pSprite, int nScale, int nX, int nY, DWORD dwPosition, char bClip);
void __fastcall GetSinCosForAngle(DWORD dwAngle, int *pSin, int *pCos);
void __fastcall SelectRacerAnimFrame(struct Entity *pEntity, struct TileView *pView);
DWORD g_nResourceOpenError;
int LoadBikerSpriteData(void) { Fail("Unexpected biker load"); return 0; }
DWORD *FinalizeCourseTree(void) { Fail("Unexpected course tree"); return 0; }
DWORD *__fastcall LoadPreparedArchive(const char *s, BYTE b) { (void)s; (void)b; Fail("Unexpected archive"); return 0; }
DWORD *__fastcall LoadTaggedChunk(DWORD tag, int id, DWORD flags)
{
    (void)tag; (void)id; (void)flags; Fail("Unexpected chunk load"); return 0;
}
ObjList *g_pTrafficLightPool, *g_pTrafficLightSetPool, *g_pEntityList;
WORD g_wNextTrafficLightNumber;
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList) { Fail("Unexpected light pool"); return 0; }
void __fastcall DestroyObjectPool(ObjList *pPool) { Fail("Unexpected light pool"); }
void __fastcall SetTrafficSpacing(signed char bValue) { Fail("Unexpected light set"); }
BYTE *__fastcall AllocateEntity(ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, struct RoadTile *pOwner) { Fail("Unexpected light allocation"); return 0; }
void __fastcall SpawnTrafficVehicle(DWORD dwDirection, char bLane, int nLaneOffset, struct TrafficLight *pLight, struct RoadTile *pTile) { Fail("Unexpected light crossing"); }
int GetRandomInt(void) { Fail("Unexpected light crossing"); return 0; }
int g_nTrackScrollBase, g_nRenderFarClip;
DWORD g_aTrafficLightKindFlags[4];
BYTE *__fastcall CreateEntity(ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, struct RoadTile *pTile) { Fail("Unexpected hazard spawn"); return 0; }
char __fastcall IsAttackAnimPlaying(BYTE *pBike) { Fail("Unexpected hazard impact"); return 0; }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected hazard voice"); }
void __fastcall MoveRacerForward(struct Entity *pRacer, int nDistance, BYTE bIntegrate) { Fail("Unexpected hazard move"); }
void __fastcall SpawnCopRacer(BYTE *pTrack, DWORD dwAnnouncement) { Fail("Unexpected cop spawn"); }
void __fastcall UpdateHazardActor(BYTE *pActor) { Fail("Unexpected hazard update"); }
void __fastcall UpdatePassiveEntityMotion(struct Entity *pRacer) { Fail("Unexpected hazard physics"); }
int g_anCameraFrame[10];
signed char g_bTrafficSpeed;
DWORD g_dwNextHazardActorNum;
void __fastcall ScheduleEntityPoolReturn(struct Entity *pEntity) { Fail("Unexpected light retire"); }
void *__fastcall GetMafEntry(DWORD dwEntry, DWORD dwTable) { Fail("Unexpected scenery lookup"); return 0; }

DWORD __fastcall BuildSceneRenderList(struct RenderNode *pFirst)
{
    Check(g_flushes < 4, "Too many sprite flushes");
    Check((DWORD *)pFirst == g_work.pool[0][0] || (DWORD *)pFirst == g_work.pool[1][0], "Invalid render pool base");
    memcpy(g_submitted[g_flushes], pFirst, sizeof(g_work.pool[0]));
    ++g_flushes;
    if (g_switchPool) {
        int block = g_flushes & 1;
        GLOBAL(void *, g_pRenderPoolBase, 0x9e66c) = g_work.pool[block][0];
        GLOBAL(DWORD *, g_pRenderPoolTailSlot, 0x9e668) = g_work.pool[block][2];
    }
    return 0;
}

static void Reset(void)
{
    int i, block;
    memset(&g_work, 0xa5, sizeof(g_work));
    memset(g_result, 0, sizeof(g_result));
    memset(g_submitted, 0, sizeof(g_submitted));
    g_flushes = 0;
    for (block = 0; block < 2; ++block) for (i = 0; i < 3; ++i) {
        g_work.pool[block][i][1] = (DWORD)(g_work.pool[block][i] + 42);
        g_work.pool[block][i][26] = i == 2 ? 0 : (DWORD)(g_work.pool[block][i + 1] + 26);
    }
    for (i = 0; i < 4; ++i) {
        g_work.shapes[i][0] = 0x7f660120;
        g_work.shapes[i][2] = (DWORD)g_work.descriptors[i];
        g_work.shapes[i][3] = (DWORD)g_work.descriptors[i];
        g_work.shapes[i][12] = 0x20000 + i;
        g_work.shapes[i][15] = g_adwReciprocalTable[8 + i];
        g_work.shapes[i][16] = g_adwReciprocalTable[16 + i];
        g_work.descriptors[i][0] = 0;
    }
    GLOBAL(void *, g_pRenderPoolBase, 0x9e66c) = g_work.pool[0][0];
    GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][0];
    GLOBAL(DWORD *, g_pRenderPoolTailSlot, 0x9e668) = g_work.pool[0][2];
    GLOBAL(DWORD *, g_pDefaultRenderTemplate, 0xb7e74) = g_work.shapes[0];
    GLOBAL(DWORD *, g_pFlatColorTemplate, 0xb7e70) = g_work.shapes[1];
    GLOBAL(int, g_nViewWidth, 0x6667c) = 320;
    GLOBAL(int, g_nAutoScaleSpriteWidth, 0x75618) = 448;
    GLOBAL(int, g_nRenderCameraX, 0xbc7d8) = 0;
    GLOBAL(int, g_nRenderCameraY, 0xbc7dc) = 0;
    GLOBAL(void *, g_pTrafficLightPoleShape, 0x68ee8) = 0;
    for (i = 0; i < 3; ++i) ARRAY(void *, g_apTrafficLightLampShape, 0x68ef0)[i] = 0;
    g_work.context[0] = (int)g_work.nextContext;
    g_work.context[2] = (int)g_work.clip;
    g_work.context[3] = (int)g_work.tiles[0];
    g_work.nextContext[3] = (int)g_work.tiles[1];
    g_work.context[4] = 100;
    g_work.context[5] = -50;
    g_work.context[6] = 256;
    g_work.nextContext[4] = 350;
    g_work.nextContext[5] = 100;
    g_work.clip[4] = 240 * 65536;
    g_work.tiles[0][0x3c] = 0;
    g_work.tiles[1][0x3c] = 0;
    g_work.sprite[0] = (DWORD)g_work.shapes[0];
    g_work.sprite[2] = 4;
    g_work.sprite[3] = 16;
    g_work.sprite[4] = 0;
    g_work.sprite[5] = 0;
}

static void Compare(void)
{
    g_result[10] = g_flushes;
    g_result[11] = (DWORD)GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660);
    g_result[12] = (DWORD)GLOBAL(DWORD *, g_pRenderPoolTailSlot, 0x9e668);
    g_result[13] = (DWORD)GLOBAL(void *, g_pRenderPoolBase, 0x9e66c);
    if (!g_side) {
        memcpy(&g_saved, &g_work, sizeof(g_work));
        memcpy(g_savedResult, g_result, sizeof(g_result));
        memcpy(g_savedSubmitted, g_submitted, sizeof(g_submitted));
    } else {
        Equal(&g_saved, &g_work, sizeof(g_work), "Sprite fixture differs");
        Equal(g_savedResult, g_result, sizeof(g_result), "Sprite result or pool metadata differs");
        Equal(g_savedSubmitted, g_submitted, sizeof(g_submitted), "Submitted render nodes differ");
        if (g_result[8]) ++g_faults;
        ++g_case;
    }
}

static void TestTrig(void)
{
    int angle, alias;
    g_label = "sine/cosine";
    Equal(g_image + 0x75768, g_anQuarterSine, sizeof(int) * 1024, "Quarter-wave table differs");
    for (angle = -4096; angle < 8192; ++angle) for (alias = 0; alias < 2; ++alias) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = angle;
            Reset();
            FN(0x4f510, GetSinCosForAngle, TrigFn)(angle, g_work.out, g_work.out + (alias ? 0 : 1));
            Compare();
        }
    }
}

static DWORD TransformCall(int mode, int absent, int angle)
{
    DWORD fault = 0;
    int *p = absent ? 0 : (int *)g_work.shapes[0];
    __try {
        if (mode == 0) FN(0x4fd30, FillNodeRectFromSpan, SpanFn)(p, g_work.span);
        else if (mode == 1) FN(0x4fe30, ComputeNodeStepsByReciprocal, SpanFn)(p, g_work.span);
        else FN(0x50ad0, RotateNodeQuadByAngle, RotateFn)(p, g_work.span, g_work.anchor, angle);
    } __except (EXCEPTION_EXECUTE_HANDLER) { fault = GetExceptionCode(); }
    return fault;
}

static void TestTransforms(void)
{
    static const DWORD sizes[] = {0, 0x80000000, 0x80000001, 0x80000003, 0x80000008, 0x80000010, 0x8000001f, 3, 7, 511};
    static const int angles[] = {0, 0x10000, 0x123456, 0x400000, 0x800000, 0xffffff, -0x123456};
    int mode, w, h, flip, angle, absent;
    g_label = "span and rotation";
    for (mode = 0; mode < 3; ++mode) for (w = 0; w < COUNT(sizes); ++w) {
        for (h = 0; h < COUNT(sizes); ++h) for (flip = 0; flip < 4; ++flip) {
            for (angle = 0; angle < (mode == 2 ? COUNT(angles) : 1); ++angle) {
                for (absent = 0; absent < 2; ++absent) for (g_side = 0; g_side < 2; ++g_side) {
                    g_seed = mode * 1000 + w * 100 + h * 10 + flip;
                    Reset();
                    g_work.shapes[0][15] = sizes[w] & 0x80000000 ? sizes[w] : g_adwReciprocalTable[sizes[w]];
                    g_work.shapes[0][16] = sizes[h] & 0x80000000 ? sizes[h] : g_adwReciprocalTable[sizes[h]];
                    g_work.span[0] = -3 * 65536 + 0x1200;
                    g_work.span[1] = 7 * 65536 + 0x3400;
                    g_work.span[2] = g_work.span[0] + (flip & 1 ? -1 : 1) * (9 * 65536 + 0x5600);
                    g_work.span[3] = g_work.span[1] + (flip & 2 ? -1 : 1) * (11 * 65536 + 0x7800);
                    g_work.anchor[0] = 3 * 65536;
                    g_work.anchor[1] = -5 * 65536;
                    g_result[8] = TransformCall(mode, absent, angles[angle]);
                    Check(!g_result[8] || g_result[8] == EXCEPTION_INT_DIVIDE_BY_ZERO ||
                          g_result[8] == EXCEPTION_INT_OVERFLOW, "Unexpected transform exception");
                    Compare();
                }
            }
        }
    }
}

static void TestSlots(void)
{
    static const DWORD flags[] = {0, 0xffffffff, 0x7f660120, 0x01000001};
    int f, count, fallback, i;
    g_label = "pool reservation";
    for (f = 0; f < COUNT(flags); ++f) for (count = 1; count <= 8; ++count) {
        for (fallback = 0; fallback < 2; ++fallback) for (g_switchPool = 0; g_switchPool < 2; ++g_switchPool) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = count;
                Reset();
                g_work.shapes[0][0] = flags[f];
                for (i = 0; i < count; ++i) {
                    g_result[i] = (DWORD)FN(0x50470, ReserveRenderPoolSlot, SlotFn)(fallback ? 0 : g_work.shapes[0]);
                }
                Compare();
            }
        }
    }
    g_switchPool = 0;
}

static DWORD EmitCall(int scale, int x, int y, DWORD position, char clip)
{
    DWORD fault = 0;
    __try { FN(0x4ba40, EmitTrackSpriteQuad, EmitFn)(g_work.context, g_work.sprite, scale, x, y, position, clip); }
    __except (EXCEPTION_EXECUTE_HANDLER) { fault = GetExceptionCode(); }
    return fault;
}

static void TestEmission(void)
{
    static const int scales[] = {0, 64, 512, 1024, -512};
    static const int xs[] = {-10000, 0, 10000};
    static const DWORD flags[] = {0, 1, 0x10000, 0x20000, 0x30001};
    static const int widths[] = {8, 9};
    int mode, s, x, f, anchor, rotate, clip, w, i;
    g_label = "sprite emission";
    for (mode = 0; mode < 4; ++mode) for (s = 0; s < COUNT(scales); ++s) {
        for (x = 0; x < COUNT(xs); ++x) for (f = 0; f < COUNT(flags); ++f) {
            for (anchor = 0; anchor < 3; ++anchor) for (rotate = 0; rotate < 2; ++rotate) {
                for (clip = 0; clip < 2; ++clip) for (w = 0; w < COUNT(widths); ++w) {
                    for (g_side = 0; g_side < 2; ++g_side) {
                        g_seed = mode * 1000 + s * 100 + f * 10 + w;
                        Reset();
                        for (i = 128; i < 256; ++i) ARRAY(int, g_anPerspectiveScale, 0x6f098)[i] = 65536;
                        g_work.shapes[0][15] = g_adwReciprocalTable[widths[w]];
                        g_work.shapes[0][16] = g_adwReciprocalTable[w ? 17 : 16];
                        g_work.descriptors[0][0] = mode == 1 || mode == 2 ? SPRITE_DYNAMIC_FRAME : 0;
                        g_work.descriptors[0][3] = mode == 2 ? 1 : 0;
                        ((short *)g_work.descriptors[0])[2] = -3;
                        ((short *)g_work.descriptors[0])[3] = -7;
                        ((short *)g_work.descriptors[0])[4] = 10;
                        ((short *)g_work.descriptors[0])[5] = 12;
                        if (mode == 3) g_work.sprite[0] = 0;
                        g_work.sprite[2] = anchor == 0 ? 0 : anchor == 1 ? widths[w] : 3;
                        g_work.sprite[3] = anchor == 0 ? 0 : anchor == 1 ? (w ? 17 : 16) : 7;
                        g_work.sprite[4] = flags[f];
                        g_work.sprite[5] = rotate ? 0x123456 : 0;
                        g_work.clip[4] = clip ? -100 * 65536 : 240 * 65536;
                        g_work.tiles[0][0x3c] = g_work.tiles[1][0x3c] = anchor == 1 ? 3 : 0;
                        GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][2];
                        g_result[8] = EmitCall(scales[s], xs[x], 50, 0x100 + (f * 53 & 255), (char)clip);
                        Check(!g_result[8], "Unexpected sprite emission exception");
                        if (g_side) {
                            if (GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) != g_work.pool[0][2]) ++g_emitted;
                            else ++g_clipped;
                        }
                        Compare();
                    }
                }
            }
        }
    }
    Check(g_emitted && g_clipped, "Emission fixtures missed a clipping outcome");
}

static void TestLights(void)
{
    int phase, kind, mode, rotated, negative;
    AssetTableEntry *pAssets;
    g_label = "traffic light draw";
    for (phase = 0; phase < 3; ++phase) for (kind = 0; kind < 4; ++kind) {
        for (mode = 0; mode < 4; ++mode) for (rotated = 0; rotated < 2; ++rotated) {
            for (negative = 0; negative < 2; ++negative) for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                pAssets = ARRAY(AssetTableEntry, g_aCelAssetTable, 0x6dfb0);
                *pAssets[10].ppDest = mode == 0 ? 0 : g_work.shapes[0];
                *pAssets[11 + phase].ppDest = mode == 3 ? g_work.shapes[phase + 1] : 0;
                *(DWORD *)(g_work.light + 0xf8) = kind;
                *(BYTE **)(g_work.light + 0xec) = g_work.set;
                *(BYTE **)(g_work.set + 0xec) = mode == 1 ? 0 : g_work.firstLight;
                *(int *)(g_work.firstLight + 0xf0) = phase;
                *(int *)(g_work.light + 0xf0) = (phase + 1) % 3;
                *(int *)(g_work.light + 0x50) = negative ? -511 : 511;
                *(int *)(g_work.light + 0x48) = 0;
                *(int *)(g_work.light + 0x4c) = 3;
                *(DWORD *)(g_work.light + 0x44) = 23;
                *(int *)(g_work.light + 0xbc) = rotated ? 0x400000 : 0;
                GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][2];
                FN(0x1f220, DrawTrafficLight, LightFn)(g_work.light, g_work.context);
                Compare();
            }
        }
    }
}

typedef int (__fastcall *PitchFn)(int, int);
typedef void (__fastcall *ViewFn)(BYTE *, int *, int *);

static DWORD PitchCall(int x, int y)
{
    DWORD fault = 0;
    __try { g_result[0] = FN(0x4f5a0, ComputeVectorAngle, PitchFn)(x, y); }
    __except (EXCEPTION_EXECUTE_HANDLER) { fault = GetExceptionCode(); }
    return fault;
}

static void TestPitch(void)
{
    static const int edges[] = {INT_MIN, INT_MIN + 1, -0x40000000, -0x8000000, -257, -33, -1,
                               0, 1, 31, 32, 255, 256, 0x7ffffff, 0x8000000, 0x40000000, INT_MAX};
    int x, y;
    g_label = "octant pitch and signed product overflow";
    for (x = -64; x <= 64; ++x) for (y = -64; y <= 64; ++y) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        g_result[8] = PitchCall(x, y);
        Compare();
    }
    for (x = 0; x < COUNT(edges); ++x) for (y = 0; y < COUNT(edges); ++y) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        g_result[8] = PitchCall(edges[x], edges[y]);
        Compare();
    }
}

static void TestViewAngles(void)
{
    static const int positions[] = {INT_MIN, -65537, -257, -1, 0, 1, 255, 256, 65536, INT_MAX};
    static const int headings[] = {-0x1000000, -0x800000, -1, 0, 0x7effff, 0x7f0000, 0x800000, 0x800001, 0x1000000};
    static const int aliases[] = {-1, 0x68, 0x6c, 0xc8, 0xd0};
    int type, x, heading, alias;
    int *output;
    g_label = "view-angle wrapping and aliased output triples";
    for (type = 0; type < 3; ++type) for (x = 0; x < COUNT(positions); ++x) {
        for (heading = 0; heading < COUNT(headings); ++heading) for (alias = 0; alias < COUNT(aliases); ++alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                *(int *)(g_work.actor + 0xc4) = type == 0 ? 8 : type == 1 ? 16 : 4;
                *(DWORD *)(g_work.actor + 0x44) = 0xdeadbe00U | x;
                *(int *)(g_work.actor + 0x50) = positions[x];
                *(int *)(g_work.actor + 0x68) = headings[heading];
                *(int *)(g_work.actor + 0x6c) = headings[(heading + 3) % COUNT(headings)];
                g_work.context[7] = headings[(heading + 1) % COUNT(headings)];
                output = aliases[alias] < 0 ? g_work.angles : (int *)(g_work.actor + aliases[alias]);
                FN(0x13ae0, ComputeRacerViewAngles, ViewFn)(g_work.actor, output, g_work.context);
                Compare();
            }
        }
    }
}

static void SetupFrame(DWORD flags, int missing)
{
    int group, frame, i;
    DWORD *pGroup;
    DWORD *pFlags;
    BYTE *pFrame = (BYTE *)g_work.frame;
    memset(g_work.cans, 0, sizeof(g_work.cans));
    g_work.cans[1] = 0x1200;
    g_work.cans[2] = 2;
    g_work.cans[3] = 9;
    g_work.cans[0x1204 / 4] = 0x200;
    pGroup = g_work.cans + 4;
    pFlags = g_work.cans + 0x140c / 4;
    for (group = 0; group < 9; ++group) {
        pGroup[0] = group + 1;
        pGroup[1] = 16;
        pFlags[0] = 16;
        for (frame = 0; frame < 16; ++frame) {
            pGroup[4 + frame * 7] = (((group * 3 + frame) % 8 + 1) << 16);
            pFlags[frame + 1] = flags;
        }
        pGroup += 4 + 16 * 7;
        pFlags += 17;
    }
    for (i = 0; i < COUNT(g_work.angleFlags); ++i) g_work.angleFlags[i] = flags;
    g_work.angleFlags[0] = 16;
    g_work.celShape[2] = (DWORD)g_work.celHeader;
    g_work.celShape[3] = (DWORD)g_work.celTemplate;
    g_work.celHeader[4] = 8;
    for (i = 0; i < 8; ++i) {
        DWORD *pCel = g_work.celShape + 7 + i * 7;
        pCel[0] = missing == 3 ? 0 : (DWORD)g_work.shapes[i & 3];
        pCel[1] = 0x11223300 + i;
        pCel[2] = missing == 2 ? 0 : missing == 4 ? (DWORD)(g_work.actor + 0xac) : (DWORD)g_work.anchors[i];
        pCel[5] = 8 + (i & 3);
        pCel[6] = 16 + (i & 3);
        g_work.anchors[i][0] = i;
        g_work.anchors[i][1] = i * 2;
    }
    *(DWORD **)(g_work.actor + 0x8c) = g_work.cans;
    *(DWORD **)(g_work.actor + 0x90) = missing == 1 ? 0 : g_work.celShape;
    *(DWORD **)(g_work.actor + 0x98) = missing == 5 ? 0 : g_work.frame;
    g_work.frame[0] = 0;
    pFrame[4] = 0;
    pFrame[5] = 4;
    pFrame[6] = 4;
    pFrame[7] = 64;
    pFrame[8] = 255;
    pFrame[9] = 1;
    g_work.frame[4] = (DWORD)g_work.angleFlags;
    *(int *)(g_work.actor + 0xc4) = 16;
    *(int *)(g_work.actor + 0x68) = 0;
    *(int *)(g_work.actor + 0x6c) = 0;
    *(int *)(g_work.actor + 0x50) = 511;
    *(int *)(g_work.actor + 0x48) = -255;
    *(DWORD *)(g_work.actor + 0x44) = 128;
    g_work.context[7] = 0;
}

static void TestFrameSelection(void)
{
    static const int headings[] = {-0x1000000, -0x800001, -0x800000, -65537, -1, 0, 0x7effff, 0x7f0000, 0x800000, 0x1000000};
    static const BYTE ranges[] = {0, 1, 64, 249, 250, 255};
    static const BYTE counts[] = {0, 1, 2, 3, 4, 8, 0x80, 0xff};
    static const DWORD flags[] = {0, 8, 0x10, 0x800, 0x1000, 0x2000, 0x4000, 0x8000, 0xf810};
    int yaw, roll, range, count, flag, mode;
    BYTE *pFrame;
    g_label = "angular frame selection through real CANS and cel lookup";
    for (yaw = 0; yaw < COUNT(headings); ++yaw) for (range = 0; range < COUNT(ranges); ++range) {
        for (count = 0; count < COUNT(counts); ++count) for (mode = 0; mode < 6; ++mode) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                SetupFrame(flags[yaw % COUNT(flags)], mode);
                pFrame = (BYTE *)g_work.frame;
                pFrame[6] = counts[count];
                pFrame[8] = ranges[range];
                pFrame[9] = (BYTE)(mode & 1);
                *(int *)(g_work.actor + 0x68) = headings[yaw];
                FN(0x3af60, SelectRacerAnimFrame, LightFn)(g_work.actor, g_work.context);
                Compare();
            }
        }
    }
    for (roll = 0; roll < COUNT(headings); ++roll) for (count = 0; count < COUNT(counts); ++count) {
        for (flag = 0; flag < COUNT(flags); ++flag) for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            SetupFrame(flags[flag], 0);
            ((BYTE *)g_work.frame)[5] = counts[count];
            *(int *)(g_work.actor + 0x6c) = headings[roll];
            FN(0x3af60, SelectRacerAnimFrame, LightFn)(g_work.actor, g_work.context);
            Compare();
        }
    }
}

static void TestTrafficDrawing(void)
{
    int mode, negative, rotation, clip, flush;
    int emitted = 0, skipped = 0;
    g_label = "traffic draw callback through frame selection and quad emission";
    for (mode = 0; mode < 6; ++mode) for (negative = 0; negative < 3; ++negative) for (rotation = 0; rotation < 2; ++rotation) {
        for (clip = 0; clip < 2; ++clip) for (flush = 0; flush < 2; ++flush) for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            SetupFrame(rotation ? 0x8010 : 0, mode == 4 ? 0 : mode);
            g_work.context[4] = g_work.context[5] = 0;
            g_work.nextContext[4] = g_work.nextContext[5] = 0;
            *(int *)(g_work.actor + 0x50) = negative == 0 ? -511 : negative == 1 ? -1 : 511;
            *(int *)(g_work.actor + 0x6c) = rotation ? 0x400000 : 0;
            g_work.clip[4] = clip ? -100 * 65536 : 240 * 65536;
            if (flush) GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][2];
            FN(0x46830, DrawTrafficVehicleSprite, LightFn)(g_work.actor, g_work.context);
            if (g_side) {
                if (GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) != g_work.pool[0][flush ? 2 : 0]) ++emitted;
                else ++skipped;
            }
            Compare();
        }
    }
    Check(emitted && skipped, "Traffic callback missed a draw outcome");
}

static void TestHazardDrawing(void)
{
    static const int biases[] = {-65537, -511, -1, 0, 1, 511, 65537};
    int scenario, repeat, step, i, bank, missing;
    int emitted = 0, skipped = 0, initialized = 0;
    AnimChannel *channel;
    g_label = "hazard draw residency, initialization, vertical bias and cache loss";
    for (scenario = 0; scenario < 2048; ++scenario) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            SetupFrame(scenario & 1 ? 0x8010 : 0, (scenario / 2) % 6);
            g_work.context[4] = g_work.context[5] = 0;
            g_work.nextContext[4] = g_work.nextContext[5] = 0;
            g_work.cans[0x1404 / 4] = 0x300;
            g_work.cans[0x1704 / 4] = 0x100;
            for (i = 0; i < 9; ++i) g_work.cans[(0x180c + i * 16) / 4] = i ? 0x12345678 : 0x53746e64;
            g_work.cans[(0x180c + 9 * 16) / 4] = 0;
            g_work.bankRoots[0] = 3;
            g_work.bankRoots[1] = g_work.bankRoots[2] = g_work.bankRoots[3] = (DWORD)(g_work.bankTable + 1);
            g_work.bankTable[0] = 1;
            g_work.bankTable[1] = (DWORD)(g_work.bankLeaves + 1);
            g_work.bankLeaves[0] = 2;
            bank = scenario % 4;
            GLOBAL(int, g_nMafStreamCount, 0x755f8) = (scenario / 4) % 5;
            for (i = 0; i < 4; ++i) {
                ARRAY(void *, g_pMafStreamBank, 0x9e550)[i] = g_work.bankRoots;
                ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i] = (scenario / 17) % 3 == 1;
            }
            channel = (AnimChannel *)(g_work.actor + 0x70);
            memset(channel, 0, sizeof(*channel));
            memset(g_work.actor + 0x208, 0, 28);
            channel->bSeq = channel->bNextSeq = 0xff;
            g_work.actor[0x1e0] = (BYTE)((scenario / 8) & 1);
            *(DWORD *)(g_work.actor + 0x1dc) = bank << 6;
            *(int *)(g_work.actor + 0xc4) = 0x20;
            *(int *)(g_work.actor + 0x50) = biases[(scenario / 11) % COUNT(biases)];
            *(int *)(g_work.actor + 0x4c) = biases[(scenario / 13) % COUNT(biases)];
            g_work.clip[4] = scenario & 256 ? -100 * 65536 : 240 * 65536;
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = scenario & 512 ? 0xfffffff0 : 0;
            if (scenario & 1024) GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][2];
            for (step = 0; step < repeat; ++step) {
                missing = (scenario / 23 + step) % 4;
                g_work.bankLeaves[1] = missing & 1 ? 0 : (DWORD)g_work.celShape;
                g_work.bankLeaves[2] = missing & 2 ? 0 : (DWORD)g_work.cans;
                FN(0x40680, DrawHazardActor, LightFn)(g_work.actor, g_work.context);
            }
            for (i = 0; i < 4; ++i) g_result[i] = ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i];
            if (g_side) {
                if (GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) != g_work.pool[0][scenario & 1024 ? 2 : 0]) ++emitted;
                else ++skipped;
                if (g_work.actor[0x1e0] && channel->ppSequences) ++initialized;
            }
            Compare();
        }
    }
    Check(emitted && skipped && initialized, "Hazard draw fixtures missed a residency or emission outcome");
    printf("Hazard draw: %d emitted, %d skipped, %d initialized prefixes\n", emitted, skipped, initialized);
}

typedef DWORD (__fastcall *RemapFn)(BYTE *);
typedef void (__fastcall *RemapWriteFn)(BYTE *);

static void SetupRacerGlobals(int network, int cop, BYTE *pBike, BYTE *pRider)
{
    int i;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(network & 1);
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(network & 2);
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_work.bikes[0];
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = cop ? pBike : 0;
    GLOBAL(int, g_nMaxRacerCount, 0x642d4) = 16;
    for (i = 0; i < 32; ++i) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = 0;
    for (i = 0; i < 3; ++i) {
        *(BYTE **)(g_work.bikes[i] + 0x2fc) = g_work.riders[i];
        *(BYTE **)(g_work.riders[i] + 0x1c4) = g_work.bikes[i];
        *(BYTE **)(g_work.riders[i] + 0x1e0) = g_work.specs[i];
    }
    *(BYTE **)(pBike + 0x2fc) = pRider;
    *(BYTE **)(pRider + 0x1c4) = pBike;
    GLOBAL(DWORD *, g_pBikerSheetSentinel, 0x66688) = g_work.descriptors[0];
}

static void TestRacerRemaps(void)
{
    static const int counts[] = {-1, 0, 1, 2, 9, 16, 17};
    static const BYTE palette[] = {0, 1, 7, 15, 0xde, 0xff};
    static const BYTE ids[] = {0, 1, 7, 15, 0x7f, 0x80, 0xff};
    int scenario, kind, slot;
    BYTE *pEntity;
    g_label = "racer remaps: type, cop precedence, signed network slot and local palette exchange";
    for (scenario = 0; scenario < 8192; ++scenario) for (kind = 0; kind < 3; ++kind) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            SetupRacerGlobals(scenario & 3, (scenario / 4) & 1, g_work.bikes[1], g_work.riders[1]);
            GLOBAL(int, g_nMaxRacerCount, 0x642d4) = counts[(scenario / 8) % COUNT(counts)];
            g_work.specs[0][5] = palette[(scenario / 13) % COUNT(palette)];
            g_work.bikes[1][0x328] = ids[(scenario / 19) % COUNT(ids)];
            slot = (scenario / 23) % 18 - 1;
            if (slot >= 0 && slot < 16) {
                ARRAY(BYTE *, &g_apRacers, 0xc7f70)[slot] = g_work.bikes[1];
                ARRAY(BYTE *, &g_apRacers, 0xc7f70)[16 + slot] = g_work.riders[1];
            }
            *(int *)(g_work.bikes[1] + 0xc4) = kind == 2 ? 3 : 4;
            *(int *)(g_work.riders[1] + 0xc4) = kind == 2 ? 3 : 8;
            pEntity = kind == 0 ? g_work.bikes[1] : g_work.riders[1];
            *(DWORD **)(pEntity + 0xa8) = g_work.shapes[0];
            g_result[0] = FN(0x460c0, LookupRiderRemapSlot, RemapFn)(pEntity);
            g_result[1] = FN(0x46190, FindBikeRemapSlot, RemapFn)(pEntity);
            g_result[2] = FN(0x46380, ResolveRacerRemapIndex, RemapFn)(pEntity);
            FN(0x46350, ApplyRacerShadowRemap, RemapWriteFn)(pEntity);
            g_result[3] = g_work.shapes[0][14];
            FN(0x463c0, RefreshRacerSkinRemap, RemapWriteFn)(pEntity);
            g_result[4] = g_work.shapes[0][14];
            Compare();
        }
    }
}

static void TestRacerDrawing(void)
{
    static const int rotations[] = {-0x100000, -0xe0001, -0xe0000, -1, 0, 0xe0000, 0xe0001, 0x100000};
    static const int offsets[] = {-65537, -511, -1, 0, 1, 511, 65537};
    int input, scenario, rider, missing, i, bank, faulted = 0, emitted = 0, shadowOnly = 0;
    BYTE *pBike, *pRider;
    BYTE abWeaponSeen[256] = {0};
    g_label = "bike/rider passes through real frame selection, remapping, signed weapon selection and emission";
    for (input = 0; input < 16384; ++input) for (rider = 0; rider < 2; ++rider) {
        scenario = input < 8192 ? input : (input - 8192) / 256;
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = input;
            Reset();
            SetupFrame(scenario & 1 ? 0x8010 : 0, 0);
            pBike = rider ? g_work.bikes[1] : g_work.actor;
            pRider = rider ? g_work.actor : g_work.riders[1];
            SetupRacerGlobals((scenario / 2) & 3, (scenario / 8) & 1, pBike, pRider);
            ARRAY(BYTE *, &g_apRacers, 0xc7f70)[1] = pBike;
            ARRAY(BYTE *, &g_apRacers, 0xc7f70)[17] = pRider;
            g_work.specs[0][5] = (BYTE)((scenario / 11) % 16);
            pBike[0x328] = (BYTE)((scenario / 13) % 16);
            *(int *)(pBike + 0xc4) = 4;
            *(int *)(pRider + 0xc4) = 8;
            missing = (scenario / 17) % 6;
            for (bank = 0; bank < 2; ++bank) {
                memcpy(g_work.shadowCels[bank], g_work.celShape, sizeof(g_work.celShape));
                for (i = 0; i < 8; ++i)
                    g_work.shadowCels[bank][7 + i * 7] = missing == 1 ? 0 : (DWORD)g_work.shapes[bank];
                ARRAY(DWORD, g_adwRacerShadowChunks, 0xb94e0)[bank * 2 + 1] = missing == 2 ? 0 : (DWORD)g_work.shadowCels[bank];
            }
            if (missing == 3) *(DWORD *)(g_work.actor + 0x90) = 0;
            if (missing == 4) *(DWORD *)(g_work.actor + 0x98) = 0;
            if (missing == 5) for (i = 0; i < 8; ++i) g_work.celShape[7 + i * 7] = 0;
            *(DWORD *)(g_work.actor + 0xac) = scenario & 32 ? (DWORD)g_work.descriptors[1] : 0;
            *(int *)(g_work.actor + 0x68) = rotations[(scenario / 29) % COUNT(rotations)];
            *(int *)(g_work.actor + 0x6c) = rotations[(scenario / 31) % COUNT(rotations)];
            *(int *)(g_work.actor + 0x50) = offsets[(scenario / 37) % COUNT(offsets)];
            *(int *)(g_work.actor + 0x48) = offsets[(scenario / 41) % COUNT(offsets)];
            *(int *)(g_work.actor + 0x4c) = (scenario % 9) - 4;
            *(DWORD *)(g_work.actor + 0x44) = 0x1200 + (scenario & 255);
            *(BYTE **)(pRider + 0x54) = g_work.mounts;
            if (rider) {
                *(DWORD *)(pBike + 0x98) = input < 8192 && (scenario & 64) ? 1 : 0;
                pBike[0x9d] = input < 8192 ? (BYTE)((scenario / 43) % 7 - 1) : (BYTE)input;
                pBike[0x9c] = (BYTE)((scenario / 47) % 3);
                g_work.mounts[0x40] = 0;
                g_work.mounts[0x50] = 1;
            }
            memcpy(g_work.weaponCels, g_work.celShape, sizeof(g_work.celShape));
            for (i = 0; i < 8; ++i) {
                g_work.weaponCels[7 + i * 7] = scenario & 128 ? 0 : (DWORD)g_work.shapes[3];
                g_work.weaponCels[9 + i * 7] = scenario & 256 ? 0 : (DWORD)g_work.anchors[i];
            }
            g_work.weaponBanks[34] = scenario & 512 ? 0 : (DWORD)g_work.weaponCels;
            g_work.weaponBanks[35] = scenario & 1024 ? 0 : (DWORD)g_work.weaponCels;
            g_work.context[63] = (int)g_work.weaponBanks;
            g_work.context[4] = g_work.context[5] = 0;
            g_work.nextContext[4] = g_work.nextContext[5] = 0;
            g_work.clip[4] = scenario & 2048 ? -100 * 65536 : 240 * 65536;
            g_switchPool = scenario & 4096;
            if (scenario & 4096) GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][2];
            __try {
                if (rider) FN(0x463e0, DrawRiderSpriteAndHazardEffect, LightFn)(pRider, g_work.context);
                else FN(0x46250, DrawBikeSpritePasses, LightFn)(pBike, g_work.context);
            } __except (EXCEPTION_EXECUTE_HANDLER) { g_result[8] = GetExceptionCode(); }
            Check(!g_result[8] || (rider && (missing == 1 || missing == 2 || missing == 4) &&
                  g_result[8] == EXCEPTION_ACCESS_VIOLATION), "Unexpected racer draw fault");
            if (g_side) {
                if (g_result[8]) ++faulted;
                if (g_flushes || GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) != g_work.pool[0][0]) ++emitted;
                if (*(DWORD *)(g_work.actor + 0x90) != (DWORD)g_work.celShape) ++shadowOnly;
                if (rider && input >= 8192 && !g_result[8] && *(DWORD *)(pRider + 0xa8) &&
                    !*(DWORD *)(pBike + 0x98)) abWeaponSeen[pBike[0x9d]] = 1;
            }
            Compare();
        }
    }
    for (i = 0; i < COUNT(abWeaponSeen); ++i) {
        g_seed = i;
        Check(abWeaponSeen[i], "Racer draw fixtures missed a weapon-byte encoding");
    }
    Check(faulted && emitted && shadowOnly, "Racer draw fixtures missed a branch");
    printf("Racer draw: %d emitted/flush prefixes, %d matched missing-shadow faults, %d unrestored/missing-body chunks\n",
           emitted, faulted, shadowOnly);
}

static void TestRenderNodeEmitters(void)
{
    static const int values[] = {INT_MIN, INT_MAX, -1048577, -65536, -17, -1, 0, 1, 17, 65536, 1048577};
    typedef DWORD *(__fastcall *PushFn)(DWORD *);
    typedef DWORD *(__fastcall *PushQuadFn)(DWORD *, int *);
    typedef DWORD *(__fastcall *NodeQuadFn)(DWORD *, int *);
    typedef DWORD *(__fastcall *FlatFn)(int *, BYTE);
    int kind, n, i;
    int *corners, *node;
    DWORD *source;

    g_label = "render-node emitters, exponent masking, overlap and flush replacement";
    for (kind = 0; kind < 8; ++kind) for (n = 0; n < 4096; ++n) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = n; Reset(); g_switchPool = !!(n & 2);
            GLOBAL(DWORD *, g_pRenderPoolFirstEmptySlot, 0x9e660) = g_work.pool[0][0] + (n & 1 ? 126 : 84);
            node = (int *)g_work.shapes[2];
            node[15] = n; node[16] = n / 7;
            corners = n & 4 ? node + (n & 8 ? 17 : 4) : g_work.clip;
            for (i = 0; i < 8; ++i) corners[i] = values[(n / (i + 1)) % COUNT(values)];
            source = n & 16 ? 0 : g_work.shapes[2];
            if (kind < 4 && (n & 32)) source = g_work.pool[0][2];
            switch (kind) {
            case 0: FN(0x504f0, PushRenderNode, PushFn)(source); break;
            case 1: g_result[0] = (DWORD)FN(0x50580, AppendMappedQuadNode, NodeQuadFn)(source, corners); break;
            case 2: g_result[0] = (DWORD)FN(0x50720, PushHorizontalQuadNode, NodeQuadFn)(source, corners); break;
            case 3: FN(0x50870, PushAxisAlignedNode, PushQuadFn)(source, corners); break;
            case 4: g_result[0] = (DWORD)FN(0x4fcd0, EmitFlatColorRect, FlatFn)(corners, (BYTE)n); break;
            case 5: g_result[0] = (DWORD)FN(0x4fd00, EmitFlatColorQuad, FlatFn)(corners, (BYTE)n); break;
            case 6: FN(0x50140, MapNodeToHorizontalQuad, SpanFn)(n & 16 ? 0 : node, corners); break;
            case 7: FN(0x4fe00, SetQuadHorizontalExtent, SpanFn)(n & 16 ? 0 : node, corners); break;
            }
            Compare();
        }
    }
}

static void TestResourceNodes(void)
{
    typedef DWORD *(__fastcall *ResourceFn)(DWORD *, int, int);
    typedef DWORD *(__fastcall *CellFn)(DWORD *);
    typedef char (__fastcall *VisibleFn)(DWORD *);
    BYTE *header, *dimensions;
    DWORD *resource;
    int kind, n, i, j, width, height;

    g_label = "resource preparation, signed LOD selection and visibility";
    Equal(g_image + 0x76af8, g_abFloorLog2, sizeof(g_abFloorLog2), "Resource log table differs");
    for (kind = 0; kind < 5; ++kind) for (n = 0; n < 2048; ++n) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = n; Reset();
            resource = g_work.resource; header = (BYTE *)resource; dimensions = header + 96;
            resource[0] = n & 8 ? RESOURCE_MAGIC : 0;
            resource[2] = (DWORD)g_work.shapes[2]; resource[3] = 0x13579bdf;
            header[0x14] = (BYTE)(n & 0x63);
            header[0x15] = 8; header[0x16] = 24;
            header[0x18] = (BYTE)(n % 4); header[0x19] = (BYTE)((n / 4) % 4);
            header[0x1a] = 2; header[0x1b] = 3;
            for (i = 0; i < 8; ++i) {
                resource[8 + i] = (DWORD)g_work.cells[i];
                for (j = 0; j < 8; ++j) g_work.cells[i][j] = (DWORD)g_work.descriptors[(i + j) % 4];
                dimensions[i * 2] = (BYTE)(n & RESOURCE_LOG_DIMENSIONS ? i + 1 : (i + 1) * 16);
                dimensions[i * 2 + 1] = (BYTE)(n & RESOURCE_LOG_DIMENSIONS ? i + 1 : (i + 1) * 8);
            }
            g_work.visibility = (BYTE)n;
            g_work.shapes[2][14] = (DWORD)&g_work.visibility;
            width = ((n % 1024) << 16) + n; height = (((n * 3) % 1024) << 16) + n;
            if (!(n & RESOURCE_LOG_DIMENSIONS) && (n & 1024)) width = -width;
            if (n & 16) resource = 0;
            switch (kind) {
            case 0: g_result[0] = (DWORD)FN(0x4a870, PrepareResourceNode, ResourceFn)(resource, width, height); break;
            case 1: g_result[0] = (DWORD)FN(0x4a8c0, SelectSpriteMipLevel, ResourceFn)(resource, width, height); break;
            case 2: g_result[0] = (DWORD)FN(0x4a9b0, BindFirstSpriteCell, CellFn)(resource); break;
            case 3: g_result[0] = (DWORD)FN(0x4aa10, SelectSpriteGridCell, ResourceFn)(resource, width, height); break;
            case 4: g_result[0] = (BYTE)FN(0x50ab0, IsFirstPixelZero, VisibleFn)(resource); break;
            }
            Compare();
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: SPRITEPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Check(*(int *)(g_image + 0x75618) == g_nAutoScaleSpriteWidth &&
          *(int *)(g_image + 0xbc7d8) == g_nRenderCameraX && *(int *)(g_image + 0xbc7dc) == g_nRenderCameraY,
          "Sprite image constants differ");
    Equal(g_image + 0x6f098, g_anPerspectiveScale, sizeof(g_anPerspectiveScale), "Perspective table differs");
    BuildReciprocalDivideTable();
    memcpy(g_image + 0xb6e70, g_adwReciprocalTable, sizeof(g_adwReciprocalTable));
    Redirect(0x0ff40, BuildSceneRenderList);
    TestTrig();
    TestTransforms();
    TestSlots();
    TestEmission();
    TestLights();
    TestPitch();
    TestViewAngles();
    TestFrameSelection();
    TestTrafficDrawing();
    TestHazardDrawing();
    TestRacerRemaps();
    TestRacerDrawing();
    TestRenderNodeEmitters();
    TestResourceNodes();
    printf("Sprite pipeline: %d paired retail/C cases passed (%d matching arithmetic faults; %d emitted, %d clipped)\n",
           g_case, g_faults, g_emitted, g_clipped);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
void __fastcall PoolFree(void *pAllocation) { Fail("Unexpected cel release"); }
void __fastcall SetRenderDimensions(DWORD dwX, DWORD dwY, DWORD dwWidth, DWORD dwHeight) { Fail("Unexpected viewport change"); }
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord) { Fail("Unexpected MAF allocation"); return 0; }
void __fastcall FreePooledBuffer(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall FixupPackedImagePointers(DWORD *pData) { Fail("Unexpected MAF image fixup"); }
void __fastcall MaskTo16Bit(DWORD *pRecord) { Fail("Unexpected MAF image fixup"); }
DWORD *__fastcall GetFamilyChunkHeader(int nFamily) { Fail("Unexpected MAF family header"); return 0; }
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension) { Fail("Unexpected MAF archive load"); return 0; }
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode, char bPreferVxd, DWORD *pdwCount) { Fail("Unexpected MAF archive load"); return 0; }
int __fastcall ReleaseGameResources(int nCode) { Fail("Unexpected MAF archive load"); return 0; }
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nFamily, DWORD **ppBuffer) { Fail("Unexpected MAF chunk load"); return 0; }
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pParent) { Fail("Unexpected MAF chunk parse"); return 0; }
int __fastcall SeekResource(DWORD dwTag, int nId) { Fail("Unexpected MAF seek"); return 0; }
char g_szDataPath[1], g_szRscExtension[1], g_szFamiliesFileName[1];
