// Isolated racer-variant probe. Map an in-memory copy of the secondary executable;
// never run its entry point or open a file. Every callee is a shared test substitute
// on both sides: the reference's jump-table entries are redirected to them in its
// private copy, and verify.py links this driver with the ordinary BIKEPHYSICS and
// RACEREPLICATION objects. The joined object's broadcast entry is redirected in memory
// to the same substitute as the secondary entry. Both sides
// work on the same entities and tiles; only the globals live in two places.
#include "../../../tests/RETAIL.H"

void __fastcall UpdateRacerVerticalBasic(BYTE *pRacer);
void __fastcall SyncRacerPositionBasic(BYTE *pEntity);
void __fastcall BroadcastNetworkDirty(BYTE bTag, BYTE bRacer);
typedef void (__fastcall *EntityFn)(BYTE *);

#define VERTICAL_ADDRESS 0x0044bab0
#define SYNC_ADDRESS 0x00452420

#define BIKE_BYTES 0x32c
#define RIDER_BYTES 0x208
#define TILE_BYTES 0x164
#define KIND_BIKE 4
#define KIND_RIDER 8
#define RECORD_BYTES 24
#define SLOT_FIRST (-2)
#define SLOT_LAST 17
#define BANK_GUARD (-SLOT_FIRST * RECORD_BYTES)
#define BANK_BYTES ((SLOT_LAST + 1) * RECORD_BYTES)
#define BANK_WINDOW (BANK_GUARD + BANK_BYTES)
#define MOUNT_GUARD 16
#define MOUNT_BYTES 32
#define MOUNT_WINDOW (MOUNT_GUARD + MOUNT_BYTES)
// Long enough that a slot read as an unsigned byte still lands inside the probe's own array.
#define MOUNT_ARRAY 288
#define EVENTS 40
#define GUARD_PAGE 0x1000
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define INT_AT(p, offset) (*(int *)((BYTE *)(p) + (offset)))
#define PTR_AT(p, offset) (*(BYTE **)((BYTE *)(p) + (offset)))

// The globals the two objects name. The guards sit directly below their arrays; main checks it.
int DAT_0046dcd8;
BYTE *g_pPlayerRacer;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
DWORD g_dwFrameCounter;
BYTE g_abRiderGuard[BANK_GUARD] = {1};
BYTE g_abNetSendRiderPos[BANK_BYTES] = {1};
BYTE g_abBikeGuard[BANK_GUARD] = {1};
BYTE g_abNetSendBikePos[BANK_BYTES] = {1};
BYTE g_abMountGuard[MOUNT_GUARD] = {1};
BYTE g_abNetBikeMountState[MOUNT_ARRAY] = {1};

static struct World {
    BYTE abGuard0[64];
    BYTE abBike[BIKE_BYTES];
    BYTE abGuard1[64];
    BYTE abRider[RIDER_BYTES];
    BYTE abGuard2[0x140];
    BYTE abTileTo[TILE_BYTES];
    BYTE abGuard3[32];
    BYTE abTileFrom[TILE_BYTES];
    BYTE abGuard4[32];
    BYTE abNode[64];
    BYTE abSegment[64];
    BYTE abCourseNode[64];
    BYTE abCourseSegment[64];
    BYTE abGuard5[32];
} g_world, g_initial;

// Where each side keeps its globals.
struct Storage {
    int *pnContactBase;
    BYTE **ppPlayer;
    BYTE *pbJoined, *pbHost;
    BYTE *pRiderBank, *pBikeBank, *pMount;
};
static struct Storage g_storage[2];

struct Snapshot {
    DWORD dwFault, dwFaultAddress;
    int nEventCount, anEvents[EVENTS];
    int nContactBase;
    BYTE *pPlayer;
    BYTE bJoined, bHost;
    BYTE abRiderBank[BANK_WINDOW], abBikeBank[BANK_WINDOW], abMount[MOUNT_WINDOW];
    struct World world;
};
static struct Snapshot g_results[2];

static BYTE *g_ann;
static int g_side, g_procedure, g_family, g_case, g_capture;
static int g_anEvents[EVENTS], g_nEventCount;
static int g_anHeights[2], g_nHeightCalls, g_nImpactResult, g_nDisturb;
static DWORD g_dwFault, g_dwFaultAddress, g_seed, g_dwDisturbSeed;
static BYTE *g_pEntity;
// Two pages of the probe's own, the lower one unreadable, and whether this run may fault there. See GuardedRacer.
static BYTE *g_pGuard;
static int g_bGuarded;

static void Event(int nValue)
{
    if (g_nEventCount == EVENTS) Fail("Racer-variant trace overflow");
    g_anEvents[g_nEventCount++] = nValue;
}

// A pointer into the shared entities as its offset; -1 for null, -2 for anything else.
static int Where(const void *p)
{
    if ((BYTE *)p >= (BYTE *)&g_world && (BYTE *)p < (BYTE *)&g_world + sizeof(g_world)) {
        return (BYTE *)p - (BYTE *)&g_world;
    }
    return p ? -2 : -1;
}

static DWORD Hash(const void *pData, DWORD nBytes, DWORD dwValue)
{
    const BYTE *p = (const BYTE *)pData;
    while (nBytes--) dwValue = dwValue * 33 + *p++;
    return dwValue;
}

// Everything either procedure may have written by the time it calls out: the entities and this side's globals.
static int StateHash(void)
{
    const struct Storage *g = g_storage + g_side;
    DWORD dwValue = Hash(&g_world, sizeof(g_world), 5381);
    dwValue = Hash(g->pRiderBank - BANK_GUARD, BANK_WINDOW, dwValue);
    dwValue = Hash(g->pBikeBank - BANK_GUARD, BANK_WINDOW, dwValue);
    dwValue = Hash(g->pMount - MOUNT_GUARD, MOUNT_WINDOW, dwValue);
    dwValue = dwValue * 33 + *g->pnContactBase;
    dwValue = dwValue * 33 + Where(*g->ppPlayer);
    return (int)(dwValue * 33 + *g->pbJoined * 256 + *g->pbHost);
}

static DWORD NextDisturbance(void)
{
    g_dwDisturbSeed = g_dwDisturbSeed * 1664525 + 1013904223;
    return g_dwDisturbSeed >> 8;
}

enum { DISTURB_SURFACE = 1, DISTURB_AUDIO = 2, DISTURB_IMPACT = 4, DISTURB_OUTCOME = 8, DISTURB_THROW = 16 };

// A callee that rewrites what the vertical step works on: every word it reads, both tile pointers, the
// rider's bike, the kind, the tiles' shape and grade, and this side's two globals. The same sequence
// runs on both sides, so a value held across a call on one side and reloaded on the other shows.
static void Disturb(int nCallee)
{
    static const int offsets[] = {0x18, 0x20, 0x24, 0x28, 0xec, 0xf4, 0xfc, 0x11c, 0x12c, 0x138, 0x160, 0x168,
                                  0x16c, 0x170, 0x1b4, 0x1b8};
    static const int kinds[] = {KIND_BIKE, KIND_RIDER, KIND_BIKE, KIND_RIDER, 0x10};
    const struct Storage *g = g_storage + g_side;
    BYTE *e = g_pEntity;
    int i;
    if (!(g_nDisturb & nCallee)) return;
    for (i = 0; i < COUNT(offsets); ++i) INT_AT(e, offsets[i]) += (int)(NextDisturbance() % 7) - 3;
    if (NextDisturbance() % 3 == 0) INT_AT(e, 0xc4) = kinds[NextDisturbance() % COUNT(kinds)];
    PTR_AT(e, 0x13c) = NextDisturbance() & 1 ? g_world.abTileTo : g_world.abTileFrom;
    PTR_AT(e, 0x140) = NextDisturbance() & 1 ? g_world.abTileTo : g_world.abTileFrom;
    PTR_AT(e, 0x1c4) = NextDisturbance() & 1 ? g_world.abBike : g_world.abGuard2;
    g_world.abTileTo[0x3c] = (BYTE)(NextDisturbance() % 3);
    g_world.abTileFrom[0x3c] = (BYTE)(NextDisturbance() % 3);
    INT_AT(g_world.abTileTo, 0xbc) += (int)(NextDisturbance() % 5) - 2;
    INT_AT(g_world.abTileFrom, 0xbc) += (int)(NextDisturbance() % 5) - 2;
    *g->pnContactBase += (int)(NextDisturbance() % 5) - 2;
    switch (NextDisturbance() % 4) {
    case 0: *g->ppPlayer = 0; break;
    case 1: *g->ppPlayer = e; break;
    case 2: *g->ppPlayer = g_world.abBike; break;
    default: *g->ppPlayer = g_world.abGuard2; break;
    }
}

int __fastcall GetSurfaceHeightAtOffset(BYTE *pTile, int nLane, int nPosition)
{
    if (!g_capture || g_procedure || g_nHeightCalls == 2) Fail("Unexpected surface sample");
    Event(1); Event(Where(pTile)); Event(nLane); Event(nPosition); Event(StateHash());
    Disturb(DISTURB_SURFACE);
    return g_anHeights[g_nHeightCalls++];
}

void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity)
{
    if (!g_capture || g_procedure) Fail("Unexpected audio event");
    Event(2); Event(dwType); Event(Where(pPosition)); Event(Where(pVelocity)); Event(StateHash());
    Disturb(DISTURB_AUDIO);
}

char __fastcall ApplyBikeImpact(BYTE *pBike, int nHealthDamage, int nBikeDamage, int nReason)
{
    if (!g_capture || g_procedure) Fail("Unexpected bike impact");
    Event(3); Event(Where(pBike)); Event(nHealthDamage); Event(nBikeDamage); Event(nReason); Event(StateHash());
    Disturb(DISTURB_IMPACT);
    return (char)g_nImpactResult;
}

void __fastcall EndRaceWithOutcome(int nState, int nDelay)
{
    if (!g_capture || g_procedure) Fail("Unexpected race outcome");
    Event(4); Event(nState); Event(nDelay); Event(StateHash());
    Disturb(DISTURB_OUTCOME);
}

void __fastcall ThrowRiderFromBike(BYTE *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason)
{
    int i;
    if (!g_capture || g_procedure) Fail("Unexpected ejection");
    Event(5); Event(Where(pBike)); Event(nReason); Event(pRiderImpulse != pBikeImpulse);
    for (i = 0; i < 3; ++i) Event(pRiderImpulse[i]);
    for (i = 0; i < 3; ++i) Event(pBikeImpulse[i]);
    Event(StateHash());
    Disturb(DISTURB_THROW);
}

static void __fastcall ProbeBroadcastNetworkDirty(BYTE bTag, BYTE bRacer)
{
    if (!g_capture || !g_procedure) Fail("Unexpected dirty broadcast");
    Event(6); Event(bTag); Event(bRacer); Event(StateHash());
}

static void __fastcall IgnoreCookie(DWORD dwCookie) {}

static void Patch(DWORD dwAddress, DWORD dwTarget, void *pFunction)
{
    BYTE *p = g_ann + dwAddress - 0x00400000;
    if (p[0] != 0xe9 || dwAddress + 5 + *(DWORD *)(p + 1) != dwTarget) Fail("Secondary jump-table entry differs");
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

// The normal object now supplies this callee too. Change only its entry in the
// private probe process, leaving both measured publisher bodies untouched.
static void HookBroadcast(void)
{
    BYTE *p = (BYTE *)BroadcastNetworkDirty;
    DWORD dwProtection, dwRestored;
    // sub esp,4; mov al,[g_bIsNetworkHost], before any dirty-table access.
    if (memcmp(p, "\x83\xec\x04\xa0", 4) || *(DWORD *)(p + 4) != (DWORD)&g_bIsNetworkHost) {
        Fail("Rebuilt broadcast entry differs");
    }
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwProtection)) Fail("Cannot intercept rebuilt broadcast");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)ProbeBroadcastNetworkDirty - (DWORD)(p + 5);
    if (!VirtualProtect(p, 5, dwProtection, &dwRestored)) Fail("Cannot restore broadcast protection");
    if (!FlushInstructionCache(GetCurrentProcess(), p, 5)) Fail("Cannot flush broadcast interception");
}

static DWORD Next(void)
{
    g_seed = g_seed * 1664525 + 1013904223;
    return g_seed >> 8;
}

static int Pick(const int *pnPool, int nCount)
{
    return pnPool[Next() % nCount];
}

static int Small(int nSpan)
{
    return (int)(Next() % (2 * nSpan + 1)) - nSpan;
}

static void Scramble(void)
{
    DWORD i;
    BYTE *p = (BYTE *)&g_initial;
    for (i = 0; i < sizeof(g_initial); ++i) p[i] = (BYTE)(Next() >> 5);
}

static int Filter(EXCEPTION_POINTERS *p)
{
    g_dwFault = p->ExceptionRecord->ExceptionCode;
    g_dwFaultAddress = 0;
    if (g_dwFault == EXCEPTION_ACCESS_VIOLATION) {
        g_dwFaultAddress = p->ExceptionRecord->ExceptionInformation[1];
        if (g_dwFaultAddress < 0x10000) return EXCEPTION_EXECUTE_HANDLER;
        // A read below a guarded racer. Both sides run the same racer, so the address is the same.
        if (g_bGuarded && !p->ExceptionRecord->ExceptionInformation[0] &&
            g_dwFaultAddress - (DWORD)g_pGuard < GUARD_PAGE) return EXCEPTION_EXECUTE_HANDLER;
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (g_dwFault == EXCEPTION_INT_DIVIDE_BY_ZERO || g_dwFault == EXCEPTION_INT_OVERFLOW) return EXCEPTION_EXECUTE_HANDLER;
    return EXCEPTION_CONTINUE_SEARCH;
}

// ---- Vertical step ----

struct VerticalCase {
    int nStep, nHeightA, nHeightB, nOldHeight, nStepRise, nContact, nVerticalSpeed, nRise, nAccel, nSlack;
    int nBounceSpeed, nBounceScale, nSpeed, nGradeTo, nGradeFrom, nGravity, nRiseLimit, nSmooth;
    int nKind, nShape, nPlayer, nContactBase, nSkid, nOtherEntity;
};
static struct VerticalCase g_vertical;

// The comparisons' operands, with the wrapping arithmetic both compilers emit. Used to place cases on
// each boundary and to tally the paths; the verdict is always the paired comparison.
#define BOUNDARIES 9
struct Derived {
    int nShift, nRise, nClearance, nVelocity, nThreshold, nLandingRise, nLimit, nThrowLimit;
    int bGround, bLanding, bBounce, bTakeoff, bThrow;
};

static void Derive(const struct VerticalCase *c, struct Derived *d)
{
    DWORD dwShift = ((DWORD)c->nHeightA - (DWORD)c->nOldHeight) * 256 + (DWORD)c->nStepRise;
    DWORD dwRise = (DWORD)c->nVerticalSpeed * (DWORD)c->nStep - (c->nContact ? dwShift : (DWORD)c->nStepRise) +
                   (DWORD)c->nRise;
    d->nShift = (int)dwShift;
    d->nRise = (int)dwRise;
    d->nClearance = (int)(dwRise - (DWORD)c->nHeightB * 256);
    d->nVelocity = (int)((DWORD)c->nAccel * (DWORD)c->nStep + (DWORD)c->nVerticalSpeed);
    d->nThreshold = (int)(((DWORD)c->nStep * 4 - 3) * (DWORD)c->nSlack);
    d->nLandingRise = (int)((DWORD)c->nRise - (DWORD)c->nHeightB * 256);
    d->nLimit = (int)((DWORD)c->nGravity * (DWORD)c->nRiseLimit);
    d->nThrowLimit = (int)((DWORD)c->nStep * 0x4600);
    d->bGround = d->nThreshold >= d->nClearance;
    d->bLanding = d->nThreshold < d->nLandingRise;
    d->bBounce = d->bGround && d->bLanding && d->nVelocity < c->nBounceSpeed;
    d->bTakeoff = !d->bGround && d->nThreshold > c->nRise;
    d->bThrow = d->bTakeoff && d->nThrowLimit <= d->nClearance;
}

static const int g_anWide[] = {0, 1, -1, 2, -2, 3, 5, 16, 64, 100, -100, 255, 256, -256, 0x4600, -0x4600, 0x2000, -0x2000,
                               0x10000, -0x10000, 0x7fffffff, (int)0x80000000, (int)0x80000001, 0x7ffffffe, 0x12345678,
                               (int)0x9abcdef0, 99, 0x100000};
static const int g_anSteps[] = {1, 1, 1, 2, 3, 4, 16, 16, 5, 17, 0, -1, -2, 0x100};
static const int g_anKinds[] = {KIND_BIKE, KIND_BIKE, KIND_BIKE, KIND_RIDER, KIND_RIDER, 0x10, 0x20, 0x24, 0x104, 0};
static const int g_anShapes[] = {0, 1, 1, 2, 0x81};

static void RandomVertical(struct VerticalCase *c, int bWide)
{
    int *pn = (int *)c;
    int i;
    for (i = 0; i < sizeof(*c) / sizeof(int); ++i) {
        pn[i] = bWide ? (Next() % 4 ? Pick(g_anWide, COUNT(g_anWide)) : (int)(Next() << 8 ^ Next())) : Small(6);
    }
    c->nStep = bWide ? Pick(g_anSteps, COUNT(g_anSteps)) : Pick(g_anSteps, 9);
    c->nKind = Pick(g_anKinds, COUNT(g_anKinds));
    c->nShape = Pick(g_anShapes, COUNT(g_anShapes));
    c->nPlayer = Next() % 5;
    c->nContact = Next() % 3 ? (bWide ? Pick(g_anWide, COUNT(g_anWide)) : Small(3)) : 0;
    c->nSkid = Next() % 3 ? 0 : Small(100);
    c->nOtherEntity = Next() & 1;
    if (!bWide) {
        c->nSmooth = Next() % 2 ? Small(0x2400) : Small(40);
        c->nSpeed = Small(0x4000);
        c->nBounceScale = Small(600);
        c->nGradeTo = Small(300);
        c->nGradeFrom = Small(300);
        c->nContactBase = Next() % 4 ? 74 : Small(8);
    }
}

// Move one operand so the named comparison sits nDelta past equality, leaving the others moderate.
static void PlaceVertical(struct VerticalCase *c, int nBoundary, int nDelta)
{
    struct Derived d;
    static const int stepsNoFault[] = {1, 2, 3, 16, 5};
    RandomVertical(c, 0);
    c->nStep = nBoundary == 1 || nBoundary == 2 || nBoundary == 3 || nBoundary == 4 ? 1 : Pick(stepsNoFault, COUNT(stepsNoFault));
    Derive(c, &d);
    switch (nBoundary) {
    case 0:  // clearance against the contact threshold
        c->nRise += d.nThreshold + nDelta - d.nClearance;
        break;
    case 1:  // the landing test, on the ground
    case 2:  // the bounce speed, when landing
        c->nRise = d.nThreshold + (nBoundary == 1 ? nDelta : 1 + (int)(Next() % 4)) + c->nHeightB * 256;
        Derive(c, &d);
        c->nVerticalSpeed -= d.nClearance - (d.nThreshold - (int)(Next() % 3));
        if (nBoundary == 2) {
            Derive(c, &d);
            c->nBounceSpeed = d.nVelocity + nDelta;
        }
        break;
    case 3:  // the take-off test, in the air
    case 4:  // the rise limit, on take-off
        c->nRise = d.nThreshold + (nBoundary == 3 ? nDelta : -1 - (int)(Next() % 4));
        Derive(c, &d);
        c->nVerticalSpeed += d.nThreshold + 1 + (int)(Next() % 3) - d.nClearance;
        if (nBoundary == 4) {
            Derive(c, &d);
            c->nGravity = Next() & 1 ? 1 : -1;
            c->nRiseLimit = (d.nVelocity + nDelta) * c->nGravity;
        }
        break;
    case 5:  // the ejection clearance, on take-off
        c->nSlack = 1 + (int)(Next() % 40);
        Derive(c, &d);
        c->nRise = d.nThreshold - 1 - (int)(Next() % 4);
        Derive(c, &d);
        c->nStepRise += d.nClearance - (d.nThrowLimit + nDelta);
        break;
    case 6:  // the ground-contact floor, settling on the ground
        c->nBounceSpeed = (int)0x80000000;
        c->nRise += d.nThreshold - (int)(Next() % 3) - d.nClearance;
        c->nContactBase = nDelta - (((c->nGradeTo - c->nGradeFrom) * c->nSpeed) / 256) / 8;
        break;
    default: // the smoothing clamp: 7 the upper end, 8 the lower
        c->nBounceSpeed = (int)0x80000000;
        c->nRise += d.nThreshold - (int)(Next() % 3) - d.nClearance;
        c->nSmooth = (nBoundary == 7 ? 1 : -1) * (0x2000 + 0x2000 / 63 + nDelta);
        break;
    }
}

// The step divides the terrain shift: every divisor form, with the shift forced to each extreme.
static void DivideVertical(struct VerticalCase *c)
{
    static const int steps[] = {0, -1, 1, 16, 2, 3, -2, -16, 0x10000, 7};
    static const int shifts[] = {(int)0x80000000, (int)0x80000001, -1, 0, 1, 17, -17, 0x7fffffff, 1600, -1600};
    struct Derived d;
    RandomVertical(c, 0);
    c->nStep = steps[g_case % COUNT(steps)];
    Derive(c, &d);
    c->nStepRise = (int)((DWORD)c->nStepRise + (DWORD)shifts[(g_case / COUNT(steps)) % COUNT(shifts)] - (DWORD)d.nShift);
    c->nBounceSpeed = (int)0x80000000;
    Derive(c, &d);
    c->nRise = (int)((DWORD)c->nRise + (DWORD)d.nThreshold - Next() % 3 - (DWORD)d.nClearance);
}

// Callees that rewrite the racer under the procedure. A third of the cases disturb the surface samples on
// any path; a third reach the ejection with the impact, outcome or ejection callee disturbing; a third
// bounce the player with the audio callee disturbing.
static void DisturbVertical(struct VerticalCase *c)
{
    static const int kinds[] = {KIND_BIKE, KIND_RIDER};
    switch (g_case % 3) {
    case 0:
        RandomVertical(c, 0);
        g_nDisturb = DISTURB_SURFACE | (int)(Next() % 32);
        break;
    case 1:
        PlaceVertical(c, 5, (int)(Next() % 2));
        c->nKind = kinds[Next() % 2];
        c->nShape = Next() % 4 ? 1 : 0;
        g_nDisturb = (1 + (int)(Next() % 7)) * DISTURB_IMPACT;
        break;
    default:
        PlaceVertical(c, 2, 1);
        c->nPlayer = 1;
        g_nDisturb = DISTURB_AUDIO;
        break;
    }
}

static BYTE *VerticalEntity(const struct VerticalCase *c)
{
    if (c->nKind == KIND_BIKE) return g_initial.abBike;
    if (c->nKind == KIND_RIDER) return g_initial.abRider;
    return c->nOtherEntity ? g_initial.abBike : g_initial.abRider;
}

static BYTE *Live(BYTE *pInitial)
{
    return (BYTE *)&g_world + (pInitial - (BYTE *)&g_initial);
}

static void SetupVertical(const struct VerticalCase *c)
{
    BYTE *e = VerticalEntity(c);
    Scramble();
    INT_AT(e, 0x18) = c->nStep;
    INT_AT(e, 0x20) = c->nRise;
    INT_AT(e, 0x24) = c->nOldHeight;
    INT_AT(e, 0xc4) = c->nKind;
    INT_AT(e, 0xec) = c->nSpeed;
    INT_AT(e, 0xf4) = c->nVerticalSpeed;
    INT_AT(e, 0xfc) = c->nSmooth;
    INT_AT(e, 0x11c) = c->nAccel;
    INT_AT(e, 0x12c) = c->nStepRise;
    PTR_AT(e, 0x13c) = g_world.abTileFrom;
    PTR_AT(e, 0x140) = g_world.abTileTo;
    INT_AT(e, 0x160) = c->nContact;
    e[0x164] = (BYTE)c->nSkid;
    INT_AT(e, 0x168) = c->nBounceSpeed;
    INT_AT(e, 0x16c) = c->nSlack;
    INT_AT(e, 0x170) = c->nBounceScale;
    INT_AT(e, 0x1b4) = c->nGravity;
    INT_AT(e, 0x1b8) = c->nRiseLimit;
    PTR_AT(g_initial.abRider, 0x1c4) = g_world.abBike;
    g_initial.abTileTo[0x3c] = (BYTE)c->nShape;
    INT_AT(g_initial.abTileTo, 0xbc) = c->nGradeTo;
    INT_AT(g_initial.abTileFrom, 0xbc) = c->nGradeFrom;
    g_anHeights[0] = c->nHeightA;
    g_anHeights[1] = c->nHeightB;
    g_nImpactResult = c->nSkid;
}

static BYTE *VerticalPlayer(const struct VerticalCase *c)
{
    switch (c->nPlayer) {
    case 0: return 0;
    case 1: return Live(VerticalEntity(c));
    case 2: return g_world.abBike;
    case 3: return g_world.abRider;
    }
    return g_world.abTileTo;
}

// ---- Position publisher ----

struct SyncCase {
    int nJoined, nHost, nKind, nSlot, nMount, nZ, nLane, nRise, nHeading, nLean;
    int nTile, nId, nOffset, nFill, nGuard;
};
static struct SyncCase g_sync;

enum { TILE_NONE, TILE_PRESENT, TILE_NO_COURSE, TILE_NO_NODE, TILE_NO_SEGMENT, TILE_MODES };
enum { GUARD_NONE, GUARD_MOUNT, GUARD_POSITION };

// The publisher's stores never fault here, so only a read that faults shows what was stored before it. A
// racer laid across the guard boundary has its low fields unreadable and its high fields readable.
// GUARD_MOUNT: the bike a rider points at, readable from +0x300: its slot reads and its mount state does not.
// GUARD_POSITION: the entity itself, readable from +0x80: kind, bike, slot and mount state read and the
// position, the first of the five fields copied into the record, does not.
static BYTE *GuardedRacer(int nGuard)
{
    return g_pGuard + GUARD_PAGE - (nGuard == GUARD_MOUNT ? 0x300 : 0x80);
}

static const int g_anFlags[] = {0, 1, 0x80};
static const int g_anHostFlags[] = {0, 1, 2};
static const int g_anSyncKinds[] = {KIND_BIKE, KIND_RIDER, 0x10, 0x104};
static const int g_anSlots[] = {-2, -1, 0, 1, 7, 14, 15, 16, 17};
static const int g_anAngles[] = {0, 1, 0xffff, 0x10000, 0x7f0000, 0x7fffff, 0x800000, 0xfeffff, 0xff0000, 0xff0001,
                                 0xffffff, 0x1000000, 0x7fffffff, -1, -0x10000, (int)0x80000000};
static const int g_anIds[] = {0, 1, 2, 0x7f, 0x80, 0xff, 0x100, 0x101, -1, 0x12345601};
static const int g_anOffsets[] = {0, 1, 0xffffff, 0x1000000, 0x1234567, -1, (int)0x80000000, 0xabcdef};
static const int g_anMounts[] = {0, 1, 2, 0xff, 0x100, 0x1ff, -1, 0x12345678};

static void TypicalSync(struct SyncCase *c)
{
    c->nJoined = 1; c->nHost = 0; c->nKind = KIND_BIKE; c->nSlot = 3; c->nMount = 1;
    c->nZ = 0x123456; c->nLane = -700; c->nRise = 0x4321; c->nHeading = 0x345678; c->nLean = 0xfedcba;
    c->nTile = TILE_PRESENT; c->nId = 0x15; c->nOffset = 0x2345; c->nFill = g_case % 3; c->nGuard = GUARD_NONE;
}

static void ConfigureSync(struct SyncCase *c)
{
    int n = g_case;
    TypicalSync(c);
    switch (g_family) {
    case 0:  // every flag pair, kind, slot and tile source
        c->nJoined = g_anFlags[n % 3]; n /= 3;
        c->nHost = g_anHostFlags[n % 3]; n /= 3;
        c->nKind = g_anSyncKinds[n % 4]; n /= 4;
        c->nSlot = g_anSlots[n % 9]; n /= 9;
        c->nTile = n % 2;
        c->nMount = g_anMounts[g_case % COUNT(g_anMounts)];
        break;
    case 1:  // the two angle bytes
        c->nHeading = g_anAngles[n % 16]; n /= 16;
        c->nLean = g_anAngles[n % 16]; n /= 16;
        c->nKind = n % 2 ? KIND_RIDER : KIND_BIKE;
        break;
    case 2:  // the segment byte and the 24-bit offset, over each prefill
        c->nId = g_anIds[n % 10]; n /= 10;
        c->nOffset = g_anOffsets[n % 8]; n /= 8;
        c->nTile = n % 2; n /= 2;
        c->nKind = n % 2 ? KIND_RIDER : KIND_BIKE; n /= 2;
        c->nFill = n % 3;
        break;
    case 3:  // a missing course node, tile node or segment, with and without the network flags
        c->nTile = TILE_NO_COURSE + n % 3; n /= 3;
        c->nKind = g_anSyncKinds[n % 4]; n /= 4;
        c->nJoined = n % 2; n /= 2;
        c->nHost = n % 2; n /= 2;
        c->nSlot = g_anSlots[n % 9];
        break;
    case 4:  // everything at once
        c->nJoined = Next() % 4 ? Pick(g_anFlags, 3) : 0;
        c->nHost = Next() % 4 ? Pick(g_anHostFlags, 3) : 0;
        c->nKind = Pick(g_anSyncKinds, 4);
        c->nSlot = Pick(g_anSlots, 9);
        c->nMount = Pick(g_anMounts, COUNT(g_anMounts));
        c->nZ = (int)(Next() << 8 ^ Next());
        c->nLane = Pick(g_anWide, COUNT(g_anWide));
        c->nRise = (int)(Next() << 8 ^ Next());
        c->nHeading = Next() % 3 ? Pick(g_anAngles, 16) : (int)(Next() << 8 ^ Next());
        c->nLean = Next() % 3 ? Pick(g_anAngles, 16) : (int)(Next() << 8 ^ Next());
        c->nTile = Next() % 16 ? (int)(Next() % 2) : TILE_NO_COURSE + (int)(Next() % 3);
        c->nId = Next() % 2 ? Pick(g_anIds, 10) : (int)(Next() << 8 ^ Next());
        c->nOffset = Next() % 2 ? Pick(g_anOffsets, 8) : (int)(Next() << 8 ^ Next());
        c->nFill = Next() % 3;
        break;
    default: // a guarded racer: the mount-state read or the position read faults, over each kind, slot, mount and prefill
        c->nGuard = GUARD_MOUNT + n % 2; n /= 2;
        c->nKind = g_anSyncKinds[c->nGuard == GUARD_MOUNT ? 1 + n % 4 % 3 : n % 4]; n /= 4;
        c->nSlot = g_anSlots[n % 9]; n /= 9;
        c->nMount = g_anMounts[n % COUNT(g_anMounts)]; n /= COUNT(g_anMounts);
        c->nFill = n % 3;
        c->nJoined = c->nFill != 1;
        c->nHost = c->nFill != 0;
        break;
    }
}

static BYTE *SyncEntity(const struct SyncCase *c)
{
    return c->nKind == KIND_BIKE ? g_initial.abBike : g_initial.abRider;
}

static void SetupSync(const struct SyncCase *c)
{
    BYTE *e = SyncEntity(c), *pBike = g_initial.abBike, *pRider = g_initial.abRider;
    Scramble();
    INT_AT(pBike, 0xc4) = KIND_BIKE;
    INT_AT(pRider, 0xc4) = c->nKind == KIND_BIKE ? KIND_RIDER : c->nKind;
    PTR_AT(pRider, 0x1c4) = g_world.abBike;
    INT_AT(e, 0x1c) = c->nZ;
    INT_AT(e, 0x20) = c->nRise;
    INT_AT(e, 0x28) = c->nLane;
    INT_AT(e, 0x5c) = c->nHeading;
    INT_AT(e, 0x60) = c->nLean;
    pBike[0x328] = (BYTE)c->nSlot;
    INT_AT(pBike, 0x2f4) = c->nMount;
    // The rider's own tile word is the opposite of its bike's: only the bike's may be read.
    PTR_AT(pBike, 0x2c) = c->nTile == TILE_PRESENT || c->nTile >= TILE_NO_NODE ? g_world.abTileTo : 0;
    PTR_AT(pRider, 0x2c) = PTR_AT(pBike, 0x2c) ? 0 : g_world.abTileFrom;
    PTR_AT(g_initial.abTileTo, 0) = c->nTile == TILE_NO_NODE ? 0 : g_world.abNode;
    INT_AT(g_initial.abTileTo, 4) = c->nOffset;
    PTR_AT(g_initial.abTileFrom, 0) = g_world.abCourseNode;
    INT_AT(g_initial.abTileFrom, 4) = ~c->nOffset;
    PTR_AT(g_initial.abNode, 0x10) = c->nTile == TILE_NO_SEGMENT ? 0 : g_world.abSegment;
    INT_AT(g_initial.abSegment, 0x30) = c->nId;
    PTR_AT(pBike, 0x304) = c->nTile == TILE_NO_COURSE ? 0 : g_world.abCourseNode;
    INT_AT(pBike, 0x308) = c->nTile == TILE_PRESENT ? ~c->nOffset : c->nOffset;
    PTR_AT(g_initial.abCourseNode, 0x10) = g_world.abCourseSegment;
    INT_AT(g_initial.abCourseSegment, 0x30) = c->nTile == TILE_PRESENT ? ~c->nId : c->nId;
    if (c->nGuard) {
        BYTE *pGuarded = GuardedRacer(c->nGuard);
        memset(g_pGuard + GUARD_PAGE, 0xa5, GUARD_PAGE);
        if (c->nGuard == GUARD_MOUNT) {
            pGuarded[0x328] = (BYTE)c->nSlot;
            PTR_AT(pRider, 0x1c4) = pGuarded;
        } else {
            INT_AT(pGuarded, 0xc4) = c->nKind;
            PTR_AT(pGuarded, 0x1c4) = g_world.abBike;
            pGuarded[0x328] = (BYTE)c->nSlot;
            INT_AT(pGuarded, 0x2f4) = c->nMount;
        }
    }
}

static void FillWindow(BYTE *p, DWORD nBytes, int nFill)
{
    DWORD i;
    for (i = 0; i < nBytes; ++i) p[i] = nFill == 0 ? 0 : nFill == 1 ? 0xff : (BYTE)(i * 29 + 7);
}

// ---- Both procedures ----

static void Run(struct Snapshot *s)
{
    struct Storage *g = g_storage + g_side;
    BYTE *e;
    memcpy(&g_world, &g_initial, sizeof(g_world));
    memset(g_anEvents, 0, sizeof(g_anEvents));
    g_nEventCount = g_nHeightCalls = 0;
    g_dwFault = g_dwFaultAddress = 0;
    g_dwDisturbSeed = 0x0badf00d + g_case * 2654435 + g_family;
    FillWindow(g->pRiderBank - BANK_GUARD, BANK_WINDOW, g_procedure ? g_sync.nFill : 2);
    FillWindow(g->pBikeBank - BANK_GUARD, BANK_WINDOW, g_procedure ? g_sync.nFill : 2);
    FillWindow(g->pMount - MOUNT_GUARD, MOUNT_WINDOW, g_procedure ? g_sync.nFill : 2);
    g_bGuarded = g_procedure && g_sync.nGuard;
    if (g_procedure) {
        e = g_sync.nGuard == GUARD_POSITION ? GuardedRacer(GUARD_POSITION) : Live(SyncEntity(&g_sync));
        *g->pnContactBase = 74;
        *g->ppPlayer = g_world.abBike;
        *g->pbJoined = (BYTE)g_sync.nJoined;
        *g->pbHost = (BYTE)g_sync.nHost;
    } else {
        e = Live(VerticalEntity(&g_vertical));
        *g->pnContactBase = g_vertical.nContactBase;
        *g->ppPlayer = VerticalPlayer(&g_vertical);
        *g->pbJoined = 1;
        *g->pbHost = 1;
    }
    g_dwFrameCounter = 0x13572468;
    g_pEntity = e;
    g_capture = 1;
    __try {
        if (g_procedure) {
            if (g_side) SyncRacerPositionBasic(e);
            else ((EntityFn)(g_ann + SYNC_ADDRESS - 0x00400000))(e);
        } else {
            if (g_side) UpdateRacerVerticalBasic(e);
            else ((EntityFn)(g_ann + VERTICAL_ADDRESS - 0x00400000))(e);
        }
    } __except (Filter(GetExceptionInformation())) {
    }
    g_capture = 0;
    memset(s, 0, sizeof(*s));
    s->dwFault = g_dwFault;
    s->dwFaultAddress = g_dwFaultAddress;
    s->nEventCount = g_nEventCount;
    memcpy(s->anEvents, g_anEvents, sizeof(g_anEvents));
    s->nContactBase = *g->pnContactBase;
    s->pPlayer = *g->ppPlayer;
    s->bJoined = *g->pbJoined;
    s->bHost = *g->pbHost;
    memcpy(s->abRiderBank, g->pRiderBank - BANK_GUARD, BANK_WINDOW);
    memcpy(s->abBikeBank, g->pBikeBank - BANK_GUARD, BANK_WINDOW);
    memcpy(s->abMount, g->pMount - MOUNT_GUARD, MOUNT_WINDOW);
    memcpy(&s->world, &g_world, sizeof(g_world));
}

static int HasEvent(const struct Snapshot *s, int nType)
{
    static const int sizes[] = {0, 5, 5, 6, 4, 11, 4};
    int i = 0;
    while (i < s->nEventCount) {
        if (s->anEvents[i] == nType) return 1;
        if (s->anEvents[i] < 1 || s->anEvents[i] > 6) Fail("Malformed racer-variant trace");
        i += sizes[s->anEvents[i]];
    }
    return 0;
}

static void Mismatch(void)
{
    const BYTE *a = (const BYTE *)g_results, *b = (const BYTE *)(g_results + 1);
    DWORD i;
    for (i = 0; i < sizeof(*g_results) && a[i] == b[i]; ++i) {}
    fprintf(stderr, "Racer-variant mismatch procedure=%s family=%d case=%d faults=%lx/%lx events=%d/%d first byte %lu "
            "(events at %lu, banks at %lu, entities at %lu): %02x/%02x\n",
            g_procedure ? "sync" : "vertical", g_family, g_case, g_results[0].dwFault, g_results[1].dwFault,
            g_results[0].nEventCount, g_results[1].nEventCount, i,
            (DWORD)((BYTE *)g_results[0].anEvents - a), (DWORD)(g_results[0].abRiderBank - a),
            (DWORD)((BYTE *)&g_results[0].world - a), a[i], b[i]);
    for (i = 0; i < EVENTS; ++i) {
        if (g_results[0].anEvents[i] != g_results[1].anEvents[i]) {
            fprintf(stderr, "First event difference at %lu: %d / %d\n", i, g_results[0].anEvents[i], g_results[1].anEvents[i]);
            break;
        }
    }
    Fail("Secondary binary and racer-variant hypothesis disagree");
}

static void Pair(void)
{
    g_side = 0; Run(g_results);
    g_side = 1; Run(g_results + 1);
    if (memcmp(g_results, g_results + 1, sizeof(*g_results))) Mismatch();
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Racer-variant probe crash: side=%d procedure=%d family=%d case=%d pc=%p code=%lx\n",
            g_side, g_procedure, g_family, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

enum { V_CASES, V_GROUND, V_BOUNCE, V_SETTLE, V_SKID, V_RISING, V_TAKEOFF, V_CAPPED, V_AUDIO, V_BIKE_THROW, V_RIDER_THROW,
       V_IMPACT, V_OUTCOME, V_DIVIDE_ZERO, V_DIVIDE_OVERFLOW, V_EQUAL_CLEARANCE, V_EQUAL_LANDING, V_EQUAL_BOUNCE,
       V_EQUAL_TAKEOFF, V_EQUAL_LIMIT, V_EQUAL_THROW, V_ZERO_CONTACT, V_FLOORED_CONTACT, V_CLAMP_HIGH, V_CLAMP_LOW,
       V_UNGATED, V_DISTURBED, V_DISTURBED_SAMPLE, V_DISTURBED_THROW, V_DISTURBED_AUDIO, V_TALLIES };
enum { S_CASES, S_PUBLISHED, S_SKIPPED, S_BIKE, S_RIDER, S_COURSE, S_NEGATIVE_SLOT, S_WRAPPED_SLOT, S_CLAMPED_ANGLE,
       S_EDGE_ANGLE, S_FAULT, S_GUARD_MOUNT, S_GUARD_POSITION, S_TALLIES };
static int g_anVertical[V_TALLIES], g_anSync[S_TALLIES];

static void TallyVertical(void)
{
    const struct Snapshot *s = g_results;
    const struct VerticalCase *c = &g_vertical;
    const BYTE *e = (const BYTE *)&s->world + (VerticalEntity(c) - (BYTE *)&g_initial);
    struct Derived d;
    int nContact;
    Derive(c, &d);
    ++g_anVertical[V_CASES];
    if (s->dwFault == EXCEPTION_ACCESS_VIOLATION) Fail("Unexpected access fault in the vertical step");
    if (g_nDisturb) {
        // The operands above no longer describe the run; only what the callees saw is tallied.
        ++g_anVertical[V_DISTURBED];
        g_anVertical[V_DISTURBED_SAMPLE] += (g_nDisturb & DISTURB_SURFACE) != 0;
        g_anVertical[V_DISTURBED_THROW] += HasEvent(s, 5);
        g_anVertical[V_DISTURBED_AUDIO] += HasEvent(s, 2);
        return;
    }
    if (s->dwFault == EXCEPTION_INT_DIVIDE_BY_ZERO) ++g_anVertical[V_DIVIDE_ZERO];
    if (s->dwFault == EXCEPTION_INT_OVERFLOW) ++g_anVertical[V_DIVIDE_OVERFLOW];
    g_anVertical[V_GROUND] += d.bGround;
    g_anVertical[V_BOUNCE] += d.bBounce;
    g_anVertical[V_SETTLE] += d.bGround && !d.bBounce;
    g_anVertical[V_SKID] += d.bGround && !d.bBounce && d.bLanding;
    g_anVertical[V_RISING] += !d.bGround && !d.bTakeoff;
    g_anVertical[V_TAKEOFF] += d.bTakeoff;
    g_anVertical[V_CAPPED] += d.bTakeoff && d.nLimit < d.nVelocity;
    g_anVertical[V_AUDIO] += HasEvent(s, 2);
    g_anVertical[V_BIKE_THROW] += HasEvent(s, 5) && c->nKind == KIND_BIKE;
    g_anVertical[V_RIDER_THROW] += HasEvent(s, 5) && c->nKind == KIND_RIDER;
    g_anVertical[V_IMPACT] += HasEvent(s, 3);
    g_anVertical[V_OUTCOME] += HasEvent(s, 4);
    g_anVertical[V_EQUAL_CLEARANCE] += d.nThreshold == d.nClearance;
    g_anVertical[V_EQUAL_LANDING] += d.bGround && d.nThreshold == d.nLandingRise;
    g_anVertical[V_EQUAL_BOUNCE] += d.bGround && d.bLanding && d.nVelocity == c->nBounceSpeed;
    g_anVertical[V_EQUAL_TAKEOFF] += !d.bGround && d.nThreshold == c->nRise;
    g_anVertical[V_EQUAL_LIMIT] += d.bTakeoff && d.nLimit == d.nVelocity;
    g_anVertical[V_EQUAL_THROW] += d.bTakeoff && d.nThrowLimit == d.nClearance;
    g_anVertical[V_UNGATED] += !c->nContact && c->nHeightA != c->nOldHeight;
    if (d.bGround && !d.bBounce && !s->dwFault) {
        nContact = INT_AT(e, 0x160);
        g_anVertical[V_ZERO_CONTACT] += !nContact;
        g_anVertical[V_FLOORED_CONTACT] += !nContact && (((c->nGradeTo - c->nGradeFrom) * c->nSpeed) / 256) / 8 + c->nContactBase < 0;
    }
    if (!s->dwFault) {
        g_anVertical[V_CLAMP_HIGH] += INT_AT(e, 0xfc) == 0x2000;
        g_anVertical[V_CLAMP_LOW] += INT_AT(e, 0xfc) == -0x2000;
    }
}

// What the secondary side had stored when a guarded read faulted: the first record byte, the mount state only
// once the position read is the one that faults, and no other byte of either bank or of the mount table.
static void CheckGuarded(const struct Snapshot *s, const struct SyncCase *c)
{
    static BYTE abFill[BANK_WINDOW];
    const BYTE *pBank = c->nKind == KIND_BIKE ? s->abBikeBank : s->abRiderBank;
    const BYTE *pOther = c->nKind == KIND_BIKE ? s->abRiderBank : s->abBikeBank;
    int nFirst = BANK_GUARD + c->nSlot * RECORD_BYTES, nMount = MOUNT_GUARD + c->nSlot, i;
    if (s->dwFault != EXCEPTION_ACCESS_VIOLATION ||
        s->dwFaultAddress != (DWORD)GuardedRacer(c->nGuard) + (c->nGuard == GUARD_MOUNT ? 0x2f4 : 0x1c)) {
        Fail("The guarded read is not the one that faulted");
    }
    FillWindow(abFill, BANK_WINDOW, c->nFill);
    if (pBank[nFirst] != (BYTE)((((c->nKind != KIND_BIKE) + 1) << 4) | (c->nSlot & 15))) Fail("Guarded fault: first record byte");
    for (i = 0; i < BANK_WINDOW; ++i) {
        if ((i != nFirst && pBank[i] != abFill[i]) || pOther[i] != abFill[i]) Fail("Guarded fault: a later record byte is stored");
    }
    for (i = 0; i < MOUNT_WINDOW; ++i) {
        if (s->abMount[i] != (c->nGuard == GUARD_POSITION && i == nMount ? (BYTE)c->nMount : abFill[i])) {
            Fail("Guarded fault: the mount table");
        }
    }
    ++g_anSync[c->nGuard == GUARD_MOUNT ? S_GUARD_MOUNT : S_GUARD_POSITION];
}

static void TallySync(void)
{
    const struct Snapshot *s = g_results;
    const struct SyncCase *c = &g_sync;
    int bActive = (c->nJoined | c->nHost) & 0xff;
    ++g_anSync[S_CASES];
    if (s->dwFault && s->dwFault != EXCEPTION_ACCESS_VIOLATION) Fail("Unexpected arithmetic fault in the publisher");
    if (HasEvent(s, 6) != (bActive && !s->dwFault)) Fail("The publisher's broadcast does not follow the network flags");
    g_anSync[S_PUBLISHED] += HasEvent(s, 6);
    g_anSync[S_SKIPPED] += !bActive;
    if (c->nGuard) CheckGuarded(s, c);
    else g_anSync[S_FAULT] += s->dwFault != 0;
    if (!HasEvent(s, 6)) return;
    g_anSync[S_BIKE] += c->nKind == KIND_BIKE;
    g_anSync[S_RIDER] += c->nKind != KIND_BIKE;
    g_anSync[S_COURSE] += c->nTile == TILE_NONE;
    g_anSync[S_NEGATIVE_SLOT] += c->nSlot < 0;
    g_anSync[S_WRAPPED_SLOT] += c->nSlot > 15;
    g_anSync[S_CLAMPED_ANGLE] += c->nHeading > 0xff0000 || c->nLean > 0xff0000;
    g_anSync[S_EDGE_ANGLE] += c->nHeading == 0xff0000 || c->nLean == 0xff0000;
}

int main(int argc, char **argv)
{
    static const int verticalCounts[] = {12000, 12000, BOUNDARIES * 3 * 240, 2000, 9000};
    static const int syncCounts[] = {3 * 3 * 4 * 9 * 2, 16 * 16 * 2, 10 * 8 * 2 * 2 * 3, 3 * 4 * 2 * 2 * 9, 8000, 2 * 4 * 9 * 8 * 3};
    DWORD dwProtection;
    int i;
    if (argc != 2) Fail("Usage: RACERVARIANTPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_pGuard = (BYTE *)VirtualAlloc(0, 2 * GUARD_PAGE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_pGuard || !VirtualProtect(g_pGuard, GUARD_PAGE, PAGE_NOACCESS, &dwProtection)) Fail("Cannot set up the guarded racer");
    if (g_abRiderGuard + BANK_GUARD != g_abNetSendRiderPos || g_abBikeGuard + BANK_GUARD != g_abNetSendBikePos ||
        g_abMountGuard + MOUNT_GUARD != g_abNetBikeMountState) Fail("The probe's guards are not below their arrays");
    g_ann = MapTestImage(argv[1], 0);
    if (g_ann[VERTICAL_ADDRESS - 0x00400000] != 0x55 || g_ann[SYNC_ADDRESS - 0x00400000] != 0x55 ||
        *(int *)(g_ann + 0x00196610) != 74) Fail("Secondary racer procedures differ");
    Patch(0x00403ba2, 0x0044cf10, GetSurfaceHeightAtOffset);
    Patch(0x00402a6d, 0x00446c70, QueueAudioEvent);
    Patch(0x00403d96, 0x00413610, ApplyBikeImpact);
    Patch(0x00405a01, 0x0042b590, EndRaceWithOutcome);
    Patch(0x004053fd, 0x00414320, ThrowRiderFromBike);
    Patch(0x004022a2, 0x00451110, ProbeBroadcastNetworkDirty);
    Patch(0x00402c98, 0x0048851c, IgnoreCookie);
    HookBroadcast();
    g_storage[0].pnContactBase = (int *)(g_ann + 0x00196610);
    g_storage[0].ppPlayer = (BYTE **)(g_ann + 0x001a69ec);
    g_storage[0].pbJoined = g_ann + 0x00218059;
    g_storage[0].pbHost = g_ann + 0x0021805a;
    g_storage[0].pRiderBank = g_ann + 0x00215680;
    g_storage[0].pBikeBank = g_ann + 0x00215980;
    g_storage[0].pMount = g_ann + 0x001c5bb8;
    g_storage[1].pnContactBase = &DAT_0046dcd8;
    g_storage[1].ppPlayer = &g_pPlayerRacer;
    g_storage[1].pbJoined = &g_bHasJoinedNetwork;
    g_storage[1].pbHost = &g_bIsNetworkHost;
    g_storage[1].pRiderBank = g_abNetSendRiderPos;
    g_storage[1].pBikeBank = g_abNetSendBikePos;
    g_storage[1].pMount = g_abNetBikeMountState;

    g_procedure = 0;
    for (g_family = 0; g_family < COUNT(verticalCounts); ++g_family) {
        for (g_case = 0; g_case < verticalCounts[g_family]; ++g_case) {
            g_seed = 0x2468ace1 + g_family * 7919 + g_case * 104729;
            g_nDisturb = 0;
            switch (g_family) {
            case 0: RandomVertical(&g_vertical, 1); break;
            case 1: RandomVertical(&g_vertical, 0); break;
            case 2: PlaceVertical(&g_vertical, g_case % BOUNDARIES, (g_case / BOUNDARIES) % 3 - 1); break;
            case 3: DivideVertical(&g_vertical); break;
            default: DisturbVertical(&g_vertical); break;
            }
            SetupVertical(&g_vertical);
            Pair();
            TallyVertical();
        }
    }
    g_procedure = 1;
    g_nDisturb = 0;
    for (g_family = 0; g_family < COUNT(syncCounts); ++g_family) {
        for (g_case = 0; g_case < syncCounts[g_family]; ++g_case) {
            g_seed = 0x13579bdf + g_family * 7919 + g_case * 104729;
            ConfigureSync(&g_sync);
            SetupSync(&g_sync);
            Pair();
            TallySync();
        }
    }
    printf("PASS: %d paired secondary/racer-variant cases.\n", g_anVertical[V_CASES] + g_anSync[S_CASES]);
    printf("vertical:");
    for (i = 0; i < V_TALLIES; ++i) printf(" %d", g_anVertical[i]);
    printf("\nsync:");
    for (i = 0; i < S_TALLIES; ++i) printf(" %d", g_anSync[i]);
    printf("\n");
    return 0;
}
