#include "RETAIL.H"
#include "../src/TILESTREAM.H"

DWORD g_dwMafRequestWrite, g_adwMafBankLock[4];
int g_nMafSeekError, g_anMafBankFamily[4];
BYTE g_abLocalPlayer[32];
extern int g_aMafRequestRingSlots[8][3], g_nMafPrefetchMargin;
extern BYTE g_bTrackWalkCompleted, g_bTileRenderingInitialized;
DWORD __fastcall TryAcquireMafLock(DWORD *, DWORD);
int __fastcall LoadMafBankSync(int, int);
void __fastcall PostMafBankRequest(int, int, int);


static BYTE *g_image;
static int g_side, g_case, g_seed, g_failAlloc, g_seekError;
static const char *g_label;
static DWORD g_rng, g_randomCalls, g_allocations, g_used;
static DWORD g_arena[4096], g_savedArena[4096];
static int g_state[320], g_savedState[320];
static DWORD g_chunks[10][512], g_savedChunks[10][512];
static DWORD g_nodes[3][8], g_sgs[3][13];
static DWORD g_result[64], g_savedResult[64], g_trace[128], g_savedTrace[128];
static int g_traceCount;

#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
#define GLOBAL(type, symbol, rva) (*(type *)(g_side ? (BYTE *)&symbol : g_image + (rva)))
#define ARRAY(type, symbol, rva) ((type *)(g_side ? (BYTE *)symbol : g_image + (rva)))
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
typedef void (__fastcall *InitFn)(int *, BYTE *, BYTE);
typedef void (__fastcall *PosFn)(int *, BYTE *, int);
typedef void (__fastcall *ResetFn)(int *, BYTE *, int, BYTE);
typedef int *(__fastcall *AllocFn)(int *, BYTE *);
typedef int *(__fastcall *AllocFlagFn)(int *, BYTE *, BYTE);
typedef int *(__fastcall *StripFn)(int *, DWORD *, BYTE);
typedef void (__fastcall *ResetChannelFn)(int *, DWORD *, int, BYTE);
typedef void (__fastcall *BindFn)(int *, DWORD *, BYTE);
typedef void (__fastcall *StepFn)(int *, int);
typedef int (__fastcall *ScrollFn)(int *, int);
typedef void (__fastcall *InfoFn)(int *, int *, int *);
typedef void (__fastcall *TriggerFn)(int *, BYTE);
typedef DWORD (__fastcall *ValueFn)(DWORD *, DWORD);
typedef int (__fastcall *LoadFn)(int, int);
typedef void (__fastcall *PostFn)(int, int, int);

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Stream %s case=%d seed=%d side=%d\n", g_label, g_case, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(void *expected, void *actual, unsigned size, const char *message)
{
    unsigned i;
    if (!memcmp(expected, actual, size)) return;
    for (i = 0; i < size; ++i) {
        if (((BYTE *)expected)[i] != ((BYTE *)actual)[i]) {
            fprintf(stderr, "Offset 0x%x: retail=%02x C=%02x\n", i, ((BYTE *)expected)[i], ((BYTE *)actual)[i]);
            break;
        }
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

DWORD *__fastcall PoolAlloc(unsigned int size)
{
    DWORD *p;
    ++g_allocations;
    if (g_failAlloc) return 0;
    Check(!(size & 3) && g_used + size <= sizeof(g_arena), "Unexpected stream allocation");
    p = (DWORD *)((BYTE *)g_arena + g_used);
    g_used += size;
    return p;
}

int GetRandomInt(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    ++g_randomCalls;
    return (int)(g_rng >> 1);
}

int __fastcall GetSurfaceHeightAtOffset(BYTE *pTile, int nLane, int nPosition) { Fail("Unexpected stream height query"); return 0; }
BYTE __fastcall AdvanceTileStrip(int *pStrip, int nStep) { Fail("Unexpected AdvanceTileStrip in the stream probe"); return 0; }

static void Trace(int kind, int *request)
{
    Check(g_traceCount + 4 <= COUNT(g_trace), "MAF trace overflow");
    g_trace[g_traceCount++] = kind;
    g_trace[g_traceCount++] = request[0];
    g_trace[g_traceCount++] = request[1];
    g_trace[g_traceCount++] = request[2];
}

// MAF.obj holds the real two; the probe sends both sides to these.
void __fastcall MafStreamSeek(int *);
DWORD *__fastcall MafStreamLoad(int *);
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
static void __fastcall ProbeMafStreamSeek(int *request)
{
    Trace(1, request);
    GLOBAL(int, g_nMafSeekError, 0x755fc) = g_seekError;
}

static DWORD *__fastcall ProbeMafStreamLoad(int *request)
{
    Trace(2, request);
    ARRAY(int, g_anMafBankFamily, 0xb7f10)[request[1]] = request[0];
    ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[request[1]] = 0;
    return (DWORD *)0x12345678;
}

static BYTE *Chunk(int index) { return (BYTE *)g_chunks[index]; }

static void Reset(void)
{
    int i;
    memset(g_state, 0xa5, sizeof(g_state));
    memset(g_chunks, 0, sizeof(g_chunks));
    memset(g_arena, 0xa5, sizeof(g_arena));
    memset(g_result, 0, sizeof(g_result));
    memset(g_trace, 0, sizeof(g_trace));
    memset(g_nodes, 0, sizeof(g_nodes));
    memset(g_sgs, 0, sizeof(g_sgs));
    g_rng = g_seed + 1;
    g_randomCalls = g_allocations = g_used = 0;
    g_traceCount = 0;
    GLOBAL(DWORD, g_dwMafRequestWrite, 0x755f0) = 0;
    GLOBAL(int, g_nMafSeekError, 0x755fc) = 0;
    GLOBAL(int, g_nMafPrefetchMargin, 0x76cd8) = 10;
    GLOBAL(BYTE, g_bTrackWalkCompleted, 0x9e810) = 0;
    GLOBAL(BYTE, g_bTileRenderingInitialized, 0xb6e54) = 0;
    memset(ARRAY(int, g_aMafRequestRingSlots, 0x9e5d0), 0xa5, sizeof(g_aMafRequestRingSlots));
    for (i = 0; i < 4; ++i) {
        ARRAY(int, g_anMafBankFamily, 0xb7f10)[i] = -1;
        ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i] = 0;
    }
}

static void Compare(void)
{
    g_result[16] = g_used;
    g_result[17] = g_allocations;
    g_result[18] = g_randomCalls;
    g_result[19] = g_rng;
    g_result[20] = g_traceCount;
    g_result[21] = GLOBAL(DWORD, g_dwMafRequestWrite, 0x755f0);
    g_result[22] = GLOBAL(int, g_nMafSeekError, 0x755fc);
    memcpy(g_result + 24, ARRAY(int, g_anMafBankFamily, 0xb7f10), 16);
    memcpy(g_result + 28, ARRAY(DWORD, g_adwMafBankLock, 0x9e630), 16);
    memcpy(g_result + 32, ARRAY(int, g_aMafRequestRingSlots, 0x9e5d0), sizeof(g_aMafRequestRingSlots));
    if (!g_side) {
        memcpy(g_savedState, g_state, sizeof(g_state));
        memcpy(g_savedChunks, g_chunks, sizeof(g_chunks));
        memcpy(g_savedArena, g_arena, sizeof(g_arena));
        memcpy(g_savedResult, g_result, sizeof(g_result));
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
    } else {
        Equal(g_savedState, g_state, sizeof(g_state), "Stream state differs");
        Equal(g_savedChunks, g_chunks, sizeof(g_chunks), "Stream chunk differs");
        Equal(g_savedArena, g_arena, sizeof(g_arena), "Stream allocation differs");
        Equal(g_savedResult, g_result, sizeof(g_result), "Stream result/globals differ");
        Equal(g_savedTrace, g_trace, sizeof(g_trace), "Stream MAF trace differs");
        ++g_case;
    }
}

static void SetupChunks(int tag)
{
    int i, j, n;
    BYTE *p;
    g_chunks[0][2] = 96;
    *(short *)(Chunk(0) + 12) = -321;
    *(short *)(Chunk(0) + 14) = 432;
    for (i = 0; i < 194; ++i) Chunk(0)[16 + i] = (BYTE)(i * 37 + g_seed);
    g_chunks[1][2] = 8;
    g_chunks[1][3] = 96;
    for (i = 0; i < 8; ++i) g_chunks[1][5 + i] = 0x03021023 | ((DWORD)(i + g_seed) << 28);
    g_chunks[2][2] = 6;
    Chunk(2)[14] = 88;
    for (i = 0; i < 6; ++i) {
        g_chunks[2][6 + i * 3] = i * 20;
        g_chunks[2][7 + i * 3] = (i % 4 + 1) | ((i % 4) << 8);
        g_chunks[2][8 + i * 3] = i + 10;
    }
    g_chunks[3][0] = tag;
    if (tag == STRIP_TAG_RHIL) {
        g_chunks[3][2] = 3;
        for (i = 0; i < 3; ++i) {
            p = Chunk(3) + 20 + i * 76;
            *(int *)p = i * 32;
            *(int *)(p + 4) = i * 32 + 31;
            for (j = 0; j < 8; ++j) {
                BYTE *r = p + 12 + j * 8;
                r[0] = 1; r[1] = 30; r[2] = 8;
                r[3] = (BYTE)-20; r[4] = 20; r[5] = 5;
                r[6] = 1; r[7] = 12;
            }
        }
    } else if (tag == STRIP_TAG_RMTN || tag == STRIP_TAG_RDWD) {
        g_chunks[3][3] = 3;
        g_chunks[3][4] = 3;
        for (i = 0; i < 6; ++i) {
            p = Chunk(3) + 24 + i * 16;
            *(int *)p = (i % 3) * 32;
            p[5] = 100; p[6] = 20; p[7] = 140; p[8] = 30;
            p[10] = 80; p[11] = 40;
        }
    }
    for (n = 4; n <= 5; ++n) {
        int stride = n == 4 ? 20 : 36;
        g_chunks[n][2] = 3;
        for (i = 0; i < 3; ++i) {
            p = Chunk(n) + 16 + i * stride;
            *(int *)p = i * 32;
            *(int *)(p + 4) = i * 32 + 31;
            p[8] = 5 + i; p[9] = 10 + i; p[10] = 20 + i; p[11] = 30 + i;
            if (n == 4) {
                *(int *)(p + 12) = 133;
                *(int *)(p + 16) = -271;
            } else {
                p[12] = 12 + i; p[13] = 15 + i; p[14] = 24 + i; p[15] = 35 + i;
                for (j = 0; j < 4; ++j) *(int *)(p + 20 + j * 4) = 123 - 145 * j;
            }
        }
    }
    g_chunks[6][2] = 8;
    for (i = 0; i < 8; ++i) {
        g_chunks[6][4 + i * 2] = ((i * 12 + 5) << 16) | (i & 1 ? 0x80000000 : 0) | i;
    }
    g_chunks[7][2] = 3;
    g_chunks[7][3] = 96;
    for (i = 0; i < 3; ++i) {
        g_chunks[7][5 + i * 3] = i * 32;
        g_chunks[7][6 + i * 3] = i * 32 + 20;
        g_chunks[7][7 + i * 3] = i + 3;
    }
    for (i = 0; i < 3; ++i) {
        g_nodes[i][4] = (DWORD)g_sgs[i];
        g_nodes[i][5] = 96;
        if (i < 2) g_nodes[i][2] = (DWORD)g_nodes[i + 1];
        if (i) g_nodes[i][3] = (DWORD)g_nodes[i - 1];
        g_sgs[i][0] = 96;
        g_sgs[i][1] = (DWORD)Chunk(0);
        g_sgs[i][2] = (DWORD)Chunk(1);
        g_sgs[i][3] = (DWORD)Chunk(2);
        g_sgs[i][4] = (DWORD)Chunk(3);
        g_sgs[i][5] = (DWORD)Chunk(5);
        g_sgs[i][6] = (DWORD)Chunk(4);
        g_sgs[i][7] = (DWORD)Chunk(6);
        g_sgs[i][9] = (DWORD)Chunk(7);
    }
}

static void TestConstructors(void)
{
    static const int tags[] = {STRIP_TAG_RBLD, STRIP_TAG_RDWD, STRIP_TAG_RHIL, STRIP_TAG_RMTN, -1};
    int flag, mode, tag, nullChunk, provided;
    int *p;
    BYTE *c;
    g_label = "constructors";
    for (mode = 0; mode < 24; ++mode) {
        for (tag = 0; tag < COUNT(tags); ++tag) {
            for (flag = 0; flag < 2; ++flag) {
                for (nullChunk = 0; nullChunk < 2; ++nullChunk) {
                    for (provided = 0; provided < 3; ++provided) {
                        for (g_side = 0; g_side < 2; ++g_side) {
                            g_seed = mode * 1000 + tag * 100 + flag * 10 + nullChunk;
                            Reset();
                            SetupChunks(tags[tag]);
                            p = provided == 0 ? g_state : 0;
                            g_failAlloc = provided == 2;
                            c = nullChunk ? 0 : Chunk(0);
                            switch (mode) {
                            case 0: FN(0x51970, InitPathState, InitFn)(g_state, c, (BYTE)flag); break;
                            case 1: g_result[0] = (DWORD)FN(0x519b0, CreatePathState, AllocFn)(p, c); break;
                            case 2: g_state[0] = (int)Chunk(1); FN(0x51a90, ParseSceneryRun, StepFn)(g_state, 0); break;
                            case 3: FN(0x51b60, InitSceneryState, InitFn)(g_state, nullChunk ? 0 : Chunk(1), (BYTE)flag); break;
                            case 4: g_result[0] = (DWORD)FN(0x51bf0, CreateSceneryState, AllocFn)(p, nullChunk ? 0 : Chunk(1)); break;
                            case 5: FN(0x52060, InitHazardState, ResetFn)(g_state, nullChunk ? 0 : Chunk(6), 96, (BYTE)flag); break;
                            case 6: g_result[0] = (DWORD)FN(0x520a0, CreateHazardState, AllocFn)(p, nullChunk ? 0 : Chunk(6)); break;
                            case 7: FN(0x522a0, InitResidencyState, PosFn)(g_state, nullChunk ? 0 : Chunk(2), flag ? -123 : 0); break;
                            case 8: g_result[0] = (DWORD)FN(0x522d0, CreateResidencyState, AllocFlagFn)(p, nullChunk ? 0 : Chunk(2), (BYTE)flag); break;
                            case 9: FN(0x52610, InitEventState, InitFn)(g_state, nullChunk ? 0 : Chunk(7), (BYTE)flag); break;
                            case 10: g_result[0] = (DWORD)FN(0x52660, CreateEventState, AllocFn)(p, nullChunk ? 0 : Chunk(7)); break;
                            case 11: FN(0x52820, InitLaneState, InitFn)(g_state, nullChunk ? 0 : Chunk(4), (BYTE)flag); break;
                            case 12: g_result[0] = (DWORD)FN(0x528c0, CreateLaneState, AllocFn)(p, nullChunk ? 0 : Chunk(4)); break;
                            case 13: FN(0x52a00, InitShoulderState, InitFn)(g_state, nullChunk ? 0 : Chunk(5), (BYTE)flag); break;
                            case 14: g_result[0] = (DWORD)FN(0x52ad0, CreateShoulderState, AllocFn)(p, nullChunk ? 0 : Chunk(5)); break;
                            case 15: FN(0x510c0, InitTileTypeState, PosFn)(g_state, nullChunk ? 0 : Chunk(3), flag ? 95 * 256 : 0); break;
                            case 16: g_result[0] = (DWORD)FN(0x511f0, CreateTileTypeState, AllocFn)(p, nullChunk ? 0 : Chunk(3)); break;
                            case 17: FN(0x52cb0, BindChannelNode, BindFn)(g_state, g_nodes[1], (BYTE)flag); break;
                            case 18: FN(0x52d70, InitStripChannel, ResetChannelFn)(g_state, nullChunk ? 0 : g_nodes[1], 7, (BYTE)flag); break;
                            case 19: g_result[0] = (DWORD)FN(0x52f50, CreateStrip, StripFn)(p, g_nodes[1], (BYTE)flag); break;
                            case 20:
                                FN(0x51970, InitPathState, InitFn)(g_state, c, (BYTE)flag);
                                FN(0x51a40, GetPathCurveAndGrade, InfoFn)(g_state, (int *)g_result, (int *)g_result + 1);
                                break;
                            case 21:
                                FN(0x52820, InitLaneState, InitFn)(g_state, nullChunk ? 0 : Chunk(4), (BYTE)flag);
                                FN(0x528f0, GetLaneCounts, InfoFn)(g_state, (int *)g_result, (int *)g_result + 1);
                                break;
                            case 22:
                                g_chunks[3][0] = STRIP_TAG_RHIL;
                                SetupChunks(STRIP_TAG_RHIL);
                                FN(0x50fc0, InitHillState, PosFn)(g_state, Chunk(3), flag ? 95 * 256 : 0);
                                break;
                            case 23:
                                g_state[0] = (int)Chunk(1);
                                FN(0x51a90, ParseSceneryRun, StepFn)(g_state, flag ? 7 : 0);
                                break;
                            }
                            Compare();
                        }
                    }
                }
            }
        }
    }
    g_failAlloc = 0;
}

static void TestMovement(void)
{
    static const int steps[] = {0, 1, 127, 255, 256, 512, -1, -127, -255, -256, -512};
    static const int tiles[] = {1, 10, 19, 20, 30, 31, 32, 33, 63, 64, 94, 95};
    int mode, t, step, nullChunk, index, pos;
    g_label = "movement";
    for (mode = 0; mode < 8; ++mode) {
        for (t = 0; t < COUNT(tiles); ++t) {
            for (step = 0; step < COUNT(steps); ++step) {
                for (nullChunk = 0; nullChunk < 2; ++nullChunk) {
                    if (mode == 0 && nullChunk) continue;
                    for (g_side = 0; g_side < 2; ++g_side) {
                        g_seed = mode * 10000 + t * 100 + step;
                        Reset();
                        SetupChunks(STRIP_TAG_RMTN);
                        pos = tiles[t] * 256 + (step & 1 ? 127 : 0);
                        index = tiles[t] / 32;
                        switch (mode) {
                        case 0:
                            FN(0x51970, InitPathState, InitFn)(g_state, Chunk(0), 1);
                            g_state[2] = pos;
                            FN(0x519f0, AdvancePathState, StepFn)(g_state, steps[step]);
                            break;
                        case 1:
                            FN(0x51b60, InitSceneryState, InitFn)(g_state, nullChunk ? 0 : Chunk(1), 1);
                            g_state[2] = pos;
                            g_state[3] = t % 8;
                            g_state[9] = tiles[t] - 1;
                            g_state[10] = tiles[t] + 1;
                            FN(0x51e20, AdvanceSceneryState, StepFn)(g_state, steps[step]);
                            break;
                        case 2:
                            FN(0x52060, InitHazardState, ResetFn)(g_state, nullChunk ? 0 : Chunk(6), 96, 1);
                            g_state[1] = pos;
                            g_state[2] = tiles[t] / 12;
                            FN(0x52230, AdvanceHazardState, StepFn)(g_state, steps[step]);
                            break;
                        case 3:
                            FN(0x52610, InitEventState, InitFn)(g_state, nullChunk ? 0 : Chunk(7), 1);
                            g_state[1] = pos;
                            g_state[2] = index;
                            g_state[4] = (int)(Chunk(7) + 20 + index * 12);
                            FN(0x52690, AdvanceEventState, StepFn)(g_state, steps[step]);
                            break;
                        case 4:
                            FN(0x52820, InitLaneState, InitFn)(g_state, nullChunk ? 0 : Chunk(4), 1);
                            g_state[2] = pos;
                            g_state[3] = index;
                            g_state[4] = (int)(Chunk(4) + 16 + index * 20);
                            FN(0x52920, AdvanceLaneState, StepFn)(g_state, steps[step]);
                            break;
                        case 5:
                            FN(0x52a00, InitShoulderState, InitFn)(g_state, nullChunk ? 0 : Chunk(5), 1);
                            g_state[2] = pos;
                            g_state[3] = index;
                            g_state[4] = (int)(Chunk(5) + 16 + index * 36);
                            FN(0x52b70, AdvanceShoulderState, StepFn)(g_state, steps[step]);
                            break;
                        case 6:
                            FN(0x510c0, InitTileTypeState, PosFn)(g_state, Chunk(3), 0);
                            g_state[3] = pos;
                            g_state[4] = tiles[t];
                            g_state[6] = g_state[7] = index;
                            g_state[8] = (int)(Chunk(3) + 24 + index * 16);
                            g_state[9] = (int)(Chunk(3) + 24 + (index + 3) * 16);
                            FN(0x516e0, AdvanceTileTypeState, StepFn)(nullChunk ? 0 : g_state, steps[step]);
                            break;
                        case 7:
                            SetupChunks(STRIP_TAG_RHIL);
                            FN(0x510c0, InitTileTypeState, PosFn)(g_state, Chunk(3), 0);
                            g_state[3] = pos;
                            g_state[4] = tiles[t];
                            g_state[5] = index;
                            g_state[16] = nullChunk ? 0 : (int)(Chunk(3) + 20 + index * 76);
                            FN(0x516e0, AdvanceTileTypeState, StepFn)(g_state, steps[step]);
                            break;
                        }
                        Compare();
                    }
                }
            }
        }
    }
}

static void TestResidencyTriggers(void)
{
    static const int positions[] = {-130, -90, -41, -40, -39, -1, 0, 1, 19, 20, 39, 40, 80, 160};
    static const int lookahead[] = {10, -10, 0, 3};
    int flags, index, p, k, type, i;
    g_label = "residency triggers";
    for (flags = 0; flags < 16; ++flags) {
        for (index = 0; index < 6; ++index) {
            for (p = 0; p < COUNT(positions); ++p) {
                for (k = 0; k < COUNT(lookahead); ++k) {
                    for (type = 0; type < 5; ++type) {
                        for (g_side = 0; g_side < 2; ++g_side) {
                            g_seed = flags * 10000 + index * 1000 + p * 10 + k;
                            Reset();
                            SetupChunks(STRIP_TAG_RBLD);
                            for (i = 0; i < 6; ++i) ((BYTE *)g_chunks[2])[28 + i * 12] = (BYTE)type;
                            FN(0x522d0, CreateResidencyState, AllocFlagFn)(g_state, Chunk(2), (BYTE)(flags & 1));
                            g_state[2] = index;
                            g_state[3] = positions[p];
                            g_state[1] = positions[p] * 256;
                            GLOBAL(BYTE, g_bTrackWalkCompleted, 0x9e810) = (BYTE)(flags & 4);
                            GLOBAL(BYTE, g_bTileRenderingInitialized, 0xb6e54) = (BYTE)(flags & 8);
                            GLOBAL(int, g_nMafPrefetchMargin, 0x76cd8) = lookahead[k];
                            FN(0x52310, ProcessResidencyTriggers, TriggerFn)(g_state, (BYTE)(flags & 2));
                            FN(0x52580, AdvanceResidencyState, StepFn)(g_state, flags & 2 ? 256 : -256);
                            Compare();
                        }
                    }
                }
            }
        }
    }
}

static void TestMaf(void)
{
    int value, old, bank, resident, busy, cursor, i;
    g_label = "MAF";
    for (value = 0; value < 4; ++value) {
        for (old = 0; old < 4; ++old) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                g_state[0] = old;
                g_result[0] = FN(0x4a1a0, TryAcquireMafLock, ValueFn)((DWORD *)g_state, value);
                Compare();
            }
        }
    }
    for (bank = 0; bank < 4; ++bank) {
        for (resident = 0; resident < 3; ++resident) {
            for (busy = 0; busy < 3; ++busy) {
                for (g_seekError = 0; g_seekError < 2; ++g_seekError) {
                    for (g_side = 0; g_side < 2; ++g_side) {
                        Reset();
                        ARRAY(int, g_anMafBankFamily, 0xb7f10)[bank] = resident == 0 ? 77 : resident == 1 ? -77 : -1;
                        ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[bank] = busy;
                        g_result[0] = FN(0x4b060, LoadMafBankSync, LoadFn)(77, bank);
                        Compare();
                    }
                }
            }
        }
    }
    g_seekError = 0;
    for (cursor = 0; cursor < 8; ++cursor) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            GLOBAL(DWORD, g_dwMafRequestWrite, 0x755f0) = cursor;
            ARRAY(int, g_anMafBankFamily, 0xb7f10)[2] = 12;
            for (i = 0; i < 20; ++i) FN(0x4b120, PostMafBankRequest, PostFn)(i + 10, i % 4, i % 2 ? 3 : 1);
            Compare();
        }
    }
}

static void TestChannels(void)
{
    static const int tags[] = {STRIP_TAG_RBLD, STRIP_TAG_RDWD, STRIP_TAG_RHIL, STRIP_TAG_RMTN};
    static const int positions[] = {0, 1, 255, 256, 95 * 256, 96 * 256 - 1};
    static const int steps[] = {0, 1, 255, 256, -1, -255, -256};
    int tag, p, step, type, flag, i;
    g_label = "channels";
    for (tag = 0; tag < COUNT(tags); ++tag) {
        for (p = 0; p < COUNT(positions); ++p) {
            for (step = 0; step < COUNT(steps); ++step) {
                for (type = 0; type < 5; ++type) {
                    for (flag = 0; flag < 2; ++flag) {
                        for (g_side = 0; g_side < 2; ++g_side) {
                            g_seed = tag * 10000 + p * 100 + step;
                            Reset();
                            SetupChunks(tags[tag]);
                            FN(0x52d70, InitStripChannel, ResetChannelFn)(g_state, g_nodes[1], 0, (BYTE)flag);
                            if (positions[p] > 0) {
                                for (i = 0; i < positions[p] / 256; ++i) {
                                    FN(0x52e10, AdvanceStripChannel, ScrollFn)(g_state, 256);
                                }
                                FN(0x52e10, AdvanceStripChannel, ScrollFn)(g_state, positions[p] & 255);
                            }
                            if (type == 4) g_nodes[1][2] = g_nodes[1][3] = 0;
                            else g_nodes[0][0] = g_nodes[2][0] = type;
                            g_result[0] = FN(0x52e10, AdvanceStripChannel, ScrollFn)(g_state, steps[step]);
                            Compare();
                        }
                    }
                }
            }
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: STREAMPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Check(*(int *)(g_image + 0x76cd8) == g_nMafPrefetchMargin, "Image lookahead constant differs");
    Redirect(0x14910, PoolAlloc);
    Redirect(0x41750, GetRandomInt);
    Redirect(0x4ab80, ProbeMafStreamSeek);
    Redirect(0x4aba0, ProbeMafStreamLoad);
    RedirectOwn(MafStreamSeek, ProbeMafStreamSeek);
    RedirectOwn(MafStreamLoad, ProbeMafStreamLoad);
    TestConstructors();
    TestMovement();
    TestResidencyTriggers();
    TestMaf();
    TestChannels();
    printf("Tile streams: %d paired retail/C cases passed\n", g_case);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord) { Fail("Unexpected MAF allocation"); return 0; }
void __fastcall FreePooledBuffer(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected MAF release"); }
DWORD __fastcall FreeAssetCache(void *pCache) { Fail("Unexpected MAF release"); return 0; }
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
BYTE g_abFloorLog2[257];
DWORD g_adwReciprocalTable[1024];
