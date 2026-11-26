#include "RETAIL.H"
#include "../src/MIDIASSET.H"

struct MidiSong *g_pMidiSong;
static BYTE *g_retail,*g_fileData;
static DWORD g_fileBytes;
static int g_side,g_tests,g_allocFailure,g_lockFailure,g_localFailure,g_fileFailure,g_streamFailure;
static int g_globalCalls,g_localCalls,g_allocCount[2],g_eventCount[2];
static DWORD g_events[2][256],g_allocSizes[2][4];
static DWORD g_memory[2][4][0x200000/4],g_stateCopy[2][9],g_hashes[2][4];
static DWORD g_expandInput[256],g_expandOutput[2][2048];
static struct MidiSong g_oldOwner;

static void Event(DWORD value) { if(g_eventCount[g_side]>=256) Fail("MIDI event overflow"); g_events[g_side][g_eventCount[g_side]++]=value; }
static DWORD Hash(const void *data,DWORD size)
{
    const BYTE *p=(const BYTE *)data; DWORD h=2166136261UL;
    while(size--) h=(h^*p++)*16777619UL; return h;
}
static DWORD Pointer(const void *p)
{
    int i;
    if(!p) return 0;
    for(i=0;i<g_allocCount[g_side];++i) if(p==(void *)g_memory[g_side][i]) return 0x100+i;
    if(p==g_fileData) return 0x200;
    return (DWORD)p;
}
static void Patch(DWORD address,void *f)
{
    BYTE *p=g_retail+address-0x400000; p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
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
    Fail("Missing MIDI import");
}
static void *Allocate(DWORD flags,DWORD size,int local)
{
    int index;
    Event(local?1:2); Event(flags); Event(size);
    if(local) { if(++g_localCalls==g_localFailure) return 0; }
    else if(++g_globalCalls==g_allocFailure) return 0;
    if(size>sizeof(g_memory[0][0])-16 || g_allocCount[g_side]==4) Fail("Unexpected MIDI allocation size");
    index=g_allocCount[g_side]++; g_allocSizes[g_side][index]=size;
    memset(g_memory[g_side][index],flags&0x40?0:0xa5,size);
    memset((BYTE *)g_memory[g_side][index]+size,0x5a,16);
    return g_memory[g_side][index];
}
static HGLOBAL WINAPI GAlloc(UINT flags,DWORD size) { return Allocate(flags,size,0); }
static HLOCAL WINAPI LAlloc(UINT flags,DWORD size) { return Allocate(flags,size,1); }
static LPVOID WINAPI GLock(HGLOBAL h) { Event(3); Event(Pointer(h)); return g_lockFailure?0:h; }
static HGLOBAL WINAPI GHandle(LPCVOID p) { Event(4); Event(Pointer(p)); return (HGLOBAL)p; }
static BOOL WINAPI GUnlock(HGLOBAL h) { Event(5); Event(Pointer(h)); return 1; }
static HGLOBAL WINAPI GFree(HGLOBAL h) { Event(6); Event(Pointer(h)); return 0; }
static HLOCAL WINAPI LFree(HLOCAL h) { Event(7); Event(Pointer(h)); return 0; }
static DWORD WINAPI FileSize(HANDLE h,LPDWORD high) { if(h!=(HANDLE)0x1234 || high) Fail("Unexpected MIDI file-size call"); Event(8); return g_fileBytes; }
void *__fastcall OpenMappedFile(const char *path,HANDLE *file,HANDLE *mapping)
{
    if(strcmp(path,"fixture.mid")) Fail("Unexpected MIDI path");
    Event(9); *file=(HANDLE)0x1234; *mapping=(HANDLE)0x5678; return g_fileFailure?0:g_fileData;
}
void __fastcall CloseMappedFile(const void *view,HANDLE file,HANDLE mapping)
{
    Event(10); Event(Pointer(view)); Event((DWORD)file); Event((DWORD)mapping);
}
void ShutdownMidiMusic(void)
{
    Event(11);
    if(g_side) g_pMidiSong=0; else *(void **)(g_retail+0x6d904)=0;
}
int __fastcall StartMidiStream(MidiState *state,DWORD flags)
{
    if(state->dwSignature!=MIDI_STATE_SIGNATURE || flags!=1) Fail("Unexpected MIDI stream initialization");
    Event(12); return g_streamFailure;
}
static void Reset(void)
{
    g_globalCalls=g_localCalls=0; g_allocCount[g_side]=g_eventCount[g_side]=0;
    memset(g_allocSizes[g_side],0,sizeof(g_allocSizes[0])); memset(g_hashes[g_side],0,sizeof(g_hashes[0]));
}
static void Snapshot(MidiState *state)
{
    int i; DWORD j,size,stride; MIDIHDR *header; BYTE *copy;
    if(!state) {
        for(i=0;i<g_allocCount[g_side];++i)
            if(g_allocSizes[g_side][i]==sizeof(MidiState) && g_memory[g_side][i][0]==MIDI_STATE_SIGNATURE) state=(MidiState *)g_memory[g_side][i];
    }
    if(state) {
        memcpy(g_stateCopy[g_side],state,sizeof(MidiState));
        g_stateCopy[g_side][4]=Pointer(state->pHeaders);
    } else memset(g_stateCopy[g_side],0,sizeof(MidiState));
    for(i=0;i<g_allocCount[g_side];++i) {
        size=g_allocSizes[g_side][i];
        copy=(BYTE *)malloc(size+16); memcpy(copy,g_memory[g_side][i],size+16);
        if(state && (void *)state==(void *)g_memory[g_side][i]) ((DWORD *)copy)[4]=Pointer(state->pHeaders);
        if(state && (void *)state->pHeaders==(void *)g_memory[g_side][i]) {
            stride=state->dwBufferBytes+sizeof(MIDIHDR);
            if(stride<sizeof(MIDIHDR)) Fail("Unexpected wrapped test stride");
            for(j=0;j<state->nHeaders && j<4096 && j*stride+sizeof(MIDIHDR)<=size;++j) {
                header=(MIDIHDR *)(copy+j*stride);
                if((DWORD)header->lpData==(DWORD)state->pHeaders+j*stride+sizeof(MIDIHDR)) header->lpData=(LPSTR)(j*stride+sizeof(MIDIHDR));
                if(header->dwUser==(DWORD)state) header->dwUser=0xabcdef01;
            }
        }
        g_hashes[g_side][i]=Hash(copy,size+16); free(copy);
    }
}
static void Compare(int a,int b)
{
    if(a!=b || g_allocCount[0]!=g_allocCount[1] || g_eventCount[0]!=g_eventCount[1] ||
       memcmp(g_events[0],g_events[1],g_eventCount[0]*4) || memcmp(g_stateCopy[0],g_stateCopy[1],sizeof(MidiState)) ||
       memcmp(g_allocSizes[0],g_allocSizes[1],sizeof(g_allocSizes[0])) || memcmp(g_hashes[0],g_hashes[1],sizeof(g_hashes[0]))) {
        printf("MIDI case %d differs results %d/%d alloc %d/%d events %d/%d\n",g_tests,a,b,g_allocCount[0],g_allocCount[1],g_eventCount[0],g_eventCount[1]);
        Fail("MIDI asset state or trace differs");
    }
    ++g_tests;
}
static void Expand(void)
{
    MIDIHDR source,target; int seed,i,side,result[2]; DWORD size,recorded[2];
    for(seed=0;seed<8192;++seed) {
        size=(seed%65)*4;
        for(i=0;i<256;++i) g_expandInput[i]=(DWORD)(i*0x4930171UL+seed*0x56771UL);
        for(i=0;i<64;i+=4) { g_expandInput[i]=i+seed; g_expandInput[i+1]=(seed&1)?0x81000004UL:0x007f4090; }
        if(seed&2) size+=seed%3;
        memset(&source,0,sizeof(source)); source.lpData=(LPSTR)g_expandInput; source.dwBufferLength=size; source.dwBytesRecorded=size;
        for(side=0;side<2;++side) {
            memset(g_expandOutput[side],0x5a,sizeof(g_expandOutput[side])); memset(&target,0xa5,sizeof(target));
            target.lpData=(LPSTR)g_expandOutput[side]; target.dwBufferLength=sizeof(g_expandOutput[side])-16; target.dwBytesRecorded=0x1234;
            result[side]=side?DecompressMidiData(&source,&target):((int (__fastcall *)(const MIDIHDR *,MIDIHDR *))(g_retail+0x34420))(&source,&target);
            recorded[side]=target.dwBytesRecorded;
        }
        if(result[0]!=result[1] || recorded[0]!=recorded[1] || memcmp(g_expandOutput[0],g_expandOutput[1],sizeof(g_expandOutput[0]))) Fail("Compact MIDI expansion differs");
        ++g_tests;
    }
}
static DWORD Fixture(DWORD *data,int kind,int headers)
{
    DWORD *p; int n,i;
    memset(data,0,4096);
    data[0]=MIDI_RIFF_TAG; data[2]=MIDI_MIDS_TAG; data[3]=MIDI_FMT_TAG; data[4]=12;
    data[5]=480; data[6]=128; data[7]=kind&1;
    data[8]=MIDI_DATA_TAG; data[10]=headers; p=data+11;
    for(n=0;n<headers;++n) {
        *p++=n*77;
        if(kind&1) { *p++=16; *p++=19; *p++=0x81000008; *p++=0x11223344; *p++=0x55667788; }
        else { *p++=24; for(i=0;i<6;++i) *p++=i*37+n; }
    }
    data[1]=(BYTE *)p-(BYTE *)data-8; data[9]=(BYTE *)p-(BYTE *)(data+10);
    return (BYTE *)p-(BYTE *)data;
}
static void Parse(const DWORD *data,DWORD size)
{
    MidiState state; int result[2];
    for(g_side=0;g_side<2;++g_side) {
        Reset(); memset(&state,0x37,sizeof(state));
        result[g_side]=g_side?ParseMidiFile(&state,data,size):((int (__fastcall *)(MidiState *,const DWORD *,DWORD))(g_retail+0x34230))(&state,data,size);
        Snapshot(&state);
    }
    Compare(result[0],result[1]);
}
static void Parsers(void)
{
    DWORD data[1024],size; int kind,headers,cut,field,variant;
    for(kind=0;kind<2;++kind) for(headers=0;headers<5;++headers) {
        size=Fixture(data,kind,headers);
        for(cut=0;cut<=(int)size;++cut) Parse(data,cut);
        for(g_allocFailure=0;g_allocFailure<2;++g_allocFailure) for(g_lockFailure=0;g_lockFailure<2;++g_lockFailure) Parse(data,size);
        g_allocFailure=g_lockFailure=0;
        for(field=0;field<11;++field) for(variant=0;variant<4;++variant) {
            size=Fixture(data,kind,headers);
            if(field==6 || field==10) continue;
            data[field]=(variant==0)?0:(variant==1?1:(variant==2?0xffffffffUL:12));
            Parse(data,size);
        }
    }
}
static void Loads(void)
{
    int flags,old,failure,result[2]; MidiState *state; struct MidiSong *owner;
    for(flags=0;flags<16;++flags) for(g_fileFailure=0;g_fileFailure<2;++g_fileFailure) for(g_localFailure=0;g_localFailure<2;++g_localFailure) {
        for(g_side=0;g_side<2;++g_side) {
            Reset(); state=(MidiState *)0x12345678;
            result[g_side]=g_side?LoadMidiAsset(&state,"fixture.mid",flags):((int (__fastcall *)(MidiState **,const void *,DWORD))(g_retail+0x34150))(&state,"fixture.mid",flags);
            if(result[g_side] && state!=(MidiState *)0x12345678) Fail("Failed MIDI load changed output");
            Snapshot(result[g_side]?0:state);
        }
        Compare(result[0],result[1]);
    }
    g_fileFailure=g_localFailure=0;
    for(old=0;old<2;++old) for(failure=0;failure<4;++failure) {
        g_fileFailure=failure==1; g_localFailure=failure==2; g_streamFailure=failure==3;
        for(g_side=0;g_side<2;++g_side) {
            Reset(); g_pMidiSong=old?&g_oldOwner:0; *(void **)(g_retail+0x6d904)=g_pMidiSong;
            result[g_side]=g_side?LoadAndPlayMidiSong("fixture.mid"):((int (__fastcall *)(const char *))(g_retail+0x340a0))("fixture.mid");
            owner=g_side?g_pMidiSong:*(struct MidiSong **)(g_retail+0x6d904);
            Event(owner!=0);
            if(owner) { Event(owner->bPlaying); Snapshot(owner->pState); free(owner); }
            else Snapshot(0);
            if(g_streamFailure) result[g_side]=0;
        }
        Compare(result[0],result[1]);
    }
    g_fileFailure=g_localFailure=g_streamFailure=0;
}
static void Assets(const char *manifest)
{
    FILE *f=fopen(manifest,"r"); char path[1024]; DWORD size; BYTE *data;
    if(!f) Fail("Cannot open MIDI manifest");
    while(fgets(path,sizeof(path),f)) {
        path[strcspn(path,"\r\n")]=0; data=LoadFile(path,&size);
        Parse((DWORD *)data,size); g_fileData=data; g_fileBytes=size; Loads(); free(data);
    }
    fclose(f);
}
int main(int argc,char **argv)
{
    if(argc!=3) Fail("Usage: MIDIASSETPROBE retail.exe files.txt");
    g_retail=MapRetail(argv[1]);
    Import("GlobalAlloc",GAlloc); Import("GlobalLock",GLock); Import("GlobalHandle",GHandle);
    Import("GlobalUnlock",GUnlock); Import("GlobalFree",GFree); Import("LocalAlloc",LAlloc); Import("LocalFree",LFree); Import("GetFileSize",FileSize);
    Patch(0x004159a0,OpenMappedFile); Patch(0x00415a20,CloseMappedFile); Patch(0x00433cf0,ShutdownMidiMusic); Patch(0x00433e30,StartMidiStream);
    Patch(0x00455db0,malloc); Patch(0x00455d90,free);
    Expand(); Parsers(); Assets(argv[2]);
    printf("MIDI asset chain: %d paired retail/C cases passed\n",g_tests);
    return 0;
}
