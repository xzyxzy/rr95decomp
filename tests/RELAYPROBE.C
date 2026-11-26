#include "RETAIL.H"
#include "../src/RACEFORWARD.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall MarkNetworkBufferDirty(int nClient, BYTE bTag, BYTE bRacer);
void __fastcall PropagateNetworkToRider(BYTE bTag, BYTE bRacer, int nRider);
void __fastcall PropagateNetworkUpdate(BYTE bTag, BYTE bRacer);
void __fastcall SetNetworkDirtyByRider(int nClient, BYTE bTag, BYTE bRacer, int nRider);

int g_nMaxRacerCount, g_nNetworkTransport;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_abSessionRoster[0x108];
WORD g_awClientInWorldMasks[8];
BYTE g_abPendingNetRelayFrames[0x260];
RaceStatePacket g_abNetRelayRecentBikePos[16];
RaceStatePacket g_abNetRelayRacerStatusCopies[128], g_abNetRelayEjections[32];
RaceStatePacket g_abNetQueueHazard[64], g_abNetQueueTrafficSnapshots[64], g_abNetQueueLight[64], g_abNetSendInputRecords[16];
extern BYTE g_abNetStageDirtyStateUpdate[0x40];
RaceStatePacket g_abNetRelayRiderPos[16], g_abNetRelayRemount[16], g_abNetRelayOwnerAssign[128], g_abNetRelayDamage[16];
DWORD g_adwNetRelayRecordCounts[8];
extern BYTE g_abNetStageDirtyChallenge[8], g_abNetStageDirtySessionInWorld[8], g_abNetStageDirtyRemount[0x80], g_abNetStageDirtyTraffic[8], g_abNetStageDirtyPace[8], g_abNetStageDirtyHazard[8];
extern BYTE g_abNetStageDirtyDamage[0x80], g_abNetStageDirtySessionOwners[8], g_abNetStageDirtyOwnerAssign[0x80], g_abNetStageDirtyRacerStatus[0x80], g_abNetStageDirtyOwnerRequest[0x80];
extern BYTE g_abNetStageDirtyCopState[0x40], g_abNetStageDirtyLight[8], g_abNetStageDirtyBikePos[0x80], g_abNetStageDirtyInput[0x80], g_abNetStageDirtyRiderPos[0x80];
extern BYTE g_abNetStageDirtyUnusedTable[0x80], g_abNetStageDirtyTransitions[0x40], g_abNetRelayDirtyUnusedFlags[0x80];
void ClearNetworkBuffers(void);
void __fastcall SendMessageToOtherRiders(int, BYTE *, DWORD);
void __fastcall SendMessageToRider(int, BYTE *, DWORD);

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))
#define DIRTY(rva) Dirty(rva)
#define SLOTS(i) (*(DWORD *)(DIRTY(0x9abb8) + (i) * 4))

typedef void (__fastcall *QueueFn)(int, int, BYTE, const void *);
typedef void (__fastcall *MarkFn)(int, BYTE, BYTE);
typedef void (__fastcall *SetFn)(int, BYTE, BYTE, int);
typedef void (__fastcall *KindFn)(int, BYTE, BYTE, BYTE, int);
typedef void (__fastcall *PropFn)(BYTE, BYTE);
typedef void (__fastcall *PropRiderFn)(BYTE, BYTE, int);
typedef void (__fastcall *PropKindFn)(BYTE, BYTE, BYTE, int);
typedef void (__fastcall *FlushFn)(int);
typedef BYTE (__fastcall *TransmitFn)(int);
typedef void (__fastcall *RouteFn)(int, BYTE *, DWORD);
typedef void (__cdecl *ClearFn)(void);

typedef struct Block {
    BYTE *data;
    DWORD rva, size;
} Block;
static Block g_blocks[] = {
    {(BYTE *)&g_NetworkTables, 0x98118, sizeof(g_NetworkTables)},
    {(BYTE *)g_abNetStageDirtyChallenge, 0x98da8, sizeof(g_abNetStageDirtyChallenge)},
    {(BYTE *)g_abNetStageDirtySessionInWorld, 0x98db0, sizeof(g_abNetStageDirtySessionInWorld)},
    {(BYTE *)g_abNetRelayDirtyRiderPos, 0x98dd0, sizeof(g_abNetRelayDirtyRiderPos)},
    {(BYTE *)g_abNetStageDirtyRemount, 0x98e50, sizeof(g_abNetStageDirtyRemount)},
    {(BYTE *)g_abNetStageDirtyUnusedTable, 0x98ed0, sizeof(g_abNetStageDirtyUnusedTable)},
    {(BYTE *)g_abNetRelayRiderPos, 0x98f50, sizeof(g_abNetRelayRiderPos)},
    {(BYTE *)g_abNetStageDirtyTraffic, 0x990d0, sizeof(g_abNetStageDirtyTraffic)},
    {(BYTE *)g_abNetRelayRemount, 0x990d8, sizeof(g_abNetRelayRemount)},
    {(BYTE *)g_abNetStageDirtyPace, 0x99258, sizeof(g_abNetStageDirtyPace)},
    {(BYTE *)g_abNetRelayDirtyRemountFlags, 0x99260, sizeof(g_abNetRelayDirtyRemountFlags)},
    {(BYTE *)g_abNetStageDirtyTransitions, 0x992e0, sizeof(g_abNetStageDirtyTransitions)},
    {(BYTE *)g_abNetStageDirtyHazard, 0x99320, sizeof(g_abNetStageDirtyHazard)},
    {(BYTE *)g_abNetStageDirtyDamage, 0x99328, sizeof(g_abNetStageDirtyDamage)},
    {(BYTE *)g_abNetStageDirtySessionOwners, 0x993a8, sizeof(g_abNetStageDirtySessionOwners)},
    {(BYTE *)g_abNetRelayDirtyEjection, 0x993b0, sizeof(g_abNetRelayDirtyEjection)},
    {(BYTE *)g_abNetStageDirtyOwnerAssign, 0x996b0, sizeof(g_abNetStageDirtyOwnerAssign)},
    {(BYTE *)g_abNetRelayDirtyRacerStatus, 0x99730, sizeof(g_abNetRelayDirtyRacerStatus)},
    {(BYTE *)g_abNetStageDirtyRacerStatus, 0x99b30, sizeof(g_abNetStageDirtyRacerStatus)},
    {(BYTE *)g_abNetStageDirtyOwnerRequest, 0x99bb0, sizeof(g_abNetStageDirtyOwnerRequest)},
    {(BYTE *)g_abNetRelayDirtyUnusedFlags, 0x99c30, sizeof(g_abNetRelayDirtyUnusedFlags)},
    {(BYTE *)g_abNetRelayDirtyDamage, 0x99cb0, sizeof(g_abNetRelayDirtyDamage)},
    {(BYTE *)g_abNetStageDirtyCopState, 0x99d30, sizeof(g_abNetStageDirtyCopState)},
    {(BYTE *)g_abNetStageDirtyLight, 0x99d70, sizeof(g_abNetStageDirtyLight)},
    {(BYTE *)g_abNetRelayOwnerAssign, 0x99d78, sizeof(g_abNetRelayOwnerAssign)},
    {(BYTE *)g_abNetRelayDamage, 0x9a978, sizeof(g_abNetRelayDamage)},
    {(BYTE *)g_abNetQueueDirtyHazards, 0x9aaf8, sizeof(g_abNetQueueDirtyHazards)},
    {(BYTE *)g_abNetStageDirtyBikePos, 0x9ab38, sizeof(g_abNetStageDirtyBikePos)},
    {(BYTE *)g_adwNetRelayRecordCounts, 0x9abb8, sizeof(g_adwNetRelayRecordCounts)},
    {(BYTE *)g_abNetStageDirtyInput, 0x9abd8, sizeof(g_abNetStageDirtyInput)},
    {(BYTE *)g_abNetRelayDirtyInput, 0x9ac58, sizeof(g_abNetRelayDirtyInput)},
    {(BYTE *)g_abNetStageDirtyRiderPos, 0x9acd8, sizeof(g_abNetStageDirtyRiderPos)},
    {g_abPendingNetRelayFrames, 0x978f8, sizeof(g_abPendingNetRelayFrames)},
    {g_abNetRelayRecentBikePos, 0x97b58, sizeof(g_abNetRelayRecentBikePos)},
    {g_abNetRelayDirtyOwnerAssign, 0x97cd8, sizeof(g_abNetRelayDirtyOwnerAssign)},
    {g_abNetStageDirtyStateUpdate, 0x980d8, sizeof(g_abNetStageDirtyStateUpdate)},
    {g_abNetRelayDirtyCopState, 0x9bc58, sizeof(g_abNetRelayDirtyCopState)},
    {g_abNetQueueDirtyTraffic, 0x9bca8, sizeof(g_abNetQueueDirtyTraffic)},
    {g_abNetRelayRacerStatusCopies, 0x9ad58, sizeof(g_abNetRelayRacerStatusCopies)},
    {g_abNetRelayEjections, 0x9b958, sizeof(g_abNetRelayEjections)},
    {g_abNetQueueHazard, 0xc1b90, sizeof(g_abNetQueueHazard)},
    {g_abNetQueueTrafficSnapshots, 0xc2910, sizeof(g_abNetQueueTrafficSnapshots)},
    {g_abNetQueueLight, 0xc2fd0, sizeof(g_abNetQueueLight)},
    {g_abNetSendInputRecords, 0xc2310, sizeof(g_abNetSendInputRecords)},
    {g_abSessionRoster, 0x97300, sizeof(g_abSessionRoster)},
    {g_abClientRaceFinished, 0x972d8, sizeof(g_abClientRaceFinished)}
};
static BYTE *g_image;
static BYTE g_saved[0x10000], g_racers[8][0x32c], g_savedRacers[8][0x32c], g_record[80];
static const char *g_label;
static int g_side, g_cases, g_seed, g_sends, g_savedSends, g_effect;
static int g_active = 255, g_blocked, g_present = 255, g_assignment;
static DWORD g_random;
static BYTE g_result, g_savedResult, g_savedRecord[80];
static int g_savedTransport;
typedef struct Send {
    DWORD client, size, frameOffset, slots;
    BYTE bytes[80];
} Send;
static Send g_trace[1024], g_savedTrace[1024];

static BYTE *Dirty(DWORD rva)
{
    int i;
    for (i = 0; i < COUNT(g_blocks); ++i)
        if (rva - g_blocks[i].rva < g_blocks[i].size) return g_side ? g_blocks[i].data + (rva - g_blocks[i].rva) : g_image + rva;
    Fail("Unmapped relay table");
    return 0;
}

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Relay %s case=%d seed=%d side=%d sends=%d effect=%d\n",
                g_label, g_cases, g_seed, g_side, g_sends, g_effect);
        Fail(message);
    }
}

static void Equal(const void *expected, const void *actual, DWORD size, DWORD address)
{
    DWORD i;
    if (!memcmp(expected, actual, size)) return;
    for (i = 0; i < size; ++i) if (((BYTE *)expected)[i] != ((BYTE *)actual)[i]) {
        fprintf(stderr, "At 0x%08lx + 0x%lx: retail=%02x C=%02x\n", address, i,
                ((BYTE *)expected)[i], ((BYTE *)actual)[i]);
        break;
    }
    Check(0, "Retail/C state differs");
}

static DWORD Next(void)
{
    g_random = g_random * 1664525UL + 1013904223UL;
    return g_random;
}

static void Redirect(DWORD rva, void *target)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)target - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

DWORD __fastcall SendNetworkPacket(int nClient, BYTE *pPacket, DWORD dwSize)
{
    BYTE *frames = ARRAY(BYTE, g_abPendingNetRelayFrames, 0x978f8);
    DWORD offset = (DWORD)pPacket - (DWORD)frames;
    Send *p;
    Check(g_sends < COUNT(g_trace) && dwSize <= 80, "Unexpected send size/count");
    p = g_trace + g_sends++;
    p->client = nClient;
    p->size = dwSize;
    p->frameOffset = offset < sizeof(g_abPendingNetRelayFrames) ? offset : 0xffffffffUL;
    p->slots = offset < sizeof(g_abPendingNetRelayFrames) ? SLOTS(offset / 76) : 0xffffffffUL;
    memcpy(p->bytes, pPacket, dwSize);
    if (g_effect == 1 && dwSize) pPacket[dwSize - 1] ^= 0x39;
    if (g_effect == 2 && g_sends == 1) GLOBAL(int, g_nNetworkTransport, 0x6c4cc) = RACE_FORWARD_TAPI;
    if (g_effect == 3 && g_sends == 1) {
        ARRAY(BYTE, g_abSessionRoster, 0x97300)[7 * 32 + 7] = 0;
        DIRTY(0x98c58)[2] = 1;
    }
    return 1;
}

static void Reset(void)
{
    int i, j;
    BYTE *p;
    g_random = g_seed + 7;
    for (i = 0; i < COUNT(g_blocks); ++i) {
        p = g_side ? g_blocks[i].data : g_image + g_blocks[i].rva;
        for (j = 0; j < (int)g_blocks[i].size; ++j) p[j] = (BYTE)(Next() >> 24);
    }
    FN(0x3d280, ClearNetworkBuffers, ClearFn)();
    memset(g_racers, 0x5a, sizeof(g_racers));
    memset(ARRAY(BYTE *, &g_apRacers, 0xc7f70), 0, sizeof(g_apRacers));
    for (i = 0; i < 8; ++i) {
        ARRAY(BYTE, g_abSessionRoster, 0x97300)[i * 32 + 7] = (BYTE)((g_active >> i) & 1);
        ARRAY(BYTE, g_abClientRaceFinished, 0x972d8)[i] = (BYTE)((g_blocked >> i) & 1);
        ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = g_present & (1 << i) ? g_racers[i] : 0;
        g_racers[i][0x328] = (BYTE)((i + 3) & 7);
        *(int *)(g_racers[i] + 0x324) = g_assignment ? i % 3 - 1 : -1;
        SLOTS(i) = 0;
    }
    for (i = 0; i < sizeof(g_record); ++i) g_record[i] = (BYTE)(Next() >> 24);
    GLOBAL(int, g_nNetworkTransport, 0x6c4cc) = 0x185;
    GLOBAL(int, g_nMaxRacerCount, 0x642d4) = 16;
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 0;
    GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = 0;
    g_sends = 0;
    g_result = 0;
    memset(g_trace, 0, sizeof(g_trace));
}

static void Compare(void)
{
    DWORD offset = 0;
    int i;
    for (i = 0; i < COUNT(g_blocks); ++i) {
        BYTE *p = g_side ? g_blocks[i].data : g_image + g_blocks[i].rva;
        Check(offset + g_blocks[i].size <= sizeof(g_saved), "Snapshot too small");
        if (!g_side) memcpy(g_saved + offset, p, g_blocks[i].size);
        else Equal(g_saved + offset, p, g_blocks[i].size, g_blocks[i].rva + 0x400000);
        offset += g_blocks[i].size;
    }
    if (!g_side) {
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
        memcpy(g_savedRacers, g_racers, sizeof(g_racers));
        g_savedResult = g_result;
        g_savedSends = g_sends;
        g_savedTransport = GLOBAL(int, g_nNetworkTransport, 0x6c4cc);
        memcpy(g_savedRecord, g_record, sizeof(g_record));
    } else {
        Check(g_sends == g_savedSends, "Send count differs");
        Check(g_result == g_savedResult, "Return byte differs");
        Check(g_savedTransport == g_nNetworkTransport, "Transport state differs");
        Equal(g_savedRecord, g_record, sizeof(g_record), 0);
        Equal(g_savedTrace, g_trace, sizeof(g_trace), 0);
        Equal(g_savedRacers, g_racers, sizeof(g_racers), 0);
        ++g_cases;
    }
}

static void TestDirty(void)
{
    static const BYTE tags[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 128, 255};
    int client, racer, tag, rider;
    g_label = "relay dirty banks";
    for (client = 0; client < 8; ++client) for (racer = 0; racer < 16; ++racer) {
        for (tag = 0; tag < 256; ++tag) {
            if (tag == 13 && racer >= 8) continue;
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                FN(0x3f200, MarkNetworkBufferDirty, MarkFn)(client, (BYTE)tag, (BYTE)racer);
                Compare();
            }
        }
    }
    for (client = 0; client < 8; ++client) for (racer = 0; racer < 8; ++racer) {
        for (rider = 0; rider < 16; ++rider) for (tag = 0; tag < COUNT(tags); ++tag) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                FN(0x3f370, SetNetworkDirtyByRider, SetFn)(client, tags[tag], (BYTE)racer, rider);
                FN(0x3f440, MarkNetworkDirtyByRider, KindFn)(client, tags[tag], (BYTE)(rider * 17), (BYTE)racer, rider);
                Compare();
            }
        }
    }
}

static void TestPropagation(void)
{
    static const int masks[] = {0, 1, 0x55, 0x80, 0xff};
    static const BYTE tags[] = {0, 1, 2, 3, 4, 5, 10, 11, 13, 14, 255};
    int active, blocked, present, tag, racer, tapi;
    g_label = "forwarding eligibility";
    for (active = 0; active < COUNT(masks); ++active) for (blocked = 0; blocked < COUNT(masks); ++blocked) {
        for (present = 0; present < COUNT(masks); ++present) for (g_assignment = 0; g_assignment < 2; ++g_assignment) {
            g_active = masks[active]; g_blocked = masks[blocked]; g_present = masks[present];
            for (tag = 0; tag < COUNT(tags); ++tag) for (racer = 0; racer < 8; ++racer) {
                for (tapi = 0; tapi < 2; ++tapi) for (g_side = 0; g_side < 2; ++g_side) {
                    Reset();
                    GLOBAL(int, g_nNetworkTransport, 0x6c4cc) = 0x185 - tapi;
                    FN(0x3f170, PropagateNetworkUpdate, PropFn)(tags[tag], (BYTE)racer);
                    FN(0x3f2e0, PropagateNetworkToRider, PropRiderFn)(tags[tag], (BYTE)racer, 15);
                    FN(0x3f3a0, PropagateNetworkByRider, PropKindFn)(tags[tag], 0xff, (BYTE)racer, 8);
                    Compare();
                }
            }
        }
    }
    g_active = g_present = 255; g_blocked = g_assignment = 0;
}

static void TestQueue(void)
{
    static const BYTE tags[] = {0, 1, 5, 6, 7, 8, 9, 255};
    int client, racer, tag, alias;
    BYTE *source, *base;
    g_label = "queued record copies";
    for (client = 0; client < 8; ++client) for (racer = 0; racer < 8; ++racer) {
        for (tag = 0; tag < COUNT(tags); ++tag) for (alias = 0; alias < 4; ++alias) {
            if (alias == 2 && !client && !racer) continue;
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                if (tags[tag] == 6) base = ARRAY(BYTE, g_abNetQueueTrafficSnapshots, 0xc2910);
                else if (tags[tag] == 7) base = ARRAY(BYTE, g_abNetQueueLight, 0xc2fd0);
                else base = ARRAY(BYTE, g_abNetQueueHazard, 0xc1b90);
                source = alias ? base + (client + racer * 8) * 24 + (alias == 2 ? -4 : 0) : g_record;
                if (alias == 3) source = base + ((client + racer * 8 + 1) & 63) * 24;
                FN(0x3f0e0, QueueNetworkUpdate, QueueFn)(racer, client, tags[tag], source);
                Compare();
            }
        }
    }
}

static void TestRouting(void)
{
    static const int masks[] = {0, 1, 0x55, 0x80, 0xff};
    int active, blocked, client, serial, fn, slot;
    g_label = "routing and flush";
    for (active = 0; active < COUNT(masks); ++active) for (blocked = 0; blocked < COUNT(masks); ++blocked) {
        g_active = masks[active]; g_blocked = masks[blocked];
        for (client = 0; client < 8; ++client) for (serial = 0; serial < 2; ++serial) {
            for (fn = 0; fn < 3; ++fn) for (slot = 0; slot < 4; ++slot) for (g_effect = 0; g_effect < 2; ++g_effect) {
                for (g_side = 0; g_side < 2; ++g_side) {
                    Reset();
                    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)serial;
                    SLOTS(client) = slot;
                    if (fn == 0) FN(0x30570, SendMessageToOtherRiders, RouteFn)(client, g_record, 76);
                    else if (fn == 1) FN(0x305c0, SendMessageToRider, RouteFn)(client, g_record, 76);
                    else FN(0x3f470, FlushNetworkStatus, FlushFn)(client);
                    Compare();
                }
            }
        }
    }
    g_active = 255; g_blocked = g_effect = 0;
}

static void SeedTransmit(int client, int which, int selected, int max)
{
    static const DWORD flags[] = {0x993b0, 0x9ac58, 0x99cb0, 0x98dd0, 0x99260, 0x98c58};
    int racer, src, tag;
    for (racer = 0; racer < max - 1; ++racer) for (tag = 0; tag < COUNT(flags); ++tag) {
        if (which == tag && racer == selected || which == 15 || which == 16 && (Next() & 3) == 0) {
            DIRTY(flags[tag])[client * 16 + racer] = 0xa5;
        }
    }
    for (src = 1; src < 8; ++src) for (racer = 0; racer < 16; ++racer) {
        if (which == 6 && racer == selected || which == 15 || which == 16 && (Next() & 7) == 0) {
            DIRTY(0x99730)[(client * 8 + src) * 16 + racer] = 0x80;
        }
        if (which == 7 && racer == selected || which == 15 || which == 16 && (Next() & 7) == 0) {
            ARRAY(BYTE, g_abNetRelayDirtyOwnerAssign, 0x97cd8)[(client * 8 + src) * 16 + racer] = 0x7f;
        }
    }
    if (which == 8 || which == 15 || which == 16) DIRTY(0x98ddf)[client * 16] = 1;
    if (which == 9 || which == 15 || which == 16) DIRTY(0x98c67)[client * 16] = 2;
    if (which == 10 || which == 15 || which == 16) {
        for (src = 0; src < 8; ++src) ARRAY(BYTE, g_abNetRelayDirtyCopState, 0x9bc58)[client * 8 + src] = 3;
    }
}

static void TestTransmit(void)
{
    static const int counts[] = {1, 2, 5, 8};
    static const int maxima[] = {1, 2, 8, 16};
    static const int selections[] = {0, 1, 7, 14, 15};
    int client, active, maximum, slot, mode, which, select;
    g_label = "frame packing and TAPI early exit";
    for (client = 0; client < 8; ++client) for (active = 0; active < COUNT(counts); ++active) {
        g_active = (1 << counts[active]) - 1;
        for (maximum = 0; maximum < COUNT(maxima); ++maximum) for (slot = 0; slot < 3; ++slot) {
            for (mode = 0; mode < 4; ++mode) for (which = 0; which < 18; ++which) {
                for (select = 0; select < COUNT(selections); ++select) for (g_side = 0; g_side < 2; ++g_side) {
                    g_seed = which * 371 + select * 39 + slot;
                    Reset();
                    GLOBAL(int, g_nMaxRacerCount, 0x642d4) = maxima[maximum];
                    GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = (BYTE)(mode & 1);
                    GLOBAL(int, g_nNetworkTransport, 0x6c4cc) = mode & 2 ? 0x184 : 0x185;
                    SLOTS(client) = slot;
                    SeedTransmit(client, which, selections[select], maxima[maximum]);
                    g_result = FN(0x3f4b0, TransmitNetworkStatus, TransmitFn)(client);
                    Compare();
                }
            }
        }
    }
    g_active = 255;
    g_label = "send-boundary state changes";
    for (g_effect = 1; g_effect <= 3; ++g_effect) for (mode = 0; mode < 2; ++mode) {
        for (client = 0; client < 8; ++client) for (which = 0; which < 17; ++which) {
            for (slot = 0; slot < 3; ++slot) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = which * 317 + slot;
                Reset();
                GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = 1;
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)mode;
                SLOTS(client) = slot;
                SeedTransmit(client, which, 14, 16);
                g_result = FN(0x3f4b0, TransmitNetworkStatus, TransmitFn)(client);
                Compare();
            }
        }
    }
    g_effect = 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: RELAYPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x3b830, SendNetworkPacket);
    TestDirty();
    TestPropagation();
    TestQueue();
    TestRouting();
    TestTransmit();
    printf("PASS: %d paired race-forwarding cases; only network delivery is recorded\n", g_cases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
