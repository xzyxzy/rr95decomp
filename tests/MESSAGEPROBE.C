#include "RETAIL.H"
#include "../src/NETSESSION.H"

BYTE g_abSessionRoster[0x108],g_abLocalPlayer[32],g_bIsNetworkHost,g_bHasJoinedNetwork,g_bDialogTimerActive;
int g_nNetworkTransport,g_nNetworkState,g_nChatLogLines,g_dwNetworkError;
char g_szChatLog[512],g_szDlgMessage[128];
SOCKET g_dwReceiveSocket,g_dwBroadcastSocket;
HWND g_dwMainWindow;
char **g_pLocaleStrings;
extern BYTE g_abMessageDialogBuffer[256],g_nDialogCursorDepth;
extern HWND g_hMessageDialog;
extern int g_dwCurrentScreen;
void __fastcall CloseDialogSession(int);
int __cdecl ShowMessageDialog(BYTE,const char *,...);
BOOL CALLBACK MessageDialogProc(HWND,UINT,WPARAM,LPARAM);

static BYTE *g_image;
static char *g_strings[512];
static int g_side,g_cases,g_count[2],g_serial,g_ipx,g_transport,g_reset,g_pending,g_timeout,g_host,g_screen,g_depth;
static int g_cancel,g_dialogMode,g_closeError,g_endReturn=1,g_dialogResult;
static UINT g_message;
static WPARAM g_command;
static MenuControl g_control;
typedef struct Event {DWORD kind,a,b,c,d,e,f;char text[256];} Event;
typedef struct Snapshot {
    int result,state,dirty,pending,error;
    DWORD dialog,receive,broadcast;
    BYTE serial,ipx,active,depth;
    char title[512],message[128];
    BYTE text[256];
} Snapshot;
static Event g_events[2][64];
static Event *Trace(int kind,DWORD a,DWORD b,DWORD c)
{
    Event *e;if(g_count[g_side]==64) Fail("Message trace overflow");
    e=&g_events[g_side][g_count[g_side]++];e->kind=kind;e->a=a;e->b=b;e->c=c;return e;
}
void TeardownTelephonyLine(void) {Trace(1,0,0,0);}
void __fastcall SendSessionDecrement(int client)
{
    Trace(2,client,0,0);*(int *)((g_side?g_abSessionRoster:g_image+0x97300)+0x100)=g_pending;
}
void __fastcall DecrementSessionCounter(int client,const void *packet) {Trace(3,client,(DWORD)packet,0);}
int __fastcall CheckNetworkTimeout(int client) {Trace(4,client,0,0);return g_timeout;}
void __fastcall BuildRosterStatus(int freeSlots,int status) {Trace(5,freeSlots,status,0);}
void __fastcall SwitchScreen(int screen) {Trace(6,screen,0,0);}
int __fastcall InitializeDialogState(MenuControl *control) {Trace(7,control!=0,control?control->nNextScreen:0,0);return 0;}
void __fastcall SetControlFont(HWND window) {Trace(8,(DWORD)window,0,0);}
void __fastcall CaptureJoystick(HWND window,UINT id) {Trace(9,(DWORD)window,id,0);}
void __fastcall ReleaseJoystick(UINT id) {Trace(10,id,0,0);}
int WINAPI closesocket(SOCKET socket) {Trace(11,socket,0,0);return g_closeError?SOCKET_ERROR:0;}
static HWND WINAPI Focus(void) {Trace(12,0,0,0);return (HWND)0x321;}
static HWND WINAPI SetFocusProbe(HWND window) {Trace(13,(DWORD)window,0,0);return (HWND)0x654;}
static HCURSOR WINAPI Cursor(HINSTANCE instance,LPCSTR id) {Trace(14,(DWORD)instance,(DWORD)id,0);return (HCURSOR)0x123;}
static HCURSOR WINAPI SetCursorProbe(HCURSOR cursor) {Trace(15,(DWORD)cursor,0,0);return 0;}
static int WINAPI CursorVisible(BOOL show) {Trace(16,show,0,0);return 1;}
static BOOL WINAPI Move(HWND window,int x,int y,int width,int height,BOOL repaint)
{
    Event *e=Trace(17,(DWORD)window,x,y);e->d=width;e->e=height;e->f=repaint;return 1;
}
static HWND WINAPI Item(HWND window,int id) {Trace(18,(DWORD)window,id,0);return (HWND)(0x1000+id);}
static BOOL WINAPI Text(HWND window,LPCSTR text) {strcpy(Trace(19,(DWORD)window,0,0)->text,text);return 1;}
static BOOL WINAPI Show(HWND window,int command) {Trace(20,(DWORD)window,command,0);return 1;}
static UINT WINAPI Timer(HWND window,UINT id,UINT delay,TIMERPROC callback)
{
    if(callback) Fail("Message timer unexpectedly has callback");Trace(21,(DWORD)window,id,delay);return id;
}
static BOOL WINAPI Kill(HWND window,UINT id) {Trace(22,(DWORD)window,id,0);return 1;}
static BOOL WINAPI End(HWND window,int result) {Trace(23,(DWORD)window,result,0);g_dialogResult=result;return g_endReturn;}
static int WINAPI Modal(HINSTANCE instance,LPCSTR resource,HWND owner,DLGPROC callback,LPARAM parameter)
{
    BOOL (CALLBACK *proc)(HWND,UINT,WPARAM,LPARAM)=(BOOL (CALLBACK *)(HWND,UINT,WPARAM,LPARAM))callback;
    BYTE *data=(BYTE *)parameter;
    Event *e=Trace(24,(DWORD)instance,(DWORD)resource,(DWORD)owner);
    if(instance || resource!=MAKEINTRESOURCE(200) || owner!=(HWND)0x456 ||
       callback!=(DLGPROC)(g_side?(BYTE *)MessageDialogProc:g_image+0x43490)) Fail("Wrong modal dialog arguments");
    e->d=data[0];strcpy(e->text,(char *)data+1);
    if(!g_dialogMode) return -1;
    g_dialogResult=-1;
    if(proc((HWND)0x789,WM_INITDIALOG,0,parameter)!=1) Fail("Dialog initialization return differs");
    if(g_dialogMode==1) proc((HWND)0x789,WM_COMMAND,3,0);
    else {
        if(g_dialogMode==3) proc((HWND)0x789,WM_COMMAND,0x10003,0);
        proc((HWND)0x789,WM_TIMER,99,0);
    }
    return g_dialogResult;
}
static void Hook(DWORD rva,void *fn) {g_image[rva]=0xe9;*(DWORD *)(g_image+rva+1)=(DWORD)fn-(DWORD)(g_image+rva+5);}
static void Import(DWORD rva,const char *name,void *fn) {*(void **)(g_image+rva)=fn;HookImport(name,fn);}
static void Seed(void)
{
    BYTE *roster=g_side?g_abSessionRoster:g_image+0x97300;
    g_count[g_side]=0;memset(g_events[g_side],0,sizeof(g_events[g_side]));memset(roster,0,0x108);roster[7]=(BYTE)g_host;
    *(int *)(roster+0x100)=91;g_control.nNextScreen=11;
    if(g_side) {
        g_bIsNetworkHost=(BYTE)g_serial;g_bHasJoinedNetwork=(BYTE)g_ipx;g_nNetworkTransport=g_transport;
        g_bDialogTimerActive=1;g_abLocalPlayer[0]=3;g_nNetworkState=0x76543201;g_nChatLogLines=6;g_dwNetworkError=73;
        memset(g_szChatLog,0,512);strcpy(g_szChatLog,"Chat");memset(g_szDlgMessage,0,128);strcpy(g_szDlgMessage,"Status");
        g_dwReceiveSocket=0x222;g_dwBroadcastSocket=0x333;g_hMessageDialog=(HWND)0x987;g_nDialogCursorDepth=(BYTE)g_depth;g_dwCurrentScreen=g_screen;
        memset(g_abMessageDialogBuffer,0xa5,256);
    } else {
        g_image[0xc5af9]=(BYTE)g_serial;g_image[0xc5b00]=(BYTE)g_ipx;*(int *)(g_image+0x6c4cc)=g_transport;
        g_image[0x972d0]=1;g_image[0xb8a10]=3;*(int *)(g_image+0x6c44c)=0x76543201;*(int *)(g_image+0x972f8)=6;*(int *)(g_image+0x9bd78)=73;
        memset(g_image+0xc58c0,0,512);strcpy((char *)g_image+0xc58c0,"Chat");memset(g_image+0xc5840,0,128);strcpy((char *)g_image+0xc5840,"Status");
        *(SOCKET *)(g_image+0x6e100)=0x222;*(SOCKET *)(g_image+0x6e108)=0x333;*(HWND *)(g_image+0x9bfdc)=(HWND)0x987;
        g_image[0x753e0]=(BYTE)g_depth;*(int *)(g_image+0x6a660)=g_screen;*(HWND *)(g_image+0x753dc)=(HWND)0x456;
        *(char ***)(g_image+0x75378)=g_strings;memset(g_image+0x9bdd8,0xa5,256);
    }
}
static void Run(int kind,Snapshot *s)
{
    BYTE text[32];Seed();memset(s,0,sizeof(*s));text[0]=(BYTE)g_cancel;strcpy((char *)text+1,"Direct message");
    if(kind==0) {
        if(g_side) CloseDialogSession(g_reset?(int)&g_control:0);else ((void (__fastcall *)(int))(g_image+0x31600))(g_reset?(int)&g_control:0);
    } else if(kind==1) {
        s->result=g_side?ShowMessageDialog((BYTE)g_cancel,"Wait %s %d", "for peers",g_pending):
            ((int (__cdecl *)(BYTE,const char *,...))(g_image+0x43410))((BYTE)g_cancel,"Wait %s %d","for peers",g_pending);
    } else {
        s->result=g_side?MessageDialogProc((HWND)0x789,g_message,g_command,(LPARAM)text):
            ((BOOL (CALLBACK *)(HWND,UINT,WPARAM,LPARAM))(g_image+0x43490))((HWND)0x789,g_message,g_command,(LPARAM)text);
    }
    s->pending=*(int *)((g_side?g_abSessionRoster:g_image+0x97300)+0x100);
    memcpy(s->title,g_side?(BYTE *)g_szChatLog:g_image+0xc58c0,512);memcpy(s->message,g_side?(BYTE *)g_szDlgMessage:g_image+0xc5840,128);
    memcpy(s->text,g_side?g_abMessageDialogBuffer:g_image+0x9bdd8,256);
    if(g_side) {
        s->state=g_nNetworkState;s->dirty=g_nChatLogLines;s->error=g_dwNetworkError;s->dialog=(DWORD)g_hMessageDialog;
        s->receive=g_dwReceiveSocket;s->broadcast=g_dwBroadcastSocket;s->serial=g_bIsNetworkHost;s->ipx=g_bHasJoinedNetwork;s->active=g_bDialogTimerActive;s->depth=g_nDialogCursorDepth;
    } else {
        s->state=*(int *)(g_image+0x6c44c);s->dirty=*(int *)(g_image+0x972f8);s->error=*(int *)(g_image+0x9bd78);s->dialog=*(DWORD *)(g_image+0x9bfdc);
        s->receive=*(DWORD *)(g_image+0x6e100);s->broadcast=*(DWORD *)(g_image+0x6e108);s->serial=g_image[0xc5af9];s->ipx=g_image[0xc5b00];s->active=g_image[0x972d0];s->depth=g_image[0x753e0];
    }
}
static void Check(int kind)
{
    Snapshot s[2];unsigned int i;g_side=0;Run(kind,s);g_side=1;Run(kind,s+1);
    if(memcmp(s,s+1,sizeof(*s)) || g_count[0]!=g_count[1] || memcmp(g_events[0],g_events[1],sizeof(g_events[0]))) {
        fprintf(stderr,"Message mismatch kind=%d serial=%d ipx=%d transport=%x reset=%d pending=%d timeout=%d host=%d screen=%d depth=%d cancel=%d mode=%d counts=%d/%d\n",
            kind,g_serial,g_ipx,g_transport,g_reset,g_pending,g_timeout,g_host,g_screen,g_depth,g_cancel,g_dialogMode,g_count[0],g_count[1]);
        for(i=0;i<sizeof(*s);++i) if(((BYTE *)s)[i]!=((BYTE *)(s+1))[i]) {fprintf(stderr,"snapshot %u: %x/%x\n",i,((BYTE *)s)[i],((BYTE *)(s+1))[i]);break;}
        for(i=0;i<sizeof(g_events[0]);++i) if(((BYTE *)g_events[0])[i]!=((BYTE *)g_events[1])[i]) {fprintf(stderr,"event %u: %x/%x\n",i,((BYTE *)g_events[0])[i],((BYTE *)g_events[1])[i]);break;}
        Fail("Message/session-end retail/C mismatch");
    }
    ++g_cases;
}
int main(int argc,char **argv)
{
    int net,i,j,k;static const int screens[]={-1,0,1,5,6,11};static const int pending[]={-1,0,1,7};
    static const UINT messages[]={WM_INITDIALOG,WM_COMMAND,WM_TIMER,WM_CLOSE,0,0xffffffff};
    static const DWORD commands[]={0,2,3,13,0x10003,0xffffffff};
    if(argc!=2) Fail("Usage: MESSAGEPROBE retail.exe");g_image=MapRetail(argv[1]);
    for(i=0;i<512;++i) g_strings[i]="";g_strings[0xcc]="Cancel";g_strings[0x1a3]="Waiting for disconnect";
    g_pLocaleStrings=g_strings;g_dwMainWindow=(HWND)0x456;
    Hook(0x102b0,TeardownTelephonyLine);Hook(0x31020,SendSessionDecrement);Hook(0x31740,DecrementSessionCounter);
    Hook(0x3b320,CheckNetworkTimeout);Hook(0x30290,BuildRosterStatus);Hook(0x21df0,SwitchScreen);Hook(0x30140,InitializeDialogState);
    Hook(0x23220,SetControlFont);Hook(0x1f430,CaptureJoystick);Hook(0x1f470,ReleaseJoystick);Hook(0x55d0e,closesocket);Hook(0x57bc0,vsprintf);
    Import(0xca8d4,"GetFocus",Focus);Import(0xca868,"SetFocus",SetFocusProbe);Import(0xca83c,"LoadCursorA",Cursor);Import(0xca8d0,"SetCursor",SetCursorProbe);
    Import(0xca914,"ShowCursor",CursorVisible);Import(0xca834,"MoveWindow",Move);Import(0xca90c,"GetDlgItem",Item);Import(0xca838,"SetWindowTextA",Text);
    Import(0xca82c,"ShowWindow",Show);Import(0xca8a8,"SetTimer",Timer);Import(0xca8ac,"KillTimer",Kill);Import(0xca8d8,"EndDialog",End);Import(0xca910,"DialogBoxParamA",Modal);
    for(net=0;net<4;++net) for(g_transport=NETWORK_TRANSPORT_TAPI;g_transport<=SESSION_UDP+1;++g_transport)
        for(g_reset=0;g_reset<2;++g_reset) for(i=0;i<4;++i) for(g_timeout=0;g_timeout<3;++g_timeout)
            for(g_host=0;g_host<2;++g_host) for(j=0;j<6;++j) for(g_closeError=0;g_closeError<2;++g_closeError) {
                g_serial=net&1;g_ipx=net>>1;g_pending=pending[i];g_screen=screens[j];g_depth=j&1;g_dialogMode=i;Check(0);
            }
    for(g_cancel=0;g_cancel<256;++g_cancel) for(g_dialogMode=0;g_dialogMode<4;++g_dialogMode)
        for(g_depth=0;g_depth<3;++g_depth) Check(1);
    for(g_cancel=0;g_cancel<2;++g_cancel) for(i=0;i<6;++i) for(j=0;j<6;++j) for(k=0;k<3;++k) {
        g_message=messages[i];g_command=commands[j];g_endReturn=k?0x123:0;Check(2);
    }
    printf("Message/session teardown: %d paired retail/C cases passed (Win32, transport and lobby-refresh boundaries controlled)\n",g_cases);return 0;
}
