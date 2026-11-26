#include "RETAIL.H"
#include "../src/MIDIASSET.H"
#include "../src/SOUNDLOAD.H"
#include <stdarg.h>

DWORD g_aMixerRows[7][6],g_dwAweDeviceOpen,g_dwAweDevice;
BYTE g_abLocalPlayer[32];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
HWND g_dwMainWindow;
SoundStreamTable g_SoundEffectTable;
IUnknown *g_pDirectSound, *g_pRacePrimaryBuffer;
void *g_pRacePrimaryFormat;
#include "../src/CAMERAFRAME.H"
int g_bRaceSfxReady,g_anCameraFrame[10];
char **g_pLocaleStrings;
extern DWORD g_adwRaceMixLevels[10],g_dwFinishYellSounded,g_dwPlayerVoiceOffset;
static BYTE *g_retail;
static int g_side,g_tests,g_aweFailure,g_pathFailure,g_midiFailure,g_volumeFailure,g_primaryFailure,g_effectFailure,g_eventsLeft,g_directBank;
static int g_count[2]; static DWORD g_trace[2][512],g_snapshot[2][18];
static char g_path[256]; static char *g_strings[512];

static void Event(DWORD n) { if(g_count[g_side]>=512) Fail("Music startup trace overflow"); g_trace[g_side][g_count[g_side]++]=n; }
static DWORD Hash(const char *s) { DWORD h=2166136261UL; if(!s) return 0; while(*s) h=(h^(BYTE)*s++)*16777619UL; return h; }
static void Patch(DWORD address,void *fn)
{
    BYTE *p=g_retail+address-0x400000; p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
int LoadAudioSamples(void);
void __fastcall ShutdownAudioOutput(int);
// InitializeRaceAudio reaches the real loader and shutdown in RACESOUND.obj; jump them to the stand-ins.
static void Divert(void *fn,void *target)
{
    DWORD old; BYTE *p=(BYTE *)fn;
    if(!VirtualProtect(p,5,PAGE_EXECUTE_READWRITE,&old)) Fail("Cannot divert race audio startup");
    p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)target-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5); VirtualProtect(p,5,old,&old);
}
static void Import(DWORD rva,const char *name,void *fn) { *(void **)(g_retail+rva)=fn; HookImport(name,fn); }
DWORD WINAPI AweManager(DWORD device,DWORD command,DWORD param,DWORD value)
{
    int failure=0; DWORD *request;
    Event(command); Event(device);
    if(command==AWE_GET_CAPS) {
        if(device || value) Fail("Invalid AWE capabilities call"); *(WORD *)param=9; failure=1;
    } else if(command==AWE_OPEN_DEVICE) {
        if(device || value) Fail("Invalid AWE open call"); *(DWORD *)param=0x13572468; failure=2;
    } else if(command==AWE_UNLOAD_BANK) {
        if(value) Fail("Invalid AWE unload call"); Event(param);
    } else if(command==AWE_LOAD_BANK) {
        request=(DWORD *)value; Event(param); Event(request[0]); Event(Hash((char *)request[1])); Event(*(WORD *)((BYTE *)request+12));
        if(*(WORD *)((BYTE *)request+12)) Fail("AWE request did not clear its flag word");
        if(!g_directBank && request[0]!=strlen((char *)request[1])) Fail("AWE filename length differs");
        failure=param==1?3:4;
    } else Fail("Unexpected AWE command");
    return failure && failure==g_aweFailure ? 0x80004005 : 0;
}
char *__fastcall BuildAssetPath(const char *directory,const char *name,const char *extension)
{
    int kind;
    if(strcmp(directory,"Audio/Music/")) Fail("Unexpected music directory");
    if(!strcmp(extension,".SBK")) kind=!strcmp(name,"RRDrums")?1:2;
    else if(!strcmp(extension,".MID")) kind=3;
    else { Fail("Unexpected music extension"); return 0; }
    Event(20); Event(kind); Event(Hash(name));
    sprintf(g_path,"%s%s%s",directory,name,extension);
    return g_pathFailure==kind?0:g_path;
}
int __fastcall LoadAndPlayMidiSong(const char *path) { Event(21); Event(Hash(path)); return g_midiFailure; }
void __cdecl ShowErrorMessage(const char *caption,const char *message,...)
{
    char text[512]; va_list args;
    va_start(args,message); vsprintf(text,message,args); va_end(args);
    Event(22); Event(Hash(caption)); Event(Hash(text));
}
static MMRESULT WINAPI MidiVolume(HMIDIOUT out,DWORD volume)
{
    if(out!=(HMIDIOUT)-1) Fail("Wrong MIDI output volume target"); Event(23); Event(volume); return g_volumeFailure;
}
int __fastcall InitializeAudioPlayback(HWND window) { Event(24); Event((DWORD)window); return g_primaryFailure; }
static int StubLoadAudioSamples(void) { Event(25); return g_effectFailure; }
static void __fastcall StubShutdownAudioOutput(int release) { if(release) Fail("Startup unexpectedly released effect records"); Event(26); }
DWORD *DequeueAudioEvent(void) { Event(27); return g_eventsLeft-- > 0 ? (DWORD *)0x1234 : 0; }
void *g_pPlayerRacer, *g_pCopRacer, *g_pSegmentTable[128];
signed char g_abSurfaceZoneDrag[4];
void __fastcall StopAudioStream(SoundEffect *pTrack) { Fail("Unexpected engine mixer call"); }
int __fastcall CheckAudioStreamStatus(SoundEffect *pTrack) { Fail("Unexpected engine mixer call"); return 0; }
void __fastcall ControlAudioStream(SoundEffect *pTrack, int nFrequency, int nVolume, int nPan) { Fail("Unexpected engine mixer call"); }
void __fastcall PlayAudioStream(SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags) { Fail("Unexpected engine mixer call"); }
int __fastcall ComputeVectorAngle(int nX, int nY) { Fail("Unexpected engine mixer call"); return 0; }
int GetRandomInt(void) { Fail("Unexpected engine mixer call"); return 0; }
SoundEffect *__fastcall LoadSoundEffect(char *pszFilename) { Fail("Unexpected effect load"); return 0; }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected audio event"); }
void ReleaseSoundEffectStreams(void) { Fail("Unexpected race audio shutdown"); }
void ShutdownMidiMusic(void) { Fail("Unexpected race audio shutdown"); }
static void Seed(int course,const char *name,int selected,int present,int masterMute,int midiMute,int pending)
{
    int i;
    g_count[g_side]=0; g_eventsLeft=pending;
    for(i=0;i<7;++i) { g_aMixerRows[i][4]=37+i*7; g_aMixerRows[i][5]=0x12340000; }
    g_aMixerRows[0][5]|=masterMute; g_aMixerRows[4][5]|=midiMute;
    memcpy(g_retail+0x63038,g_aMixerRows,sizeof(g_aMixerRows));
    memset(g_abLocalPlayer,0,sizeof(g_abLocalPlayer)); strcpy((char *)g_abLocalPlayer+12,name); g_abLocalPlayer[1]=(BYTE)selected;
    memcpy(g_retail+0xb8a10,g_abLocalPlayer,sizeof(g_abLocalPlayer));
    g_bCurrentCourseIndex=g_retail[0x67a6d]=(BYTE)course;
    g_dwMainWindow=(HWND)0x9876; *(HWND *)(g_retail+0x753dc)=g_dwMainWindow;
    g_pDirectSound=present?(IUnknown *)0x12345678:0; *(void **)(g_retail+0x677d4)=g_pDirectSound;
    g_dwAweDeviceOpen=*(DWORD *)(g_retail+0x6d900)=0xaabbccdd;
    g_dwAweDevice=*(DWORD *)(g_retail+0x97654)=0x24681357;
    g_dwFinishYellSounded=*(DWORD *)(g_retail+0x6d980)=0x54321;
    g_dwPlayerVoiceOffset=*(DWORD *)(g_retail+0x97694)=0x98765;
    g_bRaceSfxReady=*(int *)(g_retail+0x97690)=0x4321;
    g_nCameraSpeed=*(int *)(g_retail+0xb7ee4)=0xabcde;
    g_SoundEffectTable.bMidiLoaded=g_retail[0xc4174]=0xa5;
    for(i=0;i<10;++i) g_adwRaceMixLevels[i]=*(DWORD *)(g_retail+0x97668+i*4)=0xabc000+i;
}
static void Snapshot(void)
{
    DWORD *s=g_snapshot[g_side];
    s[0]=g_side?g_dwAweDeviceOpen:*(DWORD *)(g_retail+0x6d900);
    s[1]=g_side?g_dwAweDevice:*(DWORD *)(g_retail+0x97654);
    s[2]=g_side?g_dwFinishYellSounded:*(DWORD *)(g_retail+0x6d980);
    s[3]=g_side?g_dwPlayerVoiceOffset:*(DWORD *)(g_retail+0x97694);
    s[4]=g_side?g_bRaceSfxReady:*(DWORD *)(g_retail+0x97690);
    s[5]=g_side?g_nCameraSpeed:*(DWORD *)(g_retail+0xb7ee4);
    s[6]=g_side?g_SoundEffectTable.bMidiLoaded:g_retail[0xc4174];
    s[7]=g_eventsLeft;
    memcpy(s+8,g_side?(void *)g_adwRaceMixLevels:g_retail+0x97668,40);
}
static void Compare(int a,int b)
{
    if(a!=b || g_count[0]!=g_count[1] || memcmp(g_trace[0],g_trace[1],g_count[0]*4) || memcmp(g_snapshot[0],g_snapshot[1],sizeof(g_snapshot[0]))) {
        printf("Music startup case %d differs, result %d/%d trace %d/%d\n",g_tests,a,b,g_count[0],g_count[1]); Fail("Music startup state or trace differs");
    }
    ++g_tests;
}
static void Music(void)
{
    static const char *names[]={"Player","krusty","KRUSTYextra","bozo","BoZoextra","krust","","Boz"};
    int n,course,mute,result[2];
    for(course=0;course<6;++course) for(n=0;n<8;++n) for(mute=0;mute<4;++mute)
    for(g_aweFailure=0;g_aweFailure<5;++g_aweFailure) for(g_pathFailure=0;g_pathFailure<4;++g_pathFailure)
    for(g_midiFailure=0;g_midiFailure<2;++g_midiFailure) for(g_volumeFailure=0;g_volumeFailure<2;++g_volumeFailure) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(course,names[n],0,1,mute&1?0x80:0,mute&2?0x40:0,3);
            result[g_side]=g_side?HandleMusicPlayback(g_dwMainWindow,course):((int (__fastcall *)(HWND,int))(g_retail+0x33bb0))(g_dwMainWindow,course);
            Snapshot();
        }
        Compare(result[0],result[1]);
    }
}
static void Engine(void)
{
    int test;
    for(test=0;test<16384;++test) {
        g_primaryFailure=(test>>5)&1; g_effectFailure=(test>>6)&1; g_midiFailure=(test>>7)&1;
        g_volumeFailure=(test>>8)&1; g_aweFailure=(test>>9)%5; g_pathFailure=(test>>11)&3;
        for(g_side=0;g_side<2;++g_side) {
            Seed(test%6,(test&16)?"Krusty":"Player",(test*29)&255,test&1,test&2?0x80:0,test&4?0x40:0,(test>>3)&7);
            if(g_side) InitializeRaceAudio(); else ((void (*)(void))(g_retail+0x35da0))();
            Snapshot();
        }
        Compare(0,0);
    }
}
int main(int argc,char **argv)
{
    int i;
    if(argc!=2) Fail("Usage: MUSICINITPROBE retail.exe"); g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i) g_strings[i]="unselected";
    g_strings[0x1c0]="Missing MIDI file %s%s"; g_strings[0x1c1]="MIDI initialization failed: %s"; g_strings[0x1c2]="backend detail";
    g_pLocaleStrings=g_strings; *(void **)(g_retail+0x75378)=g_strings;
    Patch(0x00455d80,AweManager); Patch(0x00443380,BuildAssetPath); Patch(0x004340a0,LoadAndPlayMidiSong);
    Patch(0x00443120,ShowErrorMessage); Patch(0x00413e60,InitializeAudioPlayback); Patch(0x00435e60,StubLoadAudioSamples);
    Patch(0x004361f0,StubShutdownAudioOutput); Patch(0x004367f0,DequeueAudioEvent); Patch(0x004573c0,_strnicmp);
    Import(0xca968,"midiOutSetVolume",MidiVolume);
    Divert(LoadAudioSamples,StubLoadAudioSamples); Divert(ShutdownAudioOutput,StubShutdownAudioOutput);
    Music(); Engine();
    printf("Music and race-audio startup: %d paired retail/C cases passed\n",g_tests);
    return 0;
}
