#include "RETAIL.H"
#include "../src/TAPIUI.H"

HLINEAPP g_hLineApp;
DWORD g_dwModemMode,g_dwLineDeviceId;
HWND g_hNetworkDialog,g_dwMainWindow;
BYTE g_abLineDeviceRetired[256];
PhonebookNode *g_pPhonebookHead;
char g_szPhoneAddress[1024],g_szEmpty[1];
static char g_text[512][32],*g_strings[512];
char **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static DWORD g_capsMemory[256],g_statusMemory[64],g_idMemory[6];
static int g_side,g_kind,g_case,g_count,g_calls,g_opens,g_ids,g_events[2048];
static struct Result { int result,count,events[2048],mode;DWORD device;char name[64]; } g_result[2];
static void Event(int value){if(g_count==2048)Fail("TAPI device trace overflow");g_events[g_count++]=value;}
static int Text(const char *p){unsigned hash=0;while(*p)hash=hash*33+(BYTE)*p++;return hash;}
static void Patch(DWORD address,void *function)
{
    BYTE *p=g_retail+address-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *function,int self)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll){DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)){
            *slots=(DWORD)function;if(self)HookImport(name,function);return;
        }
    }
    Fail("TAPI device import absent");
}
DWORD __fastcall NegotiateApiVersion(DWORD device){Event(1);Event(device);return g_case%16==1?0:0x10004;}
LPLINEDEVCAPS __fastcall GetLineDeviceCaps(LPLINEDEVCAPS old,DWORD device,DWORD version)
{
    LPLINEDEVCAPS caps=(LPLINEDEVCAPS)g_capsMemory;
    int scenario=g_case%16;
    Event(2);Event(old!=0);Event(device);Event(version);
    if(scenario==2)return 0;
    memset(g_capsMemory,0,sizeof(g_capsMemory));caps->dwTotalSize=sizeof(g_capsMemory);
    caps->dwBearerModes=scenario==3||scenario==15?0:LINEBEARERMODE_VOICE;
    caps->dwMediaModes=scenario==5?0:LINEMEDIAMODE_DATAMODEM;
    caps->dwLineFeatures=scenario==6?0:LINEFEATURE_MAKECALL;
    caps->dwLineNameOffset=512;caps->dwStringFormat=STRINGFORMAT_ASCII;
    strcpy((char *)caps+512,scenario==3?"LPT1":"COM1");caps->dwLineNameSize=5;
    if(g_kind==0){
        switch((g_case/16+device)%5){
        case 0:caps->dwLineNameSize=0;break;
        case 1:caps->dwStringFormat=0;break;
        case 2:((char *)caps)[512]=0;break;
        case 3:((char *)caps)[516]='X';break;
        }
    }
    return caps;
}
LPLINEADDRESSSTATUS __fastcall GetLineAddressStatus(LPLINEADDRESSSTATUS old,HLINE line,DWORD address)
{
    LPLINEADDRESSSTATUS status=(LPLINEADDRESSSTATUS)g_statusMemory;
    Event(3);Event(old!=0);Event((int)line);Event(address);
    if(g_case%16==9)return 0;
    memset(g_statusMemory,0,sizeof(g_statusMemory));status->dwTotalSize=sizeof(g_statusMemory);
    status->dwAddressFeatures=g_case%16==10?0:LINEADDRFEATURE_MAKECALL;return status;
}
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *old,DWORD size,const char *context)
{
    Event(4);Event(old!=0);Event(size);Event(Text(context));
    if(g_case%16==11)return 0;
    memset(g_idMemory,0,sizeof(g_idMemory));g_idMemory[0]=sizeof(g_idMemory);return g_idMemory;
}
int __fastcall HandleLineError(LONG result)
{
    Event(5);Event(result);
    if(g_kind==1&&result&&(g_case&32)){
        g_hLineApp=(HLINEAPP)((DWORD)g_hLineApp+0x100);
        *(HLINEAPP *)(g_retail+0x666cc)=g_hLineApp;
    }
    return result&&(g_case%16==8||g_case%16==12)?0:1;
}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{Event(6);Event(caption?Text(caption):0);Event(Text(format));}
LONG WINAPI lineNegotiateAPIVersion(HLINEAPP app,DWORD device,DWORD low,DWORD high,LPDWORD version,LPLINEEXTENSIONID extension)
{
    Event(7);Event((int)app);Event(device);Event(low);Event(high);
    if(app!=g_hLineApp)Fail("TAPI enumeration retry used a stale application handle");
    if(++g_calls>16)Fail("TAPI version enumeration retry loop");*version=0x10003;memset(extension,0,sizeof(*extension));
    if(g_case%16==1)return LINEERR_INCOMPATIBLEAPIVERSION;
    if(g_case%16==14&&g_calls<3)return LINEERR_OPERATIONFAILED;
    return 0;
}
LONG WINAPI lineGetIcon(DWORD device,LPCSTR cls,LPHICON icon)
{Event(8);Event(device);Event(Text(cls));*icon=(HICON)0x4567;return g_case&128?LINEERR_OPERATIONFAILED:0;}
LONG WINAPI lineOpen(HLINEAPP app,DWORD device,LPHLINE line,DWORD version,DWORD extension,DWORD callback,DWORD privilege,DWORD media,LPLINECALLPARAMS const params)
{
    Event(9);Event((int)app);Event(device);Event(version);Event(extension);Event(callback);Event(privilege);Event(media);Event((int)params);
    if(++g_opens>5)Fail("TAPI line open retry loop");*line=(HLINE)(0x500+device);
    if(g_case%16==7)return LINEERR_ALLOCATED;
    if(g_case%16==8||(g_case%16==14&&g_opens<3))return LINEERR_OPERATIONFAILED;
    return 0;
}
LONG WINAPI lineGetID(HLINE line,DWORD address,HCALL call,DWORD select,LPVARSTRING id,LPCSTR cls)
{
    Event(10);Event((int)line);Event(address);Event((int)call);Event(select);Event(id->dwTotalSize);Event(Text(cls));
    if(++g_ids>5)Fail("TAPI line id retry loop");
    return g_case%16==12||(g_case%16==13&&g_ids<3)?LINEERR_OPERATIONFAILED:0;
}
LONG WINAPI lineClose(HLINE line){Event(11);Event((int)line);return LINEERR_OPERATIONFAILED;}
static HLOCAL WINAPI Free(HLOCAL value)
{
    Event(12);
    if(value==g_capsMemory)Event(1);else if(value==g_statusMemory)Event(2);else if(value==g_idMemory)Event(3);else Fail("TAPI device freed an unknown buffer");
    return 0;
}
static HWND WINAPI Item(HWND h,int id){Event(13);Event((int)h);Event(id);return (HWND)(0x2000+id);}
static BOOL WINAPI Enable(HWND h,BOOL enable){Event(14);Event((int)h);Event(enable);return TRUE;}
static UINT WINAPI Checked(HWND h,int id){Event(15);Event((int)h);Event(id);return (g_case/16)%3;}
static LRESULT WINAPI ItemMessage(HWND h,int id,UINT message,WPARAM w,LPARAM l)
{
    Event(16);Event((int)h);Event(id);Event(message);Event(w);
    if(message==CB_ADDSTRING)Event(Text((char *)l));else Event(l);
    if(message==CB_GETCOUNT)return g_case&16?3:0;
    if(message==CB_GETCURSEL)return g_kind==2?g_case%4:2;
    return 1;
}
static BOOL WINAPI SetText(HWND h,int id,LPCSTR text){Event(17);Event((int)h);Event(id);Event(Text(text));return TRUE;}
static LONG WINAPI OpenKey(HKEY key,LPCSTR name,DWORD reserved,REGSAM access,PHKEY out)
{Event(18);Event((int)key);Event(Text(name));Event(reserved);Event(access);*out=(HKEY)0x300;return g_case&32?ERROR_ACCESS_DENIED:0;}
static LONG WINAPI Query(HKEY key,LPCSTR name,LPDWORD reserved,LPDWORD type,LPBYTE data,LPDWORD size)
{
    Event(19);Event((int)key);Event(Text(name));Event((int)reserved);Event((int)type);Event(*size);
    strcpy((char *)data,g_case&64?"Line Unnamed":"COM1");*size=strlen((char *)data)+1;return 0;
}
static LONG WINAPI CloseKey(HKEY key){Event(20);Event((int)key);return 0;}
static void Reset(void)
{
    g_count=g_calls=g_opens=g_ids=0;memset(g_events,0,sizeof(g_events));memset(g_capsMemory,0,sizeof(g_capsMemory));
    g_dwModemMode=g_case&1;g_dwLineDeviceId=123;g_dwLineDeviceCount=(g_case/16)%4;g_hNetworkDialog=(HWND)0x1234;g_hLineApp=(HLINEAPP)0x3456;
    g_pPhonebookHead=g_case&32?(PhonebookNode *)0x9876:0;memset(g_abLineDeviceRetired,g_case%16==4?1:0,sizeof(g_abLineDeviceRetired));
    memset(g_szPhoneAddress,0,sizeof(g_szPhoneAddress));if(g_case&64)strcpy(g_szPhoneAddress,"+1 5550100");
    *(DWORD *)(g_retail+0x666c8)=g_dwModemMode;*(DWORD *)(g_retail+0x666f0)=g_dwLineDeviceId;
    *(DWORD *)(g_retail+0x666d0)=g_dwLineDeviceCount;*(HWND *)(g_retail+0x666d4)=g_hNetworkDialog;
    *(HLINEAPP *)(g_retail+0x666cc)=g_hLineApp;*(PhonebookNode **)(g_retail+0x82120)=g_pPhonebookHead;
    memcpy(g_retail+0x82020,g_abLineDeviceRetired,sizeof(g_abLineDeviceRetired));memcpy(g_retail+0x66700,g_szPhoneAddress,sizeof(g_szPhoneAddress));
    *(char ***)(g_retail+0x75378)=g_pLocaleStrings;
}
static int Invoke(void)
{
    static DWORD addresses[]={0x412250,0x412490,0x4124f0,0x412680,0x4108e0,0x410900,0x410a10,0x411bb0};
    void *f=g_retail+addresses[g_kind]-0x400000;
    HWND h=(HWND)0x1234;
    switch(g_kind){
    case 0:if(g_side)PopulateLineDeviceList(h);else ((void (__fastcall *)(HWND))f)(h);break;
    case 1:return g_side?NegotiateLineVersion(g_case%4):((DWORD (__fastcall *)(DWORD))f)(g_case%4);
    case 2:return g_side?ValidateLineDevice(h):((int (__fastcall *)(HWND))f)(h);
    case 3:return g_side?CheckLineDeviceStatus(g_case%4):((int (__fastcall *)(DWORD))f)(g_case%4);
    case 4:if(g_side)ClearGlobalNetworkState();else ((void (*)(void))f)();break;
    case 5:if(g_side)SetNetworkDialogState((BYTE)g_case);else ((void (__fastcall *)(BYTE))f)((BYTE)g_case);break;
    case 6:if(g_side)HandleNetworkDialogInit();else ((void (*)(void))f)();break;
    case 7:if(g_side)EnableNetworkDialogControls((BYTE)g_case);else ((void (__fastcall *)(BYTE))f)((BYTE)g_case);break;
    }
    return 0;
}
static void Capture(int result)
{
    struct Result *out=&g_result[g_side];memset(out,0,sizeof(*out));out->result=result;out->count=g_count;
    memcpy(out->events,g_events,sizeof(g_events));out->mode=g_side?g_dwModemMode:*(DWORD *)(g_retail+0x666c8);
    out->device=g_side?g_dwLineDeviceId:*(DWORD *)(g_retail+0x666f0);strcpy(out->name,(char *)g_capsMemory+512);
}
int main(int argc,char **argv)
{
    int i,tests=0;
    if(argc!=2)Fail("Usage: TAPIDEVICEPROBE original.exe");g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(g_text[i],"Text-%d",i);g_strings[i]=g_text[i];}
    Patch(0x4116f0,NegotiateApiVersion);Patch(0x411750,GetLineDeviceCaps);Patch(0x4117d0,GetLineAddressStatus);
    Patch(0x411670,AllocOrClearLocalBuffer);Patch(0x411920,HandleLineError);Patch(0x443120,ShowErrorMessage);Patch(0x4573c0,_strnicmp);
    Import("lineNegotiateAPIVersion",lineNegotiateAPIVersion,0);Import("lineGetIcon",lineGetIcon,0);
    Import("lineOpen",lineOpen,0);Import("lineGetID",lineGetID,0);Import("lineClose",lineClose,0);
    Import("LocalFree",Free,1);Import("GetDlgItem",Item,1);Import("EnableWindow",Enable,1);Import("IsDlgButtonChecked",Checked,1);
    Import("SendDlgItemMessageA",ItemMessage,1);Import("SetDlgItemTextA",SetText,1);
    Import("RegOpenKeyExA",OpenKey,1);Import("RegQueryValueExA",Query,1);Import("RegCloseKey",CloseKey,1);
    for(g_kind=0;g_kind<8;++g_kind)for(g_case=0;g_case<2048;++g_case){
        for(g_side=0;g_side<2;++g_side){Reset();Capture(Invoke());}
        if(memcmp(g_result,g_result+1,sizeof(g_result[0]))){
            fprintf(stderr,"TAPI device kind=%d case=%d results=%d/%d events=%d/%d\n",g_kind,g_case,g_result[0].result,g_result[1].result,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])fprintf(stderr,"event %d: %d/%d\n",i,g_result[0].events[i],g_result[1].events[i]);
            Fail("TAPI device differs from original");
        }
        ++tests;
    }
    printf("PASS: %d paired TAPI device cases; registry, capability failures, direct/modem controls and line lifetime\n",tests);
    return 0;
}
