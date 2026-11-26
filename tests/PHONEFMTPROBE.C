#include "RETAIL.H"
#include "../src/PHONEFMT.H"

HLINEAPP g_hLineApp;
DWORD g_dwLineDeviceId;
HWND g_dwMainWindow;
char g_szEmpty[1];
static char *g_strings[512];
char **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static DWORD g_storage[2048];
static int g_side,g_kind,g_case,g_count,g_calls,g_allocs,g_events[2048];
static DWORD g_country;
static char g_area[64],g_location[32];
static struct Result {
    int result,count,events[2048],calls,allocs;
    DWORD country;
    char area[64],canonical[1024],display[1024],dial[1024];
} g_results[2];
static void Event(int value) { if(g_count==2048)Fail("Phone formatting trace overflow");g_events[g_count++]=value; }
static int Text(const char *text) { unsigned hash=0;while(*text)hash=hash*33+(BYTE)*text++;return hash; }
static void Patch(DWORD address,void *function)
{
    BYTE *p=g_retail+address-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *function,int self)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll) {
        DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)) {
            *slots=(DWORD)function;if(self)HookImport(name,function);return;
        }
    }
    Fail("Phone formatting import absent");
}
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *old,DWORD size,const char *context)
{
    const char *expected=g_kind==0?"FillLocationInfo":(g_kind==3?"FillCountryCodeList":"lineTranslateOutput");
    Event(1);Event(old!=0);Event(size);
    if(strcmp(context,expected))Fail("Phone formatting allocation context differs");
    if(++g_allocs>5||size>sizeof(g_storage))Fail("Phone formatting allocation loop");
    if(g_case%8==3||(g_case%8==5&&g_allocs==2))return 0;
    memset(g_storage,0,sizeof(g_storage));g_storage[0]=size;return g_storage;
}
int __fastcall HandleLineError(LONG result) { Event(2);Event(result);return result&&g_case%8==2?0:1; }
void __cdecl ShowErrorMessage(const char *caption,const char *format,...)
{ Event(3);Event(caption?Text(caption):0);Event(Text(format)); }
static HLOCAL WINAPI Free(HLOCAL data) { Event(4);if(data!=g_storage)Fail("Wrong phone formatting free");return g_case%8==7?data:0; }
static LONG Result(DWORD *data)
{
    if(data!=g_storage||++g_calls>10)Fail("Phone formatting API retry loop");
    data[1]=1536;Event(data[0]);
    if(g_case%8==2||((g_case%8==1||g_case%8==6)&&g_calls<3))return LINEERR_OPERATIONFAILED;
    return 0;
}
LONG WINAPI lineGetTranslateCaps(HLINEAPP app,DWORD version,LPLINETRANSLATECAPS caps)
{
    int i;
    BYTE *base=(BYTE *)caps;
    LINELOCATIONENTRY *locations=(LINELOCATIONENTRY *)(base+64);
    LINECARDENTRY *cards=(LINECARDENTRY *)(base+320);
    LONG result;
    Event(5);Event((int)app);Event(version);result=Result((DWORD *)caps);
    if(result||caps->dwTotalSize<caps->dwNeededSize)return result;
    caps->dwNumLocations=g_case%4;caps->dwLocationListOffset=64;caps->dwCurrentLocationID=100+(g_case/4)%5;
    caps->dwNumCards=(g_case/5)%4;caps->dwCardListOffset=320;
    for(i=0;i<3;++i) {
        locations[i].dwPermanentLocationID=100+i;locations[i].dwLocationNameOffset=600+i*32;
        locations[i].dwCityCodeOffset=720+i*32;locations[i].dwCountryID=10+i;
        locations[i].dwPreferredCardID=g_case&128?0xffffffff:500+i;
        sprintf((char *)base+locations[i].dwLocationNameOffset,"Local%d",i);
        sprintf((char *)base+locations[i].dwCityCodeOffset,"20%d",i);
        cards[i].dwPermanentCardID=500+i;cards[i].dwCardNameOffset=840+i*32;
        sprintf((char *)base+cards[i].dwCardNameOffset,"Card%d",i);
    }
    return 0;
}
LONG WINAPI lineSetCurrentLocation(HLINEAPP app,DWORD location)
{ Event(6);Event((int)app);Event(location);return LINEERR_OPERATIONFAILED; }
LONG WINAPI lineGetCountry(DWORD country,DWORD version,LPLINECOUNTRYLIST list)
{
    int i;BYTE *base=(BYTE *)list;
    LINECOUNTRYENTRY *entries=(LINECOUNTRYENTRY *)(base+64);
    LONG result;
    Event(7);Event(country);Event(version);result=Result((DWORD *)list);
    if(result||list->dwTotalSize<list->dwNeededSize)return result;
    list->dwNumCountries=g_case%4;list->dwCountryListOffset=64;
    for(i=0;i<3;++i){entries[i].dwCountryID=10+i;entries[i].dwCountryCode=44+i;entries[i].dwCountryNameOffset=320+i*32;sprintf((char *)base+entries[i].dwCountryNameOffset,"Country%d",i);}
    return 0;
}
LONG WINAPI lineTranslateAddress(HLINEAPP app,DWORD device,DWORD version,LPCSTR address,DWORD card,DWORD options,LPLINETRANSLATEOUTPUT output)
{
    LONG result;
    Event(8);Event((int)app);Event(device);Event(version);Event(Text(address));Event(card);Event(options);
    result=Result((DWORD *)output);
    if(g_case%8==4&&g_calls==1)return LINEERR_INVALADDRESS;
    if(result||output->dwTotalSize<output->dwNeededSize)return result;
    output->dwDialableStringOffset=128;output->dwDisplayableStringOffset=256;
    strcpy((char *)output+128,"dial:5550100");strcpy((char *)output+256,"display:5550100");return 0;
}
static LRESULT WINAPI ItemMessage(HWND hWnd,int id,UINT message,WPARAM w,LPARAM l)
{
    Event(9);Event((int)hWnd);Event(id);Event(message);Event(w);
    if(message==CB_ADDSTRING){Event(Text((char *)l));return g_case%3;}
    Event(l);
    if(message==WM_GETTEXTLENGTH)return g_case%17?7:0;
    if(message==CB_GETCURSEL)return (g_case/4)%3;
    return 1;
}
static BOOL WINAPI SetText(HWND hWnd,int id,LPCSTR text)
{ Event(10);Event((int)hWnd);Event(id);Event(Text(text));return TRUE; }
static UINT WINAPI GetText(HWND hWnd,int id,LPSTR text,int size)
{
    const char *value;
    Event(11);Event((int)hWnd);Event(id);Event(size);
    if(id==PHONEBOOK_COUNTRY)value=g_case&32?"United Kingdom (44)":"United States (1)";
    else if(id==PHONEBOOK_AREA)value=g_case&16?"":"206";
    else if(id==PHONEBOOK_NUMBER)value="5550100";
    else {Fail("Unexpected number formatting text control");return 0;}
    strncpy(text,value,size-1);text[size-1]=0;return strlen(text);
}
static UINT WINAPI Checked(HWND hWnd,int id) { Event(12);Event((int)hWnd);Event(id);return g_case&8?BST_CHECKED:BST_UNCHECKED; }
static HWND WINAPI Item(HWND hWnd,int id) { Event(13);Event((int)hWnd);Event(id);return (HWND)(0x2000+id); }
static BOOL WINAPI Enable(HWND hWnd,BOOL enabled) { Event(14);Event((int)hWnd);Event(enabled);return TRUE; }
static void Reset(void)
{
    g_count=g_calls=g_allocs=0;memset(g_events,0,sizeof(g_events));memset(g_storage,0x5a,sizeof(g_storage));g_storage[0]=4096;
    g_country=0x76543210;strcpy(g_area,"keep");sprintf(g_location,"Local%d",(g_case/4)%5);
    memset(g_szPhoneAddress,0x65,sizeof(g_szPhoneAddress));memset(g_szDisplayableNumber,0x66,sizeof(g_szDisplayableNumber));memset(g_szDialableNumber,0x67,sizeof(g_szDialableNumber));
    memcpy(g_retail+0x66700,g_szPhoneAddress,sizeof(g_szPhoneAddress));memcpy(g_retail+0x66b00,g_szDisplayableNumber,sizeof(g_szDisplayableNumber));memcpy(g_retail+0x66f00,g_szDialableNumber,sizeof(g_szDialableNumber));
    g_hLineApp=(HLINEAPP)0x3456;g_dwLineDeviceId=g_case&64?0xffffffff:g_case%3;
    *(HLINEAPP *)(g_retail+0x666cc)=g_hLineApp;*(DWORD *)(g_retail+0x666f0)=g_dwLineDeviceId;*(char ***)(g_retail+0x75378)=g_pLocaleStrings;
}
static int Invoke(void)
{
    static DWORD addresses[]={0x412870,0x412b00,0x412d60,0x4139e0};
    void *f=g_retail+addresses[g_kind]-0x400000;
    HWND h=(HWND)0x1234;
    const char *location=g_case&16?g_location:0;
    DWORD *country=g_case&32?&g_country:0;
    char *area=g_case&64?g_area:0;
    LPLINETRANSLATEOUTPUT output=g_case&16?(LPLINETRANSLATEOUTPUT)g_storage:0;
    switch(g_kind) {
    case 0:if(g_side)EnumerateLocations(h,location,country,area);else ((void (__fastcall *)(HWND,const char *,DWORD *,char *))f)(h,location,country,area);break;
    case 1:if(g_side)TranslatePhoneNumber(h);else ((void (__fastcall *)(HWND))f)(h);break;
    case 2:return (int)(g_side?TranslateAddress(output,g_case,0x10004,"+1 (206) 5550100"):
        ((LPLINETRANSLATEOUTPUT (__fastcall *)(LPLINETRANSLATEOUTPUT,DWORD,DWORD,LPCSTR))f)(output,g_case,0x10004,"+1 (206) 5550100"));
    case 3:if(g_side)PopulateCountryList(h,10+(g_case/4)%5);else ((void (__fastcall *)(HWND,DWORD))f)(h,10+(g_case/4)%5);break;
    }
    return 0;
}
static void Capture(int result)
{
    struct Result *out=&g_results[g_side];memset(out,0,sizeof(*out));out->result=result;out->count=g_count;
    out->calls=g_calls;out->allocs=g_allocs;memcpy(out->events,g_events,sizeof(g_events));out->country=g_country;strcpy(out->area,g_area);
    memcpy(out->canonical,g_side?g_szPhoneAddress:(char *)(g_retail+0x66700),sizeof(out->canonical));
    memcpy(out->display,g_side?g_szDisplayableNumber:(char *)(g_retail+0x66b00),sizeof(out->display));
    memcpy(out->dial,g_side?g_szDialableNumber:(char *)(g_retail+0x66f00),sizeof(out->dial));
}
int main(int argc,char **argv)
{
    int i,tests=0;
    if(argc!=2)Fail("Usage: PHONEFMTPROBE original.exe");g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i)g_strings[i]="text";
    Patch(0x411670,AllocOrClearLocalBuffer);Patch(0x411920,HandleLineError);Patch(0x443120,ShowErrorMessage);
    Import("LocalFree",Free,1);Import("lineGetTranslateCaps",lineGetTranslateCaps,0);Import("lineSetCurrentLocation",lineSetCurrentLocation,0);
    Import("lineGetCountry",lineGetCountry,0);Import("lineTranslateAddress",lineTranslateAddress,0);
    Import("SendDlgItemMessageA",ItemMessage,1);Import("SetDlgItemTextA",SetText,1);Import("GetDlgItemTextA",GetText,1);
    Import("IsDlgButtonChecked",Checked,1);Import("GetDlgItem",Item,1);Import("EnableWindow",Enable,1);Import("wsprintfA",wsprintf,0);
    for(g_kind=0;g_kind<4;++g_kind)for(g_case=0;g_case<2048;++g_case) {
        for(g_side=0;g_side<2;++g_side){Reset();Capture(Invoke());}
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))) {
            fprintf(stderr,"Phone formatting kind=%d case=%d results=%d/%d events=%d/%d\n",g_kind,g_case,g_results[0].result,g_results[1].result,g_results[0].count,g_results[1].count);
            for(i=0;i<g_results[0].count||i<g_results[1].count;++i)if(g_results[0].events[i]!=g_results[1].events[i])
                fprintf(stderr,"event %d: %d/%d\n",i,g_results[0].events[i],g_results[1].events[i]);
            Fail("Phone formatting differs from original");
        }
        ++tests;
    }
    printf("PASS: %d paired phone formatting cases; location/card selection, country lists, canonical strings and TAPI boundaries\n",tests);
    return 0;
}
