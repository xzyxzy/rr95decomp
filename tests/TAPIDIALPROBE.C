#include "RETAIL.H"
#include "../src/TAPIDIAL.H"

HLINEAPP g_hLineApp;
HCALL g_hCall;
HLINE g_hLine;
DWORD g_dwLineDeviceId, g_dwLineApiVersion;
char g_szEmpty[1];
static char g_text[512][32],*g_strings[512];
char **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static DWORD g_address[64],g_params[128],g_status[64];
static char g_dial[256],g_buffer[256],g_display[128];
static LINEDEVCAPS g_caps;
static int g_side,g_kind,g_case,g_scenario,g_count,g_calls,g_statusCalls,g_waits;
static int g_events[1024];
static struct Result {int result,count,events[1024];DWORD call;BYTE params[512];char dial[256],buffer[256];} g_result[2];
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static void Event(int value){if(g_count==1024)Fail("Dial trace overflow");g_events[g_count++]=value;}
static int Text(const char *text){unsigned hash=0;while(*text)hash=hash*33+(BYTE)*text++;return hash;}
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
    Fail("Dial import absent");
}
LPLINEADDRESSCAPS __fastcall GetLineAddressCaps(LPLINEADDRESSCAPS old,DWORD device,DWORD address,DWORD version,DWORD extension)
{
    LPLINEADDRESSCAPS p=(LPLINEADDRESSCAPS)g_address;
    Event(1);Event(old!=0);Event(device);Event(address);Event(version);Event(extension);
    memset(g_address,0,sizeof(g_address));p->dwAddrCapFlags=g_case&16?LINEADDRCAPFLAGS_PARTIALDIAL:0;
    return g_scenario==1?0:p;
}
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *old,DWORD size,const char *context)
{
    Event(2);Event(old!=0);Event(size);Event(Text(context));
    if(size>sizeof(g_params))Fail("Call params exceed probe storage");
    if(g_scenario==2)return 0;
    memset(g_params,0,size);g_params[0]=size;return g_params;
}
LPLINECALLSTATUS __fastcall GetCallStatus(LPLINECALLSTATUS old,HCALL call)
{
    LPLINECALLSTATUS p=(LPLINECALLSTATUS)g_status;
    Event(3);Event(old!=0);Event((int)call);
    if(++g_statusCalls>32)Fail("Dial status loop did not terminate");
    memset(g_status,0,sizeof(g_status));
    p->dwCallFeatures=(g_scenario==11||g_scenario==12)&&g_statusCalls<3?0:LINECALLFEATURE_DIAL;
    return g_scenario==10?0:p;
}
int __fastcall RunMessageLoop(int state){Event(4);Event(state);return g_scenario==12?1:0;}
int __fastcall WaitForLineCallback(int request)
{
    static const LONG dialErrors[]={LINEERR_DIALBILLING,LINEERR_DIALDIALTONE,LINEERR_DIALPROMPT,LINEERR_DIALQUIET};
    Event(5);Event(request);++g_waits;
    if(g_scenario>=4&&g_scenario<=7&&g_waits==1)return dialErrors[g_scenario-4];
    if(g_scenario==8)return 1;
    if(g_scenario==9)return LINEERR_OPERATIONFAILED;
    if(g_scenario==13&&g_waits<3)return LINEERR_OPERATIONFAILED;
    return 0;
}
int __fastcall HandleLineError(LONG result){Event(6);Event(result);return g_scenario==9?0:1;}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{Event(7);Event(caption?Text(caption):0);Event(Text(format));}
int ShowOutOfMemoryError(void){Event(8);return 0;}
static HLOCAL WINAPI Allocate(UINT flags,UINT size)
{
    Event(9);Event(flags);Event(size);if(size>sizeof(g_buffer))Fail("Dial string allocation too large");
    if(g_scenario==3)return 0;memset(g_buffer,0,size);return g_buffer;
}
static HLOCAL WINAPI Free(HLOCAL memory)
{
    Event(10);
    if(memory==g_address)Event(1);else if(memory==g_params)Event(2);else if(memory==g_status)Event(3);else if(memory==g_buffer)Event(4);else Fail("Unexpected dial free");
    return 0;
}
static DWORD WINAPI Last(void){Event(11);return 0x1234;}
LONG WINAPI lineMakeCall(HLINE line,LPHCALL call,LPCSTR destination,DWORD country,LPLINECALLPARAMS const params)
{
    Event(12);Event((int)line);Event(Text(destination));Event(country);Event(params==(LPLINECALLPARAMS)g_params);
    if(++g_calls>32)Fail("Dial API loop did not terminate");*call=(HCALL)0x4321;return 100+g_calls;
}
LONG WINAPI lineDial(HCALL call,LPCSTR destination,DWORD country)
{
    Event(13);Event((int)call);Event(Text(destination));Event(country);
    if(++g_calls>32)Fail("Dial API loop did not terminate");return 100+g_calls;
}
static void Run(void)
{
    static const char *numbers[]={"","5551212","12$34","12W34","12w34","12@34","12?34","$Ww@?","?123?456","123W456$789","$","?","000w123@456?789"};
    struct Result *r=&g_result[g_side];
    g_scenario=g_case%16;g_count=g_calls=g_statusCalls=g_waits=0;
    memset(g_events,0,sizeof(g_events));memset(r,0,sizeof(*r));
    memset(g_params,0xa5,sizeof(g_params));memset(g_buffer,0x5a,sizeof(g_buffer));memset(g_dial,0x6b,sizeof(g_dial));
    strcpy(g_dial,numbers[(g_case/32)%13]);sprintf(g_display,"Display-%d",g_case);
    memset(&g_caps,0,sizeof(g_caps));g_caps.dwDevCapFlags=(g_case/416)%8*0x40;
    ACTIVE(HLINE,g_hLine,0x004666ec)=(HLINE)0x100;
    ACTIVE(HCALL,g_hCall,0x004666e8)=(HCALL)0x200;
    ACTIVE(DWORD,g_dwLineDeviceId,0x004666f0)=3;
    ACTIVE(DWORD,g_dwLineApiVersion,0x004666f4)=0x10004;
    if(!g_kind){
        LPLINECALLPARAMS old=g_case&32?(LPLINECALLPARAMS)g_params:0;
        const char *text=g_case&64?g_display:0;
        if(g_side)r->result=InitializeCallParams(old,text)!=0;
        else r->result=((LPLINECALLPARAMS (__fastcall *)(LPLINECALLPARAMS,const char *))(g_retail+0x10f00))(old,text)!=0;
    }else{
        if(g_side)r->result=DialPhoneNumber(&g_caps,g_dial,g_display);
        else r->result=((int (__fastcall *)(LPLINEDEVCAPS,char *,const char *))(g_retail+0x10ba0))(&g_caps,g_dial,g_display);
    }
    r->count=g_count;memcpy(r->events,g_events,sizeof(g_events));
    r->call=(DWORD)ACTIVE(HCALL,g_hCall,0x004666e8);
    memcpy(r->params,g_params,sizeof(g_params));memcpy(r->dial,g_dial,sizeof(g_dial));memcpy(r->buffer,g_buffer,sizeof(g_buffer));
}
int main(int argc,char **argv)
{
    int i;
    if(argc!=2)Fail("Usage: TAPIDIALPROBE retail.exe");g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(g_text[i],"locale-%d",i);g_strings[i]=g_text[i];}*(char ***)(g_retail+0x75378)=g_strings;
    Patch(0x004118a0,GetLineAddressCaps);Patch(0x00411670,AllocOrClearLocalBuffer);Patch(0x00411840,GetCallStatus);
    Patch(0x00411070,RunMessageLoop);Patch(0x00410fa0,WaitForLineCallback);Patch(0x00411920,HandleLineError);
    Patch(0x00443120,ShowErrorMessage);Patch(0x00411a60,ShowOutOfMemoryError);Patch(0x00457380,strcspn);
    Import("LocalAlloc",Allocate,1);Import("LocalFree",Free,1);Import("GetLastError",Last,1);
    Import("lineMakeCall",lineMakeCall,0);Import("lineDial",lineDial,0);
    for(i=0;i<5;++i){
        DWORD *row=(DWORD *)(g_retail+0x67308+i*16);
        if(row[0]!=(DWORD)g_aDialTokens[i].nError||row[1]!=g_aDialTokens[i].dwCapability||
           strcmp((char *)row[2],g_aDialTokens[i].pszToken)||row[3]!=(DWORD)g_aDialTokens[i].nPrompt)Fail("Dial token image mismatch");
    }
    for(g_kind=0;g_kind<2;++g_kind)for(g_case=0;g_case<16384;++g_case){
        for(g_side=0;g_side<2;++g_side)Run();
        if(memcmp(&g_result[0],&g_result[1],sizeof(g_result[0]))){
            fprintf(stderr,"Dial mismatch kind=%d case=%d scenario=%d result=%d/%d counts=%d/%d\n",g_kind,g_case,g_scenario,g_result[0].result,g_result[1].result,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])fprintf(stderr," event %d: %x/%x\n",i,g_result[0].events[i],g_result[1].events[i]);
            return 1;
        }
    }
    puts("PASS: 32768 paired call-parameter/dial cases and five exact token records; dialing intercepted");return 0;
}
