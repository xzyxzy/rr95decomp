#include "RETAIL.H"
#include "../src/NETSTAGE.H"
#include "../src/OBJPOOL.H"

struct Racer *g_pPlayerRacer, *g_pCopRacer;
struct RacerTable g_apRacers;
BYTE g_bIsNetworkHost;
int g_nMaxRacerCount;
ObjList *g_pHazardActorPool;
extern BYTE g_bLinkLatencyFrames, g_abPendingNetRelayFrames[0x260];
extern RaceStatePacket g_abNetRelayRecentBikePos[16];
extern RaceStatePacket g_abNetRelayRacerStatusCopies[128], g_abNetRelayEjections[32];
extern BYTE g_abNetBikeMountState[0x10];
extern RaceStatePacket g_abNetRecvRiderPos[16], g_abNetRecvEjection[32], g_abNetRecvRemount[16];
extern RaceStatePacket g_abNetQueueHazard[64], g_abNetRecvBikePos[16], g_abNetSendInputRecords[16];
extern RaceStatePacket g_abNetQueueTrafficSnapshots[64], g_abNetQueueLight[64], g_abNetRecvDamagePackets[16], g_abNetRecvInput[16];
extern DWORD g_dwNetworkSampleStage, g_dwLatencyProbeFrame, g_dwNetRemoteFrame;
extern BYTE g_abNetStageDirtyChallenge[8], g_abNetStageDirtySessionInWorld[8], g_abNetStageDirtyRemount[0x80], g_abNetStageDirtyUnusedTable[0x80];
extern BYTE g_abNetStageDirtyTraffic[8], g_abNetStageDirtyPace[8], g_abNetStageDirtyTransitions[0x40], g_abNetStageDirtyHazard[8];
extern BYTE g_abNetStageDirtyDamage[0x80], g_abNetStageDirtySessionOwners[8], g_abNetStageDirtyOwnerAssign[0x80], g_abNetStageDirtyRacerStatus[0x80];
extern BYTE g_abNetStageDirtyOwnerRequest[0x80], g_abNetRelayDirtyUnusedFlags[0x80], g_abNetStageDirtyCopState[0x40], g_abNetStageDirtyLight[8];
extern BYTE g_abNetStageDirtyBikePos[0x80], g_abNetStageDirtyInput[0x80], g_abNetStageDirtyRiderPos[0x80];
int g_anPredictedRacerState[6];
void ResetNetworkGlobals(void);

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define BLOCK(name, address) {&(name), (address), sizeof(name)}
typedef struct Block { void *pData; DWORD dwAddress, dwSize; } Block;
static Block g_blocks[] = {
    BLOCK(g_NetworkTables, 0x00498118),
    BLOCK(g_abNetStageDirtyChallenge, 0x00498da8), BLOCK(g_abNetStageDirtySessionInWorld, 0x00498db0),
    BLOCK(g_anPredictedRacerState, 0x00498db8), BLOCK(g_abNetRelayDirtyRiderPos, 0x00498dd0),
    BLOCK(g_abNetStageDirtyRemount, 0x00498e50), BLOCK(g_abNetStageDirtyUnusedTable, 0x00498ed0),
    BLOCK(g_abNetRelayRiderPos, 0x00498f50), BLOCK(g_abNetStageDirtyTraffic, 0x004990d0),
    BLOCK(g_abNetRelayRemount, 0x004990d8), BLOCK(g_abNetStageDirtyPace, 0x00499258),
    BLOCK(g_abNetRelayDirtyRemountFlags, 0x00499260), BLOCK(g_abNetStageDirtyTransitions, 0x004992e0),
    BLOCK(g_abNetStageDirtyHazard, 0x00499320), BLOCK(g_abNetStageDirtyDamage, 0x00499328),
    BLOCK(g_abNetStageDirtySessionOwners, 0x004993a8), BLOCK(g_abNetRelayDirtyEjection, 0x004993b0),
    BLOCK(g_abNetStageFrames, 0x00499430), BLOCK(g_adwNetStageRecordCounts, 0x00499690),
    BLOCK(g_abNetStageDirtyOwnerAssign, 0x004996b0), BLOCK(g_abNetRelayDirtyRacerStatus, 0x00499730),
    BLOCK(g_abNetStageDirtyRacerStatus, 0x00499b30), BLOCK(g_abNetStageDirtyOwnerRequest, 0x00499bb0),
    BLOCK(g_abNetRelayDirtyUnusedFlags, 0x00499c30), BLOCK(g_abNetRelayDirtyDamage, 0x00499cb0),
    BLOCK(g_abNetStageDirtyCopState, 0x00499d30), BLOCK(g_abNetStageDirtyLight, 0x00499d70),
    BLOCK(g_abNetRelayOwnerAssign, 0x00499d78), BLOCK(g_abNetRelayDamage, 0x0049a978),
    BLOCK(g_abNetQueueDirtyHazards, 0x0049aaf8), BLOCK(g_abNetStageDirtyBikePos, 0x0049ab38),
    BLOCK(g_adwNetRelayRecordCounts, 0x0049abb8), BLOCK(g_abNetStageDirtyInput, 0x0049abd8),
    BLOCK(g_abNetRelayDirtyInput, 0x0049ac58), BLOCK(g_abNetStageDirtyRiderPos, 0x0049acd8),
    BLOCK(g_bLinkLatencyFrames, 0x0046ddd8), BLOCK(g_dwNetworkSampleStage, 0x0046dddc),
    BLOCK(g_abPendingNetRelayFrames, 0x004978f8), BLOCK(g_abNetRelayRecentBikePos, 0x00497b58),
    BLOCK(g_abNetRelayDirtyOwnerAssign, 0x00497cd8), BLOCK(g_abNetStageDirtyStateUpdate, 0x004980d8),
    BLOCK(g_abNetRelayRacerStatusCopies, 0x0049ad58), BLOCK(g_abNetRelayEjections, 0x0049b958),
    BLOCK(g_abNetRelayDirtyCopState, 0x0049bc58), BLOCK(g_abNetBikeMountState, 0x0049bc98),
    BLOCK(g_abNetQueueDirtyTraffic, 0x0049bca8),
    BLOCK(g_abNetHazardRecords, 0x004c1280), BLOCK(g_abNetTrafficRecords, 0x004c1340),
    BLOCK(g_abNetRecvRiderPos, 0x004c1400), BLOCK(g_abNetRecvEjection, 0x004c1580),
    BLOCK(g_dwLatencyProbeFrame, 0x004c1880), BLOCK(g_abNetSendDamage, 0x004c1890),
    BLOCK(g_abNetRecvRemount, 0x004c1a10), BLOCK(g_abNetQueueHazard, 0x004c1b90),
    BLOCK(g_abNetRecvBikePos, 0x004c2190), BLOCK(g_abNetSendInputRecords, 0x004c2310),
    BLOCK(g_abNetSendRiderPos, 0x004c2490), BLOCK(g_abNetSendEjection, 0x004c2610),
    BLOCK(g_abNetQueueTrafficSnapshots, 0x004c2910), BLOCK(g_abNetPaceRecords, 0x004c2f10),
    BLOCK(g_abNetQueueLight, 0x004c2fd0), BLOCK(g_abNetLightRecords, 0x004c35d0),
    BLOCK(g_abNetRecvDamagePackets, 0x004c3690), BLOCK(g_abNetRecvInput, 0x004c3810),
    BLOCK(g_dwNetRemoteFrame, 0x004c3990), BLOCK(g_abNetSendRemount, 0x004c39a0),
    BLOCK(g_dwNetTrafficPending, 0x004c3b20), BLOCK(g_abNetSendBikePos, 0x004c3b30)
};
static BYTE *g_retail;
static DWORD g_trace[2][64], g_calls[2];
static BYTE g_packet[2][0x4c];
static int g_side, g_seed;

static void Record(DWORD value)
{
    if (g_calls[g_side] == COUNT(g_trace[0])) Fail("Reset trace overflow");
    g_trace[g_side][g_calls[g_side]++] = value;
}
void __fastcall SetRacerTableReady(BYTE mode) { Record(0x100 + mode); }
void ClearRosterBuffers(void) { Record(0x200); }
void InitializeRosterGlobals(void) { Record(0x300); }
ObjList *__fastcall CreateObjectPool(int size, int count, ObjList *list)
{ Fail("Unexpected reset pool allocation"); return 0; }
int GetNetworkClientCount(void) { Fail("Unexpected racer enumeration"); return 0; }
char __fastcall IsNetworkClientRacing(int client)
{
    Record(0x400 + client);
    return (char)((g_seed >> client) & 1);
}
void __fastcall SendMessageToRider(int client, BYTE *packet, DWORD size)
{
    DWORD *counts = g_side ? NET_STAGE_COUNTS : (DWORD *)(g_retail + 0x99690);
    Record(0x500 + client);
    Record(counts[client]);
    if (size != sizeof(g_packet[0])) Fail("Reset staging packet size");
    memcpy(g_packet[g_side], packet, size);
}
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x00400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Seed(void)
{
    unsigned int i;
    DWORD j, random = g_seed + 1;
    BYTE *p, *original;
    for (i = 0; i < COUNT(g_blocks); ++i) {
        p = (BYTE *)g_blocks[i].pData;
        original = g_retail + g_blocks[i].dwAddress - 0x00400000;
        for (j = 0; j < g_blocks[i].dwSize; ++j) {
            random = random * 1664525UL + 1013904223UL;
            p[j] = original[j] = (BYTE)(random >> 24);
        }
    }
    memset(g_trace, 0, sizeof(g_trace));
    memset(g_calls, 0, sizeof(g_calls));
    memset(g_packet, 0, sizeof(g_packet));
}
static void Check(void)
{
    unsigned int i;
    BYTE *original;
    for (i = 0; i < COUNT(g_blocks); ++i) {
        original = g_retail + g_blocks[i].dwAddress - 0x00400000;
        if (memcmp(original, g_blocks[i].pData, g_blocks[i].dwSize)) {
            printf("Reset seed %d table 0x%08lx differs\n", g_seed, g_blocks[i].dwAddress);
            Fail("Reset/staging storage comparison");
        }
    }
    if (memcmp(g_trace[0], g_trace[1], sizeof(g_trace[0])) || g_calls[0] != g_calls[1] ||
        memcmp(g_packet[0], g_packet[1], sizeof(g_packet[0]))) Fail("Reset/staging call trace");
}
int main(int argc, char **argv)
{
    int client, cases = 0;
    if (argc != 2) Fail("Usage: NETRESETPROBE retail.exe");
    g_retail = MapRetail(argv[1]);
    Patch(0x0043c480, SetRacerTableReady);
    Patch(0x00432ab0, ClearRosterBuffers);
    Patch(0x00431890, InitializeRosterGlobals);
    Patch(0x0042fb20, IsNetworkClientRacing);
    Patch(0x004305c0, SendMessageToRider);
    for (g_seed = 0; g_seed < 256; ++g_seed) {
        Seed();
        g_side = 0;
        ((void (*)(void))(g_retail + 0x40440))();
        g_side = 1;
        ResetNetworkGlobals();
        Check();
        ++cases;
        for (client = 0; client < 8; ++client) {
            NET_STAGE_FRAMES[client].bRecords = g_retail[0x99431 + client * 0x4c] = 3;
            NET_STAGE_COUNTS[client] = ((DWORD *)(g_retail + 0x99690))[client] = 2;
            g_side = 0;
            ((void (__fastcall *)(int))(g_retail + 0x3cff0))(client);
            g_side = 1;
            FlushNetworkStageFrame(client);
            Check();
            ++cases;
        }
    }
    printf("Network reset and staging integration: %d paired cases passed\n", cases);
    return 0;
}
