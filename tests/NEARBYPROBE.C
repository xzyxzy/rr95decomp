#include "RETAIL.H"
#include "../src/NEARBYNET.H"

struct Racer *g_pPlayerRacer;
struct RacerTable g_apRacers;
int g_nMaxRacerCount;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
DWORD g_dwFrameCounter, g_dwNetTrafficPending;
RaceStatePacket g_abNetHazardRecords[8], g_abNetTrafficRecords[8], g_abNetLightRecords[8];
ObjList *g_pEntityList;
int g_nNetworkRiderAhead, g_nNetworkRiderBehind;
int g_nNetworkTrafficEnabled, g_nTrackScrollBase, g_nRenderFarClip;
void *g_pSegmentTable[128];
DWORD g_adwTrafficEntityTemplate[26], g_aTrafficTypeTemplateRows[4][6];
void LoadCourseTrafficArt(void) { Fail("Unexpected traffic setup"); }
void ClearTrafficArtSlots(void) { Fail("Unexpected traffic setup"); }
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList) { Fail("Unexpected traffic setup"); return 0; }
void __fastcall DestroyObjectPool(ObjList *pPool) { Fail("Unexpected traffic setup"); }
void __fastcall ScheduleEntityPoolReturn(void *pEntity) { Fail("Unexpected traffic zone test"); }
int GetRandomInt(void) { Fail("Unexpected traffic spawn"); return 0; }
void __fastcall InitializeTrafficVehicleAnim(void *pChannel, signed char bType) { Fail("Unexpected traffic spawn"); }
BYTE *__fastcall CreateEntity(ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, void *pOwner) { Fail("Unexpected traffic spawn"); return 0; }
DWORD __fastcall GetTrafficVehicleFlags(char bType) { Fail("Unexpected traffic spawn"); return 0; }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected traffic event"); }

static BYTE *g_retail;
static BYTE g_bikes[17][0x32c], g_riders[16][0x32c], g_tracks[17][0x60];
static BYTE g_entities[18][0x32c], g_aux[0x120];
static ObjList g_list;
static DWORD g_trace[2][128][4], g_count[2];
static BYTE g_packets[2][0x240], g_savedBikes[2][sizeof(g_bikes)], g_savedEntities[2][sizeof(g_entities)];
static DWORD g_state[2][8];
static int g_side, g_test;
static DWORD g_rng;

#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail + (a) - 0x400000)))

static DWORD RandomValue(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    return g_rng;
}
static void Fill(void *p, int n)
{
    int i;
    for (i = 0; i < n; ++i) ((BYTE *)p)[i] = (BYTE)(RandomValue() >> 24);
}
static DWORD *Log(int kind)
{
    DWORD *p;
    if (g_count[g_side] >= 128) Fail("Nearby trace overflow");
    p = g_trace[g_side][g_count[g_side]++]; p[0] = kind;
    return p;
}
void __fastcall SetNetworkDirtyFlag(int client, BYTE tag, BYTE racer)
{
    DWORD *p = Log(1); p[1] = client; p[2] = tag; p[3] = racer;
}
void __fastcall UpdateEntity(struct Entity *pEntity, int frame, char track)
{
    BYTE *entity = (BYTE *)pEntity;
    DWORD *p = Log(2);
    p[1] = (DWORD)entity; p[2] = frame; p[3] = (BYTE)track;
    *(int *)(entity + 0x1c) += g_test % 5 - 2;
    if (g_test & 0x400) *(DWORD *)(entity + 0x200) = 1;
}
static void Patch(DWORD a, void *f)
{
    BYTE *p = g_retail + a - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)f - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Seed(int test)
{
    static const int distances[] = {-0x2d01,-0x2d00,-0x2cff,-513,-512,-257,-256,-255,-1,0,1,255,256,257,511,512,0x45ff,0x4600,0x4601};
    static const DWORD kinds[] = {0x10,0x10,0x40,0x80,0x100,0x200,0x20,4,8,0x50,0x3c0};
    int i, count, position, type;
    BYTE *p;

    g_test = test; g_rng = test * 47317UL + 1;
    memset(g_trace[g_side], 0, sizeof(g_trace[g_side])); g_count[g_side] = 0;
    memset(g_state[g_side], 0, sizeof(g_state[g_side]));
    Fill(g_bikes, sizeof(g_bikes)); Fill(g_riders, sizeof(g_riders));
    Fill(g_tracks, sizeof(g_tracks)); Fill(g_entities, sizeof(g_entities)); Fill(g_aux, sizeof(g_aux));
    Fill(g_abNetHazardRecords, sizeof(g_abNetHazardRecords)); Fill(g_abNetTrafficRecords, sizeof(g_abNetTrafficRecords)); Fill(g_abNetLightRecords, sizeof(g_abNetLightRecords));
    memcpy(g_retail + 0xc1280, g_abNetHazardRecords, sizeof(g_abNetHazardRecords));
    memcpy(g_retail + 0xc1340, g_abNetTrafficRecords, sizeof(g_abNetTrafficRecords));
    memcpy(g_retail + 0xc35d0, g_abNetLightRecords, sizeof(g_abNetLightRecords));
    g_dwNetTrafficPending = *(DWORD *)(g_retail + 0xc3b20) = test & 0x10 ? 3 : 0;
    g_nNetworkRiderAhead = *(int *)(g_retail + 0x75688) = test;
    g_nNetworkRiderBehind = *(int *)(g_retail + 0x7568c) = ~test;
    g_wPendingLightId = *(short *)(g_retail + 0x75764) = test & 1 ? -1 : (short)test;
    g_bPendingLightPhase = g_retail[0x9e658] = (BYTE)(test >> 3);
    g_dwFrameCounter = *(DWORD *)(g_retail + 0xb7ecc) = RandomValue();
    g_nMaxRacerCount = *(int *)(g_retail + 0x642d4) = test % 16 + 1;
    g_bIsNetworkHost = g_retail[0xc5af9] = (BYTE)(test & 1);
    g_bHasJoinedNetwork = g_retail[0xc5b00] = (BYTE)((test >> 1) & 1);
    position = test * 817UL;
    if (test & 0x80) position = -position;
    if (test & 0x100) position = 0x7fffff00UL + (test & 255);
    for (i = 0; i < 17; ++i) {
        *(int *)(g_bikes[i] + 0x1c) = position + distances[(test + i) % 19];
        *(BYTE **)(g_bikes[i] + 0x2c) = g_tracks[i];
        g_bikes[i][0x300] = (BYTE)(test & (1 << (i % 15)) ? 0 : 1);
        g_bikes[i][0x328] = (BYTE)(i % 8);
        *(int *)(g_bikes[i] + 0x324) = (test + i) % 7 == 0 ? 0 : -1;
        if (i < 16) {
            ((BYTE **)&g_apRacers)[i] = g_bikes[i]; ((BYTE **)&g_apRacers)[i + 16] = g_riders[i];
            *(BYTE **)(g_riders[i] + 0x1c4) = g_bikes[i];
        }
    }
    memcpy(g_retail + 0xc7f70, &g_apRacers, sizeof(g_apRacers));
    g_pPlayerRacer = (struct Racer *)(*(BYTE **)(g_retail + 0x642d8) = test & 0x20 ? g_bikes[0] : g_bikes[16]);
    ((BYTE *)g_pPlayerRacer)[0x328] = (BYTE)(test % 8);
    count = test % 17;
    for (i = 0; i < count + 2; ++i) {
        p = g_entities[i];
        ((ObjNode *)p)->pNext = i <= count ? (ObjNode *)g_entities[i + 1] : 0;
        ((ObjNode *)p)->pPrev = i ? (ObjNode *)g_entities[i - 1] : 0;
        type = kinds[(test + i) % 11];
        *(DWORD *)(p + 0xc4) = type;
        *(int *)(p + 0x1c) = position + distances[(test * 3 + i) % 19];
        if (test & 0x200) *(int *)(p + 0x1c) = position / 2 + i;
        *(BYTE **)(p + 0x2c) = test & (1 << (i % 15)) ? g_tracks[0] : 0;
        *(DWORD *)(p + 0x200) = (test + i) % 3 == 0;
        *(DWORD *)(p + 0x204) = (test + i) % 5 == 0;
        *(DWORD *)(p + 0x100) = (test + i) % 7 == 0;
        *(BYTE **)(p + 0x1ec) = (test + i) & 1 ? g_aux : 0;
        *(BYTE **)(p + 0xec) = g_aux;
    }
    g_list.pHead = (ObjNode *)g_entities[0]; g_list.pTail = (ObjNode *)g_entities[count + 1];
    g_pEntityList = *(ObjList **)(g_retail + 0x6dcc8) = &g_list;
}
static void Snapshot(void)
{
    memcpy(g_packets[g_side], g_side ? (BYTE *)g_abNetHazardRecords : g_retail + 0xc1280, 0xc0);
    memcpy(g_packets[g_side] + 0xc0, g_side ? (BYTE *)g_abNetTrafficRecords : g_retail + 0xc1340, 0xc0);
    memcpy(g_packets[g_side] + 0x180, g_side ? (BYTE *)g_abNetLightRecords : g_retail + 0xc35d0, 0xc0);
    memcpy(g_savedBikes[g_side], g_bikes, sizeof(g_bikes));
    memcpy(g_savedEntities[g_side], g_entities, sizeof(g_entities));
    g_state[g_side][0] = ACTIVE(DWORD, g_dwNetTrafficPending, 0x4c3b20);
    g_state[g_side][1] = ACTIVE(int, g_nNetworkRiderAhead, 0x475688);
    g_state[g_side][2] = ACTIVE(int, g_nNetworkRiderBehind, 0x47568c);
    g_state[g_side][3] = (WORD)ACTIVE(short, g_wPendingLightId, 0x475764);
    g_state[g_side][4] = ACTIVE(BYTE, g_bPendingLightPhase, 0x49e658);
    g_state[g_side][5] = g_count[g_side];
}
static void Check(int phase, int test)
{
    int i;
    if (memcmp(g_packets[0],g_packets[1],sizeof(g_packets[0])) ||
        memcmp(g_savedBikes[0],g_savedBikes[1],sizeof(g_savedBikes[0])) ||
        memcmp(g_savedEntities[0],g_savedEntities[1],sizeof(g_savedEntities[0])) ||
        memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0])) || memcmp(g_state[0],g_state[1],sizeof(g_state[0]))) {
        printf("Nearby phase %d case %d differs\n",phase,test);
        for(i=0;i<8;++i) if(g_state[0][i]!=g_state[1][i]) printf("state %d: %08lx / %08lx\n",i,g_state[0][i],g_state[1][i]);
        for(i=0;i<0x240;++i) if(g_packets[0][i]!=g_packets[1][i]) printf("packet %x: %02x / %02x\n",i,g_packets[0][i],g_packets[1][i]);
        Fail("Nearby retail/C comparison failed");
    }
}
int main(int argc, char **argv)
{
    int phase, test, position;
    BYTE *ahead, *behind;
    if(argc!=2) Fail("Usage: NEARBYPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    Patch(0x43c4a0,SetNetworkDirtyFlag); Patch(0x437e60,UpdateEntity);
    for(phase=0;phase<8;++phase) for(test=0;test<8192;++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            position=*(int *)((BYTE *)g_pPlayerRacer+0x1c);
            switch(phase) {
            case 0:
                g_state[g_side][6]=g_side?SendTrafficSnapshot(g_entities[1],g_pPlayerRacer):
                    ((int (__fastcall *)(BYTE *,BYTE *))(g_retail+0x3e320))(g_entities[1],g_pPlayerRacer); break;
            case 1:
                if(g_side) SendTrafficLightSnapshot(g_entities[1],(short)(test*13),(char)test,g_pPlayerRacer);
                else ((void (__fastcall *)(BYTE *,short,char,BYTE *))(g_retail+0x3e430))(g_entities[1],(short)(test*13),(char)test,g_pPlayerRacer); break;
            case 2:
                if(g_side) SendHazardSnapshot(g_entities[1],g_pPlayerRacer);
                else ((void (__fastcall *)(BYTE *,BYTE *))(g_retail+0x3e500))(g_entities[1],g_pPlayerRacer); break;
            case 3:
                if(g_side) FindNearestNetworkRiders(g_pPlayerRacer,(struct Racer **)&ahead,(struct Racer **)&behind);
                else ((void (__fastcall *)(BYTE *,BYTE **,BYTE **))(g_retail+0x4f0d0))(g_pPlayerRacer,&ahead,&behind);
                g_state[g_side][6]=(DWORD)ahead; g_state[g_side][7]=(DWORD)behind; break;
            case 4:
                if(test&0x800) ((BYTE **)&g_apRacers)[17]=((BYTE **)(g_retail+0xc7f70))[17]=0;
                if(test&0x1000) *(BYTE **)(g_riders[2]+0x1c4)=0;
                if(g_side) StoreRacerPositions(); else ((void (*)(void))(g_retail+0x4f1b0))(); break;
            case 5:
                if(g_side) QueueRearTrafficPackets(position,g_pPlayerRacer);
                else ((void (__fastcall *)(int,BYTE *))(g_retail+0x4f270))(position,g_pPlayerRacer); break;
            case 6:
                if(g_side) QueueNearbyEntityPackets(position,g_pPlayerRacer);
                else ((void (__fastcall *)(int,BYTE *))(g_retail+0x4f300))(position,g_pPlayerRacer); break;
            case 7:
                if(g_side) ReplicateNearbyRiders(); else ((void (*)(void))(g_retail+0x4f040))(); break;
            }
            Snapshot();
        }
        Check(phase,test);
    }
    printf("Nearby selection, replication and snapshots: 65536 paired retail/C cases passed\n");
    return 0;
}
