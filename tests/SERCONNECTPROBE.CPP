#include "RETAIL.H"
#include "../src/SERIAL.H"
#include <new.h>

extern "C" {
extern DWORD *g_pSerialPort;
BYTE g_bIsNetworkHost;
void CloseSerialConnection(void);
void __fastcall DestroySerialPort(DWORD *pPort);
int __cdecl __CxxFrameHandler(void);
}
static BYTE *g_retail;
static void *g_serialFrameInfo, *g_directFrameInfo;

// CreateSerialConnection @ 0x004339e0 and CreateDirectConnection @ 0x00433aa0
// register MOV EAX,FuncInfo / JMP __CxxFrameHandler thunks. Keep those handler
// entries in the loaded probe image, not MapRetail's private allocation: Windows
// may reject exception handlers outside a loaded image. The retail FuncInfo and
// constructor-unwind actions stay intact; only the two registration targets move.
static __declspec(naked) int SerialFrameHandler(void)
{
    __asm {
        mov eax, g_serialFrameInfo
        jmp __CxxFrameHandler
    }
}
static __declspec(naked) int DirectFrameHandler(void)
{
    __asm {
        mov eax, g_directFrameInfo
        jmp __CxxFrameHandler
    }
}

static BYTE g_object[0x178], g_queue[16000], g_read[16000];
static int g_side, g_kind, g_case, g_scenario, g_count, g_allocs, g_capture;
static int g_events[256];
static struct Result { int result, count, events[256], present; BYTE object[0x178]; } g_result[2];
static void Event(int value)
{
    if (g_count == 256) Fail("Serial connection trace overflow");
    g_events[g_count++] = value;
}
static int Hash(const void *data, unsigned size)
{
    const BYTE *p=(const BYTE *)data;
    unsigned hash=0;
    while(size--) hash=hash*33+*p++;
    return hash;
}
template<class T> static void Patch(DWORD address, T function)
{
    BYTE *p=g_retail+address-0x400000;
    p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
template<class T> static void RegisterFrame(DWORD pushAddress, DWORD handlerAddress, DWORD infoAddress, T function)
{
    BYTE *push=g_retail+pushAddress-0x400000,*handler=g_retail+handlerAddress-0x400000;
    if(push[0]!=0x68 || *(DWORD *)(push+1)!=(DWORD)handler ||
       handler[0]!=0xb8 || *(DWORD *)(handler+1)!=(DWORD)(g_retail+infoAddress-0x400000) ||
       handler[5]!=0xe9 || handler+10+*(int *)(handler+6)!=g_retail+0x57e60)
        Fail("Unexpected retail exception-handler registration");
    *(DWORD *)(push+1)=(DWORD)function;
    FlushInstructionCache(GetCurrentProcess(),push,5);
}
template<class T> static void Import(const char *name, T function, int self)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll){
        DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots) if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)){
            *slots=(DWORD)function; if(self)HookImport(name,(void *)function); return;
        }
    }
    Fail("Serial connection import absent");
}
void *operator new(size_t size)
{
    if (!g_capture) return malloc(size);
    Event(1); Event(size); ++g_allocs;
    if (g_scenario==12 && g_allocs==2) throw 123;
    if (g_scenario==1 && g_allocs==1) return 0;
    if (g_scenario==2 && g_allocs==2) return 0;
    if (g_scenario==3 && g_allocs==3) return 0;
    if (size==0x178) return g_object;
    if (size!=16000) Fail("Unexpected serial allocation size");
    return g_allocs==((g_kind==0||g_kind==4)?1:2)?g_queue:g_read;
}
void operator delete(void *p)
{
    if (!g_capture) { free(p); return; }
    Event(2);
    if(p==g_object)Event(1); else if(p==g_queue)Event(2); else if(p==g_read)Event(3); else Fail("Unexpected serial delete");
}
static BOOL WINAPI Mask(HANDLE h,DWORD mask)
{Event(3);Event((int)h);Event(mask);return g_case&128?FALSE:TRUE;}
static BOOL WINAPI Setup(HANDLE h,DWORD input,DWORD output)
{Event(4);Event((int)h);Event(input);Event(output);return g_case&256?FALSE:TRUE;}
static BOOL WINAPI Timeouts(HANDLE h,LPCOMMTIMEOUTS value)
{Event(5);Event((int)h);Event(Hash(value,sizeof(*value)));return g_scenario==4?FALSE:TRUE;}
static DWORD WINAPI LastError(void){Event(6);return 0xdeadbeef;}
static BOOL WINAPI Close(HANDLE h){Event(7);Event((int)h);return FALSE;}
static BOOL WINAPI GetState(HANDLE h,LPDCB dcb)
{
    Event(8);Event((int)h);
    memset(dcb,(BYTE)(g_case>>4),sizeof(*dcb));dcb->DCBlength=sizeof(*dcb);dcb->BaudRate=9600+g_case;
    if(g_scenario==5)return -1;
    if(g_scenario==6)return 0;
    if(g_scenario==7)return 0x12348001;
    return 1;
}
static HANDLE WINAPI Open(LPCSTR name,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES security,DWORD disposition,DWORD flags,HANDLE templateFile)
{
    Event(15);Event(Hash(name,strlen(name)));Event(access);Event(share);Event(security!=0);Event(disposition);Event(flags);Event((int)templateFile);
    return g_case&128?INVALID_HANDLE_VALUE:(HANDLE)0x1234;
}
static BOOL WINAPI Build(LPCSTR settings,LPDCB dcb)
{
    Event(16);Event(Hash(settings,strlen(settings)));Event(dcb->DCBlength);
    memset(dcb,(BYTE)(g_case>>4),sizeof(*dcb));dcb->DCBlength=sizeof(*dcb);dcb->BaudRate=9600+g_case;
    if(g_scenario==5)return -1;
    if(g_scenario==6)return 0;
    if(g_scenario==7)return 0x12348001;
    return 1;
}
static BOOL WINAPI SetState(HANDLE h,LPDCB dcb)
{
    Event(9);Event((int)h);Event(Hash(dcb,sizeof(*dcb)));
    if(g_scenario==8)return -5;
    if(g_scenario==9)return 0;
    if(g_scenario==10)return 0x12348000;
    return 1;
}
extern "C" int __fastcall StartSerialRead(SerialPort *port)
{Event(10);Event(port==(SerialPort *)g_object);port->nReadStatus=37;return 0;}
extern "C" int __fastcall ResetAllNetworkClients(const DWORD *id,int server)
{Event(11);Event(*id);Event(server);return 0;}
extern "C" void __fastcall ResetClientConnection(int client){Event(12);Event(client);}
extern "C" void ResetGlobalNetworkState(void){Event(13);}
static void Run(void)
{
    static const short codes[]={-1,-12,-11,-5,-10,-4,-3,-2,0,1,0x1010,(short)0x8000};
    static const long baud[]={-1,0,14400,14401,19200,38400,0x7fffffff};
    HANDLE handle=(HANDLE)(0x2000+g_case);
    short port=(short)(g_case%15-3),format=(short)((g_case/15)%6-1);
    long speed=baud[(g_case/90)%7];
    DWORD input=0x12340000+(g_case*37&0xffff),output=0xabcd0000+(g_case*53&0xffff);
    DWORD **slot=g_side?&g_pSerialPort:(DWORD **)(g_retail+0x97650);
    struct Result *result=&g_result[g_side];
    g_scenario=g_case%16;g_count=g_allocs=0;
    memset(g_events,0,sizeof(g_events));memset(result,0,sizeof(*result));
    memset(g_object,0xa5,sizeof(g_object));
    *slot=0;
    if(g_kind!=0 && g_kind!=2 && g_kind!=4 && (g_case&64)) {
        memset(g_object,0,sizeof(g_object));*slot=(DWORD *)g_object;
    }
    g_bIsNetworkHost=(BYTE)(g_case%3);
    g_retail[0xc5af9]=g_bIsNetworkHost;
    g_capture=1;
    try {
        switch(g_kind){
        case 0:
            if(g_side)new (g_object) SerialPort(handle,input,output);
            else ((void *(__fastcall *)(void *,DWORD,HANDLE,DWORD,DWORD))(g_retail+0x33380))(g_object,0,handle,input,output);
            break;
        case 1:
        case 3:
            if(g_side)result->result=CreateSerialConnection(handle);
            else result->result=((int (__fastcall *)(HANDLE))(g_retail+0x339e0))(handle);
            if(g_kind==3){
                if(g_side)CloseSerialConnection();
                else ((void (__cdecl *)(void))(g_retail+0x33b70))();
            }
            break;
        case 4:
            if(g_side)new (g_object) SerialPort(port,speed,format,input,output);
            else ((void *(__fastcall *)(void *,DWORD,short,long,short,DWORD,DWORD))(g_retail+0x330a0))(g_object,0,port,speed,format,input,output);
            break;
        case 5:
        case 6:
            if(g_side)result->result=CreateDirectConnection(port);
            else result->result=((int (__fastcall *)(short))(g_retail+0x33aa0))(port);
            if(g_kind==6){
                if(g_side)CloseSerialConnection();
                else ((void (__cdecl *)(void))(g_retail+0x33b70))();
            }
            break;
        case 2:
            if(g_side)((SerialPort *)g_object)->GetSerialErrorText(codes[g_case%12]);
            else ((void (__fastcall *)(void *,DWORD,short))(g_retail+0x33600))(g_object,0,codes[g_case%12]);
            break;
        }
    } catch(int code) {Event(14);Event(code);result->result=-code;}
    g_capture=0;
    result->count=g_count;memcpy(result->events,g_events,sizeof(g_events));
    result->present=*slot!=0;memcpy(result->object,g_object,sizeof(g_object));
}
static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr,"Serial connection fault %08lx at %08lx, kind=%d case=%d side=%d scenario=%d allocations=%d\n",
            info->ExceptionRecord->ExceptionCode,(DWORD)info->ExceptionRecord->ExceptionAddress,
            g_kind,g_case,g_side,g_scenario,g_allocs);
    return EXCEPTION_EXECUTE_HANDLER;
}
int main(int argc,char **argv)
{
    int i;
    if(argc!=2)Fail("Usage: SERCONNECTPROBE retail.exe");
    SetUnhandledExceptionFilter(Crash);
    g_retail=MapRetail(argv[1]);
    g_serialFrameInfo=g_retail+0x62828;
    g_directFrameInfo=g_retail+0x62850;
    RegisterFrame(0x004339eb,0x00433a76,0x00462828,SerialFrameHandler);
    RegisterFrame(0x00433aab,0x00433b3e,0x00462850,DirectFrameHandler);
    Patch(0x00457c80,(void *(__cdecl *)(size_t))operator new);
    Patch(0x00457c90,(void (__cdecl *)(void *))operator delete);Patch(0x00457e60,__CxxFrameHandler);
    Patch(0x004337c0,StartSerialRead);Patch(0x0043b2b0,ResetAllNetworkClients);
    Patch(0x0043b280,ResetClientConnection);Patch(0x0043b350,ResetGlobalNetworkState);
    Import("SetCommMask",Mask,1);Import("SetupComm",Setup,1);Import("SetCommTimeouts",Timeouts,1);
    Import("GetLastError",LastError,1);Import("CloseHandle",Close,1);
    Import("GetCommState",GetState,1);Import("SetCommState",SetState,1);Import("lstrcpyA",lstrcpyA,0);
    Import("CreateFileA",Open,1);Import("BuildCommDCBA",Build,1);Import("wsprintfA",wsprintfA,0);
    for(g_kind=0;g_kind<7;++g_kind)for(g_case=0;g_case<8192;++g_case){
        for(g_side=0;g_side<2;++g_side)Run();
        if(memcmp(&g_result[0],&g_result[1],sizeof(g_result[0]))){
            fprintf(stderr,"Serial connection mismatch kind=%d case=%d scenario=%d counts=%d/%d\n",g_kind,g_case,g_scenario,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])
                fprintf(stderr," event %d: %x/%x\n",i,g_result[0].events[i],g_result[1].events[i]);
            for(i=0;i<0x178;++i)if(g_result[0].object[i]!=g_result[1].object[i])
                fprintf(stderr," byte %x: %x/%x\n",i,g_result[0].object[i],g_result[1].object[i]);
            return 1;
        }
    }
    puts("PASS: 57344 paired serial/direct construction, factory, error and deletion cases, including constructor exception unwind");
    return 0;
}
