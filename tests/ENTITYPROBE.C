#include "RETAIL.H"
#include "../src/OBJPOOL.H"
#include <stddef.h>
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall AppendListNode(ObjList *pList, ObjNode *pNode);
void __fastcall FreeListIfEmpty(ObjList *pList);
void __fastcall LinkListNodeBefore(ObjNode *pAt, ObjNode *pNode);
void __fastcall UnlinkListNode(ObjNode *pNode);

ObjNode *__fastcall PopListTail(ObjList *);
void __fastcall InsertSortedListNode(ObjList *, ObjNode *, int, char);
ObjNode *__fastcall AcquirePoolNode(ObjList *);
ObjList *__fastcall CreateObjectPool(int, int, ObjList *);
void __fastcall AddEntity(BYTE *);
BYTE *__fastcall AllocateEntity(ObjList *, BYTE *, int, int, BYTE *);
BYTE *__fastcall CreateEntity(ObjList *, BYTE *, int, int, BYTE *);
void InitializeEntitySystem(void);
void ResetRaceFinishTracking(void);
extern BYTE g_bEntityReleasePending;
extern DWORD g_pEntityMidBandCursor, g_pEntityRearBandCursor, g_dwCameraLift, g_dwCameraPullback, g_dwEntityBandFrame;
DWORD g_dwFrameCounter;
ObjList *g_pEntityList;
int g_nRaceFinishCount;
BYTE g_bPlayerHasFinished;
// OBJSCHED.C's outside references, which these cases never reach.
int g_anCameraFrame[10];
int g_anRenderCameraSnapshot[10];
BYTE g_bDemoMode;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
int g_nMaxRacerCount;
int g_nRaceEndDelay;
int g_nGameRaceState;
struct Racer *g_pCopRacer;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
BYTE *g_pSegmentTable[128];
BYTE g_apRacers[0x80];
int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
struct Racer *g_pPlayerRacer;
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
void AdjustRacerPacingByPlace(void) { Fail("Unexpected pacing adjustment"); }

#define NODE_SIZE 0x1c0
#define NODE_COUNT 24
typedef struct World {
    ObjList lists[4];
    BYTE nodes[NODE_COUNT][NODE_SIZE], prototype[0x64], owner[0x40], segment[0x10];
    BYTE arena[0x1000];
} World;
typedef struct Event { DWORD kind, a, b, c; } Event;
typedef struct Snapshot {
    DWORD result, list, frame, bookkeeping[5];
    int finishes;
    BYTE recorded, seeded;
    World world;
} Snapshot;

static BYTE *g_image;
static World g_world;
static Snapshot g_snapshots[2];
static Event g_events[2][32];
static int g_side, g_cases, g_count[2], g_kind, g_seed, g_keys, g_pool, g_live, g_other, g_pick, g_list;
static int g_key = 0x1c, g_flag = 1, g_size, g_number, g_fail, g_lane, g_z, g_base, g_null, g_allocs, g_linked;
static DWORD g_frame, g_used;
static const DWORD g_bookkeepingRva[] = {0xc3cf0, 0xc3d20, 0xc3e00, 0xc3e04, 0xc3e08};

static Event *Trace(DWORD kind, DWORD a, DWORD b, DWORD c)
{
    Event *e;
    if (g_count[g_side] == 32) Fail("Entity trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->a = a; e->b = b; e->c = c;
    return e;
}
DWORD *__fastcall PoolAlloc(unsigned int nBytes)
{
    BYTE *p = 0;
    if (!((g_fail >> g_allocs) & 1) && nBytes <= sizeof(g_world.arena) - g_used) {
        p = g_world.arena + g_used; memset(p, 0x5c, nBytes); g_used += (nBytes + 3) & ~3;
    }
    Trace(1, nBytes, g_allocs++, (DWORD)p);
    return (DWORD *)p;
}
void __fastcall PoolFree(void *pAllocation) { Trace(2, (DWORD)pAllocation, 0, 0); }
int __fastcall GetSurfaceHeightAtOffset(BYTE *pOwner, int nLane, int nZ)
{
    Trace(3, (DWORD)pOwner, nLane, nZ);
    return nLane * 3 ^ nZ ^ 0x2468ace;
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static DWORD Next(DWORD *r)
{
    *r = *r * 1664525 + 1013904223;
    return *r;
}
static int Key(int i, DWORD *r)
{
    static const int extremes[] = {0, 1, -1, 2, 0x7fffffff, (int)0x80000000, 0x40000000, -0x40000000};
    DWORD v = Next(r) >> 16;
    switch (g_keys) {
    case 0: return (int)(v % 5) - 2;
    case 1: return i < 0 ? (int)(v % 24) - 12 : i * 3 - 10;
    case 2: return i < 0 ? (int)(v % 24) - 12 : 10 - i * 3;
    default: return v & 8 ? extremes[v & 7] : (int)Next(r);
    }
}
static void Link(ObjList *list, int index, ObjList *owner, int position, DWORD *r)
{
    ObjNode *node = (ObjNode *)g_world.nodes[index];
    node->pPrev = list->pTail->pPrev; node->pNext = list->pTail;
    list->pTail->pPrev->pNext = node; list->pTail->pPrev = node;
    node->pOwner = owner; *(int *)((BYTE *)node + 0x1c) = Key(position, r);
}
static void Seed(void)
{
    int i;
    DWORD r = g_seed * 0x9e3779b1UL + g_kind * 0x85ebca6bUL + 1;
    ObjList *lists = g_world.lists;
    g_count[g_side] = 0; memset(g_events[g_side], 0, sizeof(g_events[g_side])); g_allocs = 0; g_used = 0;
    for (i = 0; i < (int)(offsetof(World, arena) / 4); ++i) ((DWORD *)&g_world)[i] = Next(&r);
    memset(g_world.arena, 0xcd, sizeof(g_world.arena));
    for (i = 0; i < 3; ++i) {
        lists[i].pHead = &lists[i].headSentinel; lists[i].pTail = &lists[i].tailSentinel;
        lists[i].headSentinel.pNext = &lists[i].tailSentinel; lists[i].tailSentinel.pPrev = &lists[i].headSentinel;
        lists[i].headSentinel.pPrev = 0; lists[i].tailSentinel.pNext = 0;
    }
    g_linked = 0;
    for (i = 0; i < g_pool; ++i) Link(&lists[0], g_linked++, &lists[0], i, &r);
    for (i = 0; i < g_live; ++i) Link(&lists[1], g_linked++, Next(&r) & 0x100 ? &lists[2] : &lists[0], i, &r);
    for (i = 0; i < g_other; ++i) Link(&lists[2], g_linked++, &lists[0], i, &r);
    for (i = g_linked; i < NODE_COUNT; ++i) *(int *)(g_world.nodes[i] + 0x1c) = Key(-1, &r);
    *(BYTE **)(g_world.owner + 0x28) = g_world.segment; *(int *)(g_world.segment + 8) = g_base;
    if (g_side) {
        g_pEntityList = g_null ? 0 : &lists[1]; g_dwFrameCounter = g_frame;
        g_nRaceFinishCount = 0x11223344 ^ g_seed; g_bPlayerHasFinished = 0x5a; g_bEntityReleasePending = 0xa5;
        g_pEntityMidBandCursor = 0xdead0000; g_pEntityRearBandCursor = 0xdead0001; g_dwCameraLift = 0xdead0002;
        g_dwCameraPullback = 0xdead0003; g_dwEntityBandFrame = 0xdead0004;
    } else {
        *(ObjList **)(g_image + 0x6dcc8) = g_null ? 0 : &lists[1]; *(DWORD *)(g_image + 0xb7ecc) = g_frame;
        *(int *)(g_image + 0xc3df8) = 0x11223344 ^ g_seed; g_image[0xc3dfc] = 0x5a; g_image[0x977b8] = 0xa5;
        for (i = 0; i < 5; ++i) *(DWORD *)(g_image + g_bookkeepingRva[i]) = 0xdead0000 + i;
    }
}
static ObjNode *Linked(void)
{
    if (!g_linked) Fail("Entity case needs a linked node");
    return (ObjNode *)g_world.nodes[g_pick % g_linked];
}
static ObjNode *Loose(void) { return (ObjNode *)g_world.nodes[g_linked + g_pick % (NODE_COUNT - g_linked)]; }
static void Run(Snapshot *s)
{
    ObjList *lists = g_world.lists, *any = g_list == 4 ? 0 : &lists[g_list], *pool = &lists[g_list & 2];
    ObjNode *anchor;
    Seed(); memset(s, 0, sizeof(*s));
    switch (g_kind) {
    case 0: anchor = g_linked && (g_pick & 1) ? Linked() : lists[g_list % 3].pTail;
        if (g_side) LinkListNodeBefore(anchor, Loose());
        else ((void (__fastcall *)(ObjNode *, ObjNode *))(g_image + 0x38a20))(anchor, Loose()); break;
    case 1: if (g_side) AppendListNode(&lists[g_list % 3], Loose());
        else ((void (__fastcall *)(ObjList *, ObjNode *))(g_image + 0x38a60))(&lists[g_list % 3], Loose()); break;
    case 2: if (g_side) UnlinkListNode(Linked()); else ((void (__fastcall *)(ObjNode *))(g_image + 0x38a70))(Linked()); break;
    case 3: if (g_side) FreeListIfEmpty(&lists[g_list % 3]);
        else ((void (__fastcall *)(ObjList *))(g_image + 0x38b00))(&lists[g_list % 3]); break;
    case 4: s->result = (DWORD)(g_side ? InitializeList(any) : ((ObjList *(__fastcall *)(ObjList *))(g_image + 0x38b20))(any)); break;
    case 5: if (g_side) DestroyObjectPool(&lists[g_list & 3]);
        else ((void (__fastcall *)(ObjList *))(g_image + 0x38bd0))(&lists[g_list & 3]); break;
    case 6: if (g_side) ResetObjectPool(&lists[g_list & 3]); else ((void (__fastcall *)(ObjList *))(g_image + 0x38bf0))(&lists[g_list & 3]); break;
    case 7: if (g_side) ReturnNodeToPool(Linked()); else ((void (__fastcall *)(ObjNode *))(g_image + 0x38c20))(Linked()); break;
    case 8: if (g_side) ReturnAllNodesToPool(&lists[1 + (g_list & 1)]);
        else ((void (__fastcall *)(ObjList *))(g_image + 0x38c40))(&lists[1 + (g_list & 1)]); break;
    case 9: s->result = (DWORD)(g_side ? PopListTail(&lists[g_list % 3]) :
        ((ObjNode *(__fastcall *)(ObjList *))(g_image + 0x38a80))(&lists[g_list % 3])); break;
    case 10: if (g_side) InsertSortedListNode(&lists[g_list % 3], Loose(), g_key, (char)g_flag);
        else ((void (__fastcall *)(ObjList *, ObjNode *, int, char))(g_image + 0x38aa0))(&lists[g_list % 3], Loose(), g_key, (char)g_flag); break;
    case 11: s->result = (DWORD)(g_side ? AcquirePoolNode(&lists[g_list % 3]) :
        ((ObjNode *(__fastcall *)(ObjList *))(g_image + 0x38c10))(&lists[g_list % 3])); break;
    case 12: s->result = (DWORD)(g_side ? CreateObjectPool(g_size, g_number, any) :
        ((ObjList *(__fastcall *)(int, int, ObjList *))(g_image + 0x38b70))(g_size, g_number, any)); break;
    case 13: if (g_side) AddEntity((BYTE *)Loose()); else ((void (__fastcall *)(BYTE *))(g_image + 0x37bb0))((BYTE *)Loose()); break;
    case 14: s->result = (DWORD)(g_side ? AllocateEntity(pool, g_world.prototype, g_lane, g_z, g_world.owner) :
        ((BYTE *(__fastcall *)(ObjList *, BYTE *, int, int, BYTE *))(g_image + 0x38930))(pool, g_world.prototype, g_lane, g_z, g_world.owner)); break;
    case 15: s->result = (DWORD)(g_side ? CreateEntity(pool, g_world.prototype, g_lane, g_z, g_world.owner) :
        ((BYTE *(__fastcall *)(ObjList *, BYTE *, int, int, BYTE *))(g_image + 0x387a0))(pool, g_world.prototype, g_lane, g_z, g_world.owner)); break;
    case 16: if (g_side) InitializeEntitySystem(); else ((void (*)(void))(g_image + 0x37b20))(); break;
    case 17: if (g_side) ResetRaceFinishTracking(); else ((void (*)(void))(g_image + 0x377f0))(); break;
    }
    memcpy(&s->world, &g_world, sizeof(g_world));
    if (g_side) {
        s->list = (DWORD)g_pEntityList; s->frame = g_dwFrameCounter; s->finishes = g_nRaceFinishCount;
        s->recorded = g_bPlayerHasFinished; s->seeded = g_bEntityReleasePending;
        s->bookkeeping[0] = g_pEntityMidBandCursor; s->bookkeeping[1] = g_pEntityRearBandCursor; s->bookkeeping[2] = g_dwCameraLift;
        s->bookkeeping[3] = g_dwCameraPullback; s->bookkeeping[4] = g_dwEntityBandFrame;
    } else {
        int i;
        s->list = *(DWORD *)(g_image + 0x6dcc8); s->frame = *(DWORD *)(g_image + 0xb7ecc); s->finishes = *(int *)(g_image + 0xc3df8);
        s->recorded = g_image[0xc3dfc]; s->seeded = g_image[0x977b8];
        for (i = 0; i < 5; ++i) s->bookkeeping[i] = *(DWORD *)(g_image + g_bookkeepingRva[i]);
    }
}
static void Check(int kind)
{
    Snapshot *s = g_snapshots;
    unsigned int i;
    g_kind = kind; g_side = 0; Run(s); g_side = 1; Run(s + 1);
    if (memcmp(s, s + 1, sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], sizeof(g_events[0]))) {
        fprintf(stderr, "Entity mismatch kind=%d case=%d seed=%d keys=%d pool=%d live=%d other=%d pick=%d list=%d key=%x flag=%x size=%x number=%d fail=%d lane=%x z=%x base=%x frame=%lx null=%d counts=%d/%d\n",
            kind, g_cases, g_seed, g_keys, g_pool, g_live, g_other, g_pick, g_list, g_key, g_flag, g_size, g_number,
            g_fail, g_lane, g_z, g_base, g_frame, g_null, g_count[0], g_count[1]);
        for (i = 0; i < sizeof(*s); ++i) if (((BYTE *)s)[i] != ((BYTE *)(s + 1))[i]) {
            fprintf(stderr, "snapshot %u (world +%x): %x/%x\n", i, i - offsetof(Snapshot, world), ((BYTE *)s)[i], ((BYTE *)(s + 1))[i]); break;
        }
        for (i = 0; i < sizeof(g_events[0]); ++i) if (((BYTE *)g_events[0])[i] != ((BYTE *)g_events[1])[i]) {
            fprintf(stderr, "event %u: %x/%x\n", i, ((BYTE *)g_events[0])[i], ((BYTE *)g_events[1])[i]); break;
        }
        Fail("Retail and C entity/list behavior differ");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    static const int keys[] = {0x1c, 0, 4, 8, 0x0c, 0x10, 0x20, 0x1bc};
    static const int flags[] = {0, 1, 2, 0x7f, 0x80, 0xff};
    static const int sizes[] = {0x0c, 0x10, 0x14, 0x1c, 0x40, 0x1c0};
    static const int numbers[] = {-1, 0, 1, 2, 3, 7, 12, 0x7fffffff};
    static const int lanes[] = {0, 1, -1, 0x80, -0x100, 0x7fff, 0x7fffffff, (int)0x80000000};
    static const int zs[] = {0, 1, -1, 0x1234, 0x7fffffff, (int)0x80000000};
    static const int bases[] = {0, 5, -7, 0x7fffffff};
    static const DWORD frames[] = {0, 1, 0x7fffffff, 0x80000000, 0xffffffff, 0x12345678};
    int i, j, k, kind;
    if (argc != 2) Fail("Usage: ENTITYPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    if (*(DWORD *)(g_image + 0x6dcc8) || g_image[0x38c10] != 0xe9 ||
        *(int *)(g_image + 0x38c11) != 0x38a80 - 0x38c15) Fail("Entity list image state differs from retail");
    Hook(0x14910, PoolAlloc); Hook(0x14980, PoolFree); Hook(0x39b10, GetSurfaceHeightAtOffset);
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd0000);
    for (g_pool = 0; g_pool < 5; ++g_pool) for (g_live = 0; g_live < 7; ++g_live) for (g_other = 0; g_other < 4; ++g_other)
        for (g_pick = 0; g_pick < 6; ++g_pick) for (g_list = 0; g_list < 5; ++g_list) {
            g_seed = g_pool * 1000 + g_live * 100 + g_other * 10 + g_pick; g_keys = (g_pick + g_list) & 3;
            g_fail = g_list == 4 && (g_pick & 1);
            for (kind = 0; kind <= 11; ++kind) {
                if (kind == 10 || ((kind == 2 || kind == 7) && !(g_pool + g_live + g_other))) continue;
                Check(kind);
            }
        }
    g_fail = 0;
    for (g_list = 0; g_list < 3; ++g_list) for (g_live = 0; g_live < 10; ++g_live) for (g_keys = 0; g_keys < 4; ++g_keys)
        for (i = 0; i < 8; ++i) for (j = 0; j < 6; ++j) for (g_seed = 0; g_seed < 3; ++g_seed) {
            g_pool = g_seed + 1; g_other = g_live & 3; g_pick = g_seed * 5 + j; g_key = keys[i]; g_flag = flags[j]; Check(10);
        }
    g_key = 0x1c; g_flag = 1; g_pool = 2; g_other = 1;
    for (i = 0; i < 6; ++i) for (j = 0; j < 8; ++j) for (g_list = 0; g_list < 5; ++g_list)
        for (g_fail = 0; g_fail < 4; ++g_fail) for (g_seed = 0; g_seed < 2; ++g_seed) {
            g_size = sizes[i]; g_number = numbers[j]; g_live = g_seed * 3; Check(12);
        }
    g_fail = 0; g_list = 1;
    for (g_live = 0; g_live <= 10; ++g_live) for (g_keys = 0; g_keys < 4; ++g_keys) for (g_seed = 0; g_seed < 32; ++g_seed) {
        g_pick = g_seed; Check(13);
    }
    for (g_pool = 0; g_pool < 4; ++g_pool) for (g_live = 0; g_live < 6; ++g_live) for (i = 0; i < 8; ++i)
        for (j = 0; j < 6; ++j) for (k = 0; k < 6; ++k) for (g_list = 0; g_list < 4; g_list += 2) {
            g_seed = g_pool * 7 + g_live * 3 + i + k; g_keys = (i + j) & 3; g_other = (j + k) & 3; g_pick = i;
            g_lane = lanes[i]; g_z = zs[j]; g_frame = frames[k]; g_base = bases[(i + j + k) & 3];
            Check(14); Check(15);
        }
    for (g_null = 0; g_null < 2; ++g_null) for (g_fail = 0; g_fail < 2; ++g_fail) for (g_seed = 0; g_seed < 16; ++g_seed) {
        g_live = g_seed & 7; Check(16); Check(17);
    }
    printf("Entity/list: %d paired retail/C cases passed (pool allocator and surface height controlled)\n", g_cases);
    return 0;
}
