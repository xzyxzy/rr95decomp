#include "RETAIL.H"
#include "../src/TAPIUI.H"

HWND g_hNetworkDialog,g_hActiveDialog,g_dwMainWindow=(HWND)0x1234;
DWORD g_dwLineDeviceId;
HLOCAL g_hLineDevConfig;
PhonebookRecord g_CurrentPhonebookEntry;
// The callback shares TAPISESSION.obj with the dialog helpers; the probe's helper
// interceptions are the first definitions (pinned in test_tapi.py), and it
// supplies the two dialog-state words here.
int g_nUseCanonicalNumber,g_nNetworkDialogAccepted;
char g_szPhoneAddress[1024];
// The production data owner now supplies the unchanged registry-key string.
extern char g_szRegTapi[5];
static BYTE *g_retail;
static char g_text[512][32],*g_strings[512];
char **g_pLocaleStrings=g_strings;
static int g_side,g_kind,g_case,g_count,g_events[2048];
static struct Result {int result,count,events[2048],saved,canonical,dialog,editor,config;DWORD device;char address[1024],name[64];} g_result[2];
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail+(a)-0x400000)))
static void Event(int value){if(g_count==2048)Fail("TAPI dialog trace overflow");g_events[g_count++]=value;}
static int Text(const char *p){unsigned hash=0;while(*p)hash=hash*33+(BYTE)*p++;return hash;}
static PhonebookRecord *Entry(void){return g_side?&g_CurrentPhonebookEntry:(PhonebookRecord *)(g_retail+0x82130);}
static void Patch(DWORD address,void *function)
{
    BYTE *p=g_retail+address-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *function)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll){DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)){
            *slots=(DWORD)function;HookImport(name,function);return;
        }
    }
    Fail("TAPI dialog import absent");
}
static HWND WINAPI Item(HWND h,int id){Event(1);Event((int)h);Event(id);return (HWND)(0x2000+id);}
static BOOL WINAPI Move(HWND h,int x,int y,int width,int height,BOOL repaint)
{Event(2);Event((int)h);Event(x);Event(y);Event(width);Event(height);Event(repaint);return TRUE;}
static BOOL WINAPI Show(HWND h,int show){Event(3);Event((int)h);Event(show);return TRUE;}
static BOOL WINAPI WindowText(HWND h,LPCSTR text){Event(4);Event((int)h);Event(Text(text));return TRUE;}
static HLOCAL WINAPI Free(HLOCAL value){Event(5);Event((int)value);return 0;}
static UINT WINAPI Checked(HWND h,int id){Event(6);Event((int)h);Event(id);return g_case%3;}
static BOOL WINAPI Enabled(HWND h){Event(7);Event((int)h);return g_case&4?FALSE:TRUE;}
static UINT WINAPI GetText(HWND h,int id,LPSTR text,int size)
{
    Event(8);Event((int)h);Event(id);Event(size);
    strncpy(text,id==TAPI_DEVICE_LIST?"Paired modem":"Paired contact",size-1);text[size-1]=0;return strlen(text);
}
static LRESULT WINAPI Message(HWND h,UINT message,WPARAM w,LPARAM l)
{Event(9);Event((int)h);Event(message);Event(w);Event(l);return 1;}
static LRESULT WINAPI ItemMessage(HWND h,int id,UINT message,WPARAM w,LPARAM l)
{
    Event(10);Event((int)h);Event(id);Event(message);Event(w);
    if(message==CB_GETLBTEXT){strcpy((char *)l,"Location");return 8;}
    Event(l);return message==CB_GETCURSEL?2:1;
}
static BOOL WINAPI End(HWND h,int result){Event(11);Event((int)h);Event(result);return TRUE;}
static int WINAPI Box(HWND h,LPCSTR text,LPCSTR caption,UINT flags)
{Event(12);Event((int)h);Event(Text(text));Event(Text(caption));Event(flags);return g_case&8?IDCANCEL:IDOK;}
static int WINAPI Dialog(HINSTANCE instance,LPCSTR resource,HWND parent,DLGPROC callback,LPARAM param)
{
    Event(13);Event((int)instance);Event((int)resource);Event((int)parent);Event(param);
    if((void *)callback!=(g_side?(void *)PhonebookDialogProc:(void *)(g_retail+0x13700)))Fail("TAPI dialog editor callback differs");
    if(g_case&8)return IDCANCEL;strcpy(Entry()->szName,"Edited contact");return IDOK;
}
static LONG WINAPI OpenKey(HKEY key,LPCSTR name,DWORD reserved,REGSAM access,PHKEY out)
{Event(14);Event((int)key);Event(Text(name));Event(reserved);Event(access);*out=(HKEY)0x300;return g_case&16?ERROR_ACCESS_DENIED:0;}
static LONG WINAPI SetValue(HKEY key,LPCSTR name,DWORD reserved,DWORD type,const BYTE *data,DWORD size)
{Event(15);Event((int)key);Event(Text(name));Event(reserved);Event(type);Event(size);Event(Text((char *)data));return ERROR_ACCESS_DENIED;}
static LONG WINAPI CloseKey(HKEY key){Event(16);Event((int)key);return 0;}
void __fastcall SetControlFont(HWND h){Event(17);Event((int)h);}
void __fastcall PopulateLineDeviceList(HWND h){Event(18);Event((int)h);Event((int)ACTIVE(HWND,g_hNetworkDialog,0x4666d4));}
void __fastcall LoadPhonebookRegistry(HWND h){Event(19);Event((int)h);}
void __fastcall EnumerateLocations(HWND h,const char *name,DWORD *country,char *area)
{Event(20);Event((int)h);Event(name?Text(name):0);Event((int)country);Event((int)area);}
void __fastcall EnableNetworkDialogControls(BYTE enabled){Event(21);Event(enabled);}
void __fastcall TranslatePhoneNumber(HWND h)
{
    char *address=g_side?g_szPhoneAddress:(char *)(g_retail+0x66700);
    Event(22);Event((int)h);Event(Text(address));strcpy(address,"translated");
}
int __fastcall ValidateLineDevice(HWND h)
{
    Event(23);Event((int)h);ACTIVE(DWORD,g_dwLineDeviceId,0x4666f0)=g_case%7?2:0xffffffff;return g_case%7?1:0;
}
void FreePhonebookEntries(void){Event(24);}
PhonebookNode *__fastcall FindPhonebookEntry(const char *name){Event(25);Event(Text(name));return g_case&32?(PhonebookNode *)Entry():0;}
void __fastcall UpdateRedialFields(HWND h,const PhonebookRecord *entry)
{Event(26);Event((int)h);Event(entry!=0);if(entry&&entry!=Entry())Fail("Wrong redial entry");}
LRESULT __fastcall CreatePhonebookEntry(HWND h,PhonebookRecord *entry,char persist)
{Event(27);Event((int)h);Event(persist);if(entry!=Entry())Fail("Wrong new phonebook entry");return g_case%3;}
void __fastcall SavePhonebookEntry(const char *name){Event(28);Event(Text(name));}
void __fastcall DeletePhonebookEntry(HWND h,const char *name){Event(29);Event((int)h);Event(Text(name));}
BOOL CALLBACK PhonebookDialogProc(HWND h,UINT message,WPARAM w,LPARAM l){Fail("Unintercepted phonebook modal dialog");return 0;}
void __cdecl ShowErrorMessage(const char *caption,const char *format,...){Fail("Unexpected modem panel error");}
static void Reset(void)
{
    g_count=0;memset(g_events,0,sizeof(g_events));memset(&g_CurrentPhonebookEntry,0,sizeof(g_CurrentPhonebookEntry));strcpy(g_CurrentPhonebookEntry.szName,"Original contact");
    g_hNetworkDialog=(HWND)0x1111;g_hActiveDialog=(HWND)0x2222;g_dwLineDeviceId=g_case%4;g_hLineDevConfig=g_case&1?(HLOCAL)0x3333:0;
    g_nUseCanonicalNumber=(g_case/2)%3;g_nNetworkDialogAccepted=g_case&2?1:0;memset(g_szPhoneAddress,0,sizeof(g_szPhoneAddress));strcpy(g_szPhoneAddress,"initial");
    memcpy(g_retail+0x82130,&g_CurrentPhonebookEntry,sizeof(g_CurrentPhonebookEntry));memcpy(g_retail+0x66700,g_szPhoneAddress,sizeof(g_szPhoneAddress));
    *(HWND *)(g_retail+0x666d4)=g_hNetworkDialog;*(HWND *)(g_retail+0xba17c)=g_hActiveDialog;
    *(DWORD *)(g_retail+0x666f0)=g_dwLineDeviceId;*(HLOCAL *)(g_retail+0x67304)=g_hLineDevConfig;
    *(int *)(g_retail+0x6753c)=g_nUseCanonicalNumber;*(int *)(g_retail+0x67540)=g_nNetworkDialogAccepted;
    *(char ***)(g_retail+0x75378)=g_pLocaleStrings;*(HWND *)(g_retail+0x753dc)=g_dwMainWindow;
}
static int Invoke(void)
{
    static int ids[]={IDOK,IDCANCEL,PHONEBOOK_NAME,PHONEBOOK_ADD,PHONEBOOK_EDIT,PHONEBOOK_DELETE,TAPI_CANONICAL_NUMBER,TAPI_LOCATION_LIST,TAPI_DEVICE_LIST,TAPI_REFRESH_LOCATIONS,TAPI_REFRESH_DEVICES,999,4002,4003};
    static int notifications[]={0,8,9,10};
    HWND h=(HWND)0x1234;
    UINT message=g_kind==0?WM_INITDIALOG:WM_COMMAND;
    WPARAM w=g_kind==0?0xabcdef:ids[g_case%14]|(notifications[(g_case/14)%4]<<16);
    LPARAM l=g_kind==0?TAPI_DIAL_DIALOG+g_case%3:0x4567;
    return g_side?NetworkDialogProc(h,message,w,l):((BOOL (CALLBACK *)(HWND,UINT,WPARAM,LPARAM))(g_retail+0x11c60))(h,message,w,l);
}
static void Capture(int result)
{
    struct Result *out=&g_result[g_side];memset(out,0,sizeof(*out));out->result=result;out->count=g_count;
    memcpy(out->events,g_events,sizeof(g_events));out->saved=ACTIVE(int,g_nNetworkDialogAccepted,0x467540);out->canonical=ACTIVE(int,g_nUseCanonicalNumber,0x46753c);
    out->dialog=(int)ACTIVE(HWND,g_hNetworkDialog,0x4666d4);out->editor=(int)ACTIVE(HWND,g_hActiveDialog,0x4ba17c);
    out->config=(int)ACTIVE(HLOCAL,g_hLineDevConfig,0x467304);out->device=ACTIVE(DWORD,g_dwLineDeviceId,0x4666f0);
    memcpy(out->address,g_side?g_szPhoneAddress:(char *)(g_retail+0x66700),sizeof(out->address));strcpy(out->name,Entry()->szName);
}
static void Resources(const char *original,const char *rebuilt)
{
    HMODULE images[2];HRSRC resources[2];HGLOBAL data[2];DWORD sizes[2];int i,j;
    images[0]=LoadLibraryEx(original,0,LOAD_LIBRARY_AS_DATAFILE);images[1]=LoadLibraryEx(rebuilt,0,LOAD_LIBRARY_AS_DATAFILE);
    if(!images[0]||!images[1])Fail("Cannot map TAPI dialog resources");
    for(i=TAPI_DIAL_DIALOG;i<=TAPI_ANSWER_DIALOG;++i){
        for(j=0;j<2;++j){resources[j]=FindResource(images[j],MAKEINTRESOURCE(i),RT_DIALOG);if(!resources[j])Fail("Missing TAPI dialog resource");sizes[j]=SizeofResource(images[j],resources[j]);data[j]=LoadResource(images[j],resources[j]);}
        if(sizes[0]!=sizes[1]||memcmp(LockResource(data[0]),LockResource(data[1]),sizes[0]))Fail("TAPI dialog resource differs");
        printf("RT_DIALOG %d: %lu exact bytes\n",i,sizes[0]);
    }
    FreeLibrary(images[0]);FreeLibrary(images[1]);
}
int main(int argc,char **argv)
{
    int i,tests=0;
    if(argc!=3)Fail("Usage: TAPIDIALOGPROBE original.exe rebuilt.exe");Resources(argv[1],argv[2]);g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(g_text[i],i%3?"Text-%d":"+Text-%d",i);g_strings[i]=g_text[i];}g_strings[0x132]="Delete %s?";
    Patch(0x423220,SetControlFont);Patch(0x412250,PopulateLineDeviceList);Patch(0x4134c0,LoadPhonebookRegistry);
    Patch(0x412870,EnumerateLocations);Patch(0x411bb0,EnableNetworkDialogControls);Patch(0x412b00,TranslatePhoneNumber);
    Patch(0x4124f0,ValidateLineDevice);Patch(0x413490,FreePhonebookEntries);Patch(0x413140,FindPhonebookEntry);
    Patch(0x412e00,UpdateRedialFields);Patch(0x412f00,CreatePhonebookEntry);Patch(0x413190,SavePhonebookEntry);
    Patch(0x4132f0,DeletePhonebookEntry);Patch(0x455e30,sprintf);
    Import("GetDlgItem",Item);Import("MoveWindow",Move);Import("ShowWindow",Show);Import("SetWindowTextA",WindowText);Import("LocalFree",Free);
    Import("IsDlgButtonChecked",Checked);Import("IsWindowEnabled",Enabled);Import("GetDlgItemTextA",GetText);
    Import("SendMessageA",Message);Import("SendDlgItemMessageA",ItemMessage);Import("EndDialog",End);Import("MessageBoxA",Box);Import("DialogBoxParamA",Dialog);
    Import("RegOpenKeyExA",OpenKey);Import("RegSetValueExA",SetValue);Import("RegCloseKey",CloseKey);
    for(g_kind=0;g_kind<2;++g_kind)for(g_case=0;g_case<4096;++g_case){
        for(g_side=0;g_side<2;++g_side){Reset();Capture(Invoke());}
        if(memcmp(g_result,g_result+1,sizeof(g_result[0]))){
            fprintf(stderr,"TAPI dialog kind=%d case=%d results=%d/%d events=%d/%d\n",g_kind,g_case,g_result[0].result,g_result[1].result,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])fprintf(stderr,"event %d: %d/%d\n",i,g_result[0].events[i],g_result[1].events[i]);
            Fail("TAPI dialog differs from original");
        }
        ++tests;
    }
    printf("PASS: %d paired TAPI dialog cases and exact native dial/answer resources\n",tests);return 0;
}
