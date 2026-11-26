#include "RETAIL.H"
#include "../src/PHONEFMT.H"

char g_szEmpty[1];
HWND g_dwMainWindow=(HWND)0x1234, g_hActiveDialog;
static char g_text[512][32], *g_strings[512];
char **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static int g_side,g_kind,g_case,g_count,g_allocs,g_frees,g_testing,g_events[4096];
static DWORD g_heap[16][128];
static PhonebookNode g_nodes[3];
static PhonebookRecord g_input;
static char g_name[64];
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail+(a)-0x400000)))

static void Event(int value) { if(g_count==4096)Fail("Phonebook trace overflow");g_events[g_count++]=value; }
static int Text(const char *text) { unsigned hash=0;while(*text)hash=hash*33+(BYTE)*text++;return hash; }
static void Patch(DWORD address,void *function)
{
    BYTE *p=g_retail+address-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *function)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll) {
        DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)) {
            *slots=(DWORD)function;HookImport(name,function);return;
        }
    }
    Fail("Phonebook import absent");
}
void *malloc(size_t size)
{
    if(!g_testing)return HeapAlloc(GetProcessHeap(),0,size);
    Event(1);Event(size);
    if(g_case%11==0)return 0;
    if(g_allocs==16||size>sizeof(g_heap[0]))Fail("Phonebook allocation differs");
    return g_heap[g_allocs++];
}
void free(void *data)
{
    if(!g_testing){if(data)HeapFree(GetProcessHeap(),0,data);return;}
    Event(2);Event((int)data);++g_frees;
}
static HWND WINAPI Item(HWND hWnd,int id) { Event(3);Event((int)hWnd);Event(id);return (HWND)(0x2000+id); }
static BOOL WINAPI Enable(HWND hWnd,BOOL enabled) { Event(4);Event((int)hWnd);Event(enabled);return TRUE; }
static LRESULT WINAPI Message(HWND hWnd,UINT message,WPARAM w,LPARAM l)
{
    Event(5);Event((int)hWnd);Event(message);Event(w);
    if(message==CB_ADDSTRING){Event(Text((char *)l));return g_case%3;}
    if(message==CB_FINDSTRING){Event(Text((char *)l));return g_case%5==0?-1:g_case%3;}
    Event(l);
    if(message==CB_DELETESTRING)return (g_case/3)%4;
    return 1;
}
static LRESULT WINAPI ItemMessage(HWND hWnd,int id,UINT message,WPARAM w,LPARAM l)
{ Event(6);Event((int)hWnd);Event(id);return Message((HWND)(0x2000+id),message,w,l); }
static BOOL WINAPI SetText(HWND hWnd,int id,LPCSTR text)
{ Event(7);Event((int)hWnd);Event(id);Event(Text(text));return TRUE; }
static UINT WINAPI GetText(HWND hWnd,int id,LPSTR text,int size)
{
    const char *value;
    Event(8);Event((int)hWnd);Event(id);Event(size);
    if(id==PHONEBOOK_NAME)value=g_input.szName;
    else if(id==PHONEBOOK_COUNTRY)value=g_input.szCountry;
    else if(id==PHONEBOOK_AREA)value=g_input.szAreaCode;
    else if(id==PHONEBOOK_NUMBER)value=g_input.szNumber;
    else {Fail("Unexpected phonebook text control");return 0;}
    strncpy(text,value,size-1);text[size-1]=0;return strlen(text);
}
static BOOL WINAPI WindowText(HWND hWnd,LPCSTR text) { Event(9);Event((int)hWnd);Event(Text(text));return TRUE; }
static BOOL WINAPI Move(HWND hWnd,int x,int y,int width,int height,BOOL repaint)
{ Event(10);Event((int)hWnd);Event(x);Event(y);Event(width);Event(height);Event(repaint);return TRUE; }
static BOOL WINAPI Show(HWND hWnd,int show) { Event(11);Event((int)hWnd);Event(show);return TRUE; }
static BOOL WINAPI End(HWND hWnd,int result) { Event(12);Event((int)hWnd);Event(result);return TRUE; }
void __fastcall SetControlFont(HWND hWnd) { Event(13);Event((int)hWnd); }
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{ Event(14);Event(caption?Text(caption):0);Event(Text(format)); }
void __fastcall TranslatePhoneNumber(HWND hWnd) { Event(15);Event((int)hWnd); }
void __fastcall EnumerateLocations(HWND hWnd,const char *name,DWORD *country,char *area)
{
    Event(16);Event((int)hWnd);Event(name!=0);Event(country!=0);
    if(name||!country||area!=(g_side?g_CurrentPhonebookEntry.szAreaCode:(char *)(g_retail+0x82200)))Fail("Phonebook location outputs differ");
    *country=g_case+100;strcpy(area,"206");
}
void __fastcall PopulateCountryList(HWND hWnd,DWORD country) { Event(17);Event((int)hWnd);Event(country); }
static LONG WINAPI OpenKey(HKEY key,LPCSTR name,DWORD reserved,REGSAM access,PHKEY out)
{
    unsigned index;
    Event(18);Event((int)key);Event(Text(name));Event(reserved);Event(access);
    if(key==HKEY_LOCAL_MACHINE){if(g_case%7==1)return ERROR_ACCESS_DENIED;*out=(HKEY)0x100;return 0;}
    if(key==(HKEY)0x100){if(g_case%7==2)return ERROR_ACCESS_DENIED;*out=(HKEY)0x200;return 0;}
    if(sscanf(name,"Entry%u",&index)!=1)Fail("Unexpected phonebook registry key");
    if(g_case%7==3||(g_kind==2&&index>=(unsigned)(g_case%3)))return ERROR_FILE_NOT_FOUND;
    *out=(HKEY)(0x300+index);return 0;
}
static LONG WINAPI CreateKey(HKEY key,LPCSTR name,DWORD reserved,LPSTR className,DWORD options,REGSAM access,
                             LPSECURITY_ATTRIBUTES security,PHKEY out,LPDWORD disposition)
{
    Event(19);Event((int)key);Event(Text(name));Event(reserved);Event(Text(className));
    Event(options);Event(access);Event((int)security);Event((int)disposition);
    if(g_case%7==4)return ERROR_ACCESS_DENIED;
    *out=key==(HKEY)0x100?(HKEY)0x200:(HKEY)0x333;return 0;
}
static LONG WINAPI Query(HKEY key,LPCSTR name,LPDWORD reserved,LPDWORD type,LPBYTE data,LPDWORD size)
{
    const char *text;
    Event(20);Event((int)key);Event(Text(name));Event((int)reserved);Event((int)type);Event(*size);
    memset(data,0,*size);
    if(!strcmp(name,"Redial"))text="Entry0001";
    else if(!strcmp(name,"Name"))text="Paired phone";
    else if(!strcmp(name,"AreaCode"))text="206";
    else if(!strcmp(name,"Number"))text="5550100";
    else if(!strcmp(name,"Country"))text="United States (1)";
    else {Fail("Unexpected phonebook registry value");return 0;}
    strcpy((char *)data,text);*size=strlen(text)+1;return 0;
}
static LONG WINAPI EnumKey(HKEY key,DWORD index,LPSTR name,LPDWORD size,LPDWORD reserved,LPSTR cls,LPDWORD clsSize,PFILETIME time)
{
    Event(21);Event((int)key);Event(index);Event(*size);Event((int)reserved);Event((int)cls);Event((int)clsSize);Event((int)time);
    if(index>=(DWORD)(g_case%4))return ERROR_NO_MORE_ITEMS;
    memset(name,0,*size);sprintf(name,"Entry%04lu",index);*size=strlen(name);return 0;
}
static LONG WINAPI SetValue(HKEY key,LPCSTR name,DWORD reserved,DWORD type,const BYTE *data,DWORD size)
{
    DWORD i;Event(22);Event((int)key);Event(Text(name));Event(reserved);Event(type);Event(size);
    for(i=0;i<size;++i)Event(data[i]);return g_case&4?ERROR_ACCESS_DENIED:0;
}
static LONG WINAPI CloseKey(HKEY key) { Event(23);Event((int)key);return 0; }
static LONG WINAPI DeleteKey(HKEY key,LPCSTR name) { Event(24);Event((int)key);Event(Text(name));return 0; }
static struct Result {
    int result,count,events[4096],allocs,frees,nodeCount,editor;
    PhonebookRecord selected,input,nodes[16];
} g_results[2];
static void Record(PhonebookRecord *out,const PhonebookRecord *in)
{
    memset(out,0,sizeof(*out));strcpy(out->szKey,in->szKey);strcpy(out->szName,in->szName);
    strcpy(out->szCountry,in->szCountry);strcpy(out->szAreaCode,in->szAreaCode);strcpy(out->szNumber,in->szNumber);
}
static void Reset(void)
{
    int i;
    g_testing=0;g_count=g_allocs=g_frees=0;memset(g_events,0,sizeof(g_events));memset(g_heap,0xcd,sizeof(g_heap));
    memset(g_nodes,0,sizeof(g_nodes));
    for(i=0;i<3;++i) {
        sprintf(g_nodes[i].entry.szKey,"Entry%04d",i);sprintf(g_nodes[i].entry.szName,"Contact%d",i);
        strcpy(g_nodes[i].entry.szCountry,"United States (1)");strcpy(g_nodes[i].entry.szAreaCode,"206");
        sprintf(g_nodes[i].entry.szNumber,"555010%d",i);g_nodes[i].pNext=i==2?0:g_nodes+i+1;
    }
    g_input=g_nodes[0].entry;sprintf(g_input.szName,"Contact%d",g_case%4);strcpy(g_name,g_input.szName);
    if(g_kind==9&&g_case%11==0)g_input.szName[0]=0;
    g_CurrentPhonebookEntry=g_nodes[1].entry;g_pPhonebookHead=g_case%5?g_nodes:0;g_hActiveDialog=(HWND)0x4567;
    *(PhonebookNode **)(g_retail+0x82120)=g_pPhonebookHead;
    memcpy(g_retail+0x82130,&g_CurrentPhonebookEntry,sizeof(g_CurrentPhonebookEntry));
    *(HWND *)(g_retail+0xba17c)=g_hActiveDialog;*(char ***)(g_retail+0x75378)=g_pLocaleStrings;
    g_testing=1;
}
static int Invoke(void)
{
    static DWORD addresses[]={0x411c50,0x412e00,0x412f00,0x413100,0x413140,0x413190,0x4132f0,0x413490,0x4134c0,0x413700};
    void *f=g_retail+addresses[g_kind]-0x400000;
    HWND h=(HWND)0x1234;
    PhonebookRecord *record;
    int result=0;
    UINT message;
    switch(g_kind) {
    case 0:
        record=(PhonebookRecord *)(g_side?GetSelectedPhonebookName():((char *(*)(void))f)());
        if((char *)record!=(g_side?g_CurrentPhonebookEntry.szName:(char *)(g_retail+0x82140)))Fail("Selected name is not the current entry's szName");
        break;
    case 1:
        record=g_case%3==0?0:(g_case%3==1?&g_input:(g_side?&g_CurrentPhonebookEntry:(PhonebookRecord *)(g_retail+0x82130)));
        if(g_side)UpdateRedialFields(h,record);else ((void (__fastcall *)(HWND,const PhonebookRecord *))f)(h,record);break;
    case 2: result=g_side?CreatePhonebookEntry(h,&g_input,(char)(g_case&1)):((LRESULT (__fastcall *)(HWND,PhonebookRecord *,char))f)(h,&g_input,(char)(g_case&1));break;
    case 3: if(g_side)EnablePhonebookControls(h,(BYTE)g_case);else ((void (__fastcall *)(HWND,BYTE))f)(h,(BYTE)g_case);break;
    case 4: result=(int)(g_side?FindPhonebookEntry(g_name):((PhonebookNode *(__fastcall *)(const char *))f)(g_name));break;
    case 5: if(g_side)SavePhonebookEntry(g_name);else ((void (__fastcall *)(const char *))f)(g_name);break;
    case 6: if(g_side)DeletePhonebookEntry(h,g_name);else ((void (__fastcall *)(HWND,const char *))f)(h,g_name);break;
    case 7: if(g_side)FreePhonebookEntries();else ((void (*)(void))f)();break;
    case 8: if(g_side)LoadPhonebookRegistry(h);else ((void (__fastcall *)(HWND))f)(h);break;
    case 9:
        message=g_case%4<2?WM_INITDIALOG:WM_COMMAND;
        result=g_side?PhonebookDialogProc(h,message,g_case%4==2?IDOK:IDCANCEL,g_case&1):
            ((BOOL (CALLBACK *)(HWND,UINT,WPARAM,LPARAM))f)(h,message,g_case%4==2?IDOK:IDCANCEL,g_case&1);break;
    }
    return result;
}
static void Capture(int result)
{
    PhonebookNode *node;
    struct Result *out=&g_results[g_side];g_testing=0;memset(out,0,sizeof(*out));
    out->result=result;out->count=g_count;out->allocs=g_allocs;out->frees=g_frees;
    memcpy(out->events,g_events,sizeof(g_events));out->editor=(int)ACTIVE(HWND,g_hActiveDialog,0x4ba17c);
    Record(&out->selected,g_side?&g_CurrentPhonebookEntry:(PhonebookRecord *)(g_retail+0x82130));Record(&out->input,&g_input);
    for(node=ACTIVE(PhonebookNode *,g_pPhonebookHead,0x482120);node;node=node->pNext) {
        if(out->nodeCount==16)Fail("Phonebook list cycle");Record(out->nodes+out->nodeCount++,&node->entry);
    }
}
int main(int argc,char **argv)
{
    int i,tests=0;
    if(argc!=2)Fail("Usage: PHONEBOOKPROBE original.exe");g_retail=MapRetail(argv[1]);
    if(memcmp(g_aDialDialogLayout,g_retail+0x67358,sizeof(g_aDialDialogLayout))||memcmp(g_aAnswerDialogLayout,g_retail+0x674d8,sizeof(g_aAnswerDialogLayout))||
       memcmp(g_aPhonebookDialogLayout,g_retail+0x67548,sizeof(g_aPhonebookDialogLayout)))Fail("Phonebook/TAPI layout records differ");
    for(i=0;i<512;++i){sprintf(g_text[i],i%3?"Text-%d":"+Text-%d",i);g_strings[i]=g_text[i];}
    Patch(0x455db0,malloc);Patch(0x455d90,free);Patch(0x455e30,sprintf);
    Patch(0x423220,SetControlFont);Patch(0x443120,ShowErrorMessage);Patch(0x412b00,TranslatePhoneNumber);
    Patch(0x412870,EnumerateLocations);Patch(0x4139e0,PopulateCountryList);
    Import("GetDlgItem",Item);Import("EnableWindow",Enable);Import("SendMessageA",Message);Import("SendDlgItemMessageA",ItemMessage);
    Import("SetDlgItemTextA",SetText);Import("GetDlgItemTextA",GetText);Import("SetWindowTextA",WindowText);
    Import("MoveWindow",Move);Import("ShowWindow",Show);Import("EndDialog",End);
    Import("RegOpenKeyExA",OpenKey);Import("RegCreateKeyExA",CreateKey);Import("RegQueryValueExA",Query);
    Import("RegEnumKeyExA",EnumKey);Import("RegSetValueExA",SetValue);Import("RegCloseKey",CloseKey);Import("RegDeleteKeyA",DeleteKey);
    for(g_kind=0;g_kind<10;++g_kind)for(g_case=0;g_case<2048;++g_case) {
        for(g_side=0;g_side<2;++g_side){Reset();Capture(Invoke());}
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))) {
            fprintf(stderr,"Phonebook kind=%d case=%d results=%d/%d events=%d/%d\n",g_kind,g_case,g_results[0].result,g_results[1].result,g_results[0].count,g_results[1].count);
            for(i=0;i<g_results[0].count||i<g_results[1].count;++i)if(g_results[0].events[i]!=g_results[1].events[i])
                fprintf(stderr,"event %d: %d/%d\n",i,g_results[0].events[i],g_results[1].events[i]);
            Fail("Phonebook differs from original");
        }
        ++tests;
    }
    printf("PASS: %d paired phonebook cases and 41 complete native layout records; registry writes intercepted\n",tests);
    return 0;
}
