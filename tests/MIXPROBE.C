#include "RETAIL.H"
#include "../src/SOUNDLOAD.H"

DWORD g_aMixerRows[7][6];
BYTE g_abLocalPlayer[32];
SoundStreamTable g_SoundEffectTable;
int g_anCameraFrame[10];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
HWND g_dwMainWindow;
IUnknown *g_pDirectSound, *g_pRacePrimaryBuffer;
void *g_pRacePrimaryFormat;
void *g_pPlayerRacer, *g_pCopRacer, *g_pSegmentTable[128];
signed char g_abSurfaceZoneDrag[4];
void __fastcall StopAudioStream(SoundEffect *pTrack) { Fail("Unexpected engine mixer call"); }
int __fastcall CheckAudioStreamStatus(SoundEffect *pTrack) { Fail("Unexpected engine mixer call"); return 0; }
void __fastcall ControlAudioStream(SoundEffect *pTrack, int nFrequency, int nVolume, int nPan) { Fail("Unexpected engine mixer call"); }
void __fastcall PlayAudioStream(SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags) { Fail("Unexpected engine mixer call"); }
int __fastcall ComputeVectorAngle(int nX, int nY) { Fail("Unexpected engine mixer call"); return 0; }
int GetRandomInt(void) { Fail("Unexpected engine mixer call"); return 0; }
int __fastcall InitializeAudioPlayback(HWND hWindow) { Fail("Unexpected race audio startup"); return 0; }
int __fastcall HandleMusicPlayback(HWND hWindow, int nCourse) { Fail("Unexpected race audio startup"); return 0; }
void ReleaseSoundEffectStreams(void) { Fail("Unexpected race audio shutdown"); }
void ShutdownMidiMusic(void) { Fail("Unexpected race audio shutdown"); }
extern DWORD g_adwRaceMixLevels[10];
DWORD GetMidiOutputVolume(void);
void CalculateAudioVolumes(void);
int LoadAudioSamples(void);

static BYTE *g_retail;
static int g_side,g_tests,g_mode,g_failSlot,g_slot,g_loads;
static char g_path[80],g_paths[2][69][80];
static SoundEffect g_tracks[69];

static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000; p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
char *__fastcall BuildAssetPath(const char *directory,const char *name,const char *ext)
{
    int slot=g_slot++;
    if(strcmp(directory,"Audio/Effects/") || strcmp(ext,".Wav") || slot>=69) Fail("Invalid effect path request");
    sprintf(g_path,"%s%s%s",directory,name,ext); strcpy(g_paths[g_side][slot],g_path);
    if(g_mode==1 && slot==g_failSlot) return 0;
    return g_path;
}
SoundEffect *__fastcall LoadSoundEffect(char *path)
{
    if(strcmp(path,g_path)) Fail("Effect load path differs"); ++g_loads;
    return g_mode==2 && g_slot-1==g_failSlot ? 0 : &g_tracks[g_slot-1];
}
static void Samples(void)
{
    int bike,i,counts[2],result[2]; SoundEffect *slots[2][69];
    for(bike=0;bike<15;++bike) for(g_mode=0;g_mode<3;++g_mode) for(g_failSlot=0;g_failSlot<(g_mode?69:1);++g_failSlot) {
        g_abLocalPlayer[4]=g_retail[0xb8a14]=(BYTE)bike;
        for(g_side=0;g_side<2;++g_side) {
            g_slot=g_loads=0;
            for(i=0;i<69;++i) {
                if(g_side) g_SoundEffectTable.apTracks[i]=(SoundEffect *)(0x1000+i*64);
                else *(SoundEffect **)(g_retail+0xc4060+i*4)=(SoundEffect *)(0x1000+i*64);
            }
            if(g_side) result[g_side]=LoadAudioSamples(); else result[g_side]=((int (*)(void))(g_retail+0x35e60))();
            if(g_slot!=69) Fail("Effect walk ended early"); counts[g_side]=g_loads;
            memcpy(slots[g_side],g_side?(void *)g_SoundEffectTable.apTracks:g_retail+0xc4060,sizeof(slots[0]));
        }
        if(result[0]!=result[1] || counts[0]!=counts[1] || memcmp(g_paths[0],g_paths[1],sizeof(g_paths[0])) || memcmp(slots[0],slots[1],sizeof(slots[0]))) Fail("Effect bank loading differs");
        ++g_tests;
    }
}
static void Volumes(void)
{
    int master,level,flags,row,i; DWORD a,b;
    for(master=0;master<=100;++master) for(level=0;level<=100;++level) for(flags=0;flags<8;++flags) {
        for(row=0;row<7;++row) {
            g_aMixerRows[row][4]=row?((level+row*7)%101):master;
            g_aMixerRows[row][5]=0x12340000UL | ((row&1)?((flags&2)?0x80:0):((flags&1)?0x41:0)) | ((flags&4)?2:0);
        }
        memcpy(g_retail+0x63038,g_aMixerRows,sizeof(g_aMixerRows));
        for(i=0;i<10;++i) g_adwRaceMixLevels[i]=*(DWORD *)(g_retail+0x97668+i*4)=0xace01324UL+i;
        ((void (*)(void))(g_retail+0x362e0))(); CalculateAudioVolumes();
        if(memcmp(g_adwRaceMixLevels,g_retail+0x97668,sizeof(g_adwRaceMixLevels))) Fail("Mixer curve or mute differs");
        a=((DWORD (*)(void))(g_retail+0x33cb0))(); b=GetMidiOutputVolume();
        if(a!=b) Fail("MIDI volume differs"); ++g_tests;
    }
    for(i=0;i<16384;++i) {
        g_aMixerRows[0][4]=i*0x45137813UL; g_aMixerRows[4][4]=i*0x78197823UL;
        memcpy(g_retail+0x63038,g_aMixerRows,sizeof(g_aMixerRows));
        if(((DWORD (*)(void))(g_retail+0x33cb0))()!=GetMidiOutputVolume()) Fail("Wrapped MIDI volume differs"); ++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: MIXPROBE retail.exe"); g_retail=MapRetail(argv[1]);
    Patch(0x00443380,BuildAssetPath); Patch(0x00413fd0,LoadSoundEffect);
    Samples(); Volumes();
    printf("Race effect bank and mixer: %d paired retail/C cases passed\n",g_tests);
    return 0;
}
