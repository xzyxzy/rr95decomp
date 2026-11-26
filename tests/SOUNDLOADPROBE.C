#include "RETAIL.H"
#include "../src/SOUNDLOAD.H"
#include <dsound.h>
#include <msacm.h>
#include <stdarg.h>

IUnknown *g_pDirectSound, *g_pRacePrimaryBuffer;
void *g_pRacePrimaryFormat;
DWORD g_dwSoundChannels;
char **g_pLocaleStrings;
static BYTE *g_retail;
static IUnknown g_device, g_buffer;
static void *g_deviceVtbl[4], *g_bufferVtbl[20];
static BYTE g_data[0x400000], g_source[257];
static int g_side, g_failure, g_releaseCount, g_unlockCalls, g_primary;
static int g_tests, g_eventCount[2];
static DWORD g_events[2][256];
static DWORD g_dataSize, g_dataHash[2];
static char *g_strings[512];

static DWORD Hash(const void *data,DWORD size)
{
    const BYTE *p=(const BYTE *)data; DWORD h=2166136261UL;
    while(size--) h=(h^*p++)*16777619UL;
    return h;
}
static void Event(DWORD n) { if(g_eventCount[g_side]>=256) Fail("Sound load event overflow"); g_events[g_side][g_eventCount[g_side]++]=n; }
static void Compare(void)
{
    if(g_eventCount[0]!=g_eventCount[1] || memcmp(g_events[0],g_events[1],g_eventCount[0]*4) || g_dataHash[0]!=g_dataHash[1]) {
        printf("Sound trace mismatch failure=%d primary=%d release=%d\n",g_failure,g_primary,g_releaseCount); Fail("Sound load differs");
    }
    g_eventCount[0]=g_eventCount[1]=0; ++g_tests;
}
static void Patch(DWORD address,void *fn)
{
    BYTE *p=g_retail+address-0x400000; p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *fn,int local)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names,*slots;
    for(;d->Name;++d) {
        names=(DWORD *)(g_retail+(DWORD)d->OriginalFirstThunk); slots=(DWORD *)(g_retail+(DWORD)d->FirstThunk);
        for(;*names;++names,++slots) if(!(*names&IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail+*names+2),name)) { *slots=(DWORD)fn; if(local) HookImport(name,fn); return; }
    }
    Fail("Missing sound loader import");
}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{
    Event(90); Event(caption?Hash(caption,strlen(caption)):0); Event(Hash(format,strlen(format)));
}
static ULONG WINAPI Release(IUnknown *p)
{
    if(p!=&g_buffer) Fail("Wrong sound release receiver"); Event(80); return g_releaseCount;
}
static HRESULT WINAPI Create(IUnknown *device,DSBUFFERDESC *desc,IUnknown **out,IUnknown *outer)
{
    if(device!=&g_device || outer || desc->dwSize!=0x14 || desc->dwReserved) Fail("Invalid sound creation");
    Event(1); Event(desc->dwFlags); Event(desc->dwBufferBytes);
    if(desc->lpwfxFormat) Event(Hash(desc->lpwfxFormat,18)); else Event(0);
    if(g_primary && (desc->dwFlags!=1 || desc->dwBufferBytes || desc->lpwfxFormat)) Fail("Invalid primary descriptor");
    if(!g_primary && desc->dwFlags!=0xe2) Fail("Invalid secondary flags");
    if(g_failure==1) return 0x80004005;
    *out=&g_buffer; return 0;
}
static HRESULT WINAPI Lock(IUnknown *p,DWORD offset,DWORD bytes,void **first,DWORD *firstBytes,void **second,DWORD *secondBytes,DWORD flags)
{
    if(p!=&g_buffer || offset || flags || bytes>sizeof(g_data)-16) Fail("Invalid sound lock");
    Event(2); Event(bytes); g_dataSize=bytes;
    if(g_failure==2) return 0x80004005;
    *first=g_data; *firstBytes=bytes/2; *second=g_data+bytes/2; *secondBytes=bytes-bytes/2;
    return 0;
}
static HRESULT WINAPI Unlock(IUnknown *p,void *first,DWORD bytes,void *second,DWORD secondBytes)
{
    if(p!=&g_buffer || first!=g_data || bytes!=g_dataSize || second || secondBytes) Fail("Invalid sound unlock");
    Event(3); Event(bytes); Event(Hash(first,bytes)); ++g_unlockCalls;
    return g_failure==3 && g_unlockCalls==1 ? 0x80004005 : 0;
}
static HRESULT WINAPI Frequency(IUnknown *p,DWORD value)
{
    if(p!=&g_buffer) Fail("Invalid sound frequency receiver"); Event(4); Event(value); return g_failure==4?0x80004005:0;
}
static HRESULT WINAPI Volume(IUnknown *p,DWORD value)
{
    if(p!=&g_buffer || value) Fail("Invalid sound volume"); Event(5); return g_failure==5?0x80004005:0;
}
static HRESULT WINAPI Pan(IUnknown *p,DWORD value)
{
    if(p!=&g_buffer || value) Fail("Invalid sound pan"); Event(6); return g_failure==6?0x80004005:0;
}
static HRESULT WINAPI Format(IUnknown *p,WAVEFORMATEX *fmt)
{
    if(p!=&g_buffer) Fail("Invalid sound format receiver"); Event(7); Event(Hash(fmt,18)); return g_failure==7?0x80004005:0;
}
static HRESULT WINAPI Play(IUnknown *p,DWORD a,DWORD b,DWORD flags)
{
    if(p!=&g_buffer || a || b || flags!=1) Fail("Invalid primary play"); Event(8); return 0x80004005;
}
static MMRESULT WINAPI Metric(HACMOBJ obj,UINT metric,LPVOID output)
{
    if(obj || metric!=ACM_METRIC_MAX_SIZE_FORMAT) Fail("Invalid ACM metric"); Event(9);
    if(g_failure==9) return 1;
    *(DWORD *)output=50; return 0;
}
static void Reset(void)
{
    g_unlockCalls=0; g_dataSize=0; memset(g_data,0xa5,sizeof(g_data));
    g_pDirectSound=&g_device; *(void **)(g_retail+0x677d4)=&g_device;
}
static void Buffers(void)
{
    SoundEffect track; WAVEFORMATEX format; DWORD result; int size,i;
    memset(&format,0,sizeof(format)); format.wFormatTag=1; format.nChannels=2; format.nSamplesPerSec=22050; format.nAvgBytesPerSec=44100; format.nBlockAlign=2; format.wBitsPerSample=8;
    for(i=0;i<sizeof(g_source);++i) g_source[i]=(BYTE)(i*73);
    g_primary=0;
    for(g_failure=0;g_failure<=6;++g_failure) for(g_releaseCount=0;g_releaseCount<3;++g_releaseCount) for(size=0;size<=257;size+=size<8?1:83) {
        for(g_side=0;g_side<2;++g_side) {
            Reset(); memset(&track,0x5a,sizeof(track)); track.pSoundBuffer=0;
            *(void **)&track=g_source; *(DWORD *)((BYTE *)&track+4)=size; *(void **)((BYTE *)&track+8)=&format;
            if(g_side) result=InitializeSoundBuffer(&track); else result=((DWORD (__fastcall *)(SoundEffect *))(g_retail+0x14390))(&track);
            Event(result); Event(track.pSoundBuffer==&g_buffer);
            g_dataHash[g_side]=Hash(g_data,size+16);
        }
        Compare();
    }
}
static void Primaries(void)
{
    int channels,present,result; void *format;
    g_primary=1;
    for(g_failure=0;g_failure<=9;++g_failure) for(channels=1;channels<=3;++channels) for(present=0;present<2;++present) {
        for(g_side=0;g_side<2;++g_side) {
            Reset();
            g_pDirectSound=present?&g_device:0; *(void **)(g_retail+0x677d4)=g_pDirectSound;
            g_pRacePrimaryFormat=0; *(void **)(g_retail+0xc8088)=0;
            g_pRacePrimaryBuffer=0; *(void **)(g_retail+0xc80a4)=0;
            g_dwSoundChannels=channels; *(DWORD *)(g_retail+0x82310)=channels;
            if(g_side) result=InitializeAudioPlayback((HWND)0x1234); else result=((int (__fastcall *)(HWND))(g_retail+0x13e60))((HWND)0x1234);
            format=g_side?g_pRacePrimaryFormat:*(void **)(g_retail+0xc8088);
            Event(result); Event((g_side?g_pRacePrimaryBuffer:*(IUnknown **)(g_retail+0xc80a4))==&g_buffer);
            g_dataHash[g_side]=format?Hash(format,50):0;
            if(format) { GlobalUnlock(GlobalHandle(format)); GlobalFree(GlobalHandle(format)); }
        }
        Compare();
    }
}
static void Tracks(const char *manifest)
{
    FILE *f=fopen(manifest,"r"); char path[1024]; SoundEffect *track; int i;
    if(!f) Fail("Cannot open wave manifest");
    g_primary=0;
    while(fgets(path,sizeof(path),f)) {
        path[strcspn(path,"\r\n")]=0;
        for(g_failure=0;g_failure<=6;++g_failure) for(g_releaseCount=0;g_releaseCount<2;++g_releaseCount) {
            for(g_side=0;g_side<2;++g_side) {
                Reset();
                if(g_side) track=LoadSoundEffect(path); else track=((SoundEffect *(__fastcall *)(char *))(g_retail+0x13fd0))(path);
                Event(track!=0);
                if(track) {
                    Event(*(DWORD *)((BYTE *)track+4)); Event(track->pSoundBuffer==&g_buffer);
                    Event(Hash(*(void **)((BYTE *)track+8),18));
                    for(i=12;i<36;i+=4) Event(*(DWORD *)((BYTE *)track+i));
                    if(*(HGLOBAL *)track) Fail("Successful track retained raw sample storage");
                    GlobalFree(*(HGLOBAL *)((BYTE *)track+8)); GlobalUnlock(GlobalHandle(track)); GlobalFree(GlobalHandle(track));
                }
                g_dataHash[g_side]=Hash(g_data,g_dataSize+16);
            }
            Compare();
        }
    }
    fclose(f);
    for(g_side=0;g_side<2;++g_side) {
        Reset(); track=g_side?LoadSoundEffect(0):((SoundEffect *(__fastcall *)(char *))(g_retail+0x13fd0))(0);
        Event(track!=0); g_dataHash[g_side]=0;
    }
    Compare();
}
int main(int argc,char **argv)
{
    static const char *kernel[]={"GlobalAlloc","GlobalLock","GlobalUnlock","GlobalFree","GlobalHandle"};
    static const char *mmio[]={"mmioOpenA","mmioDescend","mmioRead","mmioAscend","mmioClose","mmioSeek","mmioGetInfo","mmioAdvance","mmioSetInfo"};
    int i; HMODULE kernelDll,winmmDll;
    if(argc!=3) Fail("Usage: SOUNDLOADPROBE retail.exe waves.txt");
    g_retail=MapRetail(argv[1]); kernelDll=GetModuleHandle("kernel32.dll"); winmmDll=LoadLibrary("winmm.dll");
    for(i=0;i<sizeof(kernel)/sizeof(kernel[0]);++i) Import(kernel[i],GetProcAddress(kernelDll,kernel[i]),0);
    for(i=0;i<sizeof(mmio)/sizeof(mmio[0]);++i) Import(mmio[i],GetProcAddress(winmmDll,mmio[i]),0);
    Import("acmMetrics",Metric,1); Patch(0x00443120,ShowErrorMessage);
    for(i=0;i<512;++i) g_strings[i]="Localized sound load error";
    g_pLocaleStrings=g_strings; *(void **)(g_retail+0x75378)=g_strings;
    g_deviceVtbl[3]=Create; g_device.lpVtbl=(IUnknownVtbl *)g_deviceVtbl;
    g_bufferVtbl[2]=Release; g_bufferVtbl[11]=Lock; g_bufferVtbl[19]=Unlock; g_bufferVtbl[17]=Frequency;
    g_bufferVtbl[15]=Volume; g_bufferVtbl[16]=Pan; g_bufferVtbl[14]=Format; g_bufferVtbl[12]=Play;
    g_buffer.lpVtbl=(IUnknownVtbl *)g_bufferVtbl;
    Buffers(); Primaries(); Tracks(argv[2]);
    printf("Race sound loading: %d paired retail/C cases passed\n",g_tests);
    return 0;
}
