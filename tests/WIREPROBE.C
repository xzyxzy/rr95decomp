#include "RETAIL.H"
#include "../src/RACEWIRE.H"

int g_nMaxRacerCount;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_abSessionRoster[0x108];
WORD g_awClientInWorldMasks[8];

static BYTE *g_image;
static BYTE g_racers[17][0x32c], g_partners[17][0x32c];
static int g_side, g_cases, g_client, g_racer, g_tag, g_serial, g_ipx, g_mode, g_flag;
static int g_count = 16, g_cop = -1, g_type, g_signedId;
static unsigned g_present = 0xffff, g_active = 0xff, g_blocked;
static DWORD g_frame;
typedef struct Snapshot {
    DWORD result, racers, partners, owners, masks, dirty, packets;
    BYTE mode;
} Snapshot;

static DWORD Hash(const void *p, DWORD n)
{
    const BYTE *b = (const BYTE *)p;
    DWORD h = 2166136261UL;
    while (n--) { h ^= *b++; h *= 16777619UL; }
    return h;
}
extern BYTE g_abNetStageDirtyChallenge[0x8], g_abNetStageDirtySessionInWorld[0x8], g_abNetStageDirtyRemount[0x80], g_abNetStageDirtyTraffic[0x8], g_abNetStageDirtyPace[0x8], g_abNetStageDirtyHazard[0x8], g_abNetStageDirtyDamage[0x80], g_abNetStageDirtySessionOwners[0x8], g_abNetStageDirtyOwnerAssign[0x80], g_abNetStageDirtyRacerStatus[0x80], g_abNetStageDirtyOwnerRequest[0x80], g_abNetStageDirtyCopState[0x40], g_abNetStageDirtyLight[0x8], g_abNetStageDirtyBikePos[0x80], g_abNetStageDirtyInput[0x80], g_abNetStageDirtyRiderPos[0x80];
typedef struct DirtyTable { BYTE *p; DWORD rva, size; } DirtyTable;
static DirtyTable g_dirty[] = {
    {(BYTE *)&g_NetworkTables, 0x98118, sizeof(g_NetworkTables)},
    {g_abNetStageDirtyChallenge, 0x98da8, 0x8},
    {g_abNetStageDirtySessionInWorld, 0x98db0, 0x8},
    {g_abNetStageDirtyRemount, 0x98e50, 0x80},
    {g_abNetStageDirtyTraffic, 0x990d0, 0x8},
    {g_abNetStageDirtyPace, 0x99258, 0x8},
    {g_abNetStageDirtyHazard, 0x99320, 0x8},
    {g_abNetStageDirtyDamage, 0x99328, 0x80},
    {g_abNetStageDirtySessionOwners, 0x993a8, 0x8},
    {g_abNetStageDirtyOwnerAssign, 0x996b0, 0x80},
    {g_abNetStageDirtyRacerStatus, 0x99b30, 0x80},
    {g_abNetStageDirtyOwnerRequest, 0x99bb0, 0x80},
    {g_abNetStageDirtyCopState, 0x99d30, 0x40},
    {g_abNetStageDirtyLight, 0x99d70, 0x8},
    {g_abNetStageDirtyBikePos, 0x9ab38, 0x80},
    {g_abNetStageDirtyInput, 0x9abd8, 0x80},
    {g_abNetStageDirtyRiderPos, 0x9acd8, 0x80},
};
static DWORD DirtyHash(void)
{
    int i;
    DWORD h = 0;
    for (i = 0; i < (int)(sizeof(g_dirty) / sizeof(g_dirty[0])); ++i)
        h = h * 31 + Hash(g_side ? g_dirty[i].p : g_image + g_dirty[i].rva, g_dirty[i].size);
    return h;
}
static void Initialize(void)
{
    int i;
    BYTE **racers = g_side ? (BYTE **)&g_apRacers : (BYTE **)(g_image + 0xc7f70);
    BYTE *roster = g_side ? g_abSessionRoster : g_image + 0x97300;
    BYTE *blocked = g_side ? g_abClientRaceFinished : g_image + 0x972d8;
    signed char *owners = g_side ? g_abNetworkRacerOwner : (signed char *)(g_image + 0xc4fb0);
    WORD *masks = g_side ? g_awClientInWorldMasks : (WORD *)(g_image + 0xc4e20);

    memset(g_racers, 0x79, sizeof(g_racers));
    memset(g_partners, 0xd5, sizeof(g_partners));
    memset(roster, 0xa6, sizeof(g_abSessionRoster));
    for (i = 0; i < (int)(sizeof(g_dirty) / sizeof(g_dirty[0])); ++i)
        memset(g_side ? g_dirty[i].p : g_image + g_dirty[i].rva, 0x5a, g_dirty[i].size);
    memset(g_side ? (BYTE *)g_abNetSendCopStateBuf : g_image + 0xc5780, 0x9e, sizeof(g_abNetSendCopStateBuf));
    for (i = 0; i < 17; ++i) {
        g_racers[i][0x328] = (BYTE)(i == 16 ? 15 : i);
        *(int *)(g_racers[i] + 0x324) = g_type == 3 ? i % 3 - 1 : g_type - 1;
        *(BYTE **)(g_racers[i] + 0x2fc) = g_partners[i];
        if (i < 16) {
            racers[i] = g_present & (1 << i) ? g_racers[i] : 0;
            owners[i] = (signed char)(i % 8);
        }
        if (i < 8) {
            roster[i * 32 + 7] = (BYTE)((g_active >> i) & 1);
            blocked[i] = (BYTE)((g_blocked >> i) & 1);
            masks[i] = (WORD)(0xffff ^ (1 << ((i + 3) & 15)));
        }
    }
    g_racers[0][0x328] = (BYTE)g_racer;
    if (g_signedId) g_racers[3][0x328] = 0xff;
    if (g_side) {
        g_pPlayerRacer = g_racers[0]; g_pCopRacer = g_cop < 0 ? 0 : g_racers[g_cop];
        g_nMaxRacerCount = g_count; g_dwFrameCounter = g_frame;
        g_bIsNetworkHost = (BYTE)g_serial; g_bHasJoinedNetwork = (BYTE)g_ipx;
        g_bCopReleasePending = 0xa5; g_bCopAnnouncementPending = (BYTE)g_flag; g_bRacerTableReady = (BYTE)g_mode;
    } else {
        *(BYTE **)(g_image + 0x642d8) = g_racers[0];
        *(BYTE **)(g_image + 0x642dc) = g_cop < 0 ? 0 : g_racers[g_cop];
        *(int *)(g_image + 0x642d4) = g_count; *(DWORD *)(g_image + 0xb7ecc) = g_frame;
        g_image[0xc5af9] = (BYTE)g_serial; g_image[0xc5b00] = (BYTE)g_ipx;
        g_image[0x6cf20] = 0xa5; g_image[0x6cf24] = (BYTE)g_flag; g_image[0x6ddd4] = (BYTE)g_mode;
    }
}
static void Run(int kind, Snapshot *s)
{
    Initialize(); memset(s, 0, sizeof(*s));
    switch (kind) {
    case 0: s->result = g_side ? (BYTE)IsNetworkClientRacing(g_client) :
        (BYTE)((char (__fastcall *)(int))(g_image + 0x2fb20))(g_client); break;
    case 1: s->result = g_side ? GetNetworkClientCount() : ((int (*)(void))(g_image + 0x31840))(); break;
    case 2: if (g_side) PublishCopState(); else ((void (*)(void))(g_image + 0x320d0))(); break;
    case 3: if (g_side) BuildCopStatePacket(); else ((void (*)(void))(g_image + 0x32100))(); break;
    case 4: if (g_side) ReleaseClientRacerAssignments(g_client); else ((void (__fastcall *)(int))(g_image + 0x32370))(g_client); break;
    case 5: if (g_side) ReleaseRacerOwnership(g_racers[g_racer], g_client);
        else ((void (__fastcall *)(BYTE *, int))(g_image + 0x323f0))(g_racers[g_racer], g_client); break;
    case 6: if (g_side) ReleaseCopOwnership(g_client); else ((void (__fastcall *)(int))(g_image + 0x32420))(g_client); break;
    case 7: if (g_side) DeactivateNetworkRacer(g_client); else ((void (__fastcall *)(int))(g_image + 0x32440))(g_client); break;
    case 8: if (g_side) SetCopReleasePending((BYTE)g_mode); else ((void (__fastcall *)(BYTE))(g_image + 0x32930))((BYTE)g_mode); break;
    case 9: s->result = g_side ? IsCopAnnouncementPending() : ((BYTE (*)(void))(g_image + 0x329a0))(); break;
    case 10: s->result = g_side ? IsRacerTableReady() : ((BYTE (*)(void))(g_image + 0x3c490))(); break;
    case 11: if (g_side) SetNetworkDirtyFlag(g_client, (BYTE)g_tag, (BYTE)g_racer);
        else ((void (__fastcall *)(int, BYTE, BYTE))(g_image + 0x3c4a0))(g_client, (BYTE)g_tag, (BYTE)g_racer); break;
    case 12: if (g_side) BroadcastNetworkDirty((BYTE)g_tag, (BYTE)g_racer);
        else ((void (__fastcall *)(BYTE, BYTE))(g_image + 0x3c640))((BYTE)g_tag, (BYTE)g_racer); break;
    case 13: s->result = g_side ? (DWORD)FindRacerById(g_client) :
        (DWORD)((BYTE *(__fastcall *)(int))(g_image + 0x3c770))(g_client); break;
    }
    s->racers = Hash(g_racers, sizeof(g_racers)); s->partners = Hash(g_partners, sizeof(g_partners));
    s->owners = Hash(g_side ? (BYTE *)g_abNetworkRacerOwner : g_image + 0xc4fb0, sizeof(g_abNetworkRacerOwner));
    s->masks = Hash(g_side ? (BYTE *)g_awClientInWorldMasks : g_image + 0xc4e20, sizeof(g_awClientInWorldMasks));
    s->dirty = DirtyHash();
    s->packets = Hash(g_side ? (BYTE *)g_abNetSendCopStateBuf : g_image + 0xc5780, sizeof(g_abNetSendCopStateBuf));
    s->mode = g_side ? g_bCopReleasePending : g_image[0x6cf20];
}
static void Check(int kind)
{
    Snapshot s[2];
    g_side = 0; Run(kind, s); g_side = 1; Run(kind, s + 1);
    if (memcmp(s, s + 1, sizeof(*s))) {
        fprintf(stderr, "Wire mismatch kind=%d case=%d client=%d racer=%d tag=%d serial=%d ipx=%d count=%d cop=%d present=%x active=%x blocked=%x type=%d\n",
            kind, g_cases, g_client, g_racer, g_tag, g_serial, g_ipx, g_count, g_cop, g_present, g_active, g_blocked, g_type);
        fprintf(stderr, "result=%lx/%lx racers=%lx/%lx partners=%lx/%lx owners=%lx/%lx masks=%lx/%lx dirty=%lx/%lx packets=%lx/%lx\n",
            s[0].result,s[1].result,s[0].racers,s[1].racers,s[0].partners,s[1].partners,s[0].owners,s[1].owners,
            s[0].masks,s[1].masks,s[0].dirty,s[1].dirty,s[0].packets,s[1].packets);
        Fail("Retail and C racer-network behavior differ");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    int i, j, k, mode, cop;
    int counts[] = {0,1,2,8,15,16};
    unsigned masks[] = {0,1,0x55,0x80,0xff};
    unsigned present[] = {0,0x7fff,0xffff,0xaaaa};
    if (argc != 2) Fail("Usage: WIREPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    for (g_mode = 0; g_mode < 256; ++g_mode) {
        g_flag = g_mode; Check(8); Check(9); Check(10);
    }
    for (g_client = 0; g_client < 8; ++g_client) {
        for (g_tag = 0; g_tag < 256; ++g_tag) for (g_racer = 0; g_racer < 16; ++g_racer) Check(11);
        for (g_racer = 0; g_racer < 16; ++g_racer) Check(5);
        for (i = 0; i < 5; ++i) for (j = 0; j < 5; ++j) {
            g_active = masks[i]; g_blocked = masks[j]; Check(0); Check(1);
        }
    }
    for (mode = 0; mode < 4; ++mode) for (g_racer = 0; g_racer < 16; ++g_racer) {
        g_serial = mode & 1; g_ipx = mode >> 1; g_tag = NETWORK_COP_STATE_TAG;
        g_frame = g_racer & 1 ? 0xffffffff : 0x12345678;
        for (g_type = 0; g_type < 4; ++g_type) for (i = 0; i < 5; ++i) {
            g_active = masks[i]; g_blocked = masks[(i + 1) % 5];
            // The player's slot is its network client index, so the tag-13 table holds eight records.
            if (g_racer < NETWORK_CLIENT_COUNT) { Check(2); Check(3); }
            Check(12);
            if (g_racer < NETWORK_CLIENT_COUNT) for (g_client = 0; g_client < 8; ++g_client) Check(6);
        }
    }
    g_racer = 0;
    g_serial = 0; g_ipx = 0;
    for (g_client = 0; g_client < 8; ++g_client) for (g_mode = 0; g_mode < 2; ++g_mode) {
        for (g_type = 0; g_type < 4; ++g_type) for (cop = 0; cop < 3; ++cop) {
            g_cop = cop == 0 ? -1 : cop == 1 ? 15 : 16;
            for (k = 0; k < 4; ++k) for (i = 0; i < 6; ++i) for (g_flag = 0; g_flag < 2; ++g_flag) {
                g_present = present[k]; g_count = counts[i]; g_serial = i & 1; g_ipx = (i >> 1) & 1;
                Check(4); Check(7);
            }
        }
    }
    g_signedId = 1;
    for (g_mode = 0; g_mode < 2; ++g_mode) for (g_client = -1; g_client < 17; ++g_client) {
        for (i = 0; i < 6; ++i) for (cop = 0; cop < 3; ++cop) for (k = 0; k < 4; ++k) {
            g_cop = cop == 0 ? -1 : cop == 1 ? 15 : 16;
            g_present = present[k]; g_count = counts[i]; Check(13);
        }
    }
    printf("Racer/network: %d paired retail/C cases passed (unhooked dependency chain)\n", g_cases);
    return 0;
}
