#include "RETAIL.H"
#include "../src/TAPIUI.H"

HWND g_dwMainWindow=(HWND)0x1234;
HWND g_hNetworkDialog,g_hActiveDialog;
DWORD g_dwLineDeviceId;
HLOCAL g_hLineDevConfig;
PhonebookRecord g_CurrentPhonebookEntry;
char g_szPhoneAddress[1024];
// Use the unchanged key from the production data owner.
extern char g_szRegTapi[5];
void __fastcall SetControlFont(HWND h){Fail("Unexpected network dialog font");}
void __fastcall PopulateLineDeviceList(HWND h){Fail("Unexpected network dialog device list");}
void __fastcall LoadPhonebookRegistry(HWND h){Fail("Unexpected network dialog phonebook load");}
void __fastcall EnumerateLocations(HWND h,const char *name,DWORD *country,char *area){Fail("Unexpected network dialog locations");}
void __fastcall TranslatePhoneNumber(HWND h){Fail("Unexpected network dialog translation");}
int __fastcall ValidateLineDevice(HWND h){Fail("Unexpected network dialog device check");return 0;}
void FreePhonebookEntries(void){Fail("Unexpected network dialog phonebook free");}
PhonebookNode *__fastcall FindPhonebookEntry(const char *name){Fail("Unexpected network dialog phonebook search");return 0;}
void __fastcall UpdateRedialFields(HWND h,const PhonebookRecord *entry){Fail("Unexpected network dialog redial fields");}
LRESULT __fastcall CreatePhonebookEntry(HWND h,PhonebookRecord *entry,char persist){Fail("Unexpected network dialog phonebook entry");return 0;}
void __fastcall SavePhonebookEntry(const char *name){Fail("Unexpected network dialog phonebook save");}
void __fastcall DeletePhonebookEntry(HWND h,const char *name){Fail("Unexpected network dialog phonebook delete");}
BOOL CALLBACK PhonebookDialogProc(HWND h,UINT message,WPARAM w,LPARAM l){Fail("Unexpected network dialog phonebook editor");return 0;}
static char g_text[512][32],*g_strings[512];
char **g_pLocaleStrings=g_strings;
int ConfirmDialPrompt(void);
int LaunchModemControlPanel(void);
static BYTE *g_retail;
static int g_kind,g_case,g_side,g_count,g_events[64];
static struct Result {int value,count,events[64];} g_result[2];
static void Event(int value){if(g_count==64)Fail("Modem panel trace overflow");g_events[g_count++]=value;}
static void Import(const char *name,void *function)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll){DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)){
            *slots=(DWORD)function;HookImport(name,function);return;
        }
    }
    Fail("Modem panel import absent");
}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{Event(1);Event(caption!=0);Event(!strcmp(format,"locale-484"));}
static int WINAPI Box(HWND window,LPCSTR text,LPCSTR caption,UINT flags)
{
    Event(2);Event((int)window);Event(!strcmp(text,"locale-495"));Event(!strcmp(caption,"locale-371"));Event(flags);
    return g_case%9;
}
static BOOL WINAPI Create(LPCSTR app,LPSTR command,LPSECURITY_ATTRIBUTES processSecurity,LPSECURITY_ATTRIBUTES threadSecurity,
                          BOOL inherit,DWORD flags,LPVOID environment,LPCSTR directory,LPSTARTUPINFO startup,LPPROCESS_INFORMATION process)
{
    Event(3);Event(app!=0);Event(!strcmp(command,"CONTROL.EXE MODEM.CPL,,ADD"));
    Event(processSecurity!=0);Event(threadSecurity!=0);Event(inherit);Event(flags);Event(environment!=0);Event(directory!=0);
    Event(startup->cb);Event(startup->lpReserved!=0);Event(startup->wShowWindow);Event(startup->lpDesktop!=0);
    Event(startup->cbReserved2);Event(startup->lpTitle!=0);Event(startup->dwFlags);Event(startup->lpReserved2!=0);
    process->hThread=(HANDLE)0x5555;process->hProcess=(HANDLE)0x6666;
    return g_case&16?TRUE:FALSE;
}
static BOOL WINAPI Close(HANDLE handle){Event(4);Event((int)handle);return g_case&32?TRUE:FALSE;}
static DWORD WINAPI Last(void){Event(5);return 1234;}
int main(int argc,char **argv)
{
    int i;BYTE *p;
    if(argc!=2)Fail("Usage: MODEMPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(g_text[i],"locale-%d",i);g_strings[i]=g_text[i];}
    *(char ***)(g_retail+0x75378)=g_strings;*(HWND *)(g_retail+0x753dc)=g_dwMainWindow;
    p=g_retail+0x43120;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)ShowErrorMessage-(DWORD)(p+5);FlushInstructionCache(GetCurrentProcess(),p,5);
    Import("MessageBoxA",Box);Import("CreateProcessA",Create);Import("CloseHandle",Close);Import("GetLastError",Last);
    for(g_kind=0;g_kind<2;++g_kind)for(g_case=0;g_case<4096;++g_case){
        for(g_side=0;g_side<2;++g_side){
            struct Result *r=&g_result[g_side];g_count=0;memset(g_events,0,sizeof(g_events));memset(r,0,sizeof(*r));
            if(g_side)r->value=g_kind?LaunchModemControlPanel():ConfirmDialPrompt();
            else r->value=((int (__cdecl *)(void))(g_retail+(g_kind?0x11b10:0x11ad0)))();
            r->count=g_count;memcpy(r->events,g_events,sizeof(g_events));
        }
        if(memcmp(&g_result[0],&g_result[1],sizeof(g_result[0]))){
            fprintf(stderr,"Modem panel mismatch kind=%d case=%d\n",g_kind,g_case);return 1;
        }
    }
    puts("PASS: 8192 paired modem prompt/panel cases; CreateProcess intercepted, no system configuration launched");
    return 0;
}
