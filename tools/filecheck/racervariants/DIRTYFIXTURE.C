// Unused references from RACEREPLICATION's complete joined object. The publisher's
// BroadcastNetworkDirty call is intercepted in the paired process; reaching
// either roster callee means that boundary was not substituted.
#include "../../../tests/RETAIL.H"
#include "../../../src/RACEWIRE.H"

struct NetworkTables g_NetworkTables;
struct RacerTable g_apRacers;
struct Racer *g_pCopRacer;
int g_nMaxRacerCount;
BYTE g_abNetStageDirtyChallenge[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtySessionInWorld[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyRemount[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtyTraffic[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyPace[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyHazard[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtySessionOwners[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtyRacerStatus[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtyOwnerRequest[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyLight[NETWORK_CLIENT_COUNT];
BYTE g_abNetStageDirtyBikePos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
BYTE g_abNetStageDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

int GetNetworkClientCount(void)
{
    Fail("Unexpected roster count in the racer-variant probe");
    return 0;
}

char __fastcall IsNetworkClientRacing(int nClient)
{
    Fail("Unexpected roster query in the racer-variant probe");
    return 0;
}
