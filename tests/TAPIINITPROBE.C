#include "RETAIL.H"
#include "../src/TAPICALL.H"

HLINEAPP g_hLineApp;
HCALL g_hCall;
HLINE g_hLine;
HINSTANCE g_hTapiInstance;
DWORD g_dwLineDeviceCount;
int g_nLineInitBusy, g_nTelephonyActive;
char g_szTapiAppName[]="TapiComm";
static char g_text[512][32],*g_strings[512];
char **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static int g_side,g_kind,g_case,g_count,g_calls,g_ticks,g_peeks,g_prompts;
static int g_events[512];
static struct Result {int result,count,events[512],busy,active;DWORD app,call,line,devices,instance;} g_result[2];
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static void Event(int value){if(g_count==512)Fail("TAPI init trace overflow");g_events[g_count++]=value;}
static void Patch(DWORD address,void *function)
{BYTE *p=g_retail+address-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);FlushInstructionCache(GetCurrentProcess(),p,5);}
static void Import(const char *name,void *function,int self)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll){DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)){
            *slots=(DWORD)function;if(self)HookImport(name,function);return;
        }
    }
    Fail("TAPI init import absent");
}
void CALLBACK TapiLineCallback(DWORD device,DWORD message,DWORD instance,DWORD p1,DWORD p2,DWORD p3)
{Fail("TAPI initialization unexpectedly dispatched a real callback");}
LONG WINAPI lineInitialize(LPHLINEAPP app,HINSTANCE instance,LINECALLBACK callback,LPCSTR name,LPDWORD devices)
{
    int scenario=g_case%8;
    Event(1);Event((int)instance);Event(!strcmp(name,"TapiComm"));
    Event((BYTE *)callback==(g_side?(BYTE *)TapiLineCallback:g_retail+0x11150));
    Event(app==(g_side?&g_hLineApp:(HLINEAPP *)(g_retail+0x666cc)));
    Event(devices==(g_side?&g_dwLineDeviceCount:(DWORD *)(g_retail+0x666d0)));
    if(++g_calls>5)Fail("TAPI initialization retry did not terminate");
    if(scenario==1&&g_calls==1)return LINEERR_REINIT;
    if(scenario==2)return LINEERR_REINIT;
    if(scenario==3&&g_calls==1)return LINEERR_NODEVICE;
    if(scenario==4)return LINEERR_NODEVICE;
    if(scenario==5)return LINEERR_OPERATIONFAILED;
    if(scenario==6&&g_calls<3)return LINEERR_OPERATIONFAILED;
    *app=(HLINEAPP)0x321;*devices=scenario==7?0:3;return 0;
}
int ConfirmDialPrompt(void)
{Event(2);if(++g_prompts>5)Fail("TAPI prompt retry did not terminate");return g_case%8==4?0:!(g_case&128);}
int __fastcall HandleLineError(LONG result){Event(3);Event(result);return result&&g_case%8==5?0:1;}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{Event(4);Event(caption!=0);Event(!strcmp(format,"locale-457"));}
static HMODULE WINAPI Module(LPCSTR name){Event(5);Event(name!=0);return (HMODULE)0x654;}
static DWORD WINAPI Tick(void){Event(6);return (g_case&64?0xfffff400:500)+g_ticks++*997;}
static BOOL WINAPI Peek(LPMSG msg,HWND window,UINT low,UINT high,UINT flags)
{
    Event(7);Event((int)window);Event(low);Event(high);Event(flags);
    memset(msg,0,sizeof(*msg));msg->message=WM_USER+g_peeks++;
    return g_peeks%3!=0;
}
static BOOL WINAPI Translate(const MSG *msg){Event(8);Event(msg->message);return TRUE;}
static LONG WINAPI Dispatch(const MSG *msg){Event(9);Event(msg->message);return 0;}
static void Run(void)
{
    struct Result *r=&g_result[g_side];
    g_count=g_calls=g_ticks=g_peeks=g_prompts=0;memset(g_events,0,sizeof(g_events));memset(r,0,sizeof(*r));
    ACTIVE(HLINEAPP,g_hLineApp,0x004666cc)=g_case&8?(HLINEAPP)0x100:0;
    ACTIVE(HCALL,g_hCall,0x004666e8)=(HCALL)0x200;
    ACTIVE(HLINE,g_hLine,0x004666ec)=(HLINE)0x300;
    ACTIVE(HINSTANCE,g_hTapiInstance,0x00482018)=(HINSTANCE)0x400;
    ACTIVE(DWORD,g_dwLineDeviceCount,0x004666d0)=g_case&16?5:0;
    ACTIVE(int,g_nLineInitBusy,0x004666e0)=g_case&32?1:0;
    ACTIVE(int,g_nTelephonyActive,0x004666e4)=g_case&256?0x100:0;
    if(!g_kind){
        if(g_side)r->result=InitializeTelephony();
        else r->result=((char (__cdecl *)(void))(g_retail+0x10720))();
    }else{
        if(g_side)r->result=InitializeTapiLine(0);
        else r->result=((int (__fastcall *)(int))(g_retail+0x10780))(0);
    }
    r->count=g_count;memcpy(r->events,g_events,sizeof(g_events));
    r->busy=ACTIVE(int,g_nLineInitBusy,0x004666e0);r->active=ACTIVE(int,g_nTelephonyActive,0x004666e4);
    r->app=(DWORD)ACTIVE(HLINEAPP,g_hLineApp,0x004666cc);r->call=(DWORD)ACTIVE(HCALL,g_hCall,0x004666e8);
    r->line=(DWORD)ACTIVE(HLINE,g_hLine,0x004666ec);r->instance=(DWORD)ACTIVE(HINSTANCE,g_hTapiInstance,0x00482018);
    r->devices=ACTIVE(DWORD,g_dwLineDeviceCount,0x004666d0);
}
int main(int argc,char **argv)
{
    int i;
    if(argc!=2)Fail("Usage: TAPIINITPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(g_text[i],"locale-%d",i);g_strings[i]=g_text[i];}
    *(char ***)(g_retail+0x75378)=g_strings;
    Patch(0x00411ad0,ConfirmDialPrompt);Patch(0x00411920,HandleLineError);Patch(0x00443120,ShowErrorMessage);
    Import("lineInitialize",lineInitialize,0);Import("GetTickCount",Tick,1);
    Import("PeekMessageA",Peek,1);Import("TranslateMessage",Translate,1);Import("DispatchMessageA",Dispatch,1);
    Import("GetModuleHandleA",Module,1);
    for(g_kind=0;g_kind<2;++g_kind)for(g_case=0;g_case<4096;++g_case){
        for(g_side=0;g_side<2;++g_side)Run();
        if(memcmp(&g_result[0],&g_result[1],sizeof(g_result[0]))){
            fprintf(stderr,"TAPI init mismatch kind=%d case=%d result=%d/%d counts=%d/%d\n",g_kind,g_case,g_result[0].result,g_result[1].result,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])
                fprintf(stderr," event %d: %x/%x\n",i,g_result[0].events[i],g_result[1].events[i]);
            return 1;
        }
    }
    puts("PASS: 8192 paired TAPI initialization cases; callback registration, reentry, five-second retry, clock wrap and cancellation");
    return 0;
}
