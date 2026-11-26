#include "RETAIL.H"
#include "../src/TAPIDIAL.H"

HLINEAPP g_hLineApp;
HLINE g_hLine;
HCALL g_hCall;
HWND g_dwMainWindow=(HWND)0x1234;
HLOCAL g_hLineDevConfig;
DWORD g_dwModemMode,g_dwLineDeviceId,g_dwLineApiVersion,g_dwLineDevConfigSize;
int g_nTelephonyActive;
BYTE g_dwSessionCounter;
char g_szDialableNumber[1024],g_szDisplayableNumber[1024],g_szDataModemClass[]="comm/datamodem";
static char g_text[512][32],*g_strings[512];
char **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static DWORD g_caps[160],g_address[64];
static int g_side,g_kind,g_case,g_scenario,g_count,g_opens,g_statusCalls,g_events[512];
static struct Result {int result,count,events[512],active;DWORD mode,version,line;BYTE session;} g_result[2];
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static void Event(int value){if(g_count==512)Fail("TAPI session trace overflow");g_events[g_count++]=value;}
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
    Fail("TAPI session import absent");
}
char InitializeTelephony(void)
{Event(1);if(g_scenario==1)return 0;ACTIVE(int,g_nTelephonyActive,0x004666e4)=1;return 1;}
BOOL CALLBACK NetworkDialogProc(HWND window,UINT msg,WPARAM w,LPARAM l)
{Fail("Session test unexpectedly entered a native dialog");return FALSE;}
static int WINAPI Dialog(HINSTANCE instance,LPCSTR resource,HWND parent,DLGPROC proc,LPARAM data)
{
    Event(2);Event((int)instance);Event((int)resource);Event((int)parent);
    Event((BYTE *)proc==(g_side?(BYTE *)NetworkDialogProc:g_retail+0x11c60));Event(data);
    return g_scenario==2?0:g_scenario==3?-1:1;
}
int TeardownTelephonyLine(void)
{Event(3);if(g_case&64)ACTIVE(int,g_nTelephonyActive,0x004666e4)=0;return 1;}
DWORD __fastcall NegotiateApiVersion(DWORD device){Event(4);Event(device);return g_scenario==4?0:0x10004;}
LPLINEDEVCAPS __fastcall GetLineDeviceCaps(LPLINEDEVCAPS old,DWORD device,DWORD version)
{
    LPLINEDEVCAPS caps=(LPLINEDEVCAPS)g_caps;
    Event(5);Event(old!=0);Event(device);Event(version);
    memset(g_caps,0,sizeof(g_caps));
    caps->dwBearerModes=g_case&32?0:LINEBEARERMODE_VOICE;
    caps->dwMediaModes=g_scenario==6?0:LINEMEDIAMODE_DATAMODEM;
    caps->dwLineFeatures=g_scenario==7?0:LINEFEATURE_MAKECALL;
    caps->dwLineNameOffset=512;sprintf((char *)caps+512,"COM%d",g_case%13);
    return g_scenario==5?0:caps;
}
void ClearGlobalNetworkState(void){Event(6);ACTIVE(DWORD,g_dwModemMode,0x004666c8)=0;}
void HandleNetworkDialogInit(void){Event(7);ACTIVE(DWORD,g_dwModemMode,0x004666c8)=1;}
int __fastcall CreateDirectConnection(short port){Event(8);Event(port);return g_scenario==16?0:1;}
void __fastcall EndMessageDialog(int result){Event(9);Event(result);}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{Event(10);Event(caption?Text(caption):0);Event(Text(format));}
LONG WINAPI lineOpen(HLINEAPP app,DWORD device,LPHLINE line,DWORD version,DWORD extension,DWORD callback,DWORD privilege,DWORD media,LPLINECALLPARAMS const params)
{
    Event(11);Event((int)app);Event(device);Event(version);Event(extension);Event(callback);Event(privilege);Event(media);Event(params!=0);
    if(++g_opens>5)Fail("Session lineOpen loop did not terminate");*line=(HLINE)0x4321;
    if(g_scenario==8)return LINEERR_ALLOCATED;
    if(g_scenario==9||(g_scenario==10&&g_opens<3))return LINEERR_OPERATIONFAILED;
    return 0;
}
int __fastcall HandleLineError(LONG result){Event(12);Event(result);return result&&(g_scenario==9||g_scenario==12)?0:1;}
LONG WINAPI lineSetStatusMessages(HLINE line,DWORD states,DWORD addresses)
{
    Event(13);Event((int)line);Event(states);Event(addresses);
    if(++g_statusCalls>5)Fail("Session status registration loop did not terminate");
    return g_scenario==12||(g_scenario==11&&g_statusCalls<3)?LINEERR_OPERATIONFAILED:0;
}
LPLINEADDRESSSTATUS __fastcall GetLineAddressStatus(LPLINEADDRESSSTATUS old,HLINE line,DWORD address)
{
    LPLINEADDRESSSTATUS status=(LPLINEADDRESSSTATUS)g_address;
    Event(14);Event(old!=0);Event((int)line);Event(address);memset(g_address,0,sizeof(g_address));
    status->dwAddressFeatures=g_scenario==14?0:LINEADDRFEATURE_MAKECALL;return g_scenario==13?0:status;
}
LONG WINAPI lineSetDevConfig(DWORD device,LPVOID const config,DWORD size,LPCSTR cls)
{Event(15);Event(device);Event((int)config);Event(size);Event(Text(cls));return LINEERR_OPERATIONFAILED;}
int __fastcall DialPhoneNumber(LPLINEDEVCAPS caps,char *dial,const char *display)
{Event(16);Event(caps==(LPLINEDEVCAPS)g_caps);Event(Text(dial));Event(Text(display));return g_scenario==15?0:1;}
static HLOCAL WINAPI Free(HLOCAL memory)
{Event(17);if(memory==g_caps)Event(1);else if(memory==g_address)Event(2);else Fail("Unexpected session free");return 0;}
static void Run(void)
{
    struct Result *r=&g_result[g_side];g_scenario=g_case%17;g_count=g_opens=g_statusCalls=0;
    memset(r,0,sizeof(*r));memset(g_events,0,sizeof(g_events));
    ACTIVE(HLINEAPP,g_hLineApp,0x004666cc)=(HLINEAPP)0x100;ACTIVE(HLINE,g_hLine,0x004666ec)=(HLINE)0x200;
    ACTIVE(HLOCAL,g_hLineDevConfig,0x00467304)=g_case&128?(HLOCAL)0x300:0;
    ACTIVE(DWORD,g_dwLineDevConfigSize,0x00482300)=12;
    ACTIVE(DWORD,g_dwModemMode,0x004666c8)=g_scenario==5?1:(g_case>>8)%3;
    ACTIVE(DWORD,g_dwLineDeviceId,0x004666f0)=3;ACTIVE(DWORD,g_dwLineApiVersion,0x004666f4)=0;
    ACTIVE(int,g_nTelephonyActive,0x004666e4)=0;ACTIVE(BYTE,g_dwSessionCounter,0x00475428)=0;
    strcpy(g_side?g_szDialableNumber:(char *)g_retail+0x66f00,"5551212");
    strcpy(g_side?g_szDisplayableNumber:(char *)g_retail+0x66b00,"Display");
    if(!g_kind){
        if(g_side)r->result=InitiateNetworkConnection();
        else r->result=((DWORD (__cdecl *)(void))(g_retail+0x10420))();
    }else{
        if(g_side)r->result=ShowNetworkSetupDialog();
        else r->result=((int (__cdecl *)(void))(g_retail+0x10a40))();
    }
    r->count=g_count;memcpy(r->events,g_events,sizeof(g_events));r->active=ACTIVE(int,g_nTelephonyActive,0x004666e4);
    r->mode=ACTIVE(DWORD,g_dwModemMode,0x004666c8);r->version=ACTIVE(DWORD,g_dwLineApiVersion,0x004666f4);
    r->line=(DWORD)ACTIVE(HLINE,g_hLine,0x004666ec);r->session=ACTIVE(BYTE,g_dwSessionCounter,0x00475428);
}
int main(int argc,char **argv)
{
    int i;if(argc!=2)Fail("Usage: TAPISESSIONPROBE retail.exe");g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(g_text[i],"locale-%d",i);g_strings[i]=g_text[i];}
    *(char ***)(g_retail+0x75378)=g_strings;*(HWND *)(g_retail+0x753dc)=g_dwMainWindow;
    Patch(0x00410720,InitializeTelephony);Patch(0x004102b0,TeardownTelephonyLine);Patch(0x004116f0,NegotiateApiVersion);
    Patch(0x00411750,GetLineDeviceCaps);Patch(0x004117d0,GetLineAddressStatus);
    Patch(0x004108e0,ClearGlobalNetworkState);Patch(0x00410a10,HandleNetworkDialogInit);
    Patch(0x00433aa0,CreateDirectConnection);Patch(0x004435f0,EndMessageDialog);Patch(0x00443120,ShowErrorMessage);
    Patch(0x00411920,HandleLineError);Patch(0x00410ba0,DialPhoneNumber);
    Import("DialogBoxParamA",Dialog,1);Import("LocalFree",Free,1);Import("lineOpen",lineOpen,0);
    Import("lineSetStatusMessages",lineSetStatusMessages,0);Import("lineSetDevConfig",lineSetDevConfig,0);
    for(g_kind=0;g_kind<2;++g_kind)for(g_case=0;g_case<8192;++g_case){
        for(g_side=0;g_side<2;++g_side)Run();
        if(memcmp(&g_result[0],&g_result[1],sizeof(g_result[0]))){
            fprintf(stderr,"Session mismatch kind=%d case=%d scenario=%d result=%d/%d counts=%d/%d\n",g_kind,g_case,g_scenario,g_result[0].result,g_result[1].result,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])fprintf(stderr," event %d: %x/%x\n",i,g_result[0].events[i],g_result[1].events[i]);
            return 1;
        }
    }
    puts("PASS: 16384 paired dial/answer setup cases; native dialog, direct/modem branches, retries and all line operations intercepted");return 0;
}
