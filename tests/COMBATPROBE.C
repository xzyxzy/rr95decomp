#include "RETAIL.H"
#include "../src/ANIMCHAN.H"
#include "../src/ATTACKANIM.H"
#include "../src/RACEWIRE.H"
#include "../src/RACERCONTROL.H"
#include <limits.h>

struct Racer *g_pCopRacer;
BYTE g_abLocalPlayer[32];
extern DWORD g_dwGameMode;
extern int g_dwFixedRandomSeed;

BYTE g_abNetRecvInput[0x180];
BYTE g_abNetSendBikePos[0x180];
struct NetworkTables g_NetworkTables;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
DWORD g_dwFrameCounter;
char __fastcall IsAttackAnimLeftSide(BYTE *);
char __fastcall IsAttackAnimRightSide(BYTE *);
char __fastcall IsAttackAnimBackhandOrKick(BYTE *);
char __fastcall ValidateCombatHit(struct Entity *, struct Entity *, BYTE, int);
void __fastcall SetWeaponHandoverPending(int, BYTE);
void __fastcall PublishWeaponHandover(BYTE *, BYTE *);
void __fastcall ApplyAttitudeDelta(BYTE *, BYTE *, char);
BYTE *__fastcall FindCombatTarget(BYTE *);
void __fastcall StartRiderAttack(BYTE *, BYTE *, BYTE);
BYTE *__fastcall FindNearestEntityOfKind(BYTE *, DWORD, int);
DWORD __fastcall TakeReceivedRacerInput(BYTE *);
char __fastcall SetRacerAnimation(AnimChannel *, signed char);
char __fastcall SetRacerNextAnimation(AnimChannel *, signed char);

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
#define INPUT (g_side ? g_abNetRecvInput : g_image + 0xc3810)
#define HANDOVER (g_side ? g_abNetSendBikePos : g_image + 0xc3b30)
#define DIRTY (g_side ? (BYTE *)&g_NetworkTables : g_image + 0x98118)
#define HANDOVER_PENDING (g_side ? g_NetworkTables.abWeaponHandoverPending : g_image + 0x98cd8)

typedef struct World {
    BYTE bikes[9][0x32c], riders[9][0x208], tiles[9][0x164];
    BYTE specs[3][0x1800];
    AnimFrame frames[ANIMATION_MAP_WORDS];
    AnimFrame *sequences[ANIMATION_MAP_WORDS];
} World;
static World g_world, g_saved;
static BYTE *g_image;
static BYTE g_savedInput[0x180], g_savedHandover[0x180], g_savedDirty[0xc90];
static DWORD g_random, g_result[4], g_savedResult[4];
static int g_side, g_seed, g_cases;
static const char *g_label;
int __fastcall ApplyBikeImpact(int a0, int a1, int a2, int a3) { Fail("Unexpected ApplyBikeImpact"); return 0; }
int __fastcall ApplyReceivedRiderEjection(int a0) { Fail("Unexpected ApplyReceivedRiderEjection"); return 0; }
int __fastcall CalculateCorneringSpeed(int a0) { Fail("Unexpected CalculateCorneringSpeed"); return 0; }
int __fastcall PredictRemoteRacerState(int a0, int a1) { Fail("Unexpected PredictRemoteRacerState"); return 0; }
int __fastcall EndRaceWithOutcome(int a0, int a1) { Fail("Unexpected EndRaceWithOutcome"); return 0; }
int __fastcall GetCameraScrollBase(int a0) { Fail("Unexpected GetCameraScrollBase"); return 0; }
int __fastcall HandleRacerStateCombatFollow(int a0) { Fail("Unexpected HandleRacerStateCombatFollow"); return 0; }
int __fastcall IntegrateBikeLeanAngle(int a0, int a1, int a2) { Fail("Unexpected IntegrateBikeLeanAngle"); return 0; }
int __fastcall LoadRacerPositionData(int a0, int a1) { Fail("Unexpected LoadRacerPositionData"); return 0; }
int __fastcall QueueAudioEvent(int a0, int a1, int a2) { Fail("Unexpected QueueAudioEvent"); return 0; }
int __fastcall PoolAlloc(int a0) { Fail("Unexpected PoolAlloc"); return 0; }
int __fastcall ReleaseGameResources(int a0) { Fail("Unexpected ReleaseGameResources"); return 0; }
int __fastcall ApplyReceivedRemount(int a0) { Fail("Unexpected ApplyReceivedRemount"); return 0; }
void __fastcall ResetRiderState(struct Racer *pBike) { Fail("Unexpected ResetRiderState"); }
int __fastcall SetLaneCruiseTargets(int a0) { Fail("Unexpected SetLaneCruiseTargets"); return 0; }
int __fastcall SetRacerStartPosition(int a0, int a1) { Fail("Unexpected SetRacerStartPosition"); return 0; }
int __fastcall SpawnCopRacer(int a0, int a1) { Fail("Unexpected SpawnCopRacer"); return 0; }
void __fastcall UpdateRemoteFallenRiderWalk(struct Racer *pBike) { Fail("Unexpected UpdateRemoteFallenRiderWalk"); }
int __fastcall UpdateOpponentBehavior(int a0) { Fail("Unexpected UpdateOpponentBehavior"); return 0; }
void ResetCopAfterBust(void) { Fail("Unexpected ResetCopAfterBust"); }
int g_abBikeSpecDataTable;
int g_abNetRecvEjection;
int g_abNetRecvRemount;
signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];
int g_adwJitteredRacerSpecs;
int g_anCameraFrame;
int g_bDemoMode;
int g_bJoystickEnabled;
int g_bPlayerFinishPlace;
int g_nJoySteerAxis;
int g_nJoyThrottleAxis;
int g_nRaceEndDelay;
int g_nGameRaceState;
struct Racer *g_pPlayerRacer;

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Combat %s seed=%d side=%d case=%d\n", g_label, g_seed, g_side, g_cases);
        Fail(message);
    }
}

static DWORD Next(void)
{
    g_random = g_random * 1664525UL + 1013904223UL;
    return g_random;
}

static int Value(void)
{
    static const int values[] = {INT_MIN, INT_MIN + 1, -0x100001, -0x100000, -0xfffff,
        -1, 0, 1, 0xfffff, 0x100000, 0x100001, INT_MAX};
    DWORD choice = Next();
    return choice & 1 ? values[(choice >> 8) % COUNT(values)] : (int)Next();
}

static void Reset(void)
{
    DWORD i;
    int j;
    g_random = g_seed + 0x31415926;
    for (i = 0; i < sizeof(g_world) / 4; ++i) ((DWORD *)&g_world)[i] = Next();
    for (i = 0; i < sizeof(g_abNetRecvInput) / 4; ++i) ((DWORD *)INPUT)[i] = Next();
    memset(g_result, 0, sizeof(g_result));
    memset(HANDOVER, 0xa5, sizeof(g_abNetSendBikePos));
    memset(DIRTY, 0x5a, sizeof(g_NetworkTables));
    *(BYTE *)(g_side ? &g_bHasJoinedNetwork : g_image + 0xc5b00) = 0;
    *(BYTE *)(g_side ? &g_bIsNetworkHost : g_image + 0xc5af9) = 0;
    *(DWORD *)(g_side ? (BYTE *)&g_dwFrameCounter : g_image + 0xb7ecc) = 0xfffffff8;
    *(BYTE **)(g_side ? (BYTE *)&g_pCopRacer : g_image + 0x642dc) = 0;
    (g_side ? g_abLocalPlayer : g_image + 0xb8a10)[2] = (BYTE)(g_seed % 5);
    *(DWORD *)(g_side ? (BYTE *)&g_dwGameMode : g_image + 0x753b0) = g_seed & 1 ? 3 : 0;
    *(int *)(g_side ? (BYTE *)&g_dwFixedRandomSeed : g_image + 0x9bce8) = g_seed % 257 - 1;
    srand(g_seed);
    for (j = 0; j < 9; ++j) {
        *(BYTE **)(g_world.bikes[j] + 0x2fc) = g_world.riders[j];
        *(BYTE **)(g_world.riders[j] + 0x1c4) = g_world.bikes[j];
        *(BYTE **)(g_world.riders[j] + 0x1d8) = g_world.specs[j % 3] + 0x800;
        g_world.bikes[j][0x328] = (BYTE)j;
    }
}

static void Compare(void)
{
    if (!g_side) {
        memcpy(&g_saved, &g_world, sizeof(g_world));
        memcpy(g_savedInput, INPUT, sizeof(g_savedInput));
        memcpy(g_savedResult, g_result, sizeof(g_result));
        memcpy(g_savedHandover, HANDOVER, sizeof(g_savedHandover));
        memcpy(g_savedDirty, DIRTY, sizeof(g_savedDirty));
    } else {
        if (memcmp(&g_saved, &g_world, sizeof(g_world))) {
            DWORD i;
            for (i = 0; i < sizeof(g_world); ++i) if (((BYTE *)&g_saved)[i] != ((BYTE *)&g_world)[i]) {
                fprintf(stderr, "Fixture +0x%lx: retail=%02x C=%02x\n", i, ((BYTE *)&g_saved)[i], ((BYTE *)&g_world)[i]);
                break;
            }
            Check(0, "Combat fixture differs");
        }
        Check(!memcmp(g_savedInput, INPUT, sizeof(g_savedInput)), "Command storage differs");
        Check(!memcmp(g_savedResult, g_result, sizeof(g_result)), "Combat result differs");
        Check(!memcmp(g_savedHandover, HANDOVER, sizeof(g_savedHandover)), "Weapon packet storage differs");
        Check(!memcmp(g_savedDirty, DIRTY, sizeof(g_savedDirty)), "Handover flags or surrounding storage differ");
        ++g_cases;
    }
}

static void TestAttitudeDeltas(void)
{
    typedef void (__fastcall *AttitudeDeltaFn)(BYTE *, BYTE *, char);
    static const int ids[] = {-128, -2, -1, 0, 1, 8, 9, 10, 127};
    static const int rows[] = {-128, -1, 0, 1, 2, 3, 4, 127};
    int repeat, step, i, alias;
    BYTE *target, *source;

    g_label = "three-column updates, signed indices, wrapping sums and aliasing";
    for (g_seed = 0; g_seed < 8192; ++g_seed) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            target = g_world.specs[0] + 0x800;
            alias = g_seed % 4;
            source = alias == 0 ? g_world.specs[1] + 0x800 :
                     alias == 1 ? target : target - 0x165 + (alias - 2) * 4;
            *(BYTE **)(g_world.riders[0] + 0x1d8) = target;
            *(BYTE **)(g_world.riders[1] + 0x1d8) = source;
            for (i = -384; i < 448; ++i) ((int *)target)[i] = Value();
            source[0x165] = (BYTE)(alias >= 2 ? 0 : ids[(g_seed / 4) % COUNT(ids)]);
            for (step = 0; step < repeat; ++step) {
                FN(0x8d50, ApplyAttitudeDelta, AttitudeDeltaFn)(g_world.bikes[0], g_world.bikes[1],
                    (char)rows[(g_seed / 7 + step) % COUNT(rows)]);
            }
            Compare();
        }
    }
}

static void SetupTargets(void)
{
    static const DWORD masks[] = {0, 4, 8, 0x10, 0x20, 0x38, 0xffffffff};
    static const int distances[] = {-1, 0, 1, 127, 128, 479, 480, 481, 0x10000000, INT_MIN, INT_MAX};
    int i;
    BYTE *node;

    for (i = 0; i < 9; ++i) {
        node = g_world.riders[i];
        *(BYTE **)node = i == 8 ? 0 : g_world.riders[i + 1];
        *(BYTE **)(node + 4) = i == 0 ? 0 : g_world.riders[i - 1];
        *(BYTE **)(node + 0x2c) = g_seed & (1 << i) ? 0 : g_world.tiles[i];
        g_world.tiles[i][0x36] = (BYTE)((g_seed + i) % 4);
        *(DWORD *)(node + 0xc4) = masks[(g_seed + i) % COUNT(masks)];
        *(DWORD *)(node + 0x1c) = 0x4000 + (DWORD)distances[(g_seed / 3 + i) % COUNT(distances)];
        *(int *)(node + 0x28) = i * 127 - 512;
    }
    *(int *)(g_world.riders[4] + 0x1c) = 0x4000;
    if (!(g_seed % 8)) {
        *(BYTE **)(g_world.riders[4] + 0x2c) = g_world.tiles[4];
        g_world.tiles[4][0x36] = 3;
        for (i = 1; i < 8; ++i) {
            *(BYTE **)(g_world.riders[i] + 0x2c) = g_world.tiles[i];
            g_world.tiles[i][0x36] = 3;
            *(DWORD *)(g_world.riders[i] + 0xc4) = 8;
            *(int *)(g_world.riders[i] + 0x1c) = 0x4000 + (i - 4) * 128;
        }
    }
}

static void TestTargets(void)
{
    typedef BYTE *(__fastcall *NearestFn)(BYTE *, DWORD, int);
    typedef BYTE *(__fastcall *TargetFn)(BYTE *);
    static const int ranges[] = {-1, 0, 1, 128, 129, 479, 480, 481};
    BYTE *nearest;

    g_label = "nearest-node ties and rider-owner target publication";
    for (g_seed = 0; g_seed < 16384; ++g_seed) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        SetupTargets();
        nearest = FN(0x49c80, FindNearestEntityOfKind, NearestFn)(g_world.riders[4], 0x38, ranges[g_seed % COUNT(ranges)]);
        g_result[0] = (DWORD)nearest;
        if (!(g_seed % 8)) Check(nearest == g_world.riders[3], "Nearest-node tie did not prefer behind");
        g_result[1] = (DWORD)FN(0x9400, FindCombatTarget, TargetFn)(g_world.bikes[4]);
        if (!(g_seed % 8)) {
            Check(!g_result[1] && *(BYTE **)(g_world.specs[1] + 0x800 + 0x168) == g_world.bikes[3],
                  "Rider target did not publish its owner bike");
        }
        Compare();
    }
}

static void TestSelection(void)
{
    typedef BYTE *(__fastcall *TargetFn)(BYTE *);
    typedef void (__fastcall *SelectFn)(BYTE *, BYTE *, BYTE);
    int i, repeat, step;
    BYTE *rider, *target;
    AnimChannel *channel;

    g_label = "attack-side selection, record updates and real animation fallback";
    for (g_seed = 0; g_seed < 16384; ++g_seed) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            SetupTargets();
            rider = g_world.riders[4];
            for (i = 0; i < 3; ++i) {
                g_world.specs[i][0x800 + 0x165] = (BYTE)((g_seed / 3 + i) % 13);
                if (!(g_seed & 0x40)) {
                    memcpy(g_world.specs[i] + 0x800 + 0x78, g_world.specs[i] + 0x800, 0x78);
                }
            }
            *(DWORD *)(rider + 0x1d4) = (g_seed << 8) | (g_seed & 3);
            *(int *)(g_world.bikes[4] + 0x28) = Value();
            *(int *)(g_world.bikes[4] + 0x60) = Value();
            channel = (AnimChannel *)(rider + 0x70);
            channel->ppSequences = g_world.sequences;
            channel->bSeq = (BYTE)(g_seed & 0x80 ? g_seed % 32 : 0xff);
            for (i = 0; i < COUNT(g_world.frames); ++i) {
                g_world.sequences[i] = (g_seed + i) % 3 ? &g_world.frames[i] : 0;
                g_world.frames[i].pFlagList = (g_seed + i) % 5 ? (DWORD *)g_world.tiles[0] : 0;
            }
            for (step = 0; step < repeat; ++step) {
                target = FN(0x9400, FindCombatTarget, TargetFn)(g_world.bikes[4]);
                FN(0x95d0, StartRiderAttack, SelectFn)(g_world.bikes[4], target, (BYTE)((g_seed >> 2) & 1));
            }
            Compare();
        }
    }
}

static void TestSharedAnimationMap(void)
{
    typedef char (__fastcall *AnimationFn)(AnimChannel *, signed char);
    int sequence, variant, i, fallback;
    AnimChannel *channel;

    g_label = "complete shared fallback/attack image and missing sequences";
    Check(!memcmp(g_image + 0x64430, g_anRiderAnimMap, sizeof(g_anRiderAnimMap)), "Shared animation map differs from retail");
    for (sequence = -1; sequence < ANIMATION_MAP_WORDS; ++sequence) for (variant = 0; variant < 8; ++variant) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = (sequence + 1) * 8 + variant;
            Reset();
            channel = (AnimChannel *)(g_world.riders[4] + 0x70);
            channel->ppSequences = g_world.sequences;
            for (i = 0; i < COUNT(g_world.frames); ++i) {
                g_world.sequences[i] = 0;
                g_world.frames[i].pFlagList = 0;
            }
            if (sequence >= 0) {
                g_world.sequences[sequence] = variant & 1 ? &g_world.frames[sequence] : 0;
                g_world.frames[sequence].pFlagList = variant & 2 ? (DWORD *)g_world.tiles[0] : 0;
                fallback = g_anRiderAnimMap[sequence];
                g_world.sequences[fallback] = variant & 4 ? &g_world.frames[fallback] : 0;
                g_world.frames[fallback].pFlagList = variant & 4 ? (DWORD *)g_world.tiles[0] : 0;
            }
            g_result[0] = FN(0xac70, SetRacerAnimation, AnimationFn)(channel, (signed char)sequence);
            g_result[1] = FN(0xaca0, SetRacerNextAnimation, AnimationFn)(channel, (signed char)sequence);
            if (sequence == -1) Check(g_result[0] == 1 && g_result[1] == 1, "Idle sequence incorrectly indexed fallback data");
            Compare();
        }
    }
}

static void TestCommandConsume(void)
{
    typedef DWORD (__fastcall *CommandFn)(BYTE *);
    int slot, present, repeat, step;
    DWORD flags;

    g_label = "tag-14 pending-byte consume and repeat reads";
    for (slot = 0; slot < 16; ++slot) for (present = 0; present < 256; ++present) {
        for (repeat = 1; repeat <= 2; ++repeat) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = slot * 256 + present;
            Reset();
            flags = Next();
            g_world.bikes[0][0x328] = (BYTE)slot;
            *(DWORD *)(INPUT + slot * 24 + 5) = flags;
            INPUT[slot * 24 + 9] = (BYTE)present;
            for (step = 0; step < repeat; ++step) {
                g_result[step] = FN(0x40410, TakeReceivedRacerInput, CommandFn)(g_world.bikes[0]);
                Check(g_result[step] == (present && !step ? flags : 0), "Queued command result or consume semantics differ");
            }
            Compare();
        }
    }
}

static void TestAttackPredicates(void)
{
    typedef char (__fastcall *PredicateFn)(BYTE *);
    int attack, sequence;
    BYTE *bike, *rider;

    g_label = "left/right/backhand-or-kick membership across signed row offsets and all sequence bytes";
    for (attack = -50; attack <= 11; ++attack) for (sequence = 0; sequence < 256; ++sequence) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = (attack + 50) * 256 + sequence;
            Reset();
            bike = g_world.bikes[0];
            rider = g_world.riders[0];
            rider[0x1d4] = (BYTE)attack;
            rider[0x80] = (BYTE)sequence;
            g_result[0] = FN(0x9560, IsAttackAnimLeftSide, PredicateFn)(bike);
            g_result[1] = FN(0x95a0, IsAttackAnimRightSide, PredicateFn)(bike);
            g_result[2] = FN(0x9bd0, IsAttackAnimBackhandOrKick, PredicateFn)(bike);
            Check((int)g_result[0] == ((signed char)sequence == g_anRiderAnimMap[ATTACK_LEFT_PRIMARY + attack] ||
                  (signed char)sequence == g_anRiderAnimMap[ATTACK_LEFT_BACKHAND + attack]), "Left predicate differs");
            Check((int)g_result[1] == ((signed char)sequence == g_anRiderAnimMap[ATTACK_RIGHT_PRIMARY + attack] ||
                  (signed char)sequence == g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + attack]), "Right predicate differs");
            Check((int)g_result[2] == ((signed char)sequence == g_anRiderAnimMap[ATTACK_LEFT_BACKHAND + attack] ||
                  (signed char)sequence == g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + attack]), "Backhand-or-kick predicate differs");
            Compare();
        }
    }
}

static void TestHitGeometry(void)
{
    typedef char (__fastcall *HitFn)(struct Entity *, struct Entity *, BYTE, int);
    static const int along[] = {-65, -64, -63, -1, 0, 1, 63, 64, 65, INT_MIN, INT_MAX};
    static const int across[] = {-0x8001, -0x8000, -0x7fff, -0x7001, -0x7000, -0x6fff,
        -0x5001, -0x5000, -0x4fff, 0, 0x4fff, 0x5000, 0x5001, 0x6fff, 0x7000, 0x7001,
        0x7fff, 0x8000, 0x8001, INT_MIN, INT_MAX};
    static const int above[] = {-0x3001, -0x3000, -0x2fff, 0, 0x2fff, 0x3000, 0x3001, INT_MIN, INT_MAX};
    int i, attack, dx, dy, dz, expected, side;
    BYTE *attacker, *target;
    __int64 ax, ay, az;

    g_label = "exclusive combat hit bounds and raw side byte";
    for (i = 0; i < 24000; ++i) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = i;
        Reset();
        attacker = g_world.bikes[0];
        target = g_world.riders[1];
        attack = i % 6 - 1;
        dz = along[(i / 6) % COUNT(along)];
        dx = across[(i / 11) % COUNT(across)];
        dy = above[(i / 29) % COUNT(above)];
        side = i & 0x400 ? (i >> 1) & 255 : i & 1;
        *(int *)(attacker + 0x1c) = 0;
        *(int *)(attacker + 0x28) = 0;
        *(int *)(attacker + 0x20) = 0;
        *(int *)(target + 0x1c) = dz;
        *(int *)(target + 0x28) = dx;
        *(int *)(target + 0x20) = dy;
        g_result[0] = FN(0x9c10, ValidateCombatHit, HitFn)((struct Entity *)attacker,
            (struct Entity *)target, (BYTE)side, attack);
        ax = dx < 0 ? -(__int64)dx : dx;
        ay = dy < 0 ? -(__int64)dy : dy;
        az = dz < 0 ? -(__int64)dz : dz;
        expected = (dx > 0) == side && (int)az < 64 &&
            (int)ax < (attack == 1 ? 7 : attack == 2 ? 8 : 5) * 0x1000 && (int)ay < 0x3000;
        Check((int)g_result[0] == expected, "Hit bounds or signed wrap differs");
        Compare();
    }
}

static void TestWeaponPublication(void)
{
    typedef void (__fastcall *PendingFn)(int, BYTE);
    typedef void (__fastcall *HandoverFn)(BYTE *, BYTE *);
    int i, mode, slot, donor;
    DWORD weapon;
    BYTE *record, *bike, *rider, *target;
    BYTE expected, old;

    g_label = "raw weapon handover pending bytes and network-only weapon publication";
    for (i = 0; i < 4096; ++i) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = i;
        Reset();
        FN(0x3c960, SetWeaponHandoverPending, PendingFn)(i & 15, (BYTE)(i >> 4));
        Check(HANDOVER_PENDING[i & 15] == (BYTE)(i >> 4), "Handover flag was normalized");
        Compare();
    }
    for (i = 0; i < 16384; ++i) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = i;
        Reset();
        mode = i & 3; slot = (i >> 2) & 15; donor = (i >> 6) & 255;
        weapon = Next();
        bike = g_world.bikes[0]; rider = g_world.riders[0]; target = g_world.bikes[1];
        bike[0x328] = (BYTE)slot; target[0x328] = (BYTE)donor;
        *(DWORD *)(rider + 0x1c8) = weapon;
        record = HANDOVER + slot * 24;
        old = record[7] = (BYTE)(i >> 4);
        *(BYTE *)(g_side ? &g_bHasJoinedNetwork : g_image + 0xc5b00) = mode & 1 ? 0x80 : 0;
        *(BYTE *)(g_side ? &g_bIsNetworkHost : g_image + 0xc5af9) = mode & 2 ? 0xff : 0;
        if (!mode) bike = target = 0;
        FN(0x3c980, PublishWeaponHandover, HandoverFn)(bike, target);
        expected = mode ? (BYTE)((old & 1) | ((weapon & 7) << 1) | ((donor & 15) << 4)) : old;
        Check(record[7] == expected && HANDOVER_PENDING[slot] == (mode ? 1 : 0x5a),
              "Weapon/donor bit packing or offline gate differs");
        Compare();
    }
}

static void TestStateCommit(void)
{
    typedef void (__fastcall *CommitFn)(BYTE *, int, BYTE *);
    static const int states[] = {-128, -1, 0, 1, 8, 9, 10, 11, 12, 127, 0x101, INT_MIN, INT_MAX};
    int scenario, repeat, state;
    BYTE *spec, *target;

    g_label = "state transitions, signed timer slots and unchanged-state preservation";
    for (scenario = 0; scenario < 4096; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        spec = g_world.specs[0] + 0x800;
        state = states[scenario % COUNT(states)];
        *(int *)(spec + 0x160) = scenario & 1 ? state : ~state;
        target = scenario & 2 ? g_world.bikes[1] : 0;
        for (repeat = 0; repeat < 2; ++repeat)
            FN(0x8df0, (CommitFn)CommitRacerStateTransition, CommitFn)(g_world.bikes[0], state, target);
        Compare();
    }
}

static void TestStatePredicates(void)
{
    typedef char (__fastcall *PredicateFn)(BYTE *, BYTE *);
    static const int gaps[] = {INT_MIN, INT_MAX, -32769, -32768, -257, -240, -16, -1, 0, 1, 15, 16, 239, 240, 32767, 32768};
    static const int ranges[] = {INT_MIN, -1, 0, 1, 2, 8, 0x20000, INT_MAX};
    static const int ids[] = {-128, -1, 0, 8, 9, 10, 127};
    int scenario, hits = 0, misses = 0;
    BYTE *bike, *target, *rider, *other;

    g_label = "attack prediction, strict geometry, cooldowns, PRNG and cop weapon rules";
    Check(!memcmp(g_image + 0x65a10, g_anAttackChanceByLevel, sizeof(g_anAttackChanceByLevel)), "Attack probability image differs");
    for (scenario = 0; scenario < 16384; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        bike = g_world.bikes[0]; target = g_world.bikes[1];
        rider = g_world.riders[0]; other = g_world.riders[1];
        *(BYTE **)(g_side ? (BYTE *)&g_pCopRacer : g_image + 0x642dc) = scenario & 1 ? bike : 0;
        *(DWORD *)(rider + 0x1d0) = scenario % 11 ? 0 : 0xfffffff8;
        *(DWORD *)(other + 0x1d0) = scenario % 13 ? 0 : 0xffffffff;
        *(int *)(g_world.specs[0] + 0x800 + 0x1d4) = ranges[(scenario / 7) % COUNT(ranges)];
        *(int *)(rider + 0x1d4) = (scenario / 5) % 4;
        g_world.specs[1][0x800 + 0x165] = (BYTE)ids[(scenario / 3) % COUNT(ids)];
        *(int *)(bike + 0x18) = scenario % 19 - 3;
        *(int *)(bike + 0x1c) = Value();
        *(int *)(other + 0x1c) = *(int *)(bike + 0x1c) + gaps[(scenario / 2) % COUNT(gaps)];
        *(int *)(target + 0x1c) = *(int *)(other + 0x1c);
        *(int *)(bike + 0x28) = Value();
        *(int *)(other + 0x28) = *(int *)(bike + 0x28) + gaps[(scenario / 4) % COUNT(gaps)];
        *(int *)(target + 0x28) = *(int *)(other + 0x28);
        *(int *)(bike + 0xec) = Value();
        *(int *)(other + 0xec) = *(int *)(bike + 0xec) + gaps[(scenario / 6) % COUNT(gaps)];
        *(int *)(bike + 0x178) = scenario & 2 ? 0 : Value();
        *(int *)(target + 0x178) = scenario & 2 ? 0 : Value();
        g_result[0] = (BYTE)FN(0x92b0, CheckRacerAhead, PredicateFn)(bike, target);
        g_result[1] = (BYTE)FN(0xa4a0, CheckRacerCloseBehind, PredicateFn)(bike, target);
        g_result[2] = (BYTE)FN(0x92e0, CanRiderStartAttack, PredicateFn)(bike, target);
        g_result[3] = rand();
        if (g_side) { if (g_result[2]) ++hits; else ++misses; }
        Compare();
    }
    Check(hits && misses, "Attack predicate coverage missed an outcome");
    printf("Attack decisions: %d accepted, %d rejected\n", hits, misses);
}

static void TestStateSelector(void)
{
    typedef void (__fastcall *SelectFn)(BYTE *);
    static const int lanes[] = {INT_MIN, -64001, -64000, -256, -1, 0, 1, 63999, 64000, 127999, 128000, INT_MAX};
    int scenario, repeat, i, counts[10] = {0};
    BYTE *bike, *target, *spec, *other;

    g_label = "state selector with real attack predicates and transition commits";
    for (scenario = 0; scenario < 16384; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        bike = g_world.bikes[0]; target = g_world.bikes[1];
        spec = g_world.specs[0] + 0x800; other = g_world.riders[1];
        for (i = 0; i < 2; ++i) {
            *(BYTE **)(g_world.bikes[i] + 0x2c) = g_world.tiles[i];
            *(int *)(g_world.tiles[i] + 0xcc) = -250;
            *(int *)(g_world.tiles[i] + 0x2c) = (scenario / 19) % 5 * 256;
            *(int *)(g_world.bikes[i] + 0x28) = -64000 + lanes[(scenario / (i + 1)) % COUNT(lanes)];
            *(int *)(g_world.bikes[i] + 0x178) = (scenario / 23) % 3 * 8;
            *(DWORD *)(g_world.riders[i] + 0x1d0) = scenario % 17 ? 0 : 0xfffffff8;
        }
        *(int *)(bike + 0x2f4) = scenario % 3 ? 0 : (scenario / 3) % 5;
        *(BYTE **)(spec + 0x168) = scenario % 11 ? target : 0;
        if (!(scenario % 13)) *(BYTE **)(target + 0x2c) = 0;
        *(int *)(spec + 0x160) = (scenario / 7) % 10;
        *(int *)(spec + 0x174) = (scenario / 5) % 6;
        *(int *)(spec + 0x1d4) = (scenario / 11) % 5;
        *(int *)(g_world.riders[0] + 0x1d4) = scenario % 4;
        g_world.riders[0][0x80] = (BYTE)(scenario % 7 ? 2 : 10 + scenario % 16);
        *(int *)(bike + 0x18) = 4;
        *(int *)(bike + 0x1c) = 10000;
        *(int *)(target + 0x1c) = 10000 + scenario % 480 - 240;
        *(int *)(other + 0x1c) = *(int *)(target + 0x1c);
        *(int *)(other + 0x28) = *(int *)(target + 0x28);
        *(int *)(bike + 0xec) = *(int *)(other + 0xec) = 16000;
        for (repeat = 0; repeat < 2; ++repeat) FN(0x8ad0, SelectRacerState, SelectFn)(bike);
        g_result[0] = rand();
        if (g_side) ++counts[*(int *)(spec + 0x160)];
        Compare();
    }
    Check(counts[1] && counts[2] && counts[3] && counts[4] && counts[5] && counts[8] && counts[9],
          "Selector coverage missed a state");
    printf("Selector states: cruise=%d ahead=%d attack=%d combat=%d rear=%d remount=%d thrown=%d\n",
           counts[1], counts[2], counts[3], counts[4], counts[5], counts[8], counts[9]);
}

static void TestCopSearch(void)
{
    typedef BYTE *(__fastcall *CopFn)(BYTE *);
    static const int distances[] = {-2561, -2560, -2559, -1281, -1280, -1279, -1, 0, 1, 1279, 1280, 1281, 2559, 2560, 2561};
    int scenario, cop, i, found = 0, absent = 0;

    g_label = "cop search direction, per-hop range and mounted-rider identity";
    for (scenario = 0; scenario < 8192; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        SetupTargets();
        cop = scenario % 10;
        *(BYTE **)(g_side ? (BYTE *)&g_pCopRacer : g_image + 0x642dc) = cop < 9 ? g_world.bikes[cop] : 0;
        for (i = 0; i < 9; ++i) {
            *(DWORD *)(g_world.riders[i] + 0xc4) = 8;
            *(int *)(g_world.bikes[i] + 0x2f4) = scenario & 16 ? 0 : (scenario + i) % 4;
            *(BYTE **)(g_world.riders[i] + 0x2c) = g_world.tiles[i];
            g_world.tiles[i][0x36] = 3;
            *(int *)(g_world.riders[i] + 0x1c) = 10000 + (i - 4) * 128;
        }
        g_world.bikes[4][0xc0] = scenario & 32 ? 0 : RACER_FLAG_10;
        if (cop < 9 && cop != 4)
            *(int *)(g_world.riders[cop] + 0x1c) = 10000 + distances[(scenario / 10) % COUNT(distances)];
        g_result[0] = (DWORD)FN(0x7860, FindCopInBustRange, CopFn)(g_world.bikes[4]);
        if (g_side) { if (g_result[0]) ++found; else ++absent; }
        Compare();
    }
    Check(found && absent, "Cop search coverage missed an outcome");
    printf("Cop search: %d found, %d absent\n", found, absent);
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: COMBATPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    g_image[0x55eb0] = 0xe9;
    *(DWORD *)(g_image + 0x55eb1) = (DWORD)rand - (DWORD)(g_image + 0x55eb5);
    FlushInstructionCache(GetCurrentProcess(), g_image + 0x55eb0, 5);
    TestStateCommit();
    TestStatePredicates();
    TestStateSelector();
    TestCopSearch();
    TestAttackPredicates();
    TestHitGeometry();
    TestWeaponPublication();
    TestAttitudeDeltas();
    TestTargets();
    TestSelection();
    TestSharedAnimationMap();
    TestCommandConsume();
    printf("PASS: %d paired combat cases; real search, relation updates, animation fallback and command consumption\n", g_cases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
