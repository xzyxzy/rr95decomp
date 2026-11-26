#include "RETAIL.H"
#include "../src/MAFSTREAM.H"

DWORD g_dwMafRequestWrite, g_dwMafRequestRead, g_dwMafLoaderLock, g_adwMafBankLock[MAF_STREAM_BANKS];
int g_anMafBankFamily[MAF_STREAM_BANKS], g_anMafPendingRequest[3], g_aMafRequestRingSlots[8][3];
HANDLE g_hMafLoaderEvent;
int __fastcall DispatchMafBankRequest(int *pRequest);
void DrainMafBankRequestRing(void);

static BYTE *g_retail;
static DWORD g_state[2][46], g_trace[2][16][12], g_calls[2];
static int g_side, g_test;
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail + (a) - 0x400000)))

static BOOL WINAPI Event(HANDLE h)
{
    DWORD *p;
    if(g_calls[g_side]>=16) Fail("MAF event trace overflow");
    p=g_trace[g_side][g_calls[g_side]++];
    p[0]=(DWORD)h; p[1]=ACTIVE(DWORD,g_dwMafLoaderLock,0x49e640);
    memcpy(p+2,g_side?(BYTE *)g_adwMafBankLock:g_retail+0x9e630,16);
    memcpy(p+6,g_side?(BYTE *)g_anMafPendingRequest:g_retail+0x9e578,12);
    p[9]=ACTIVE(DWORD,g_dwMafRequestRead,0x4755f4);
    if(g_test&0x1000) {
        ACTIVE(DWORD,g_dwMafLoaderLock,0x49e640)=0;
        memset(g_side?(BYTE *)g_adwMafBankLock:g_retail+0x9e630,0,16);
    }
    return (g_test&0x800)?FALSE:TRUE;
}
static void RetailImport(const char *name,void *fn)
{
    IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)g_retail;
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+dos->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names,*slots;
    for(;dll->Name;++dll) {
        names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk);
        slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots) if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)) {
            *slots=(DWORD)fn; return;
        }
    }
    Fail("MAF retail import missing");
}
static void Seed(int test)
{
    int i,bank=test%4,family=test*0x13579UL;
    g_test=test;
    memset(g_state[g_side],0,sizeof(g_state[g_side]));
    memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_calls[g_side]=0;
    g_dwMafRequestWrite=*(DWORD *)(g_retail+0x755f0)=(test/4)%8;
    g_dwMafRequestRead=*(DWORD *)(g_retail+0x755f4)=(test/32)%8;
    g_dwMafLoaderLock=*(DWORD *)(g_retail+0x9e640)=(test/256)%3;
    g_hMafLoaderEvent=*(HANDLE *)(g_retail+0x9e5c8)=(HANDLE)0x76543210;
    for(i=0;i<4;++i) {
        g_adwMafBankLock[i]=(test>>(i*2))&3;
        g_anMafBankFamily[i]=i*31;
    }
    switch((test/768)%4) {
    case 0:g_anMafBankFamily[bank]=family;break;
    case 1:g_anMafBankFamily[bank]=-family;break;
    case 2:g_anMafBankFamily[bank]=family+1;break;
    case 3:g_anMafBankFamily[bank]=0;break;
    }
    memcpy(g_retail+0x9e630,g_adwMafBankLock,16);memcpy(g_retail+0xb7f10,g_anMafBankFamily,16);
    for(i=0;i<8;++i) {
        g_aMafRequestRingSlots[i][0]=family+i;
        g_aMafRequestRingSlots[i][1]=(bank+i)%4;
        g_aMafRequestRingSlots[i][2]=(test+i)%6;
    }
    memcpy(g_retail+0x9e5d0,g_aMafRequestRingSlots,sizeof(g_aMafRequestRingSlots));
    for(i=0;i<3;++i) g_anMafPendingRequest[i]=test+i*331;
    memcpy(g_retail+0x9e578,g_anMafPendingRequest,12);
}
static void Snapshot(void)
{
    g_state[g_side][0]=ACTIVE(DWORD,g_dwMafRequestWrite,0x4755f0);
    g_state[g_side][1]=ACTIVE(DWORD,g_dwMafRequestRead,0x4755f4);
    g_state[g_side][2]=ACTIVE(DWORD,g_dwMafLoaderLock,0x49e640);
    memcpy(g_state[g_side]+3,g_side?(BYTE *)g_adwMafBankLock:g_retail+0x9e630,16);
    memcpy(g_state[g_side]+7,g_side?(BYTE *)g_anMafBankFamily:g_retail+0xb7f10,16);
    memcpy(g_state[g_side]+11,g_side?(BYTE *)g_anMafPendingRequest:g_retail+0x9e578,12);
    memcpy(g_state[g_side]+14,g_side?(BYTE *)g_aMafRequestRingSlots:g_retail+0x9e5d0,sizeof(g_aMafRequestRingSlots));
    g_state[g_side][38]=g_calls[g_side];
}
int main(int argc,char **argv)
{
    int phase,test,i,request[3];
    if(argc!=2) Fail("Usage: MAFDISPATCHPROBE retail.exe");
    g_retail=MapRetail(argv[1]);HookImport("SetEvent",Event);RetailImport("SetEvent",Event);
    for(phase=0;phase<2;++phase) for(test=0;test<16384;++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            if(!phase) {
                request[0]=test*0x13579UL;request[1]=test%4;request[2]=test%6;
                g_state[g_side][39]=g_side?DispatchMafBankRequest(request):
                    ((int (__fastcall *)(int *))(g_retail+0x4af80))(request);
            } else for(i=0;i<10;++i) {
                if(g_side) DrainMafBankRequestRing();else ((void (*)(void))(g_retail+0x4b0e0))();
            }
            Snapshot();
        }
        if(memcmp(g_state[0],g_state[1],sizeof(g_state[0]))||memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
            printf("MAF dispatch phase %d case %d differs\n",phase,test);
            for(i=0;i<46;++i) if(g_state[0][i]!=g_state[1][i]) printf("state %d: %08lx/%08lx\n",i,g_state[0][i],g_state[1][i]);
            Fail("MAF dispatch comparison failed");
        }
    }
    printf("MAF request dispatch, locking and ring retries: 32768 paired retail/C cases passed\n");
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord) { Fail("Unexpected MAF allocation"); return 0; }
void __fastcall FreePooledBuffer(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected MAF release"); }
DWORD __fastcall FreeAssetCache(void *pCache) { Fail("Unexpected MAF release"); return 0; }
void __fastcall FixupPackedImagePointers(DWORD *pData) { Fail("Unexpected MAF image fixup"); }
void __fastcall MaskTo16Bit(DWORD *pRecord) { Fail("Unexpected MAF image fixup"); }
DWORD *__fastcall GetFamilyChunkHeader(int nFamily) { Fail("Unexpected MAF family header"); return 0; }
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension) { Fail("Unexpected MAF archive load"); return 0; }
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode, char bPreferVxd, DWORD *pdwCount) { Fail("Unexpected MAF archive load"); return 0; }
int __fastcall ReleaseGameResources(int nCode) { Fail("Unexpected MAF archive load"); return 0; }
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nFamily, DWORD **ppBuffer) { Fail("Unexpected MAF chunk load"); return 0; }
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pParent) { Fail("Unexpected MAF chunk parse"); return 0; }
int __fastcall SeekResource(DWORD dwTag, int nId) { Fail("Unexpected MAF seek"); return 0; }
char g_szDataPath[1], g_szRscExtension[1], g_szFamiliesFileName[1];
BYTE g_abFloorLog2[257];
DWORD g_adwReciprocalTable[1024];
