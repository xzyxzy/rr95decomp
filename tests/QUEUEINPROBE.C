#include "RETAIL.H"
#include "../src/NETFRAME.H"
#include "../src/NETSTATEIN.H"
#include "../src/NETOWN.H"
#include "../src/RACEFORWARD.H"
#include "../src/TRAFFICBUILD.H"
#include "../src/RACESYNC.H"

CRITICAL_SECTION g_RaceStateCritSec, g_RaceSyncLock, g_NetSendLock;
BYTE g_abLocalPlayer[32], g_bIsNetworkHost, g_bHasJoinedNetwork;
struct RacerTable g_apRacers;
struct NetworkTables g_NetworkTables;
BYTE g_abPendingNetRelayFrames[0x260];
RaceStatePacket g_abNetRelayRecentBikePos[16];
RaceStatePacket g_abNetRelayRacerStatusCopies[128], g_abNetRelayEjections[32];
RaceStatePacket g_abNetHazardRecords[8], g_abNetTrafficRecords[8], g_abNetRecvRiderPos[16], g_abNetRecvEjection[32];
RaceStatePacket g_abNetRecvRemount[16], g_abNetRecvBikePos[16], g_abNetSendInputRecords[16];
RaceStatePacket g_abNetPaceRecords[8], g_abNetLightRecords[8], g_abNetRecvDamagePackets[16], g_abNetRecvInput[16];
DWORD g_dwNetRemoteFrame;
RaceStatePacket g_abNetRelayRiderPos[16], g_abNetRelayRemount[16], g_abNetRelayOwnerAssign[128], g_abNetRelayDamage[16];
DWORD g_adwNetRelayRecordCounts[8];
DWORD __fastcall TakeReceivedRacerInput(BYTE *pBike);
RaceStatePacket g_aNetIncomingOwnerRequest[16], g_aNetworkReceivedRacerStatus[16], g_aNetIncomingOwnerAssign[16];
extern RaceStatePacket g_abChallengeRecord, g_abNetSessionOwnerBuffer, g_abNetSessionInWorldBuf, g_abNetRecvCopStatePackets[8];

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))
#define BLOCK(name, rva) {(BYTE *)&name, rva, sizeof(name)}

typedef void (__fastcall *QueueFn)(int, const BYTE *);
typedef struct Fixture { BYTE racers[16][0x32c], frame[98]; } Fixture;
typedef struct Trace {
    int event, a, b, c, d;
    DWORD pointer, hash;
    LONG raceLock, relayLock;
    BYTE payload[48];
} Trace;
typedef struct Block { BYTE *data; DWORD rva, size; } Block;
static Block g_blocks[] = {
    BLOCK(g_NetworkTables, 0x98118), BLOCK(g_abPendingNetRelayFrames, 0x978f8), BLOCK(g_abNetRelayRecentBikePos, 0x97b58),
    BLOCK(g_abNetRelayRiderPos, 0x98f50), BLOCK(g_abNetRelayRemount, 0x990d8), BLOCK(g_abNetRelayOwnerAssign, 0x99d78),
    BLOCK(g_abNetRelayDamage, 0x9a978), BLOCK(g_adwNetRelayRecordCounts, 0x9abb8),
    BLOCK(g_abNetRelayRacerStatusCopies, 0x9ad58), BLOCK(g_abNetRelayEjections, 0x9b958),
    BLOCK(g_abNetHazardRecords, 0xc1280), BLOCK(g_abNetTrafficRecords, 0xc1340), BLOCK(g_abNetRecvRiderPos, 0xc1400),
    BLOCK(g_abNetRecvEjection, 0xc1580), BLOCK(g_abNetRecvRemount, 0xc1a10), BLOCK(g_abNetRecvBikePos, 0xc2190),
    BLOCK(g_abNetSendInputRecords, 0xc2310), BLOCK(g_abNetPaceRecords, 0xc2f10), BLOCK(g_abNetLightRecords, 0xc35d0),
    BLOCK(g_abNetRecvDamagePackets, 0xc3690), BLOCK(g_abNetRecvInput, 0xc3810), BLOCK(g_dwNetRemoteFrame, 0xc3990),
    BLOCK(g_aNetIncomingOwnerRequest, 0xc4a40), BLOCK(g_aNetworkReceivedRacerStatus, 0xc4bc0), BLOCK(g_aNetIncomingOwnerAssign, 0xc4fc0),
    BLOCK(g_abChallengeRecord, 0xc4d40), BLOCK(g_abNetSessionOwnerBuffer, 0xc5140), BLOCK(g_abNetSessionInWorldBuf, 0xc53a0),
    BLOCK(g_abNetRecvCopStatePackets, 0xc5600)
};
static Fixture g_work, g_savedWork;
static BYTE *g_image;
static BYTE g_saved[0x8000];
static Trace g_trace[128], g_savedTrace[128];
static int g_side, g_seed, g_calls, g_savedCalls, g_cases, g_gate, g_mutate;
static DWORD g_random;
static int g_seen[32];

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Queue case=%d seed=%d side=%d calls=%d: %s\n", g_cases, g_seed, g_side, g_calls, message);
        exit(2);
    }
}

static void Equal(const void *a, const void *b, DWORD size, DWORD address)
{
    DWORD i;
    if (!memcmp(a, b, size)) return;
    for (i = 0; i < size; ++i) if (((BYTE *)a)[i] != ((BYTE *)b)[i]) {
        fprintf(stderr, "At %08lx + %lx: retail=%02x C=%02x\n", address, i, ((BYTE *)a)[i], ((BYTE *)b)[i]);
        break;
    }
    Check(0, "Retail/C mismatch");
}

static DWORD Pointer(const void *pointer)
{
    int i;
    DWORD p = (DWORD)pointer, start;
    if (!pointer) return 0;
    if (p >= (DWORD)&g_work && p < (DWORD)&g_work + sizeof(g_work)) return 0x100000 + p - (DWORD)&g_work;
    for (i = 0; i < COUNT(g_blocks); ++i) {
        start = (DWORD)(g_side ? g_blocks[i].data : g_image + g_blocks[i].rva);
        if (p >= start && p < start + g_blocks[i].size) return 0x400000 + g_blocks[i].rva + p - start;
    }
    Check(0, "Unexpected callback pointer");
    return 0;
}

static Trace *Record(int event, int a, int b, int c, int d, const void *data, int size)
{
    int i;
    DWORD j, hash = 0;
    Trace *trace;
    Check(g_calls < COUNT(g_trace), "Trace overflow");
    trace = &g_trace[g_calls++];
    trace->event = event; trace->a = a; trace->b = b; trace->c = c; trace->d = d;
    trace->pointer = Pointer(data);
    if (size) memcpy(trace->payload, data, size);
    trace->raceLock = GLOBAL(CRITICAL_SECTION, g_RaceStateCritSec, 0xb88a0).RecursionCount;
    trace->relayLock = GLOBAL(CRITICAL_SECTION, g_NetSendLock, 0xb88e0).RecursionCount;
    Check(trace->raceLock == 1, "Callback outside race lock");
    for (i = 0; i < COUNT(g_blocks); ++i) {
        BYTE *p = g_side ? g_blocks[i].data : g_image + g_blocks[i].rva;
        for (j = 0; j < g_blocks[i].size; ++j) hash = hash * 33 + p[j];
    }
    trace->hash = hash;
    if (g_side) ++g_seen[event];
    return trace;
}

BYTE IsRacerTableReady(void) { Record(0, 0, 0, 0, 0, 0, 0); return (BYTE)(g_gate & 1); }
char __fastcall IsNetworkClientRacing(int client) {
    Record(1, client, 0, 0, 0, 0, 0);
    return (char)((g_gate & 2) && (client < 0 || client == g_abLocalPlayer[0] || ((client + g_seed) & 1)));
}
int GetNetworkClientCount(void) { Record(2, 0, 0, 0, 0, 0, 0); return 8; }
void __fastcall SyncPaceRecord(int client) { Record(3, client, 0, 0, 0, 0, 0); }
void __fastcall ProcessNetworkInput(signed char racer, const NetworkInputSample *sample) {
    Trace *trace = Record(4, racer, 0, 0, 0, 0, 0);
    memcpy(trace->payload, sample->anValues, 16);
    memcpy(trace->payload + 16, &sample->dwFrame, 4);
}
struct Racer *__fastcall HandleRacerIdByte(const RaceStatePacket *packet) {
    int slot = packet->bRacer;
    Record(5, slot, 0, 0, 0, packet, 24);
    return g_seed % 3 == 0 ? 0 : (struct Racer *)g_work.racers[slot];
}
void LockNetworkState(void) { Record(6, 0, 0, 0, 0, 0, 0); if (g_mutate) g_gate = 0; }
void ReleaseCopRacer(void) { Record(7, 0, 0, 0, 0, 0, 0); }
void __fastcall ApplyReceivedRemount(BYTE *bike) { Record(8, 0, 0, 0, 0, bike, 0); }
int __fastcall ApplyRacerDamage(BYTE *bike) { Record(9, 0, 0, 0, 0, bike, 0); return 0; }
void __fastcall ReceiveTrafficPacket(const struct TrafficReplicationPacket *p) { Record(10, 0, 0, 0, 0, p, 24); }
void __fastcall ApplyTrafficLightPacket(const struct LightReplicationPacket *p) { Record(11, 0, 0, 0, 0, p, 24); }
void __fastcall ApplyHazardPacket(const struct HazardReplicationPacket *p) { Record(12, 0, 0, 0, 0, p, 24); }
void __fastcall HandleRacerStatusRecord(const struct RacerStatusPacket *p) { Record(13, 0, 0, 0, 0, p, 24); }
void __fastcall HandleOwnerRequest(const struct OwnerPacket *p) { Record(14, 0, 0, 0, 0, p, 24); }
void __fastcall HandleOwnerAssign(const struct OwnerPacket *p) { Record(15, 0, 0, 0, 0, p, 24); }
void __fastcall HandleCopReleaseRecord(const RaceStatePacket *p) { Record(16, 0, 0, 0, 0, p, 24); if (g_mutate) g_gate = 0; }
void __fastcall ApplyInWorldMaskSnapshot(const RaceStatePacket *p) { Record(17, 0, 0, 0, 0, p, 24); }
void __fastcall ApplyRacerOwnerSnapshot(const RaceStatePacket *p) { Record(18, 0, 0, 0, 0, p, 24); }
void __fastcall SetChallengeState(const RaceStatePacket *p) { Record(19, 0, 0, 0, 0, p, 24); }
void __fastcall PropagateNetworkUpdate(BYTE tag, BYTE racer) { Record(20, tag, racer, 0, 0, 0, 0); }
void __fastcall PropagateNetworkToRider(BYTE tag, BYTE racer, int rider) { Record(21, tag, racer, rider, 0, 0, 0); }
void __fastcall PropagateNetworkByRider(BYTE tag, BYTE kind, BYTE racer, int rider) { Record(22, tag, kind, racer, rider, 0, 0); }
void __fastcall QueueNetworkUpdate(int racer, int client, BYTE tag, const void *p) { Record(23, racer, client, tag, 0, p, 24); }
BYTE __fastcall TransmitNetworkStatus(int client) {
    Record(24, client, 0, 0, 0, 0, 0);
    Check(!ARRAY(BYTE, g_abPendingNetRelayFrames, 0x978f8)[client * 0x4c + 1], "Frame mask not cleared before transmit");
    Check(!ARRAY(DWORD, g_adwNetRelayRecordCounts, 0x9abb8)[client], "Forward count not cleared before transmit");
    ARRAY(BYTE, g_abPendingNetRelayFrames, 0x978f8)[client * 0x4c + 1] = (BYTE)((client + g_seed) % 3);
    return 1;
}
void __fastcall FlushNetworkStatus(int client) { Record(25, client, 0, 0, 0, 0, 0); }
void __fastcall BroadcastNetworkMessage(int excluded, DWORD tag, const void *data, DWORD size) { Fail("Unexpected race record broadcast"); }
char __fastcall ProcessRaceCommand(BYTE *command, BYTE *racer) { Fail("Unexpected race command"); return 0; }
struct Racer *__fastcall FindRacerById(int racer) { Fail("Unexpected racer lookup"); return 0; }
void __fastcall BroadcastStateChange(RaceSyncPacket *packet) { Fail("Unexpected state-change broadcast"); }
void __fastcall TransmitRosterUpdate(RaceSyncPacket *packet) { Fail("Unexpected roster update"); }

static void Fill(void *data, DWORD size)
{
    BYTE *p = (BYTE *)data;
    while (size--) { g_random = g_random * 1664525UL + 1013904223UL; *p++ = (BYTE)(g_random >> 24); }
}

static const BYTE *Setup(int tag, int mask, int mode, int variant, int gate)
{
    int i;
    BYTE *packet;
    g_random = g_seed + 1;
    Fill(&g_work, sizeof(g_work));
    for (i = 0; i < COUNT(g_blocks); ++i) Fill(g_side ? g_blocks[i].data : g_image + g_blocks[i].rva, g_blocks[i].size);
    memset(g_trace, 0, sizeof(g_trace)); g_calls = 0;
    g_gate = gate; g_mutate = variant & 8;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
    GLOBAL(BYTE, g_abLocalPlayer, 0xb8a10) = (BYTE)(variant & 7);
    g_abLocalPlayer[0] = (BYTE)(variant & 7);
    for (i = 0; i < 16; ++i) {
        g_work.racers[i][0x300] = (BYTE)(variant & 1);
        g_work.racers[i][0x328] = (BYTE)(variant & 32 ? i - 128 : i);
        *(int *)(g_work.racers[i] + 0x324) = (i + variant) % 3 ? -1 : 1;
        ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = (i + variant) % 5 ? g_work.racers[i] : 0;
    }
    g_work.frame[1] = (BYTE)(mask | (variant & 4 ? 0xf8 : 0));
    for (i = 0; i < 3; ++i) {
        int currentTag = (tag + (i == 0 ? 0 : i == 1 ? 1 : 5)) & 15;
        int slot = (variant + i) & 7;
        if (currentTag == 3 && (variant & 2)) slot = 15;
        packet = g_work.frame + 2 + i * 24;
        packet[0] = (BYTE)((currentTag << 4) | slot);
        packet[5] = (BYTE)(variant % 10);
        packet[6] = (BYTE)((variant + i * 3) & 15);
    }
    if (variant & 16) {
        BYTE *alias = ARRAY(BYTE, g_abNetRecvRiderPos, 0xc1400) + 0x100;
        memcpy(alias, g_work.frame, sizeof(g_work.frame));
        return alias;
    }
    return g_work.frame;
}

static void Compare(void)
{
    DWORD offset = 0;
    int i;
    Check(!GLOBAL(CRITICAL_SECTION, g_RaceStateCritSec, 0xb88a0).RecursionCount, "Race lock leaked");
    Check(!GLOBAL(CRITICAL_SECTION, g_NetSendLock, 0xb88e0).RecursionCount, "Relay lock leaked");
    for (i = 0; i < COUNT(g_blocks); ++i) {
        BYTE *p = g_side ? g_blocks[i].data : g_image + g_blocks[i].rva;
        Check(offset + g_blocks[i].size <= sizeof(g_saved), "Snapshot overflow");
        if (!g_side) memcpy(g_saved + offset, p, g_blocks[i].size);
        else Equal(g_saved + offset, p, g_blocks[i].size, g_blocks[i].rva + 0x400000);
        offset += g_blocks[i].size;
    }
    if (!g_side) {
        memcpy(&g_savedWork, &g_work, sizeof(g_work));
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
        g_savedCalls = g_calls;
    } else {
        Check(g_savedCalls == g_calls, "Callback count differs");
        Equal(g_savedTrace, g_trace, sizeof(g_trace), 0);
        Equal(&g_savedWork, &g_work, sizeof(g_work), 0);
        ++g_cases;
    }
}

static void Redirect(DWORD rva, void *function)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)function - (DWORD)(g_image + rva + 5);
    FlushInstructionCache(GetCurrentProcess(), g_image + rva, 5);
}

static void TestCommandConsumption(void)
{
    typedef DWORD (__fastcall *CommandFn)(BYTE *);
    int slot, pending, variant, mask, gate;
    BYTE *frame, *record, *stored;
    DWORD expected, flags, first, second;

    for (slot = 0; slot < 16; ++slot) for (pending = 0; pending < 256; ++pending) {
        for (variant = 0; variant < 8; ++variant) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = slot * 2048 + pending * 8 + variant;
            mask = (variant & 4) ? 1 : 0;
            gate = variant & 3;
            frame = (BYTE *)Setup(NETWORK_INPUT_TAG, mask, pending / 64, variant, gate);
            record = frame + 2;
            stored = ARRAY(BYTE, g_abNetRecvInput, 0xc3810) + slot * 24;
            expected = stored[9] ? *(DWORD *)(stored + 5) : 0;
            flags = 0x9e3779b9UL * (g_seed + 1);
            record[0] = (BYTE)((NETWORK_INPUT_TAG << 4) | slot);
            *(DWORD *)(record + 5) = flags;
            record[9] = (BYTE)pending;
            if (mask && gate == 3) expected = pending ? flags : 0;
            g_work.racers[slot][0x328] = (BYTE)slot;
            (g_side ? HandleGameplayFrame : (QueueFn)(g_image + 0x3e9c0))(variant & 7, frame);
            first = (g_side ? TakeReceivedRacerInput : (CommandFn)(g_image + 0x40410))(g_work.racers[slot]);
            second = (g_side ? TakeReceivedRacerInput : (CommandFn)(g_image + 0x40410))(g_work.racers[slot]);
            Check(first == expected && !second, "Tag-14 publication/consumption or repeat read differs");
            Compare();
        }
    }
}

int main(int argc, char **argv)
{
    int tag, mask, mode, variant, gate, i;
    const BYTE *frame;
    if (argc != 2) Fail("Usage: QUEUEINPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x3c490, IsRacerTableReady); Redirect(0x2fb20, IsNetworkClientRacing);
    Redirect(0x31840, GetNetworkClientCount); Redirect(0x40340, SyncPaceRecord);
    Redirect(0x3fe90, ProcessNetworkInput); Redirect(0x3c7d0, HandleRacerIdByte);
    Redirect(0x32980, LockNetworkState); Redirect(0x07310, ReleaseCopRacer);
    Redirect(0x04480, ApplyReceivedRemount); Redirect(0x3cbb0, ApplyRacerDamage);
    Redirect(0x4e220, ReceiveTrafficPacket); Redirect(0x1f3a0, ApplyTrafficLightPacket);
    Redirect(0x416a0, ApplyHazardPacket); Redirect(0x31c20, HandleRacerStatusRecord);
    Redirect(0x31ae0, HandleOwnerRequest); Redirect(0x31ba0, HandleOwnerAssign);
    Redirect(0x321f0, HandleCopReleaseRecord); Redirect(0x32780, ApplyInWorldMaskSnapshot);
    Redirect(0x32640, ApplyRacerOwnerSnapshot); Redirect(0x32880, SetChallengeState);
    Redirect(0x3f170, PropagateNetworkUpdate); Redirect(0x3f2e0, PropagateNetworkToRider);
    Redirect(0x3f3a0, PropagateNetworkByRider); Redirect(0x3f0e0, QueueNetworkUpdate);
    Redirect(0x3f4b0, TransmitNetworkStatus); Redirect(0x3f470, FlushNetworkStatus);
    *(void **)(g_image + 0xca698) = EnterCriticalSection;
    *(void **)(g_image + 0xca69c) = LeaveCriticalSection;
    InitializeCriticalSection(&g_RaceStateCritSec); InitializeCriticalSection(&g_NetSendLock);
    InitializeCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88a0));
    InitializeCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88e0));
    for (tag = 0; tag < 16; ++tag) for (mask = 0; mask < 8; ++mask) for (mode = 0; mode < 4; ++mode) {
        for (variant = 0; variant < 64; ++variant) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = tag * 1024 + mask * 128 + mode * 64 + variant;
            frame = Setup(tag, mask, mode, variant, 3);
            (g_side ? HandleGameplayFrame : (QueueFn)(g_image + 0x3e9c0))(variant & 7, frame);
            Compare();
        }
    }
    for (gate = 0; gate < 3; ++gate) for (mode = 0; mode < 4; ++mode) for (variant = 0; variant < 64; ++variant) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = variant;
            Setup(1, 7, mode, variant, gate);
            (g_side ? HandleGameplayFrame : (QueueFn)(g_image + 0x3e9c0))(variant & 7, 0);
            Compare();
        }
    }
    TestCommandConsumption();
    for (i = 0; i < 26; ++i) Check(g_seen[i] > 0, "Uncovered dispatch boundary");
    DeleteCriticalSection(&g_RaceStateCritSec); DeleteCriticalSection(&g_NetSendLock);
    DeleteCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88a0));
    DeleteCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88e0));
    VirtualFree(g_image, 0, MEM_RELEASE);
    printf("PASS: %d paired queue dispatch cases; all 26 callback boundaries, masks, aliasing, locking and serial flushes\n", g_cases);
    return 0;
}
