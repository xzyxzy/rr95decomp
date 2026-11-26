#include "RETAIL.H"
#include "../src/MIXERUI.H"
#include "../src/MENU.H"

HWND g_dwMainWindow;
char **g_pLocaleStrings;
BYTE g_bSwapSpeakers, g_bMixerHeader;
DWORD g_aMixerRows[MIXER_ROW_COUNT][6], g_dwMusicThreadId;
UINT g_auMusicMessageIds[10];
DWORD __fastcall RestroomOpenSoundMixDialog(MenuControl *control);

static BYTE *g_retail;
static int g_side,g_case,g_kind,g_count,g_depth;
static int g_events[2048];
static DWORD g_rows[MIXER_ROW_COUNT][6];
static char *g_strings[256];
static MixerDialogControl g_layout[48];
static struct Result {
    int events[2048], count, result, depth;
    DWORD rows[MIXER_ROW_COUNT][6];
    BYTE swapSpeakers;
} g_results[2];

static void Event(int n) { if(g_count==2048)Fail("Mixer event overflow");g_events[g_count++]=n; }
static void Patch(DWORD address,void *function)
{
    BYTE *p=g_retail+address-0x400000;
    p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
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
    Fail("Mixer import absent");
}
void PushDialogCursor(void){Event(1);++g_depth;}
void PopDialogCursor(void){Event(2);--g_depth;}
void __fastcall SetControlFont(HWND window){Event(3);Event((int)window);}
static HWND WINAPI Item(HWND window,int id){Event(4);Event((int)window);Event(id);return(HWND)(0x10000+id);}
static BOOL WINAPI Text(HWND window,LPCSTR text){Event(5);Event((int)window);Event(text[0]);return 1;}
static BOOL WINAPI Move(HWND window,int x,int y,int w,int h,BOOL redraw)
{Event(6);Event((int)window);Event(x);Event(y);Event(w);Event(h);Event(redraw);return 1;}
static BOOL WINAPI Show(HWND window,int show){Event(7);Event((int)window);Event(show);return 1;}
static LRESULT WINAPI Send(HWND window,UINT message,WPARAM wp,LPARAM lp)
{Event(8);Event((int)window);Event(message);Event(wp);Event(lp);return ((int)window+g_case)%101;}
static BOOL WINAPI SetInt(HWND window,int id,UINT value,BOOL sign)
{Event(9);Event((int)window);Event(id);Event(value);Event(sign);return 1;}
static BOOL WINAPI Check(HWND window,int id,UINT value)
{Event(10);Event((int)window);Event(id);Event(value);return 1;}
static UINT WINAPI Checked(HWND window,int id)
{Event(11);Event((int)window);Event(id);return (g_case+id)%4;}
static UINT WINAPI GetInt(HWND window,int id,BOOL *ok,BOOL sign)
{if(ok||sign)Fail("Mixer integer flags differ");Event(12);Event((int)window);Event(id);return(g_case+id)%150;}
static BOOL WINAPI Post(DWORD thread,UINT message,WPARAM wp,LPARAM lp)
{Event(13);Event(thread);Event(message);Event(wp);Event(lp);return 1;}
static BOOL WINAPI End(HWND window,int result){Event(14);Event((int)window);Event(result);return 1;}
static LONG WINAPI OpenKey(HKEY key,LPCSTR name,DWORD options,REGSAM access,PHKEY out)
{
    if(key!=HKEY_LOCAL_MACHINE||strcmp(name,"SOFTWARE\\Electronic Arts\\RoadRash 95")||options||access!=KEY_ALL_ACCESS)
        Fail("Mixer registry open differs");
    Event(15);*out=(HKEY)0x4321;return(g_case&1)?ERROR_ACCESS_DENIED:0;
}
static LONG WINAPI SetValue(HKEY key,LPCSTR name,DWORD reserved,DWORD type,const BYTE *bytes,DWORD size)
{
    int i;
    if(key!=(HKEY)0x4321||strcmp(name,"Mixer")||reserved||type!=REG_BINARY||size!=64)Fail("Mixer registry shape differs");
    Event(16);for(i=0;i<16;++i)Event(((DWORD *)bytes)[i]);return ERROR_ACCESS_DENIED;
}
static LONG WINAPI CloseKey(HKEY key){if(key!=(HKEY)0x4321)Fail("Mixer registry key differs");Event(17);return 0;}
static int WINAPI Dialog(HINSTANCE instance,LPCSTR resource,HWND parent,DLGPROC callback,LPARAM param)
{
    if(instance||resource!=MAKEINTRESOURCE(300)||parent!=g_dwMainWindow||param||g_depth!=1||
       (void *)callback!=(g_side?(void *)MixerDialogProc:(void *)(g_retail+0x1e20)))Fail("Mixer native dialog arguments differ");
    Event(18);return -1;
}
static void Reset(void)
{
    int i;
    g_count=g_depth=0;memset(g_events,0,sizeof(g_events));
    memcpy(g_aMixerRows,g_rows,sizeof(g_rows));
    for(i=0;i<7;++i){g_aMixerRows[i][4]=(g_case+i*7)%101;g_aMixerRows[i][5]=0x12340000|((g_case+i)%4);}
    memcpy(g_retail+0x63038,g_aMixerRows,sizeof(g_aMixerRows));
    g_bSwapSpeakers=(BYTE)(g_case%3);g_retail[0x63030]=g_bSwapSpeakers;
    g_bMixerHeader=(BYTE)(g_case%5);g_retail[0x63034]=g_bMixerHeader;
    memcpy(g_aMixerDialogLayout,g_layout,sizeof(g_layout));
    if(g_kind==1&&g_case%3==0)g_aMixerDialogLayout[g_case%47].wWidth=0;
    memcpy(g_retail+0x630e0,g_aMixerDialogLayout,sizeof(g_layout));
    for(i=0;i<256;++i)g_strings[i]=(g_case+i)&1?"+Wrapped":"Label";
    g_pLocaleStrings=g_strings;*(char ***)(g_retail+0x75378)=g_strings;
    for(i=0;i<10;++i)g_auMusicMessageIds[i]=0xd001+i;
    memcpy(g_retail+0xc8000,g_auMusicMessageIds,sizeof(g_auMusicMessageIds));
    g_dwMusicThreadId=0x2345;*(DWORD *)(g_retail+0x753f4)=g_dwMusicThreadId;
    g_dwMainWindow=(HWND)0x1234;*(HWND *)(g_retail+0x753dc)=g_dwMainWindow;
}
static int Run(void)
{
    static int ids[]={1,2,0xbbc,0xbc1,0xbdc,0,3002,3032};
    static int notices[]={0,0x300,0x200,0xffff};
    HWND dialog=(HWND)0x1234;
    HWND edit=(HWND)(0x10000+g_rows[g_case%7][0]);
    HWND slider=(HWND)(0x10000+g_rows[g_case%7][1]);
    if(g_case&16){edit=(HWND)0x5678;slider=edit;}
    switch(g_kind){
    case 0:return g_side?RestroomOpenSoundMixDialog(0):((int(__fastcall *)(MenuControl *))(g_retail+0x1df0))(0);
    case 1:return g_side?SetupMixerDialog(dialog,0x12345678,0x87654321):((int(__fastcall *)(HWND,WPARAM,LPARAM))(g_retail+0x1ee0))(dialog,0x12345678,0x87654321);
    case 2:
        if(g_side)UpdateMixerSlider(slider,g_case%8,(g_case%300)-100);
        else((void(__fastcall *)(HWND,int,LPARAM))(g_retail+0x2040))(slider,g_case%8,(g_case%300)-100);
        return 0;
    case 3:return g_side?ProcessMixerDialog(dialog,ids[g_case%8],edit,notices[(g_case/8)%4]):
        ((int(__fastcall *)(HWND,int,HWND,int))(g_retail+0x20a0))(dialog,ids[g_case%8],edit,notices[(g_case/8)%4]);
    case 4:return g_side?HandleMixerScroll(dialog,slider,g_case%10,(g_case%300)-100):
        ((int(__fastcall *)(HWND,HWND,int,LPARAM))(g_retail+0x22d0))(dialog,slider,g_case%10,(g_case%300)-100);
    default:{
        static UINT messages[]={WM_INITDIALOG,WM_COMMAND,WM_HSCROLL,WM_VSCROLL,WM_PAINT,WM_CLOSE};
        UINT msg=messages[g_case%6];
        WPARAM wp=msg==WM_COMMAND?MAKELONG(ids[(g_case/6)%8],notices[(g_case/48)%4]):MAKELONG(g_case%10,0x8000+g_case);
        return g_side?MixerDialogProc(dialog,msg,wp,(LPARAM)slider):
            ((BOOL(CALLBACK *)(HWND,UINT,WPARAM,LPARAM))(g_retail+0x1e20))(dialog,msg,wp,(LPARAM)slider);
    }}
}
static void Resource(const char *retail,const char *rebuilt)
{
    HMODULE modules[2];HRSRC resources[2];DWORD size[2];void *bytes[2];int i;
    modules[0]=LoadLibraryEx(retail,0,LOAD_LIBRARY_AS_DATAFILE);modules[1]=LoadLibraryEx(rebuilt,0,LOAD_LIBRARY_AS_DATAFILE);
    for(i=0;i<2;++i){
        if(!modules[i])Fail("Cannot load dialog resource image");
        resources[i]=FindResource(modules[i],MAKEINTRESOURCE(300),RT_DIALOG);
        if(!resources[i])Fail("Sound Mix resource missing");
        size[i]=SizeofResource(modules[i],resources[i]);
        bytes[i]=LockResource(LoadResource(modules[i],resources[i]));
        if(!bytes[i])Fail("Sound Mix resource cannot be read");
    }
    if(size[0]!=size[1]||memcmp(bytes[0],bytes[1],size[0]))Fail("Sound Mix resource bytes differ");
    FreeLibrary(modules[0]);FreeLibrary(modules[1]);
}
static LONG WINAPI Fault(EXCEPTION_POINTERS *exception)
{
    fprintf(stderr,"Mixer fault kind=%d case=%d side=%d pc=%lx retail=%p code=%lx address=%lx events=%d\n",
            g_kind,g_case,g_side,exception->ContextRecord->Eip,g_retail,exception->ExceptionRecord->ExceptionCode,
            exception->ExceptionRecord->ExceptionInformation[1],g_count);
    return EXCEPTION_EXECUTE_HANDLER;
}
int main(int argc,char **argv)
{
    int tests=0;
    SetUnhandledExceptionFilter(Fault);
    if(argc!=3)Fail("usage: MIXERPROBE retail rebuilt");
    Resource(argv[1],argv[2]);
    g_retail=MapRetail(argv[1]);
    if(memcmp(g_aMixerDialogLayout,g_retail+0x630e0,sizeof(g_layout)))Fail("Mixer geometry image differs");
    memcpy(g_rows,g_retail+0x63038,sizeof(g_rows));memcpy(g_layout,g_aMixerDialogLayout,sizeof(g_layout));
    Patch(0x41f490,PushDialogCursor);Patch(0x41f4c0,PopDialogCursor);Patch(0x423220,SetControlFont);
    Import("GetDlgItem",Item);Import("SetWindowTextA",Text);Import("MoveWindow",Move);Import("ShowWindow",Show);
    Import("SendMessageA",Send);Import("SetDlgItemInt",SetInt);Import("CheckDlgButton",Check);
    Import("IsDlgButtonChecked",Checked);Import("GetDlgItemInt",GetInt);Import("PostThreadMessageA",Post);Import("EndDialog",End);
    Import("RegOpenKeyExA",OpenKey);Import("RegSetValueExA",SetValue);Import("RegCloseKey",CloseKey);Import("DialogBoxParamA",Dialog);
    for(g_kind=0;g_kind<6;++g_kind)for(g_case=0;g_case<4096;++g_case){
        for(g_side=0;g_side<2;++g_side){
            Reset();g_results[g_side].result=Run();
            memcpy(g_results[g_side].events,g_events,sizeof(g_events));g_results[g_side].count=g_count;g_results[g_side].depth=g_depth;
            memcpy(g_results[g_side].rows,g_side?(void *)g_aMixerRows:g_retail+0x63038,sizeof(g_rows));
            g_results[g_side].swapSpeakers=g_side?g_bSwapSpeakers:g_retail[0x63030];
        }
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))){
            int i;fprintf(stderr,"kind=%d case=%d count=%d/%d\n",g_kind,g_case,g_results[0].count,g_results[1].count);
            for(i=0;i<g_results[0].count||i<g_results[1].count;++i)if(g_results[0].events[i]!=g_results[1].events[i]){
                fprintf(stderr,"event %d: %x/%x\n",i,g_results[0].events[i],g_results[1].events[i]);break;}
            Fail("Mixer paired result differs");
        }
        ++tests;
    }
    printf("PASS: %d paired native mixer cases, 48 geometry records and exact resource 300; registry writes intercepted\n",tests);
    return 0;
}
