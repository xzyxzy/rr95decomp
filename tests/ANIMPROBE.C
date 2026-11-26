#include "RETAIL.H"
#include "../src/TRAFFICART.H"
#include "../src/HAZARDANIM.H"
#include <limits.h>

int g_nMafStreamCount;
void *g_pMafStreamBank[4];
DWORD g_adwMafBankLock[4];
BYTE *g_pPlayerRacer, *g_pCopRacer, *g_apRacers[32];
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
int g_nMaxRacerCount;
DWORD *g_pBikerSheetSentinel;

extern DWORD g_adwRacerAnimChunks[2][2], g_adwRacerShadowChunks[2][2];
extern AnimFrame *g_apRiderAnimSequences[52], *g_apCopAnimSequences[52];
extern char g_szCarsPath[], g_szCarsHiPath[], g_szCarExtension[];
void LoadRacerAnimations(void);

DWORD g_adwReciprocalTable[1024], g_dwFrameCounter;
BYTE g_bHiResCars, g_bPreferVxdAllocation;
char g_abRaceSelection[2] = {0, 0};
#include "../src/RACESELECT.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall InitializeHazardActorAnims(struct HazardActor *pActor);
char *g_CourseDataNames[6] = { "one", "two", "three", "four", "five", "six" };

static BYTE *g_image;
static DWORD g_cans[0x1000], g_shapes[4][0x100], g_template[0x40], g_header[8];
static AnimChunkPair g_chunkPair;
static DWORD g_flags[32];
static int g_side, g_cases, g_seed, g_version, g_groups, g_perm, g_run;
static int g_limit, g_pathFail, g_archiveFail, g_missingCans, g_preloaded, g_tagMode;
static int g_calls, g_buildCalls, g_cansCalls, g_events;
static const int g_perms[6][3] = { {0,2,4}, {0,4,2}, {2,0,4}, {2,4,0}, {4,0,2}, {4,2,0} };
static BYTE g_output[2][256];
static DWORD g_results[2];
typedef struct Event { DWORD kind, a, b, c, d; } Event;
static Event g_trace[2][512];
static int g_counts[2];

#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
#define GLOBAL(type, symbol, rva) (*(type *)(g_side ? (BYTE *)&symbol : g_image + (rva)))
typedef char (__fastcall *VariantFn)(AnimChunkPair *, const int *, AnimFrame *);
typedef char (__fastcall *TableFn)(AnimChunkPair *, const int *, AnimFrame *, int);
typedef struct AnimGroup *(__fastcall *GroupFn)(AnimChunkPair *, int);
typedef struct AnimEntry *(__fastcall *EntryFn)(AnimChunkPair *, int);
typedef DWORD *(__fastcall *FlagsFn)(AnimChunkPair *, int);
typedef DWORD (__fastcall *ValueFn)(AnimChunkPair *, int, int);
typedef int (__fastcall *FindFn)(AnimChunkPair *, int, int);
typedef struct AnimCel *(__fastcall *DataFn)(AnimChunkPair *, int, int);
typedef struct ShapeFrame *(__fastcall *ShapeFn)(struct AnimShape *, int);
typedef struct ShapeFrame *(__fastcall *CelFn)(AnimChunkPair *, int, int, DWORD *);

static void Redirect(BYTE *p, void *pTarget)
{
    DWORD old;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot redirect animation test boundary");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pTarget - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}
static DWORD Next(DWORD *pState)
{
    *pState = *pState * 1664525 + 1013904223;
    return *pState;
}
static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Animation case=%d seed=%d version=%d groups=%d perm=%d run=%d side=%d\n",
                g_cases, g_seed, g_version, g_groups, g_perm, g_run, g_side);
        Fail(message);
    }
}
static void BuildCans(void)
{
    BYTE *p = (BYTE *)g_cans;
    int *pGroup;
    DWORD *pFlags;
    DWORD state = g_seed + 1;
    int i, j, nFrames;

    memset(g_cans, 0, sizeof(g_cans));
    g_cans[1] = 0x1000;
    g_cans[2] = g_version;
    g_cans[g_version == 1 ? 11 : 3] = g_groups;
    *(DWORD *)(p + 0x1004) = 0x400;
    *(DWORD *)(p + 0x1404) = 0x400;
    *(DWORD *)(p + 0x1804) = 0x400;
    pFlags = (DWORD *)(p + (g_version == 1 ? 0x100c : 0x140c));
    pGroup = (int *)(p + (g_version == 1 ? 0x30 : 0x10));
    for (i = 0; i < g_groups; i++) {
        nFrames = (i + g_seed) % 3 + 1;
        pGroup[0] = i + 1;
        pGroup[1] = nFrames;
        pGroup[2] = (g_seed & 1 ? -1 : 1) * (20 * (i + 1) + g_seed % 20);
        pFlags[0] = nFrames;
        g_flags[i] = (Next(&state) & ~6UL) | g_perms[g_perm][(i / g_run) % 3];
        for (j = 0; j < nFrames; j++) {
            pFlags[j + 1] = g_flags[i] ^ (j << 16);
            pGroup[4 + j * 7] = ((i % 8 + 1) << 16) | (j & 0xffff);
        }
        pGroup += 4 + nFrames * 7;
        pFlags += nFrames + 1;
        *(DWORD *)(p + 0x1c0c + i * 16) = 0x52696465;
    }
    *(DWORD *)(p + 0x1c0c + g_groups * 16) = 0;
    g_chunkPair.pCans = g_cans;
    g_chunkPair.pAnim = g_shapes[0];
}
static void SetupShape(void)
{
    int i;
    memset(g_shapes, 0, sizeof(g_shapes));
    memset(g_template, 0xa5, sizeof(g_template));
    memset(g_header, 0, sizeof(g_header));
    g_header[4] = 4;
    for (i = 0; i < 4; i++) {
        g_shapes[i][2] = (DWORD)g_header;
        g_shapes[i][3] = (DWORD)g_template;
    }
    for (i = 0; i < 8; i++) {
        g_shapes[0][7 + i * 7 + 1] = 0xabcdef00 + i;
        g_shapes[0][7 + i * 7 + 5] = (g_seed * 31 + i * 17) & 1023;
        g_shapes[0][7 + i * 7 + 6] = (g_seed * 43 + i * 19) & 1023;
    }
}
static void TestLookups(void)
{
    int i, nFrame, nCount, missing;
    int ids[6];
    BYTE templateCopy[sizeof(g_template)];
    DWORD result[2], flags[2];
    DWORD state = 1;

    for (i = 0; i < 1024; i++) {
        g_adwReciprocalTable[i] = Next(&state);
        ((DWORD *)(g_image + 0xb6e70))[i] = g_adwReciprocalTable[i];
    }
    for (g_version = 1; g_version <= 4; g_version++) {
        for (g_seed = 0; g_seed < 32; g_seed++) {
            g_perm = g_seed % 6;
            g_run = g_seed % 3 + 1;
            g_groups = g_seed % 9 + 1;
            BuildCans(); SetupShape();
            for (i = 0; i < g_groups; i++) {
                for (g_side = 0; g_side < 2; g_side++) {
                    result[g_side] = (DWORD)FN(0xb5a0, FindAnimGroupByIndex, GroupFn)(&g_chunkPair, i);
                }
                Check(result[0] == result[1], "Animation group walk differs");
                nCount = ((int *)result[0])[1];
                for (g_side = 0; g_side < 2; g_side++) {
                    result[g_side] = (DWORD)FN(0xb5f0, FindAnimFlagListByIndex, FlagsFn)(&g_chunkPair, i);
                }
                Check(result[0] == result[1], "Animation flag-list walk differs");
                for (nFrame = 0; nFrame < nCount; nFrame++) {
                    for (g_side = 0; g_side < 2; g_side++) {
                        result[g_side] = FN(0xb620, GetAnimFrameFlags, ValueFn)(&g_chunkPair, i, nFrame);
                    }
                    Check(result[0] == result[1], "Animation frame flags differ");
                    for (g_side = 0; g_side < 2; g_side++) {
                        result[g_side] = (DWORD)FN(0xb730, GetAnimFrameRecord, DataFn)(&g_chunkPair, i, nFrame);
                    }
                    Check(result[0] == result[1], "Animation frame record differs");
                    for (g_side = 0; g_side < 2; g_side++) {
                        SetupShape();
                        result[g_side] = (DWORD)FN(0xb6f0, ResolveAnimFrameCel, CelFn)(&g_chunkPair, i, nFrame, &flags[g_side]);
                        if (!g_side) memcpy(templateCopy, g_template, sizeof(g_template));
                    }
                    Check(result[0] == result[1] && flags[0] == flags[1] && !memcmp(templateCopy, g_template, sizeof(g_template)), "Cel selection result or state differs");
                    g_cases += 3;
                }
                for (g_side = 0; g_side < 2; g_side++) {
                    result[g_side] = (DWORD)FN(0xb630, GetAnimEntryTableBase, EntryFn)(&g_chunkPair, i);
                }
                Check(result[0] == result[1], "Animation directory base differs");
                g_cases += 3;
            }
            for (i = 0; i <= g_groups; i++) {
                for (missing = 0; missing < 2; missing++) {
                    for (g_side = 0; g_side < 2; g_side++) {
                        result[g_side] = FN(0xb650, FindAnimEntryById, FindFn)(&g_chunkPair, missing ? 0x43415253 : 0x52696465, i);
                    }
                    Check(result[0] == result[1], "Animation id search differs");
                    g_cases++;
                }
            }
            for (i = 0; i < 9; i++) {
                for (g_side = 0; g_side < 2; g_side++) {
                    SetupShape();
                    result[g_side] = (DWORD)FN(0xb750, SelectShapeFrameRecord, ShapeFn)(i == 8 ? 0 : (struct AnimShape *)g_shapes[0], i & 7);
                    if (!g_side) memcpy(templateCopy, g_template, sizeof(g_template));
                }
                Check(result[0] == result[1] && !memcmp(templateCopy, g_template, sizeof(g_template)), "Direct shape selection differs");
                g_cases++;
            }
        }
    }
}
static void TestVariants(void)
{
    int nVariants, sign, missing, nCount;
    int ids[6];

    for (g_version = 1; g_version <= 4; g_version++) {
        for (g_perm = 0; g_perm < 6; g_perm++) {
            for (g_run = 1; g_run <= 3; g_run++) {
                for (nVariants = 1; nVariants <= 3; nVariants++) {
                    g_groups = nVariants * g_run;
                    for (g_seed = 0; g_seed < 32; g_seed++) {
                        BuildCans();
                        for (sign = 0; sign < 2; sign++) {
                            ids[0] = sign ? -0x52696465 : 0x52696465;
                            ids[1] = g_seed * 173;
                            for (g_side = 0; g_side < 2; g_side++) {
                                memset(g_output[g_side], 0xa5, sizeof(g_output[0]));
                                g_results[g_side] = (BYTE)FN(0xb200, ResolveAnimVariantSet, VariantFn)(&g_chunkPair, ids, (AnimFrame *)g_output[g_side]);
                            }
                            Check(g_results[0] == g_results[1] && !memcmp(g_output[0], g_output[1], sizeof(g_output[0])), "Animation variant resolution differs");
                            g_cases++;
                        }
                    }
                }
            }
        }
    }
    for (missing = 0; missing < 4; missing++) {
        for (nCount = 0; nCount <= 3; nCount++) {
            g_version = 3; g_seed = 17; g_groups = 3; g_perm = 2; g_run = 1;
            BuildCans();
            for (sign = 0; sign < 3; sign++) {
                ids[sign * 2] = sign == missing ? 0x12345678 : 0x52696465;
                ids[sign * 2 + 1] = sign * 257;
            }
            for (g_side = 0; g_side < 2; g_side++) {
                memset(g_output[g_side], 0xa5, sizeof(g_output[0]));
                g_results[g_side] = (BYTE)FN(0xb6a0, BuildAnimTableFromIdList, TableFn)(&g_chunkPair, ids, (AnimFrame *)g_output[g_side], nCount);
            }
            Check(g_results[0] == g_results[1] && !memcmp(g_output[0], g_output[1], sizeof(g_output[0])), "Animation table early exit differs");
            g_cases++;
        }
    }
}

static DWORD Token(const void *p)
{
    DWORD a = (DWORD)p;
    int i;
    if (!p) return 0;
    if (a - (DWORD)g_cans < sizeof(g_cans)) return 0x10000000 + a - (DWORD)g_cans;
    if (a - (DWORD)g_shapes < sizeof(g_shapes)) return 0x20000000 + a - (DWORD)g_shapes;
    if (!g_side && a - (DWORD)g_image < 0xd0000) return a - (DWORD)g_image;
    if (a - (DWORD)g_adwRacerAnimChunks < sizeof(g_adwRacerAnimChunks)) return 0xb9220 + a - (DWORD)g_adwRacerAnimChunks;
    if (a - (DWORD)g_TrafficAnimRequestCar2 < sizeof(g_TrafficAnimRequestCar2)) return 0x74db0 + a - (DWORD)g_TrafficAnimRequestCar2;
    if (a - (DWORD)g_aTrafficAnimFrames < sizeof(g_aTrafficAnimFrames)) return 0xb8a40 + a - (DWORD)g_aTrafficAnimFrames;
    if (a - (DWORD)g_adwTrafficTypeFlags < sizeof(g_adwTrafficTypeFlags)) return 0xb8fe0 + a - (DWORD)g_adwTrafficTypeFlags;
    for (i = 0; i < 52; i++) {
        if (p == g_apRiderAnimSequences[i]) return ((DWORD *)(g_image + 0x74bd8))[i] - (DWORD)g_image;
        if (p == g_apCopAnimSequences[i]) return ((DWORD *)(g_image + 0x74ca8))[i] - (DWORD)g_image;
    }
    return a;
}
static Event *Trace(DWORD kind, DWORD a, DWORD b, DWORD c, DWORD d)
{
    Event *e;
    Check(g_events < 512, "Animation trace overflow");
    e = &g_trace[g_side][g_events++];
    e->kind = kind; e->a = a; e->b = b; e->c = c; e->d = d;
    return e;
}
DWORD *__fastcall LoadTaggedChunk(DWORD tag, int id, int flags)
{
    DWORD *p;
    if (tag == ANIM_TAG_CANS) {
        p = g_missingCans & (1 << g_cansCalls++) ? 0 : g_cans;
    } else {
        p = id > g_limit ? 0 : g_shapes[(id - 1) & 3];
        if (p) p[0] = g_tagMode == 0 ? ANIM_TAG_RRAN : g_tagMode == 1 ? ANIM_TAG_OFSS : 0x12345678;
    }
    Trace(1, tag, id, flags, Token(p));
    return p;
}
void __fastcall EmitTrackSpriteQuad(int *pView, DWORD *pSprite, int nScale, int nX, int nY, DWORD dwPosition, char bClip)
{
    Fail("Unexpected racer sprite emission");
}
void __fastcall SelectRacerAnimFrame(BYTE *pEntity, int *pView) { Fail("Unexpected racer frame selection"); }
// MAF.obj holds the real two; the probe sends both sides to these.
void __fastcall FixupDataPointers(DWORD *);
void __fastcall FixupRelativePointers(DWORD *);
static void RedirectOwn(void *pFunction, void *pTarget)
{
    DWORD old;
    BYTE *p = (BYTE *)pFunction;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot redirect a merged unit's function");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pTarget - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}
static void __fastcall ProbeFixupDataPointers(DWORD *p) { Trace(2, Token(p), p[0], 0, 0); }
static void __fastcall ProbeFixupRelativePointers(DWORD *p) { Trace(3, Token(p), p[0], 0, 0); }
const char *__fastcall BuildAssetPath(const char *dir, const char *name, const char *ext)
{
    int kind = strstr(dir, "Hi") ? 1 : 0;
    int result = !(g_pathFail & (1 << kind));
    Trace(4, kind, !strcmp(name, g_CourseDataNames[GLOBAL(BYTE, g_bCurrentCourseIndex, 0x67a6d)]), !strcmp(ext, ".CAR"), result);
    return result ? "fixture.CAR" : 0;
}
DWORD *__fastcall LoadPreparedArchive(const char *path, BYTE prefer)
{
    Trace(5, !strcmp(path, "fixture.CAR"), prefer, g_archiveFail, 0);
    return g_archiveFail ? 0 : g_cans;
}
DWORD __fastcall FreeAssetCache(void *p) { Trace(8, Token(p), 0, 0, 0); return 0; }
void __fastcall DestroyObjectPool(void *p) { Trace(9, Token(p), 0, 0, 0); }
void *__fastcall CreateObjectPool(int nNodeSize, int nCount, void *pList) { Fail("Unexpected hazard pool"); return 0; }
BYTE *__fastcall CreateEntity(void *pPool, BYTE *pTemplate, int nLane, int nOffset, BYTE *pTile) { Fail("Unexpected hazard spawn"); return 0; }
char __fastcall IsAttackAnimPlaying(BYTE *pBike) { Fail("Unexpected hazard impact"); return 0; }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected hazard voice"); }
void __fastcall MoveRacerForward(BYTE *pRacer, int nDistance, BYTE bIntegrate) { Fail("Unexpected hazard move"); }
void __fastcall SpawnCopRacer(BYTE *pTrack, DWORD dwAnnouncement) { Fail("Unexpected cop spawn"); }
void __fastcall UpdateHazardActor(BYTE *pActor) { Fail("Unexpected hazard update"); }
void __fastcall UpdatePassiveEntityMotion(BYTE *pRacer) { Fail("Unexpected hazard physics"); }
int GetRandomInt(void) { Fail("Unexpected hazard draw"); return 0; }
int g_anCameraFrame[10];
signed char g_bTrafficSpeed;
DWORD g_dwNextHazardActorNum;
static char __fastcall BuildTable(DWORD *pChunks, const int *pIds, AnimFrame *pOutput, int count)
{
    int i;
    int ok = (g_buildCalls++ + g_seed) % 5 != 0;
    DWORD hash = 2166136261UL;
    for (i = 0; i < count * 2; i++) hash = (hash ^ pIds[i]) * 16777619UL;
    Trace(6, Token(pChunks), Token(pOutput), hash, count | ok << 16);
    Trace(10, Token((void *)pChunks[0]), Token((void *)pChunks[1]), 0, 0);
    if (ok) {
        for (i = 0; i < count; i++) {
            memset(pOutput + i, (BYTE)(hash + i), sizeof(*pOutput));
            pOutput[i].pFlagList = g_cans + i;
        }
    }
    return (char)ok;
}
static struct ShapeFrame *__fastcall SelectCel(DWORD *pChunks, int index, int frame, DWORD *flags)
{
    Trace(7, Token(pChunks), index, frame, Token(flags));
    *flags = 0xabcdef00 + g_buildCalls;
    return 0;
}
static const BYTE g_lengths[52] = {
    1,1,1,1,1,2,2,1,1,2,5,5,5,5,2,2,3,3,3,3,2,2,3,3,3,3,
    2,2,7,8,4,4,4,5,4,2,5,4,6,5,5,5,5,5,4,4,3,3,1,1,0,0
};
static const BYTE g_shadowLengths[52] = {
    0,0,1,0,0,0,0,0,1,2,0,0,0,0,0,0,3,3,0,0,0,0,0,0,0,0,
    0,0,8,0,0,0,0,5,0,0,0,4,0,0,0,0,0,5,0,0,3,0,1,0,0,0
};
static BYTE g_state[2][0x3000];
static int SaveState(BYTE *out, int initialize)
{
    int i, j, n = 0;
    AnimFrame **pTables[2];
    DWORD *chunks = g_side ? &g_adwRacerAnimChunks[0][0] : (DWORD *)(g_image + 0xb9220);
    DWORD *shadow = g_side ? &g_adwRacerShadowChunks[0][0] : (DWORD *)(g_image + 0xb94e0);
    BYTE *traffic = g_side ? (BYTE *)g_aTrafficAnimFrames : g_image + 0xb8a40;
    DWORD *pairs = g_side ? &g_TrafficAnimRequestCar2[0][0] : (DWORD *)(g_image + 0x74db0);
    DWORD *flags = g_side ? g_adwTrafficTypeFlags : (DWORD *)(g_image + 0xb8fe0);
    pTables[0] = g_side ? g_apRiderAnimSequences : (AnimFrame **)(g_image + 0x74bd8);
    pTables[1] = g_side ? g_apCopAnimSequences : (AnimFrame **)(g_image + 0x74ca8);
    if (initialize) {
        memset(shadow, 0x5a, 16);
        for (i = 0; i < 2; i++) {
            chunks[i * 2] = g_preloaded & (1 << i) ? (DWORD)g_cans : 0;
            chunks[i * 2 + 1] = (DWORD)g_shapes[i];
        }
        memset(traffic, 0xa5, sizeof(g_aTrafficAnimFrames));
        memset(flags, 0x5a, sizeof(g_adwTrafficTypeFlags));
        memset(pairs + 2, 0, 120);
        GLOBAL(char, g_nTrafficTypeCount, 0x74d88) = 0x71;
        GLOBAL(void *, g_pTrafficArchive, 0x74d8c) = g_shapes;
        GLOBAL(BYTE, g_bHiResCars, 0x75388) = g_seed & 1;
        GLOBAL(BYTE, g_bCurrentCourseIndex, 0x67a6d) = g_seed % 6;
        GLOBAL(BYTE, g_bPreferVxdAllocation, 0x753cc) = g_seed * 17;
        for (i = 0; i < 6; i++) ((char **)(g_image + 0x6df58))[i] = g_CourseDataNames[i];
    } else {
        memcpy(out + n, chunks, 16); n += 16;
        memcpy(out + n, shadow, 16); n += 16;
        memcpy(out + n, traffic, sizeof(g_aTrafficAnimFrames)); n += sizeof(g_aTrafficAnimFrames);
        memcpy(out + n, pairs, sizeof(g_TrafficAnimRequestCar2)); n += sizeof(g_TrafficAnimRequestCar2);
        memcpy(out + n, flags, sizeof(g_adwTrafficTypeFlags)); n += sizeof(g_adwTrafficTypeFlags);
        out[n++] = GLOBAL(char, g_nTrafficTypeCount, 0x74d88);
        *(DWORD *)(out + n) = (DWORD)GLOBAL(void *, g_pTrafficArchive, 0x74d8c); n += 4;
    }
    for (j = 0; j < 2; j++) {
        for (i = 0; i < 52; i++) {
            int size = (j ? g_shadowLengths[i] : g_lengths[i]) * sizeof(AnimFrame);
            if (!pTables[j][i]) continue;
            if (initialize) memset(pTables[j][i], 0xa5, size);
            else { memcpy(out + n, pTables[j][i], size); n += size; }
        }
    }
    return n;
}
static void TestLoaders(void)
{
    int n, kind, index, i, size[2];
    Redirect(g_image + 0x153a0, LoadTaggedChunk);
    Redirect(g_image + 0x4a200, ProbeFixupDataPointers);
    Redirect(g_image + 0x4a1d0, ProbeFixupRelativePointers);
    RedirectOwn(FixupDataPointers, ProbeFixupDataPointers);
    RedirectOwn(FixupRelativePointers, ProbeFixupRelativePointers);
    Redirect(g_image + 0x43380, BuildAssetPath);
    Redirect(g_image + 0x14f90, LoadPreparedArchive);
    Redirect(g_image + 0xb6a0, BuildTable);
    Redirect((BYTE *)BuildAnimTableFromIdList, BuildTable);
    Redirect(g_image + 0xb6f0, SelectCel);
    Redirect((BYTE *)ResolveAnimFrameCel, SelectCel);
    for (i = 0; i < 15; i++) {
        int j;
        for (j = 0; j < 3; j++) {
            AnimFrame *p = ((AnimFrame **)(g_image + 0x74e30))[i * 3 + j];
            Check((BYTE *)g_aTrafficAnimSlotTriples[i][j] - (BYTE *)g_aTrafficAnimFrames == (BYTE *)p - (g_image + 0xb8a40), "Traffic frame pointer image differs");
        }
        Check((BYTE *)g_apTrafficAnimSlots[i] - (BYTE *)g_aTrafficAnimSlotTriples == ((BYTE **)(g_image + 0x74ee8))[i] - (g_image + 0x74e30), "Traffic slot pointer image differs");
    }
    Check(!memcmp(g_TrafficAnimRequestCars, g_image + 0x74da0, 8) && !memcmp(g_TrafficAnimRequestCar1, g_image + 0x74da8, 8) && !memcmp(g_TrafficAnimRequestCar2[0], g_image + 0x74db0, 8), "Traffic id image differs");
    for (kind = 0; kind < 2; kind++) {
        for (n = 0; n < (kind ? 8192 : 240); n++) {
            g_seed = n % 30;
            g_preloaded = n % 4;
            g_tagMode = n / 4 % 3;
            g_limit = kind ? n / 16 % 16 : 4;
            g_pathFail = kind ? n % 4 : 0;
            g_archiveFail = kind ? n / 4 % 2 : 0;
            g_missingCans = kind ? n / 256 % 16 : 0;
            for (g_side = 0; g_side < 2; g_side++) {
                g_events = g_buildCalls = g_cansCalls = 0;
                SetupShape();
                SaveState(0, 1);
                if (kind) {
                    if (g_side) LoadCourseTrafficArt();
                    else ((void (*)(void))(g_image + 0x465f0))();
                } else {
                    if (g_side) LoadRacerAnimations();
                    else ((void (*)(void))(g_image + 0x45a60))();
                }
                g_counts[g_side] = g_events;
                size[g_side] = SaveState(g_state[g_side], 0);
            }
            if (g_counts[0] != g_counts[1] || memcmp(g_trace[0], g_trace[1], g_counts[0] * sizeof(Event))) {
                fprintf(stderr, "loader kind=%d n=%d events=%d/%d\n", kind, n, g_counts[0], g_counts[1]);
                for (index = 0; index < g_counts[0] && index < g_counts[1]; index++) {
                    if (memcmp(&g_trace[0][index], &g_trace[1][index], sizeof(Event))) {
                        Event *a = &g_trace[0][index], *b = &g_trace[1][index];
                        fprintf(stderr, "%d: %lx %lx %lx %lx %lx / %lx %lx %lx %lx %lx\n", index, a->kind,a->a,a->b,a->c,a->d,b->kind,b->a,b->b,b->c,b->d);
                        break;
                    }
                }
                Check(0, "Animation loader call trace differs");
            }
            Check(size[0] == size[1] && !memcmp(g_state[0], g_state[1], size[0]), "Animation loader state differs");
            g_cases++;
        }
    }
}
typedef void *(__fastcall *LumpFn)(DWORD, DWORD, DWORD);
typedef void (__fastcall *HazardAnimFn)(BYTE *);
static DWORD g_bankRoots[4][4], g_bankTables[4][3][65], g_bankLeaves[4][3][64][5];
static BYTE g_hazard[0x488], g_savedHazard[0x488];

static void SetupBanks(int count, DWORD lock)
{
    int b, t, i, j;
    GLOBAL(int, g_nMafStreamCount, 0x755f8) = count;
    for (b = 0; b < 4; ++b) {
        (g_side ? g_pMafStreamBank : (void **)(g_image + 0x9e550))[b] = g_bankRoots[b];
        (g_side ? g_adwMafBankLock : (DWORD *)(g_image + 0x9e630))[b] = lock;
        g_bankRoots[b][0] = 3;
        for (t = 0; t < 3; ++t) {
            g_bankRoots[b][t + 1] = (DWORD)(g_bankTables[b][t] + 1);
            g_bankTables[b][t][0] = 64;
            for (i = 0; i < 64; ++i) {
                g_bankTables[b][t][i + 1] = (DWORD)(g_bankLeaves[b][t][i] + 1);
                g_bankLeaves[b][t][i][0] = 4;
                for (j = 0; j < 4; ++j) g_bankLeaves[b][t][i][j + 1] = 0xa0000000 + b * 0x10000 + t * 0x1000 + i * 16 + j;
            }
        }
    }
}

static void TestMafLookup(void)
{
    static const DWORD indices[] = {0xffffffff, 0, 1, 2, 3, 4, 0x80000000, 0x7fffffff};
    DWORD results[2], locks[2][4], entry, table, leaf;
    int scenario, b;
    for (scenario = 0; scenario < 32768; ++scenario) {
        entry = (DWORD)scenario * 0x1000001;
        b = (entry & 0xc0) >> 6;
        table = indices[(scenario / 256) % 8];
        leaf = indices[(scenario / 2048) % 8];
        for (g_side = 0; g_side < 2; ++g_side) {
            SetupBanks(scenario % 6 - 1, (scenario / 37) % 4);
            if (scenario & 256) g_bankRoots[b][0] = 0;
            if (scenario & 512) g_bankTables[b][table < 3 ? table : 0][0] = scenario % 64;
            if (scenario & 1024) g_bankLeaves[b][table < 3 ? table : 0][entry & 63][0] = scenario % 4;
            results[g_side] = (DWORD)FN(0x4acd0, GetMafLeaf, LumpFn)(entry, table, leaf);
            memcpy(locks[g_side], g_side ? g_adwMafBankLock : (DWORD *)(g_image + 0x9e630), sizeof(locks[0]));
        }
        Check(results[0] == results[1] && !memcmp(locks[0], locks[1], sizeof(locks[0])), "Nested MAF lookup or lock state differs");
        ++g_cases;
    }
}

static void TestHazardAnimations(void)
{
    static const DWORD frameTimes[] = {0, 1, 3599, 3600, 0xfffffff0, 0xffffffff};
    int scenario, repeat, step, i, id, initialized = 0, skipped = 0, full = 0, partial = 0;
    DWORD locks[2][4];
    BYTE *actor = g_hazard + 16;
    AnimChannel *channel = (AnimChannel *)(actor + 0x70);
    Check(!memcmp(g_image + 0x6de48, g_aHazardActorAnimIds, sizeof(g_aHazardActorAnimIds)), "Hazard animation id image differs");
    for (scenario = 0; scenario < 4096; ++scenario) for (repeat = 1; repeat <= 2; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            g_version = scenario % 4 + 1;
            g_perm = scenario % 6;
            g_groups = 29;
            g_run = 1;
            BuildCans();
            SetupShape();
            for (i = 0; i < 29; ++i) {
                id = g_aHazardActorAnimIds[i * 2];
                if (id < 0) id = -id;
                if (i == scenario % 31 || scenario % 31 == 30) id = 0x12345678;
                *(int *)((BYTE *)g_cans + 0x1c0c + i * 16) = id;
            }
            SetupBanks(4, scenario % 7 == 0 ? 1 : 0);
            g_bankLeaves[0][2][0][1] = scenario % 11 == 0 ? 0 : (DWORD)g_shapes[0];
            g_bankLeaves[0][2][0][2] = scenario % 13 == 0 ? 0 : (DWORD)g_cans;
            memset(g_hazard, 0xa5, sizeof(g_hazard));
            memset(channel, 0, sizeof(*channel));
            memset(actor + 0x208, 0, 28);
            channel->bSeq = channel->bNextSeq = 0xff;
            actor[0x1e0] = (BYTE)(scenario % 17 == 0);
            *(DWORD *)(actor + 0x1dc) = 0;
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = frameTimes[scenario % 6];
            for (step = 0; step < repeat; ++step) {
                if (step && (scenario & 1)) actor[0x1e0] = 0;
                FN(0x40b80, InitializeHazardActorAnims, HazardAnimFn)(actor);
            }
            memcpy(locks[g_side], g_side ? g_adwMafBankLock : (DWORD *)(g_image + 0x9e630), sizeof(locks[0]));
            if (!g_side) memcpy(g_savedHazard, g_hazard, sizeof(g_hazard));
            else {
                Check(!memcmp(g_savedHazard, g_hazard, sizeof(g_hazard)), "Hazard animation initialization differs");
                Check(!memcmp(locks[0], locks[1], sizeof(locks[0])), "Hazard animation bank locks differ");
                if (actor[0x1e0] && channel->ppSequences) {
                    int count = 0;
                    ++initialized;
                    for (i = 0; i < 7; ++i) if (channel->ppSequences[i]) ++count;
                    if (count == 7) ++full;
                    else if (count) ++partial;
                } else ++skipped;
            }
        }
        ++g_cases;
    }
    Check(initialized && skipped && full && partial, "Hazard animation fixtures missed a table/residency outcome");
    printf("Hazard animation: %d initialized, %d skipped, %d full, %d partial tables\n", initialized, skipped, full, partial);
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: ANIMPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    TestLookups();
    TestVariants();
    TestMafLookup();
    TestHazardAnimations();
    TestLoaders();
    printf("ANIMPROBE: %d paired cases passed\n", g_cases);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord) { Fail("Unexpected MAF allocation"); return 0; }
void __fastcall FreePooledBuffer(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall FixupPackedImagePointers(DWORD *pData) { Fail("Unexpected MAF image fixup"); }
void __fastcall MaskTo16Bit(DWORD *pRecord) { Fail("Unexpected MAF image fixup"); }
DWORD *__fastcall GetFamilyChunkHeader(int nFamily) { Fail("Unexpected MAF family header"); return 0; }
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode, char bPreferVxd, DWORD *pdwCount) { Fail("Unexpected MAF archive load"); return 0; }
int __fastcall ReleaseGameResources(int nCode) { Fail("Unexpected MAF archive load"); return 0; }
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nFamily, DWORD **ppBuffer) { Fail("Unexpected MAF chunk load"); return 0; }
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pParent) { Fail("Unexpected MAF chunk parse"); return 0; }
int __fastcall SeekResource(DWORD dwTag, int nId) { Fail("Unexpected MAF seek"); return 0; }
char g_szDataPath[1], g_szRscExtension[1], g_szFamiliesFileName[1];
BYTE g_abFloorLog2[257];
