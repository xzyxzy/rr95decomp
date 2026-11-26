#include "RETAIL.H"
#include "../src/STREAMCTL.H"
#include "../src/CAMERAFRAME.H"
#include "../src/GAMEEVENT.H"

extern BYTE g_bNitroEngineLoop, g_bPlayerInTunnel;
extern int g_bRiderSlideLooping, g_bSirenActive, g_bSirenFast;
extern int g_nSirenPhaseFrames, g_bSirenPhaseEnding, g_nLastPlayerMountState, g_nRiderSlideVolume;
void ServiceRaceAudio(void);
void __fastcall UpdateEngineRpm(BYTE *pRacer);
void UpdatePlayerAudioEvents(void);
void __fastcall LogSkidEvent(BYTE *pRacer);
void ProcessAudioStreams(void);
void __fastcall ApplyEngineAudio(BYTE *pRacer);
void __fastcall CalculateRacerAudio(BYTE *pRacer);
int __fastcall GetMeanBranchGap(BYTE *pRacer);
void __fastcall RouteAudioStream(BYTE *pRacer, int nSlot);
void __fastcall ControlEngineStream(BYTE *pRacer, int nSlot);
void __fastcall ControlCarEngineStream(BYTE *pRacer, int nSlot);
void __fastcall FindClosestAudioRacer(BYTE **ppFirst, BYTE **ppSecond);
void ProcessAudioEvents(void);
void __fastcall CalculateAudioProperties(BYTE *pRacer, int *pEvent, int *pPitch, int *pVolume, int *pPan);
void __fastcall ProcessRiderSlideLoop(int *pEvent);
void __fastcall ProcessCopSiren(int *pEvent);
void __fastcall PlayOffRoadSkidSound(int *pEvent);

BYTE g_bSwapSpeakers;
DWORD g_aMixerRows[7][6], g_adwRaceMixLevels[10], g_dwPlayerVoiceOffset, g_dwFinishYellSounded;
int g_bRaceSfxReady, g_anCameraFrame[10];
BYTE *g_pPlayerRacer, *g_pCopRacer, *g_pSegmentTable[128];
SoundStreamTable g_SoundEffectTable;
BYTE g_abLocalPlayer[32];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
int __fastcall CheckAudioStreamStatus(SoundEffect *pTrack);
void __fastcall ControlAudioStream(SoundEffect *pTrack, int nFrequency, int nVolume, int nPan);
void __fastcall PlayAudioStream(SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags);
HWND g_dwMainWindow;
IUnknown *g_pDirectSound, *g_pRacePrimaryBuffer;
void *g_pRacePrimaryFormat;
int __fastcall InitializeAudioPlayback(HWND hWindow) { Fail("Unexpected race audio startup"); return 0; }
int __fastcall HandleMusicPlayback(HWND hWindow, int nCourse) { Fail("Unexpected race audio startup"); return 0; }
SoundEffect *__fastcall LoadSoundEffect(char *pszFilename) { Fail("Unexpected effect load"); return 0; }
char *__fastcall BuildAssetPath(const char *pszDir, const char *pszName, const char *pszExt) { Fail("Unexpected effect load"); return 0; }
void ReleaseSoundEffectStreams(void) { Fail("Unexpected race audio shutdown"); }
void ShutdownMidiMusic(void) { Fail("Unexpected race audio shutdown"); }
signed char g_abSurfaceZoneDrag[4] = {0, 2, 20, 30};

static BYTE *g_retail;
static int g_side, g_tests, g_case, g_kind;
static DWORD g_seed, g_randomSeed;
static BYTE g_racers[15][0x32c], g_nodes[15][0x200], g_segments[128][0x38];
static SoundEffect g_tracks[69];
static void *g_vtable[19];
static struct { void **vtable; int slot; DWORD status; HRESULT result; } g_buffers[69];
static int g_calls[4096][6], g_callCount;
static DWORD g_stateAddresses[] = {0x0046d994,0x0046d998,0x0046d99c,0x0046d9a0,0x0046d9a4,0x0046d9a8,0x004977b0};
static int *g_statePointers[] = {&g_bRiderSlideLooping,&g_bSirenActive,&g_bSirenFast,&g_nSirenPhaseFrames,&g_bSirenPhaseEnding,&g_nLastPlayerMountState,&g_nRiderSlideVolume};
static struct Result {
    BYTE racers[sizeof(g_racers)];
    SoundEffect tracks[69];
    DWORD status[69];
    struct AudioEvent events[AUDIO_EVENT_CAPACITY];
    int state[7], flags[3], queue[3], calls[4096][6], count;
    DWORD randomSeed;
} g_results[2];

static DWORD Next(void) { g_seed = g_seed * 1664525UL + 1013904223UL; return g_seed; }
int GetRandomInt(void) { g_randomSeed = g_randomSeed * 214013UL + 2531011UL; return (int)g_randomSeed; }
static void Patch(DWORD a, void *f)
{
    BYTE *p = g_retail + a - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)f - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Record(IUnknown *p, int op, int a, int b, int c)
{
    int slot = ((int *)p)[1], *call;
    if (slot < 0 || slot >= 69 || p != (IUnknown *)&g_buffers[slot]) Fail("Invalid sound buffer");
    if (g_callCount == 4096) Fail("Audio trace overflow");
    call = g_calls[g_callCount++];
    call[0] = slot; call[1] = op; call[2] = a; call[3] = b; call[4] = c;
    call[5] = g_tracks[slot].dwLooping;
}
static HRESULT WINAPI Status(IUnknown *p, DWORD *out)
{
    int slot = ((int *)p)[1]; Record(p, 9, 0, 0, 0);
    *out = g_buffers[slot].status; return g_buffers[slot].result;
}
static HRESULT WINAPI Play(IUnknown *p, DWORD a, DWORD b, DWORD c)
{
    Record(p, 12, a, b, c); g_buffers[((int *)p)[1]].status |= 1; return 0;
}
static HRESULT WINAPI Volume(IUnknown *p, DWORD n) { Record(p, 15, n, 0, 0); return 0; }
static HRESULT WINAPI Pan(IUnknown *p, DWORD n) { Record(p, 16, n, 0, 0); return 0; }
static HRESULT WINAPI Frequency(IUnknown *p, DWORD n) { Record(p, 17, n, 0, 0); return 0; }
static HRESULT WINAPI Stop(IUnknown *p)
{
    Record(p, 18, 0, 0, 0); g_buffers[((int *)p)[1]].status &= ~1UL; return 0;
}
static void Reset(int seed)
{
    int i, j;
    BYTE *p;
    g_seed = seed; g_randomSeed = seed * 31337UL; g_callCount = 0;
    memset(g_calls, 0, sizeof(g_calls));
    for (i = 0; i < 15; ++i) {
        p = g_racers[i];
        for (j = 0; j < sizeof(g_racers[i]); ++j) p[j] = (BYTE)(Next() >> 24);
        memset(g_nodes[i], 0, sizeof(g_nodes[i]));
        *(BYTE **)p = i == 14 ? 0 : g_racers[i + 1];
        *(BYTE **)(p + 4) = i ? g_racers[i - 1] : 0;
        *(int *)(p + 0x1c) = (i - 7) * 500 + (Next() % 401) - 200;
        *(int *)(p + 0x20) = Next() % 500;
        *(int *)(p + 0x28) = (int)(Next() % 1500 - 750) * 256 + (Next() & 255);
        *(BYTE **)(p + 0x2c) = g_nodes[i];
        *(int *)(p + 0xc4) = (i % 3) ? 4 : 16;
        *(int *)(p + 0xc8) = Next() % 700;
        *(int *)(p + 0xcc) = Next() % 256;
        *(int *)(p + 0xd4) = Next() % 20000 - 10000;
        *(int *)(p + 0xec) = Next() % 20000;
        *(int *)(p + 0x108) = Next() % 24000;
        *(BYTE **)(p + 0x140) = g_nodes[i];
        *(int *)(p + 0x158) = (int)(Next() % 7) - 2;
        *(int *)(p + 0x160) = Next() % 3;
        *(int *)(p + 0x23c) = Next() % 5;
        for (j = 0; j < 5; ++j) *(int *)(p + 0x1cc + j * 16) = Next() % 500;
        *(int *)(p + 0x2dc) = Next() % 0x10000;
        *(int *)(p + 0x2e0) = 0x9ffe;
        *(int *)(p + 0x2e8) = (seed & 1) ? *(int *)(p + 0xec) : 0;
        *(int *)(p + 0x2f4) = seed % 6;
        *(BYTE **)(p + 0x2fc) = g_racers[(i + 1) % 15];
        *(BYTE **)(g_nodes[i] + 0x28) = g_segments[i];
        g_nodes[i][0x36] = (BYTE)(Next() & 3);
        g_nodes[i][0x3c] = (BYTE)(Next() & 3);
    }
    g_pPlayerRacer = g_racers[7]; g_pCopRacer = g_racers[9];
    for (i = 0; i < 128; ++i) {
        memset(g_segments[i], 0, sizeof(g_segments[i]));
        *(BYTE **)g_segments[i] = g_segments[(i + 1) & 127];
        *(int *)(g_segments[i] + 0x24) = (int)(Next() % 2400) - 1200;
        g_pSegmentTable[i] = g_segments[i];
    }
    memset(g_anCameraFrame, 0, sizeof(g_anCameraFrame));
    g_nCameraSpeed = Next() % 12000;
    g_nCameraX = (int)(Next() % 200) - 100;
    g_nCameraZ = (int)(Next() % 401) - 200;
    for (i = 0; i < 69; ++i) {
        memset(&g_tracks[i], 0x8a, sizeof(g_tracks[i]));
        g_tracks[i].dwLooping = Next() % 3;
        g_buffers[i].vtable = g_vtable; g_buffers[i].slot = i;
        g_buffers[i].status = Next() & 3;
        g_buffers[i].result = (Next() % 7) ? 0 : (HRESULT)0x80004005;
        g_tracks[i].pSoundBuffer = (IUnknown *)&g_buffers[i];
        g_SoundEffectTable.apTracks[i] = &g_tracks[i];
    }
    g_bSwapSpeakers = (BYTE)(seed % 3);
    memset(g_aMixerRows, 0, sizeof(g_aMixerRows));
    g_aMixerRows[0][5] = !(seed % 5);
    for (i = 0; i < 10; ++i) g_adwRaceMixLevels[i] = (i & 1) ? !(Next() % 5) : Next() % 257;
    g_bRaceSfxReady = seed & 1; g_dwPlayerVoiceOffset = (seed & 1) ? 3 : 0;
    g_dwFinishYellSounded = seed % 3;
    g_bNitroEngineLoop = (BYTE)(seed & 1); g_bPlayerInTunnel = (BYTE)(seed & 2);
    for (i = 0; i < 7; ++i) *g_statePointers[i] = (int)(Next() % 3);
    g_nSirenPhaseFrames = seed % 605; g_nRiderSlideVolume = 12900 + seed % 8000;
    memset(g_adwAudioQueue, 0, sizeof(g_adwAudioQueue));
    g_dwAudioQueueCount = g_dwAudioQueueWriteCursor = g_dwAudioQueueReadCursor = 0;
}
static void ToRetail(void)
{
    int i;
    *(BYTE **)(g_retail + 0x642d8) = g_pPlayerRacer;
    *(BYTE **)(g_retail + 0x642dc) = g_pCopRacer;
    memcpy(g_retail + 0x9e820, g_pSegmentTable, sizeof(g_pSegmentTable));
    memcpy(g_retail + 0xb7ee0, g_anCameraFrame, sizeof(g_anCameraFrame));
    memcpy(g_retail + 0xc4060, &g_SoundEffectTable, sizeof(g_SoundEffectTable));
    memcpy(g_retail + 0x63038, g_aMixerRows, sizeof(g_aMixerRows));
    memcpy(g_retail + 0x97668, g_adwRaceMixLevels, sizeof(g_adwRaceMixLevels));
    memcpy(g_retail + 0x97698, g_adwAudioQueue, sizeof(g_adwAudioQueue));
    g_retail[0x63030] = g_bSwapSpeakers;
    g_retail[0x6d978] = g_bNitroEngineLoop; g_retail[0x6d97c] = g_bPlayerInTunnel;
    *(DWORD *)(g_retail + 0x6d980) = g_dwFinishYellSounded;
    *(int *)(g_retail + 0x97690) = g_bRaceSfxReady;
    *(DWORD *)(g_retail + 0x97694) = g_dwPlayerVoiceOffset;
    *(int *)(g_retail + 0x6d984) = g_dwAudioQueueCount;
    *(int *)(g_retail + 0x6d988) = g_dwAudioQueueWriteCursor;
    *(int *)(g_retail + 0x6d98c) = g_dwAudioQueueReadCursor;
    for (i = 0; i < 7; ++i) *(int *)(g_retail + g_stateAddresses[i] - 0x400000) = *g_statePointers[i];
}
static void Capture(void)
{
    int i; struct Result *p = &g_results[g_side];
    memset(p, 0, sizeof(*p));
    memcpy(p->racers, g_racers, sizeof(g_racers));
    memcpy(p->tracks, g_tracks, sizeof(g_tracks));
    memcpy(p->calls, g_calls, sizeof(g_calls)); p->count = g_callCount;
    for (i = 0; i < 69; ++i) p->status[i] = g_buffers[i].status;
    for (i = 0; i < 7; ++i) p->state[i] = g_side ? *g_statePointers[i] : *(int *)(g_retail + g_stateAddresses[i] - 0x400000);
    p->flags[0] = g_side ? g_bNitroEngineLoop : g_retail[0x6d978];
    p->flags[1] = g_side ? g_bPlayerInTunnel : g_retail[0x6d97c];
    p->flags[2] = g_side ? g_dwFinishYellSounded : *(DWORD *)(g_retail + 0x6d980);
    p->queue[0] = g_side ? g_dwAudioQueueCount : *(int *)(g_retail + 0x6d984);
    p->queue[1] = g_side ? g_dwAudioQueueWriteCursor : *(int *)(g_retail + 0x6d988);
    p->queue[2] = g_side ? g_dwAudioQueueReadCursor : *(int *)(g_retail + 0x6d98c);
    memcpy(p->events, g_side ? (void *)g_adwAudioQueue : g_retail + 0x97698, sizeof(p->events));
    p->randomSeed = g_randomSeed;
}
static void Compare(void)
{
    if (memcmp(&g_results[0], &g_results[1], sizeof(g_results[0]))) {
        int i; BYTE *a=(BYTE *)&g_results[0], *b=(BYTE *)&g_results[1];
        for(i=0;i<sizeof(g_results[0]);++i) if(a[i]!=b[i]) break;
        fprintf(stderr,"Audio kind=%d case=%d first difference=%d (%02x/%02x), calls=%d/%d\n",g_kind,g_case,i,a[i],b[i],g_results[0].count,g_results[1].count);
        for(i=0;i<g_results[0].count || i<g_results[1].count;++i) {
            int *x=g_results[0].calls[i], *y=g_results[1].calls[i];
            if(memcmp(x,y,6*sizeof(int))) fprintf(stderr,"call %d: %d,%d,%d,%d,%d,%d / %d,%d,%d,%d,%d,%d\n",i,x[0],x[1],x[2],x[3],x[4],x[5],y[0],y[1],y[2],y[3],y[4],y[5]);
        }
        Fail("Race mixer state or DirectSound trace differs");
    }
    ++g_tests;
}
static void LowLevel(void)
{
    static int edges[] = {0,1,-1,100,99,101,100000,100001,1638,1639,1640,16384,10000,-10000,0x7fffffff,(int)0x80000000};
    int v, p, f, flags, ret[2];
    for(g_kind=0;g_kind<4;++g_kind) for(g_case=0;g_case<12000;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            Reset(g_case+1); ToRetail();
            v = g_case<4096 ? edges[g_case&15] : (int)Next();
            p = g_case<4096 ? edges[(g_case>>4)&15] : (int)Next();
            f = g_case<4096 ? edges[(g_case>>8)&15] : (int)Next(); flags=g_case%4;
            ret[g_side]=0;
            if(g_kind==0) {
                if(g_side) StopAudioStream(&g_tracks[0]);
                else ((void (__fastcall *)(SoundEffect *))(g_retail+0x14160))(&g_tracks[0]);
            } else if(g_kind==1) ret[g_side]=g_side?CheckAudioStreamStatus(&g_tracks[0]):((int (__fastcall *)(SoundEffect *))(g_retail+0x14180))(&g_tracks[0]);
            else if(g_kind==2) {
                if(g_side) ControlAudioStream(g_case%13?&g_tracks[0]:0,f,v,p);
                else ((void (__fastcall *)(SoundEffect *,int,int,int))(g_retail+0x141c0))(g_case%13?&g_tracks[0]:0,f,v,p);
            } else {
                if(g_side) PlayAudioStream(g_case%13?&g_tracks[0]:0,v,p,f,flags);
                else ((void (__fastcall *)(SoundEffect *,int,int,int,int))(g_retail+0x142c0))(g_case%13?&g_tracks[0]:0,v,p,f,flags);
            }
            Capture();
        }
        if(ret[0]!=ret[1]) Fail("Status return differs"); Compare();
    }
}
static void Computation(void)
{
    int out[2][3], event[7], result[2]; BYTE *r;
    for(g_kind=4;g_kind<9;++g_kind) for(g_case=0;g_case<16000;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            Reset(g_case+1); r=g_pPlayerRacer;
            *(int *)(r+0x1c)=(int)(Next()%20000)-10000;
            *(int *)(r+0x28)=(int)(Next()%2000000)-1000000;
            if(!(g_case%9)) *(BYTE **)(r+0x2c)=0;
            if(g_case&1) { *(int *)(r+0xec)=(int)Next(); *(int *)(r+0x1cc+16**(int *)(r+0x23c))=(int)Next(); }
            ToRetail();
            out[g_side][0]=0x13572468;out[g_side][1]=0x76543210;out[g_side][2]=0x10203040;result[g_side]=0;
            if(g_kind==4) {
                if(g_side) UpdateEngineRpm(r); else ((void (__fastcall *)(BYTE *))(g_retail+0x349c0))(r);
            } else if(g_kind==5) {
                result[g_side]=g_side?GetMeanBranchGap(g_case%11?r:0):((int (__fastcall *)(BYTE *))(g_retail+0x34f40))(g_case%11?r:0);
            } else if(g_kind==6) {
                if(g_side) CalculateRacerAudio(r); else ((void (__fastcall *)(BYTE *))(g_retail+0x34db0))(r);
            } else if(g_kind==7) {
                memset(event,0,sizeof(event));event[1]=*(int *)(r+0x28);event[3]=*(int *)(r+0x1c);event[6]=g_case*3;
                if(g_side) CalculateAudioProperties(g_case%3?r:0,event,out[1],out[1]+1,out[1]+2);
                else ((void (__fastcall *)(BYTE *,int *,int *,int *,int *))(g_retail+0x35840))(g_case%3?r:0,event,out[0],out[0]+1,out[0]+2);
            } else {
                BYTE *first,*second;
                if(g_side) FindClosestAudioRacer(&first,&second);
                else ((void (__fastcall *)(BYTE **,BYTE **))(g_retail+0x350e0))(&first,&second);
                out[g_side][0]=(int)first;out[g_side][1]=(int)second;
            }
            Capture();
        }
        if(result[0]!=result[1] || memcmp(out[0],out[1],sizeof(out[0]))) { fprintf(stderr,"Computation %d case %d\n",g_kind,g_case);Fail("Spatial output differs"); }
        Compare();
    }
}
static void Integrated(void)
{
    static DWORD addresses[]={0x34980,0x34a80,0x34bd0,0x34c40,0x34ce0,0x34fd0,0x35030,0x35090,0x351f0,0x359b0,0x35ae0,0x35d30};
    int op,i,event[7];
    for(op=0;op<12;++op) for(g_case=0;g_case<2400;++g_case) {
        g_kind=9+op;
        for(g_side=0;g_side<2;++g_side) {
            Reset(g_case+1);
            memset(event,0,sizeof(event));event[1]=12345;event[3]=68+g_case%69;event[6]=(g_case%7)?5000:g_case%8;
            for(i=0;i<10;++i) {
                memcpy(&g_adwAudioQueue[i],event,sizeof(event));
                g_adwAudioQueue[i].nType=(g_case+i)%25;
            }
            g_dwAudioQueueCount=(op==1 || op==2)?0:10;
            g_dwAudioQueueWriteCursor=0;g_dwAudioQueueReadCursor=0;
            ToRetail();
            if(!g_side) {
                void *f=g_retail+addresses[op];
                if(op==0 || op==1 || op==3 || op==8) ((void (*)(void))f)();
                else if(op==5 || op==6 || op==7) ((void (__fastcall *)(BYTE *,int))f)(g_pPlayerRacer,3);
                else if(op>=9) ((void (__fastcall *)(int *))f)(event);
                else ((void (__fastcall *)(BYTE *))f)(g_pPlayerRacer);
            } else switch(op) {
            case 0:ServiceRaceAudio();break;case 1:UpdatePlayerAudioEvents();break;case 2:LogSkidEvent(g_pPlayerRacer);break;
            case 3:ProcessAudioStreams();break;case 4:ApplyEngineAudio(g_pPlayerRacer);break;case 5:RouteAudioStream(g_pPlayerRacer,3);break;
            case 6:ControlEngineStream(g_pPlayerRacer,3);break;case 7:ControlCarEngineStream(g_pPlayerRacer,3);break;
            case 8:ProcessAudioEvents();break;case 9:ProcessRiderSlideLoop(event);break;case 10:ProcessCopSiren(event);break;case 11:PlayOffRoadSkidSound(event);break;
            }
            Capture();
        }
        Compare();
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: RACEMIXPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    g_vtable[9]=Status;g_vtable[12]=Play;g_vtable[15]=Volume;g_vtable[16]=Pan;g_vtable[17]=Frequency;g_vtable[18]=Stop;
    Patch(0x00441750,GetRandomInt);
    LowLevel();Computation();Integrated();
    printf("Race mixer: %d paired retail/C cases passed\n",g_tests);
    return 0;
}
