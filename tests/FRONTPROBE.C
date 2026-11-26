#include "RETAIL.H"
#include "../src/FRONTEND.H"
#include "../src/SAVEGAME.H"
#include "../src/CHATSTATE.H"

DWORD g_dwGameMode, g_adwBikePrices[15], g_dwChatCount;
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
BYTE g_abSessionRoster[0x108];
BYTE g_bUnsavedChanges, g_abLocalPlayer[32], g_bHasJoinedNetwork, g_bIsNetworkHost;
char g_szDebugMsgBuffer[80], g_szDynamicText[260];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
int g_dwPendingNextScreen;
ChatRegistryState g_QuickChatRegistryState;
static char g_key[7]="ChatFx", *g_strings[512];
char *g_pQuickChatValueName=g_key, **g_pLocaleStrings=g_strings;
static BYTE *g_retail;
static int g_side,g_kind,g_case,g_count,g_events[256];
static MenuControl g_controls[2],g_shopSeed[7],g_chatSeed[18];
static char g_formats[15][32];
static struct Result {
    int events[256],count,result,selected,pending,mode,dirty,savedRow;
    DWORD locale,align,spare,chatCount;
    int chatDestination;
    BYTE flags[32];
    MenuControl controls[2],shop[7],chat[18];
    char debug[80],description[260],key[7];
} g_results[2];
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))

static void Event(int value){if(g_count==256)Fail("front trace overflow");g_events[g_count++]=value;}
static void Patch(DWORD address,void *function)
{
    BYTE *p=g_retail+address-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)function-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Redirect(void *from,void *fn)
{
    DWORD old;BYTE *p=(BYTE *)from;
    if(!VirtualProtect(p,5,PAGE_EXECUTE_READWRITE,&old))Fail("cannot patch probe boundary");
    p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);VirtualProtect(p,5,old,&old);
}
static void Import(const char *name,void *function)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;dll->Name;++dll){
        DWORD *names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk),*slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots)if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)){
            *slots=(DWORD)function;HookImport(name,function);return;
        }
    }
    Fail("front import absent");
}
DWORD __fastcall RestroomGoHome(MenuControl *control){Fail("unexpected home callback");return 0;}
// MENU.obj's character-selection functions need these; no case reaches them.
WORD g_awStartingCash[9];BYTE g_abBikeTypeTable[1];char g_szLevelBikeDebugFormat[1];
void InitializeRacerSpecs(void){Fail("unexpected racer spec setup");}
int __fastcall InitializeDialogState(MenuControl *control){Fail("unexpected dialog state");return 0;}
void ResetCharacterCareer(void);
void __fastcall StagePendingScreen(int,int);
char __fastcall CharacterToRacerIndex(char character){Event(1);Event(character);return (char)((character*3)%16-1);}
static void ProbeResetCharacterCareer(void){Event(2);Event(ACTIVE(char,g_bSelectedRacerIndex,0x467a6c));ACTIVE(int,g_dwPendingNextScreen,0x49705c)=10+g_case%20;}
void __fastcall SetGameMode(int mode){Event(3);Event(mode);ACTIVE(DWORD,g_dwGameMode,0x4753b0)=mode;g_controls[0].nNextScreen+=g_case%3;}
void __fastcall CloseDialogSession(int reset){Event(4);Event(reset);g_controls[0].nNextScreen+=g_case%3;}
void __fastcall CreateRiderDataPacket(int slot,DWORD flags){Event(5);Event(slot);Event(flags);}
static void WINAPI DebugText(LPCSTR text){Event(6);if(strcmp(text,g_side?g_szDebugMsgBuffer:(char *)(g_retail+0xc5b50)))Fail("debug buffer differs");}
static void __fastcall ProbeStagePendingScreen(int selector,int screen)
{
    Event(7);Event(selector);Event(screen);
    if(selector!=MENU_SCREEN_SCHMOOZE)Fail("unexpected chat selector");
    ACTIVE(int,g_schmoozeControls[0].nNextScreen,0x469e1c)=screen;
}
BYTE __fastcall TranslateControlId(DWORD id){Event(8);Event(id);return (BYTE)((id-0x80)*7%15);}
static BOOL WINAPI Enable(HWND window,BOOL enabled){Event(9);Event((int)window);Event(enabled);return TRUE;}
static HWND WINAPI Focus(HWND window){Event(10);Event((int)window);return 0;}
void __fastcall DrawDialogMessage(int message,DWORD flags){Event(11);Event(message);Event(flags);}
void __fastcall DrawControlHelpText(MenuControl *control)
{
    if(control!=g_controls+1)Fail("purchase help control differs");
    Event(12);Event(control->dwHelpId);Event(control->dwFlags);
}
DWORD __fastcall PlayVideoClip(const char *name,int variants,DWORD flags)
{
    const char *names[]={"Rat/Banzai","Rat/Corsair","Rat/Kamikaze","Rat/Perro","Rat/Killer","Sport/Diablo","Sport/Kamikaze","Sport/Stiletto","Sport/DMG","Sport/Perro","Super/Banzai","Super/Diablo","Super/Stiletto","Super/Corsair","Super/Kamikaze"};
    int index=g_controls[0].dwCtrlId-0x60;
    if(strcmp(name,names[index]))Fail("bike video differs");
    Event(13);Event(index);Event(variants);Event(flags);return 123;
}
void __fastcall RefreshDialogFocus(HWND window)
{
    MenuControl *rows=g_side?g_quickChatControls:(MenuControl *)(g_retail+0x6ca90);
    int i;
    Event(14);Event((int)window);
    for(i=0;i<18;++i){Event(rows[i].bEnabled);Event(rows[i].dwCtrlId);}
}
void __fastcall InitializeTextInput(MenuControl *control,char *buffer,int capacity)
{
    MenuControl *base=g_side?g_quickChatControls:(MenuControl *)(g_retail+0x6ca90);
    int index=control-base-10;
    char *expected=g_side?(char *)g_QuickChatRegistryState.abChatMessages[index]:(char *)(g_retail+0x97408+index*60);
    if(buffer!=expected)Fail("chat profile buffer differs");
    Event(15);Event(index);Event(capacity);
}
static LONG WINAPI OpenKey(HKEY key,LPCSTR name,DWORD options,REGSAM access,PHKEY out)
{
    if(key!=HKEY_LOCAL_MACHINE||strcmp(name,"SOFTWARE\\Electronic Arts\\RoadRash 95")||options||access!=KEY_ALL_ACCESS)Fail("chat registry key differs");
    Event(16);*out=(HKEY)0x1234;return g_case&4?ERROR_ACCESS_DENIED:0;
}
static LONG WINAPI SetValue(HKEY key,LPCSTR name,DWORD reserved,DWORD type,const BYTE *bytes,DWORD size)
{
    int index=g_case%8;
    BYTE *expected=g_side?g_QuickChatRegistryState.abChatMessages[index]:g_retail+0x97408+index*60;
    if(key!=(HKEY)0x1234||reserved||type!=REG_SZ||bytes!=expected||size!=strlen((char *)expected)+1)Fail("chat registry data differs");
    if(strncmp(name,"ChatF",5)||name[5]!='1'+index||name[6])Fail("chat registry name differs");
    Event(17);Event(index);Event(size);return ERROR_ACCESS_DENIED;
}
static LONG WINAPI CloseKey(HKEY key){if(key!=(HKEY)0x1234)Fail("chat key differs");Event(18);return 0;}
static struct Callback{DWORD address;void *function;} g_callbacks[]={
    {0x41f570,OnRosterSpacerControl},{0x41f5a0,OnSelectRosterRacer},{0x41f4f0,RestroomGoHome},
    {0x420b50,OnKlubSchmooze},{0x420b90,OnChatLeave},{0x4215e0,OnBuyBike},{0x4216d0,OnLeaveBikeShowcase},{0x4216e0,OnShowroomBikeSelected},
    {0x430380,EditChatMessage},{0x4303f0,SaveChatMessage}
};
static void Table(DWORD address,MenuControl *controls,int count)
{
    int i,j;
    for(i=0;i<count;++i){
        MenuControl expected=((MenuControl *)(g_retail+address-0x400000))[i];
        if(expected.pCallback){
            for(j=0;j<sizeof(g_callbacks)/sizeof(g_callbacks[0]);++j)if(expected.pCallback==g_retail+g_callbacks[j].address-0x400000)break;
            if(j==sizeof(g_callbacks)/sizeof(g_callbacks[0]))Fail("unbound front callback");
            expected.pCallback=g_callbacks[j].function;
        }
        if(memcmp(&expected,controls+i,sizeof(expected))){fprintf(stderr,"table %lx row %d\n",address,i);Fail("front image table differs");}
    }
}
static void Reset(void)
{
    int i,j;DWORD cash;
    g_count=0;memset(g_events,0,sizeof(g_events));memset(g_controls,0x33,sizeof(g_controls));
    for(i=0;i<2;++i){g_controls[i].hWnd=(HWND)(100+i);g_controls[i].pCallback=0;}
    g_controls[0].nNextScreen=g_kind==1?1+g_case%8:g_case%36;
    g_controls[0].dwCtrlId=0x60+g_case%15;g_controls[0].dwHelpId=0x80+g_case%15;
    g_dwSelectedBikeLocaleId=0x80+g_case%15;g_dwBikeShowcaseMessageFlags=0x7788;g_nBikeShowcaseFocus=0x8899;
    g_dwGameMode=g_case%4;g_bUnsavedChanges=(BYTE)(g_case%3);g_dwPendingNextScreen=-7;
    g_bSelectedRacerIndex=12;g_bHasJoinedNetwork=(BYTE)((g_case>>1)&1);g_bIsNetworkHost=(BYTE)((g_case>>2)&1);
    for(i=0;i<32;++i)g_abLocalPlayer[i]=(BYTE)(g_case+i);
    g_abLocalPlayer[4]=(BYTE)((g_case/15)%15);
    for(i=0;i<15;++i)g_adwBikePrices[i]=(DWORD)(3000+i*37+g_case*3);
    cash=g_adwBikePrices[(g_case%15)*7%15]-(g_adwBikePrices[g_abLocalPlayer[4]]>>1)+(g_case%3)-1;
    if(g_case&16)cash=g_case&32?0xffffffff:0;
    *(DWORD *)(g_abLocalPlayer+8)=cash;
    memset(g_szDebugMsgBuffer,0x44,80);memset(g_szDynamicText,0x55,260);
    g_dwChatCount=g_case%6;if(g_case&64)g_dwChatCount=0xffffffff;
    g_schmoozeControls[0].nNextScreen=g_case&1?MENU_SCREEN_KLUB:MENU_SCREEN_SCHMOOZE;
    memcpy(g_bikeShowcaseControls,g_shopSeed,sizeof(g_shopSeed));memcpy(g_quickChatControls,g_chatSeed,sizeof(g_chatSeed));
    for(i=0;i<18;++i)g_quickChatControls[i].bEnabled=(BYTE)((g_case+i)%3);
    g_quickChatControls[10+g_case%8].dwDrawFlags=g_case&1?VK_RETURN:VK_ESCAPE;
    g_pQuickChatRow=g_quickChatControls+g_case%8;
    for(i=0;i<8;++i){for(j=0;j<g_case%60;++j)g_QuickChatRegistryState.abChatMessages[i][j]=(BYTE)('a'+(i+j)%26);g_QuickChatRegistryState.abChatMessages[i][j]=0;}
    strcpy(g_key,"ChatFx");memcpy(g_retail+0x6c43c,g_key,7);
    memcpy(g_retail+0x97408,&g_QuickChatRegistryState,sizeof(g_QuickChatRegistryState));
    memcpy(g_retail+0x69c90,g_bikeShowcaseControls,sizeof(g_shopSeed));memcpy(g_retail+0x6ca90,g_quickChatControls,sizeof(g_chatSeed));
    *(void **)(g_retail+0x97404)=g_retail+0x6ca90+(g_case%8)*56;
    memcpy(g_retail+0xb8a10,g_abLocalPlayer,32);memcpy(g_retail+0x68fc0,g_adwBikePrices,sizeof(g_adwBikePrices));
    memcpy(g_retail+0xc5b50,g_szDebugMsgBuffer,80);memcpy(g_retail+0x96a18,g_szDynamicText,260);
    *(DWORD *)(g_retail+0x6a578)=g_dwSelectedBikeLocaleId;*(DWORD *)(g_retail+0x6a57c)=g_dwBikeShowcaseMessageFlags;*(DWORD *)(g_retail+0x6a580)=g_nBikeShowcaseFocus;
    *(DWORD *)(g_retail+0x753b0)=g_dwGameMode;g_retail[0x753ac]=g_bUnsavedChanges;*(int *)(g_retail+0x9705c)=g_dwPendingNextScreen;
    g_retail[0x67a6c]=g_bSelectedRacerIndex;g_retail[0xc5b00]=g_bHasJoinedNetwork;g_retail[0xc5af9]=g_bIsNetworkHost;
    *(DWORD *)(g_retail+0x6ab40)=g_dwChatCount;*(int *)(g_retail+0x69e1c)=g_schmoozeControls[0].nNextScreen;
    *(void **)(g_retail+0x75378)=g_pLocaleStrings;
}
static void Capture(int value)
{
    struct Result *out=&g_results[g_side];
    MenuControl *saved=ACTIVE(MenuControl *,g_pQuickChatRow,0x497404);
    memset(out,0,sizeof(*out));memcpy(out->events,g_events,sizeof(g_events));out->count=g_count;out->result=value;
    out->selected=ACTIVE(char,g_bSelectedRacerIndex,0x467a6c);out->pending=ACTIVE(int,g_dwPendingNextScreen,0x49705c);
    out->mode=ACTIVE(DWORD,g_dwGameMode,0x4753b0);out->dirty=ACTIVE(BYTE,g_bUnsavedChanges,0x4753ac);
    out->locale=ACTIVE(DWORD,g_dwSelectedBikeLocaleId,0x46a578);out->align=ACTIVE(DWORD,g_dwBikeShowcaseMessageFlags,0x46a57c);out->spare=ACTIVE(DWORD,g_nBikeShowcaseFocus,0x46a580);
    out->chatCount=ACTIVE(DWORD,g_dwChatCount,0x46ab40);
    out->chatDestination=ACTIVE(int,g_schmoozeControls[0].nNextScreen,0x469e1c);
    memcpy(out->flags,g_side?g_abLocalPlayer:g_retail+0xb8a10,32);
    memcpy(out->controls,g_controls,sizeof(g_controls));
    memcpy(out->shop,g_side?g_bikeShowcaseControls:(MenuControl *)(g_retail+0x69c90),sizeof(g_shopSeed));
    memcpy(out->chat,g_side?g_quickChatControls:(MenuControl *)(g_retail+0x6ca90),sizeof(g_chatSeed));
    memcpy(out->debug,g_side?g_szDebugMsgBuffer:(char *)(g_retail+0xc5b50),80);
    memcpy(out->description,g_side?g_szDynamicText:(char *)(g_retail+0x96a18),260);
    memcpy(out->key,g_side?g_key:(char *)(g_retail+0x6c43c),7);
    out->savedRow=saved-(g_side?g_quickChatControls:(MenuControl *)(g_retail+0x6ca90));
}
int main(int argc,char **argv)
{
    static DWORD addresses[]={0x41f570,0x41f5a0,0x420b50,0x420b90,0x4215e0,0x4216d0,0x4216e0,0x430380,0x4303f0,0x4304b0};
    static DWORD (__fastcall *callbacks[])(MenuControl *)={OnRosterSpacerControl,OnSelectRosterRacer,0,0,OnBuyBike,OnLeaveBikeShowcase,OnShowroomBikeSelected,EditChatMessage,SaveChatMessage,0};
    int i,tests=0;
    if(argc!=2)Fail("usage: FRONTPROBE retail");g_retail=MapRetail(argv[1]);
    Table(0x4692f0,g_characterPickerControls,9);Table(0x4694e8,g_streetControls,3);Table(0x469590,g_klubControls,7);Table(0x469718,g_olleysControls,7);
    Table(0x4698a0,g_ratShowroomControls,6);Table(0x4699f0,g_sportShowroomControls,6);Table(0x469b40,g_superShowroomControls,6);Table(0x469c90,g_bikeShowcaseControls,7);Table(0x469e18,g_schmoozeControls,2);Table(0x46ca90,g_quickChatControls,18);
    memcpy(g_shopSeed,g_bikeShowcaseControls,sizeof(g_shopSeed));memcpy(g_chatSeed,g_quickChatControls,sizeof(g_chatSeed));
    for(i=0;i<7;++i){g_shopSeed[i].hWnd=(HWND)(200+i);g_shopSeed[i].pCallback=0;}
    for(i=0;i<18;++i){g_chatSeed[i].hWnd=(HWND)(300+i);g_chatSeed[i].pCallback=0;}
    for(i=0;i<15;++i){sprintf(g_formats[i],"bike %d price %%lu",i);g_strings[0x90+i]=g_formats[i];}
    Patch(0x415fc0,CharacterToRacerIndex);Patch(0x41f630,ProbeResetCharacterCareer);Patch(0x444fb0,SetGameMode);Patch(0x431600,CloseDialogSession);Patch(0x4306e0,CreateRiderDataPacket);
    Patch(0x41f6b0,ProbeStagePendingScreen);Patch(0x41ff00,TranslateControlId);Patch(0x41f770,DrawDialogMessage);Patch(0x420810,DrawControlHelpText);Patch(0x4023e0,PlayVideoClip);
    Patch(0x421cf0,RefreshDialogFocus);Patch(0x415d10,InitializeTextInput);
    Redirect(ResetCharacterCareer,ProbeResetCharacterCareer);Redirect(StagePendingScreen,ProbeStagePendingScreen);
    Import("OutputDebugStringA",DebugText);Import("EnableWindow",Enable);Import("SetFocus",Focus);
    Import("RegOpenKeyExA",OpenKey);Import("RegSetValueExA",SetValue);Import("RegCloseKey",CloseKey);
    for(g_kind=0;g_kind<10;++g_kind)for(g_case=0;g_case<4096;++g_case){
        for(g_side=0;g_side<2;++g_side){
            MenuControl *control=g_controls;int result=0;
            Reset();
            if(g_kind>=7)control=(g_side?g_quickChatControls:(MenuControl *)(g_retail+0x6ca90))+(g_kind==9?0:g_case%8+(g_kind==8?10:0));
            if(callbacks[g_kind])result=g_side?callbacks[g_kind](control):((DWORD (__fastcall *)(MenuControl *))(g_retail+addresses[g_kind]-0x400000))(control);
            else if(g_kind==9){if(g_side)MarkDialogDirty(control);else ((void (__fastcall *)(MenuControl *))(g_retail+0x304b0))(control);}
            else if(!g_side)result=((DWORD (__cdecl *)(void))(g_retail+addresses[g_kind]-0x400000))();
            else result=g_kind==2?OnKlubSchmooze():OnChatLeave();
            Capture(result);
        }
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))){
            fprintf(stderr,"kind=%d case=%d count=%d/%d\n",g_kind,g_case,g_results[0].count,g_results[1].count);
            for(i=0;i<g_results[0].count||i<g_results[1].count;++i)fprintf(stderr,"%d: %d / %d\n",i,g_results[0].events[i],g_results[1].events[i]);
            Fail("front paired result differs");
        }
        ++tests;
    }
    printf("PASS: %d paired character/shop/chat cases and 71 image controls; registry, video and network boundaries intercepted\n",tests);
    return 0;
}
