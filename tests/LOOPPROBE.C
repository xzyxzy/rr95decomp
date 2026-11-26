#include "RETAIL.H"
#include "../src/RACEFADE.H"
#include "../src/RACEINPUT.H"
#include "../src/RACEWIRE.H"
#include "../src/TILEBUILD.H"
#include <io.h>
#include <stdarg.h>

char *FindGameCdRoot(void);
extern char g_szTextDllPath[];
static int g_cdDrive, g_accessResult;
static char g_localeBuffer[128];

void StartPerformanceTimer(void);
void InitializeGameTimer(void);
void DetectJoystick(void);
void __fastcall ClearRiderSlot(int);
int __fastcall SumMemoryRange(int *, int *);
void *SelfReference(void);
void *GetCodeEnd(void);
extern LARGE_INTEGER g_liRaceClockOrigin;
extern int g_nRaceTickCount, g_nCountdownStart, g_nCountdownRemaining;
extern BYTE g_bJoystickEnabled;
extern DWORD g_dwControlBindingCount;
BYTE g_bRaceOver, g_bHasJoinedNetwork, g_bIsNetworkHost, g_bNetworkRaceEntered;
int g_nRaceEndDelay;
DWORD g_dwInputMask;
BYTE g_aControlBindings[40], g_abClientRaceFinished[8], g_abSessionRoster[0x108];
BYTE g_abControlByVk[256];
struct Racer *g_pPlayerRacer;
static BYTE g_bike[0x32c], g_keys[256];
static JOYINFOEX g_joy;
static int g_keyboardFailure, g_joystickFailure;
int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
int g_TileStripReverseTraversal[STRIP_BUFFER_SIZE / 4], g_TileStripForwardTraversal[STRIP_BUFFER_SIZE / 4];
BYTE g_bForkBranchLatched;
struct RingSegment *g_pSegmentTable[128];
static BYTE g_segments[128][0x30];
void __fastcall AdvanceCameraTrack(int);
IDirectDrawPalette *g_pScreenPalette;
BYTE g_abHalfBrightPalette[0x400];

static BYTE *g_retail;
static int g_side, g_tests, g_createFail, g_timerFail, g_calls[2], g_event[2][128];
static PALETTEENTRY g_palette[2][256];
static void *g_vtable[7];
static IDirectDrawPalette g_object;
static LPTIMECALLBACK g_callback;
static int g_paletteCalls, g_releases;
static LARGE_INTEGER g_counter;

static void Event(int n) { if(g_calls[g_side]>=128) Fail("Loop event overflow"); g_event[g_side][g_calls[g_side]++]=n; }
static void CompareEvents(void)
{
    if(g_calls[0]!=g_calls[1] || memcmp(g_event[0],g_event[1],g_calls[0]*sizeof(int))) Fail("Loop event trace mismatch");
    g_calls[0]=g_calls[1]=0;
}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;
    p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *f)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names,*slots;
    for(;d->Name;++d) {
        names=(DWORD *)(g_retail+(DWORD)d->OriginalFirstThunk); slots=(DWORD *)(g_retail+(DWORD)d->FirstThunk);
        for(;*names;++names,++slots) if(!(*names&IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail+*names+2),name)) { *slots=(DWORD)f; HookImport(name,f); return; }
    }
    Fail("Missing loop import");
}
static HRESULT WINAPI Palette(IDirectDrawPalette *p,DWORD flags,DWORD start,DWORD count,PALETTEENTRY *entries)
{
    if(p!=&g_object || flags || start || count!=256) Fail("Invalid palette call");
    memcpy(g_palette[g_side],entries,1024); ++g_paletteCalls; Event(1); return 0x80004005;
}
static BOOL WINAPI Release(HANDLE h,LONG n,LPLONG old)
{
    if(h!=(HANDLE)0x1234 || n!=1 || old) Fail("Invalid fade release");
    ++g_releases; Event(2); return 1;
}
static HANDLE WINAPI Create(LPSECURITY_ATTRIBUTES sa,LONG initial,LONG maximum,LPCSTR name)
{
    if(sa || initial || maximum!=42 || strcmp(name,"RashFadeSemaphore")) Fail("Invalid fade semaphore");
    Event(10); return g_createFail ? 0 : (HANDLE)0x1234;
}
static MMRESULT WINAPI Timer(UINT delay,UINT resolution,LPTIMECALLBACK cb,DWORD user,UINT flags)
{
    if(delay!=14 || resolution!=1 || cb!=g_callback || user!=0x1234 || flags!=TIME_PERIODIC) Fail("Invalid fade timer");
    Event(11); return g_timerFail ? 0 : 99;
}
static DWORD WINAPI Wait(HANDLE h,DWORD timeout)
{
    if(h!=(HANDLE)0x1234 || timeout!=INFINITE) Fail("Invalid fade wait");
    Event(12); return WAIT_FAILED;
}
static MMRESULT WINAPI Kill(UINT id) { if(id!=(g_timerFail?0U:99U)) Fail("Invalid timer kill"); Event(13); return 0; }
static BOOL WINAPI Close(HANDLE h) { if(h!=(HANDLE)0x1234) Fail("Invalid semaphore close"); Event(14); return 1; }
static BOOL WINAPI Counter(LARGE_INTEGER *p) { *p=g_counter; Event(20); return 0; }
void __fastcall RouteNetworkMessage(int client,DWORD tag,const void *data,DWORD size)
{
    if(client || tag!=5 || size!=1) Fail("Invalid readiness packet"); Event(30+*(const BYTE *)data);
}
void SendRosterUpdateMessage(void) { Event(40); }

static void Fades(void)
{
    int trial,mode,step,i; BYTE seed[1024],scratch[1024]; double ramp[64];
    LPTIMECALLBACK fn;
    for(trial=0;trial<12;++trial) {
        for(i=0;i<1024;++i) { seed[i]=(BYTE)(i*73+trial*19); scratch[i]=(BYTE)(i*53+trial*37); }
        for(mode=0;mode<2;++mode) {
            for(g_side=0;g_side<2;++g_side) {
                memcpy(g_side ? (void *)RACE_DIM_PALETTE : g_retail+0xb8030,seed,1024);
                memcpy(g_side ? (void *)g_aFadePalette : g_retail+0x82358,scratch,1024);
                if(g_side) g_nPaletteFadeStepsLeft=64; else *(int *)(g_retail+0x82350)=64;
            }
            for(step=0;step<66;++step) {
                for(g_side=0;g_side<2;++g_side) {
                    g_paletteCalls=g_releases=0;
                    fn=g_side ? (mode ? AnimatePaletteFadeOut : AnimatePaletteFade) : (LPTIMECALLBACK)(g_retail+(mode?0x15e90:0x15d90));
                    fn(29,13,0x1234,47,71);
                    if(g_paletteCalls!=(step<63) || g_releases!=(step>=63)) Fail("Wrong fade countdown boundary");
                    if(!g_side) memcpy(ramp,g_retail+0x67858,sizeof(ramp));
                }
                if(g_nPaletteFadeStepsLeft!=*(int *)(g_retail+0x82350) || memcmp(g_aFadePalette,g_retail+0x82358,1024)) Fail("Palette bytes differ");
                if(!mode && memcmp(ramp,g_adPaletteFadeRamp,sizeof(ramp))) Fail("Fade ramp differs");
                if(step<63 && memcmp(g_palette[0],g_palette[1],1024)) Fail("Palette call payload differs");
                CompareEvents(); ++g_tests;
            }
        }
    }
    for(g_createFail=0;g_createFail<2;++g_createFail) for(g_timerFail=0;g_timerFail<2;++g_timerFail) {
        for(g_side=0;g_side<2;++g_side) {
            g_callback=AnimatePaletteFade;
            if(g_side) { g_nPaletteFadeStepsLeft=-31; RunPaletteFade(g_callback); }
            else { *(int *)(g_retail+0x82350)=-31; ((void (__fastcall *)(LPTIMECALLBACK))(g_retail+0x15f70))(g_callback); }
        }
        CompareEvents(); if(g_nPaletteFadeStepsLeft!=*(int *)(g_retail+0x82350)) Fail("Fade wait state differs"); ++g_tests;
    }
}
static void Clocks(void)
{
    int i,bits,flags; BYTE bindings[40];
    for(bits=0;bits<2048;++bits) for(flags=0;flags<4;++flags) {
        for(i=0;i<40;++i) bindings[i]=(BYTE)(i*47+19);
        for(i=0;i<11;++i) bindings[i*2]=(bits&(1<<i)) ? (BYTE)(i+1) : 0;
        memcpy(g_aControlBindings,bindings,40); memcpy(g_retail+0x65fb8,bindings,40);
        g_bIsNetworkHost=g_retail[0xc5af9]=(BYTE)(flags&1 ? 0x80 : 0);
        g_bHasJoinedNetwork=g_retail[0xc5b00]=(BYTE)(flags&2 ? 0x40 : 0);
        g_bRaceOver=g_retail[0x753b4]=99;
        g_nRaceEndDelay=*(int *)(g_retail+0x753c4)=-53;
        g_dwInputMask=*(DWORD *)(g_retail+0xb7ed0)=0xabcdef;
        ((void (*)(void))(g_retail+0x42dd0))(); InitializeGameTimer();
        if(g_bRaceOver!=g_retail[0x753b4] || g_nRaceEndDelay!=*(int *)(g_retail+0x753c4) || g_dwInputMask!=*(DWORD *)(g_retail+0xb7ed0) ||
           g_nCountdownStart!=*(int *)(g_retail+0x753bc) || g_nCountdownRemaining!=*(int *)(g_retail+0x753c0) ||
           g_bJoystickEnabled!=g_retail[0x76c98] || g_dwControlBindingCount!=*(DWORD *)(g_retail+0x9e65c)) Fail("Clock/joystick state differs");
        ++g_tests;
    }
    for(i=0;i<1024;++i) {
        g_counter.LowPart=i*0x71352719UL; g_counter.HighPart=i*0x452b128bUL;
        for(g_side=0;g_side<2;++g_side) {
            if(g_side) StartPerformanceTimer(); else ((void (*)(void))(g_retail+0x163b0))();
        }
        if(memcmp(&g_liRaceClockOrigin,g_retail+0x82b60,8) || g_nRaceTickCount!=1 || *(int *)(g_retail+0x82b6c)!=1) Fail("Performance epoch differs");
        CompareEvents(); ++g_tests;
    }
}
static void Acks(void)
{
    int client,mode,i;
    for(client=0;client<8;++client) for(mode=0;mode<256;++mode) {
        for(i=0;i<0x108;++i) g_abSessionRoster[i]=g_retail[0x97300+i]=(BYTE)(i*67+mode);
        memset(g_abClientRaceFinished,0xa5,8); memset(g_retail+0x972d8,0xa5,8);
        g_bHasJoinedNetwork=g_retail[0xc5b00]=(BYTE)mode;
        g_bNetworkRaceEntered=g_retail[0x97630]=0;
        for(g_side=0;g_side<2;++g_side) {
            if(g_side) ClearRiderSlot(client); else ((void (__fastcall *)(int))(g_retail+0x309f0))(client);
        }
        CompareEvents();
        if(memcmp(g_abSessionRoster,g_retail+0x97300,0x108) || memcmp(g_abClientRaceFinished,g_retail+0x972d8,8) || g_bNetworkRaceEntered!=g_retail[0x97630]) Fail("Readiness state differs");
        ++g_tests;
    }
}
static void Pages(void)
{
    int i,start,end; int *words=(int *)malloc(0x12000);
    for(i=0;i<0x4800;++i) words[i]=i*0x79421439UL;
    for(start=0;start<16;++start) for(end=0;end<17;++end) {
        if(SumMemoryRange(words+start*0x400,words+end*0x400)!=((int (__fastcall *)(int *,int *))(g_retail+0x4b5d0))(words+start*0x400,words+end*0x400)) Fail("Page sum differs");
        ++g_tests;
    }
    if(SelfReference()!=SelfReference || GetCodeEnd()!=GetCodeEnd ||
       ((void *(*)(void))(g_retail+0x1000))()!=g_retail+0x1000 || ((void *(*)(void))(g_retail+0x55580))()!=g_retail+0x55580) Fail("Code interval anchor differs");
    free(words); ++g_tests;
}
static BOOL WINAPI Keyboard(PBYTE keys)
{
    Event(50); if(g_keyboardFailure) return 0; memcpy(keys,g_keys,256); return 1;
}
static MMRESULT WINAPI Joystick(UINT id,LPJOYINFOEX info)
{
    if(id || info->dwSize!=sizeof(*info) || info->dwFlags!=0x8cb) Fail("Invalid joystick polling request");
    Event(51); if(g_joystickFailure) return JOYERR_UNPLUGGED; *info=g_joy; return 0;
}
static void AxisSeed(void)
{
    g_nJoyThrottleAxis=*(int *)(g_retail+0xb7e78)=0x1357913;
    g_nJoySteerAxis=*(int *)(g_retail+0xb7e7c)=0x2468246;
}
static void AxisCheck(void)
{
    if(g_nJoyThrottleAxis!=*(int *)(g_retail+0xb7e78) || g_nJoySteerAxis!=*(int *)(g_retail+0xb7e7c)) Fail("Analog input state differs");
}
static void Inputs(void)
{
    static DWORD edges[]={0,0x3ffe,0x3fff,0x4000,0x6ffe,0x6fff,0x7000,0x7fff,0x8ffe,0x8fff,0x9000,0xbffc,0xbffd,0xbffe,0xffff,0xffffffff};
    int control,selector,sample,i,trial; char r,c; DWORD a,b;
    if(memcmp(g_aControlActions,g_retail+0x76c00,sizeof(g_aControlActions)) || memcmp(g_adwJoyHatAngles,g_retail+0x76ca0,sizeof(g_adwJoyHatAngles))) Fail("Input table image differs");
    g_pPlayerRacer=g_bike; *(void **)(g_retail+0x642d8)=g_bike;
    for(control=0;control<19;++control) for(selector=0;selector<256;++selector) {
        if(selector>42 && !g_aControlActions[control].bDigital) continue;
        for(sample=0;sample<16;++sample) {
            g_joy.dwXpos=edges[sample]; g_joy.dwYpos=edges[(sample+5)&15]; g_joy.dwRpos=edges[(sample+9)&15];
            g_joy.dwPOV=sample<4?g_adwJoyHatAngles[sample]:0xffff;
            g_joy.dwButtons=0x45261931UL*sample;
            *(DWORD *)(g_bike+0x260)=sample*0x41728639UL;
            g_aControlBindings[control*2]=g_retail[0x65fb8+control*2]=(BYTE)selector;
            AxisSeed();
            r=((char (__fastcall *)(int,JOYINFOEX *))(g_retail+0x4f880))(control,&g_joy);
            c=ProcessJoystickInput(control,&g_joy);
            if(r!=c) { printf("Joystick mismatch control=%d selector=%d sample=%d\n",control,selector,sample); Fail("Joystick result differs"); }
            AxisCheck(); ++g_tests;
        }
    }
    for(control=-2;control<22;++control) for(sample=0;sample<16;++sample) {
        AxisSeed();
        ((void (__fastcall *)(int,int))(g_retail+0x4fa00))(control,(int)(edges[sample]*0x732327UL));
        SetAxisValue(control,(int)(edges[sample]*0x732327UL)); AxisCheck(); ++g_tests;
        AxisSeed(); ((void (__fastcall *)(int))(g_retail+0x4fa50))(control); ResetAxis(control); AxisCheck(); ++g_tests;
    }
    for(trial=0;trial<4096;++trial) {
        for(i=0;i<256;++i) { g_keys[i]=(BYTE)(i*53+trial*31); g_abControlByVk[i]=g_retail[0xc5d90+i]=(BYTE)(i*3+trial); }
        for(i=0;i<19;++i) { g_aControlBindings[i*2]=g_retail[0x65fb8+i*2]=(BYTE)((trial+i)%43); g_aControlBindings[i*2+1]=g_retail[0x65fb9+i*2]=(BYTE)(i*17+trial); }
        g_szChatDraftText[0]=g_retail[0xc5b10]=(trial&1)?'|':0;
        g_bJoystickEnabled=g_retail[0x76c98]=(BYTE)(trial&2);
        g_dwControlBindingCount=*(DWORD *)(g_retail+0x9e65c)=(trial&16)?19:((trial&32)?15:((trial&64)?11:0));
        g_keyboardFailure=trial&4; g_joystickFailure=trial&8;
        g_joy.dwXpos=edges[trial&15]; g_joy.dwYpos=edges[(trial+3)&15]; g_joy.dwRpos=edges[(trial+7)&15];
        g_joy.dwPOV=g_adwJoyHatAngles[(trial>>3)&3]; g_joy.dwButtons=trial*0x54357641UL;
        AxisSeed();
        g_side=0; a=((DWORD (*)(void))(g_retail+0x4f800))();
        g_side=1; b=PollInput();
        if(a!=b) Fail("Polled action mask differs"); AxisCheck(); CompareEvents(); ++g_tests;
    }
}
static int StripId(int *p)
{
    if(p==g_TileStripReverseTraversal || p==(int *)(g_retail+0x9ea20)) return 0;
    if(p==g_TileStripForwardTraversal || p==(int *)(g_retail+0x9ee30)) return 1;
    Fail("Unknown camera strip"); return 0;
}
BYTE __fastcall AdvanceTileStrip(int *p,int step) { Event(60+StripId(p)); Event(step); return 0; }
void __fastcall AdvanceRejoinEdge(int edge,int distance) { Event(62+edge); Event(distance); }
static void __fastcall RecordTrackSegment(DWORD position,int *p) { Event(64+StripId(p)); Event(position); }
static void Hook(void *pFunction, void *pTarget)
{
    BYTE *p = (BYTE *)pFunction;
    DWORD dwOld;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwOld)) Fail("Cannot hook UpdateTrackSegment");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pTarget - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
BYTE g_abLocalPlayer[32];
int g_nFinishLinePosition;
int g_nLatchedForkBranch;
struct ObjList *g_pTilePool;
struct TileNode *g_pTileTreeRoot;
BYTE *__fastcall AllocateEntity(struct ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, struct RoadTile *pTile) { Fail("Unexpected AllocateEntity in the loop probe"); return 0; }
int __fastcall ComputeArcTanAngle(int nValue) { Fail("Unexpected ComputeArcTanAngle in the loop probe"); return 0; }
void __fastcall DestroyObjectPool(struct ObjList *pPool) { Fail("Unexpected DestroyObjectPool in the loop probe"); }
void __fastcall GetEventData(int *pState, BYTE *pType, BYTE *pParam0, BYTE *pParam1, BYTE *pParam2) { Fail("Unexpected GetEventData in the loop probe"); }
DWORD __fastcall GetEventFlags(int *pState) { Fail("Unexpected GetEventFlags in the loop probe"); return 0; }
void __fastcall GetLaneCounts(int *pState, int *pLeft, int *pRight) { Fail("Unexpected GetLaneCounts in the loop probe"); }
void __fastcall GetPathCurveAndGrade(int *pState, int *pCurve, int *pGrade) { Fail("Unexpected GetPathCurveAndGrade in the loop probe"); }
int __fastcall GetPathElevation(int *pState) { Fail("Unexpected GetPathElevation in the loop probe"); return 0; }
void __fastcall GetShoulderData(int *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite) { Fail("Unexpected GetShoulderData in the loop probe"); }
void __fastcall PlaceTileHazards(int *pState, BYTE *pTile) { Fail("Unexpected PlaceTileHazards in the loop probe"); }
void __fastcall PlaceTileScenery(int *pState, struct RoadTile *pTile) { Fail("Unexpected PlaceTileScenery in the loop probe"); }
int __fastcall ProcessTileType(int *pState, struct RoadTile *pTile) { Fail("Unexpected ProcessTileType in the loop probe"); return 0; }
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile) { Fail("Unexpected ProcessTrafficZoneRecord in the loop probe"); }
void ReleaseRejoinEdges(void) { Fail("Unexpected ReleaseRejoinEdges in the loop probe"); }
void __fastcall ReleaseTreeSnapshots(struct TileNode *pNode) { Fail("Unexpected ReleaseTreeSnapshots in the loop probe"); }
void SegmentUpdateStub(void) { Fail("Unexpected SegmentUpdateStub in the loop probe"); }
void __fastcall SetSceneryAndHazardHeights(struct RoadTile *pTile) { Fail("Unexpected SetSceneryAndHazardHeights in the loop probe"); }
void TileResidencyStub(void) { Fail("Unexpected TileResidencyStub in the loop probe"); }
void __fastcall UpdateTileRenderState(struct RoadTile *pTile) { Fail("Unexpected UpdateTileRenderState in the loop probe"); }
static void Camera(void)
{
    static int origins[]={-0x8101,-0x8000,-257,-256,-1,0,1,255,256,0x7fff,0x8000,0x7fffff80,(int)0x80000080UL};
    static int steps[]={-1024,-257,-256,-255,-1,0,1,255,256,257,1024};
    int i,o,s,type;
    Hook((void *)UpdateTrackSegment,(void *)RecordTrackSegment);
    for(i=0;i<128;++i) { g_pSegmentTable[i]=(struct RingSegment *)g_segments[i]; *(void **)(g_retail+0x9e820+i*4)=g_segments[i]; }
    for(o=0;o<sizeof(origins)/sizeof(origins[0]);++o) for(s=0;s<sizeof(steps)/sizeof(steps[0]);++s) for(type=0;type<7;++type) {
        for(i=0;i<128;++i) *(int *)(g_segments[i]+0x2c)=type;
        g_nTrackScrollBase=*(int *)(g_retail+0x9f240)=origins[o];
        g_nTrackPosition=*(int *)(g_retail+0xb6e5c)=origins[o]+0x128;
        g_nRenderFarClip=*(int *)(g_retail+0xb6e50)=origins[o]+0x5000;
        g_bForkBranchLatched=g_retail[0x76cd4]=0xa5;
        g_side=0; ((void (__fastcall *)(int))(g_retail+0x54120))(steps[s]);
        g_side=1; AdvanceCameraTrack(steps[s]);
        if(g_nTrackScrollBase!=*(int *)(g_retail+0x9f240) || g_nTrackPosition!=*(int *)(g_retail+0xb6e5c) ||
           g_nRenderFarClip!=*(int *)(g_retail+0xb6e50) || g_bForkBranchLatched!=g_retail[0x76cd4]) Fail("Camera scrolling state differs");
        CompareEvents(); ++g_tests;
    }
}
static UINT WINAPI DriveType(const char *path)
{
    if(path[0]<'A' || path[0]>'Z' || strcmp(path+1,":/")) Fail("Unexpected CD-drive query");
    Event(100+path[0]-'A'); return path[0]-'A'==g_cdDrive ? DRIVE_CDROM : DRIVE_FIXED;
}
int __cdecl _access(const char *path,int mode)
{
    if(mode || path[0]-'A'!=g_cdDrive || strcmp(path+1,":/RoadRash/Text/enu.dll")) Fail("CD access did not use the drive's path");
    Event(130); return g_accessResult;
}
char *__fastcall LoadLocalizedString(int index)
{
    if(index!=0 && index!=4 && index!=5) Fail("Unexpected CD error string");
    Event(140+index); strcpy(g_localeBuffer,index==4?"No CD drive was found.":index==5?"The game CD was not found.":"CD warning"); return g_localeBuffer;
}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{
    if(strcmp(caption,"CD warning") || (strcmp(format,"No CD drive was found.") && strcmp(format,"The game CD was not found.")))
        Fail("CD warning text was not copied before caption lookup");
    Event(150);
}
static void CdPaths(void)
{
    int fail,side; char *result[2]; static const char initial[]="x:/RoadRash/Text/enu.dll";
    for(g_cdDrive=-1;g_cdDrive<26;++g_cdDrive) for(fail=0;fail<3;++fail) {
        g_accessResult=fail?(-fail):0;
        for(side=0;side<2;++side) {
            g_side=side;
            if(side) { memcpy(g_szTextDllPath,initial,sizeof(initial)); result[side]=FindGameCdRoot(); }
            else { memcpy(g_retail+0x75490,initial,sizeof(initial)); result[side]=((char *(*)(void))(g_retail+0x497c0))(); }
            if(g_cdDrive<0 || fail) { if(result[side]) Fail("Missing CD unexpectedly returned a path"); }
            else if(result[side]!=(side?g_szTextDllPath:(char *)g_retail+0x75490)) Fail("Wrong returned CD path");
        }
        CompareEvents();
        if(memcmp(g_szTextDllPath,g_retail+0x75490,sizeof(initial))) Fail("CD path image bytes differ");
        ++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: LOOPPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    g_vtable[6]=Palette; g_object.lpVtbl=(IDirectDrawPaletteVtbl *)g_vtable;
    g_pScreenPalette=&g_object; *(void **)(g_retail+0x75424)=&g_object;
    Import("ReleaseSemaphore",Release); Import("CreateSemaphoreA",Create); Import("timeSetEvent",Timer);
    Import("WaitForSingleObject",Wait); Import("timeKillEvent",Kill); Import("CloseHandle",Close); Import("QueryPerformanceCounter",Counter);
    Patch(0x00430530,RouteNetworkMessage); Patch(0x00430a50,SendRosterUpdateMessage);
    Import("GetKeyboardState",Keyboard); Import("joyGetPosEx",Joystick);
    Patch(0x00453030,AdvanceTileStrip); Patch(0x00450f90,AdvanceRejoinEdge); Patch(0x00454c80,UpdateTrackSegment);
    Import("GetDriveTypeA",DriveType); Patch(0x00461640,_access); Patch(0x0042f270,LoadLocalizedString); Patch(0x00443120,ShowErrorMessage);
    Fades(); Clocks(); Acks(); Pages(); Inputs(); Camera(); CdPaths();
    printf("Race-loop leaves: %d paired retail/C cases passed\n",g_tests);
    return 0;
}
