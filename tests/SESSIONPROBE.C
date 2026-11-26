#include "RETAIL.H"
#include "../src/NETSESSION.H"
#include "../src/SCREENSTATE.H"
#include <stdarg.h>

BYTE g_abSessionRoster[0x108], g_abLocalPlayer[32], g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPeerConnected, g_dwSessionCounter, g_abClientCloseScheduled[8];
int g_nNetworkTransport, g_nChatLogLines;
char g_szChatLog[512], g_szDlgMessage[128];
int g_nNetworkTrafficEnabled;
char **g_pLocaleStrings;
HWND g_dwMainWindow;
MenuControl g_manoControls[6] = {
    {0,0,0,0,0,0,0,{0},0,1}, {0,0,0,0,0,0,0,{0},0,1},
    {0}, {0,0,0,0,0,0,0,{0},0,1}, {0,0,0,0,0,0,0,{0},0,1}, {0}
};

// Production definitions whose header prototypes now live in build-time records.
void __fastcall BuildRosterStatus(int nFree, int nStatus);
void __fastcall CreateRiderDataPacket(int nRecipient, DWORD dwClient);
void __fastcall HandleJoinPacket(struct JoinPacket *pPacket);
void __fastcall InitializeRiderDataSlot(int nClient);
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime);
void __fastcall RemoveDepartedClient(int nClient);
void __fastcall ScheduleClientCloseAfterAcks(int nClient, const void *pPacket);

// Production definitions whose header prototypes now live in build-time records.
int __fastcall InitializeDialogState(MenuControl *pControl);

static BYTE *g_image;
static char *g_strings[512];
static int g_side,g_cases,g_count[2],g_serial,g_ipx,g_mask,g_votes,g_client,g_mode,g_status,g_active,g_optional;
static int g_success=1,g_transport=SESSION_UDP,g_join,g_queue,g_pending=1;
static BYTE g_packet[20];
static int g_left;
typedef struct Event { DWORD kind,a,b,c; char text[128]; BYTE packet[64]; } Event;
typedef struct Snapshot {
    BYTE roster[0x108],flags[32],cleanup[8],packet[20],controls[sizeof(g_manoControls)],active,session,ready;
    WORD ports[8];
    int mode,status,state,dirty,setting1,setting2;
    char title[512],message[128];
    int result;
} Snapshot;
static Event g_events[2][64];

static Event *Trace(int kind,DWORD a,DWORD b,DWORD c)
{
    Event *e;
    if(g_count[g_side]==64) Fail("Session trace overflow");
    e=&g_events[g_side][g_count[g_side]++]; e->kind=kind;e->a=a;e->b=b;e->c=c;return e;
}
void __fastcall SetGameMode(int mode) {Trace(1,mode,0,0);}
void __fastcall SwitchScreen(int screen) {Trace(2,screen,0,0);}
void SelectRaceTrack(void) {Trace(3,0,0,0);}
void __cdecl UpdateDialogText(const char *format,...)
{
    va_list args; Event *e=Trace(4,0,0,0); va_start(args,format);vsprintf(e->text,format,args);va_end(args);
}
void __cdecl AppendChatLog(const char *format,...)
{
    va_list args; Event *e=Trace(5,0,0,0); va_start(args,format);vsprintf(e->text,format,args);va_end(args);
}
char *__fastcall FormatNumberedPlayerName(BYTE client)
{
    static char names[8][16]; sprintf(names[client],"Peer%d",client); Trace(6,client,0,0);return names[client];
}
void __fastcall RouteNetworkMessage(int client,DWORD tag,const void *data,DWORD size)
{
    Event *e=Trace(7,client,tag,size);
    DWORD defined=tag==3 ? 4+strlen((const char *)data+4)+1 : size;
    if(defined>size || size>64) Fail("Invalid session packet size"); memcpy(e->packet,data,defined);
}
int __fastcall SendNetworkMessage(int client,const void *data,DWORD tag,DWORD size,DWORD flags,void (__fastcall *callback)(int, const void *))
{
    Event *e=Trace(8,client,tag,size);
    if(flags!=1 || callback!=(void (__fastcall *)(int, const void *))(g_side ? (BYTE *)ScheduleClientCloseAfterAcks : g_image+0x31780)) Fail("Wrong rejection callback");
    memcpy(e->packet,data,size);return 1;
}
void __fastcall EndMessageDialog(int result) {Trace(9,result,0,0);}
void __fastcall ResetClientConnection(int client) {Trace(10,client,0,0);}
char __fastcall OpenNetworkSocket(const union PeerAddress *peer) {memcpy(Trace(11,0,0,0)->packet,peer,19);return (char)g_success;}
char __fastcall InitializeNetworkClient(int client,const union PeerAddress *peer) {memcpy(Trace(12,client,0,0)->packet,peer,19);return (char)g_success;}
void __fastcall GetLocalAddress(void *dest,char refresh) {Trace(13,refresh,0,0);memset(dest,0x52,16);}
char __fastcall SendBroadcastPacket(const char *packet,int size)
{
    DWORD defined=37+strlen(packet+37)+1; Event *e=Trace(14,size,0,0);
    if(size!=57 || defined>(DWORD)size) Fail("Wrong roster broadcast extent");memcpy(e->packet,packet,defined);return 1;
}
int __fastcall ReceiveUdpPacket(char *dest,DWORD size)
{
    Trace(15,size,0,0);if(!g_left--) return 0; memcpy(dest,g_packet,19);return 19;
}
static UINT WINAPI Timer(HWND window,UINT id,UINT interval,TIMERPROC callback)
{
    if(window!=(HWND)0x456 || callback!=(TIMERPROC)(g_side ? (BYTE *)RefreshRosterDialog : g_image+0x301e0)) Fail("Wrong roster timer callback");
    Trace(16,id,interval,0);return id;
}
static HCURSOR WINAPI Cursor(HINSTANCE instance,LPCSTR name) {Trace(17,(DWORD)instance,(DWORD)name,0);return (HCURSOR)0x123;}
static HCURSOR WINAPI SetCursorProbe(HCURSOR cursor) {Trace(18,(DWORD)cursor,0,0);return 0;}
static BOOL WINAPI Counter(LARGE_INTEGER *counter) {counter->LowPart=0x12345678;counter->HighPart=0;Trace(19,0,0,0);return 1;}
static BOOL WINAPI Post(HWND window,UINT message,WPARAM w,LPARAM l) {Trace(20,message,w,l);return 1;}
static void Hook(DWORD rva,void *fn) {g_image[rva]=0xe9;*(DWORD *)(g_image+rva+1)=(DWORD)fn-(DWORD)(g_image+rva+5);}
static void Seed(void)
{
    int i; BYTE *roster=g_side ? g_abSessionRoster : g_image+0x97300;
    BYTE *flags=g_side ? g_abLocalPlayer : g_image+0xb8a10;
    WORD *ports=g_side ? g_awClientAddressPorts : (WORD *)(g_image+0x972e8);
    g_count[g_side]=0;memset(g_events[g_side],0,sizeof(g_events[g_side]));g_left=g_queue;
    memset(roster,0,0x108);memset(flags,0,32);flags[0]=(BYTE)g_client;flags[1]=2;flags[2]=3;flags[5]=2;
    if(g_optional) strcpy((char *)flags+12,"Alias");
    for(i=0;i<8;++i) {roster[i*32+7]=(BYTE)((g_mask>>i)&1);roster[i*32+5]=(BYTE)((g_votes>>i)&1);roster[i*32+1]=(BYTE)i;roster[i*32+2]=3;
        if(g_optional) sprintf((char *)roster+i*32+12,"Rider%d",i);ports[i]=(WORD)(0x9000+i);}
    *(int *)(roster+0x100)=g_pending;
    for(i=0;i<20;++i) g_packet[i]=(BYTE)(i+10);g_packet[16]=(BYTE)g_join;
    if(g_side) {
        g_bIsNetworkHost=(BYTE)g_serial;g_bHasJoinedNetwork=(BYTE)g_ipx;g_nNetworkTransport=g_transport;
        g_nPendingRosterCheck=g_mode;g_nLobbyStatus=g_status;g_bDialogTimerActive=(BYTE)g_active;g_nNetworkState=0x76543201;
        g_bPeerConnected=0;g_dwSessionCounter=0;g_nChatLogLines=5;g_nNetworkBikerMode=0x12345678;g_nNetworkTrafficEnabled=0x24681357;
        memset(g_manoControls,0x93,sizeof(g_manoControls));memset(g_abClientCloseScheduled,0,8);
        memset(g_szChatLog,0,512);strcpy(g_szChatLog,"Chat");memset(g_szDlgMessage,0,128);strcpy(g_szDlgMessage,"Status");
        memset(g_szLocalHostName,0,80);if(g_optional&2) strcpy(g_szLocalHostName,"Host");
    } else {
        g_image[0xc5af9]=(BYTE)g_serial;g_image[0xc5b00]=(BYTE)g_ipx;*(int *)(g_image+0x6c4cc)=g_transport;
        *(int *)(g_image+0x6c4d0)=g_mode;*(int *)(g_image+0x6c448)=g_status;g_image[0x972d0]=(BYTE)g_active;*(int *)(g_image+0x6c44c)=0x76543201;
        g_image[0x972e0]=0;g_image[0x75428]=0;*(int *)(g_image+0x972f8)=5;*(int *)(g_image+0xb88f8)=0x12345678;*(int *)(g_image+0xb8484)=0x24681357;
        memset(g_image+0x6c938,0x93,sizeof(g_manoControls));memset(g_image+0x97830,0,8);
        memset(g_image+0xc58c0,0,512);strcpy((char *)g_image+0xc58c0,"Chat");memset(g_image+0xc5840,0,128);strcpy((char *)g_image+0xc5840,"Status");
        memset(g_image+0xc1220,0,80);if(g_optional&2) strcpy((char *)g_image+0xc1220,"Host");
        *(char ***)(g_image+0x75378)=g_strings;*(HWND *)(g_image+0x753dc)=(HWND)0x456;
    }
}
static void Run(int kind,Snapshot *s)
{
    MenuControl control;MenuControl *pControl=g_optional ? &control : 0;
    Seed();memset(s,0,sizeof(*s));memset(&control,0,sizeof(control));control.nNextScreen=-37;
    switch(kind) {
    case 0:if(g_side) InitializeRiderDataSlot(g_client);else ((void (__fastcall *)(int))(g_image+0x2fd70))(g_client);break;
    case 1:s->result=g_side ? InitializeDialogState(pControl) : ((int (__fastcall *)(MenuControl *))(g_image+0x30140))(pControl);break;
    case 2:if(g_side) CreateRiderDataPacket(g_client,g_client);else ((void (__fastcall *)(int,DWORD))(g_image+0x306e0))(g_client,g_client);break;
    case 3:if(g_side) ProcessRosterEvent();else ((void (*)(void))(g_image+0x307f0))();break;
    case 4:if(g_side) RemoveDepartedClient(g_client);else ((void (__fastcall *)(int))(g_image+0x310e0))(g_client);break;
    case 5:if(g_side) HandleJoinPacket((struct JoinPacket *)g_packet);else ((void (__fastcall *)(BYTE *))(g_image+0x30b30))(g_packet);break;
    case 6:if(g_side) BuildRosterStatus(g_client,g_status);else ((void (__fastcall *)(int,int))(g_image+0x30290))(g_client,g_status);break;
    case 7:if(g_side) RefreshRosterDialog((HWND)0x456,WM_TIMER,11,99);else ((void (CALLBACK *)(HWND,UINT,UINT,DWORD))(g_image+0x301e0))((HWND)0x456,WM_TIMER,11,99);break;
    case 8:if(g_side) ScheduleClientCloseAfterAcks(g_client,0);else ((void (__fastcall *)(int,const void *))(g_image+0x31780))(g_client,0);break;
    }
    memcpy(s->roster,g_side ? g_abSessionRoster : g_image+0x97300,0x108);memcpy(s->flags,g_side ? g_abLocalPlayer : g_image+0xb8a10,32);
    memcpy(s->ports,g_side ? (BYTE *)g_awClientAddressPorts : g_image+0x972e8,16);memcpy(s->cleanup,g_side ? g_abClientCloseScheduled : g_image+0x97830,8);
    memcpy(s->title,g_side ? (BYTE *)g_szChatLog : g_image+0xc58c0,512);memcpy(s->message,g_side ? (BYTE *)g_szDlgMessage : g_image+0xc5840,128);
    memcpy(s->packet,g_packet,20);
    if(g_side) {
        s->mode=g_nPendingRosterCheck;s->status=g_nLobbyStatus;s->state=g_nNetworkState;s->dirty=g_nChatLogLines;s->setting1=g_nNetworkBikerMode;s->setting2=g_nNetworkTrafficEnabled;
        s->active=g_bDialogTimerActive;s->session=g_dwSessionCounter;s->ready=g_bPeerConnected;
        memcpy(s->controls,g_manoControls,sizeof(s->controls));
    } else {
        s->mode=*(int *)(g_image+0x6c4d0);s->status=*(int *)(g_image+0x6c448);s->state=*(int *)(g_image+0x6c44c);s->dirty=*(int *)(g_image+0x972f8);
        s->setting1=*(int *)(g_image+0xb88f8);s->setting2=*(int *)(g_image+0xb8484);s->active=g_image[0x972d0];s->session=g_image[0x75428];s->ready=g_image[0x972e0];
        memcpy(s->controls,g_image+0x6c938,sizeof(s->controls));
    }
}
static void Check(int kind)
{
    Snapshot s[2];unsigned int i;g_side=0;Run(kind,s);g_side=1;Run(kind,s+1);
    if(memcmp(s,s+1,sizeof(*s)) || g_count[0]!=g_count[1] || memcmp(g_events[0],g_events[1],sizeof(g_events[0]))) {
        fprintf(stderr,"Session mismatch kind=%d mask=%x votes=%x serial=%d ipx=%d mode=%d status=%d active=%d client=%d optional=%d counts=%d/%d\n",
            kind,g_mask,g_votes,g_serial,g_ipx,g_mode,g_status,g_active,g_client,g_optional,g_count[0],g_count[1]);
        for(i=0;i<sizeof(*s);++i) if(((BYTE *)s)[i]!=((BYTE *)(s+1))[i]) {fprintf(stderr,"snapshot %u: %x/%x\n",i,((BYTE *)s)[i],((BYTE *)(s+1))[i]);break;}
        for(i=0;i<sizeof(g_events[0]);++i) if(((BYTE *)g_events[0])[i]!=((BYTE *)g_events[1])[i]) {fprintf(stderr,"event %u: %x/%x\n",i,((BYTE *)g_events[0])[i],((BYTE *)g_events[1])[i]);break;}
        Fail("Session retail/C mismatch");
    }
    ++g_cases;
}
int main(int argc,char **argv)
{
    int i,kind,scenario; if(argc!=2) Fail("Usage: SESSIONPROBE retail.exe");g_image=MapRetail(argv[1]);
    for(i=0;i<6;++i) if(g_manoControls[i].bEnabled!=g_image[0x6c960+i*sizeof(MenuControl)]) Fail("Lobby enabled-byte image mismatch");
    for(i=0;i<512;++i) g_strings[i]="Track";
    g_strings[0x138]="Ready %d/%d";g_strings[0x187]="Alone %d";g_strings[0xdf]="Players %d free %d";
    g_strings[0x188]="Full %d";g_strings[0x198]="%s voted %s";g_pLocaleStrings=g_strings;g_dwMainWindow=(HWND)0x456;
    Hook(0x44fb0,SetGameMode);Hook(0x21df0,SwitchScreen);Hook(0x308d0,SelectRaceTrack);Hook(0x2fa30,UpdateDialogText);
    Hook(0x2f920,AppendChatLog);Hook(0x1c030,FormatNumberedPlayerName);Hook(0x30530,RouteNetworkMessage);Hook(0x1a90,SendNetworkMessage);
    Hook(0x435f0,EndMessageDialog);Hook(0x3b280,ResetClientConnection);Hook(0x41ea0,OpenNetworkSocket);Hook(0x42070,InitializeNetworkClient);
    Hook(0x421e0,GetLocalAddress);Hook(0x42330,SendBroadcastPacket);Hook(0x41d00,ReceiveUdpPacket);
    *(void **)(g_image+0xca8a8)=Timer;HookImport("SetTimer",Timer);*(void **)(g_image+0xca83c)=Cursor;HookImport("LoadCursorA",Cursor);
    *(void **)(g_image+0xca8d0)=SetCursorProbe;HookImport("SetCursor",SetCursorProbe);
    *(void **)(g_image+0xca6c4)=Counter;HookImport("QueryPerformanceCounter",Counter);*(void **)(g_image+0xca884)=Post;HookImport("PostMessageA",Post);
    for(g_client=0;g_client<8;++g_client) for(g_optional=0;g_optional<4;++g_optional) {Check(0);Check(2);Check(6);}
    for(g_mask=0;g_mask<256;++g_mask) for(scenario=0;scenario<8;++scenario) for(g_client=0;g_client<8;++g_client) {
        g_votes=scenario&1 ? g_mask : ~g_mask;g_serial=scenario&2 ? 1 : 0;g_ipx=scenario&4 ? 1 : 0;
        g_mode=g_client&3;g_status=(g_client>>1)&3;g_active=g_client&1;g_optional=(g_client>>1)&3;
        g_success=scenario&1;g_join=scenario&4 ? 0 : 3;g_queue=scenario&1;g_transport=g_client&1 ? NETWORK_TRANSPORT_TAPI : SESSION_UDP;
        for(kind=1;kind<=7;++kind) if(kind!=2 && kind!=6) Check(kind);
    }
    for(g_client=0;g_client<8;++g_client) for(g_pending=-1;g_pending<4;++g_pending) Check(8);
    g_mask=255;g_votes=255;g_active=0;g_transport=SESSION_UDP;
    for(g_serial=0;g_serial<256;++g_serial) {g_ipx=g_serial^0x80;Check(1);}
    printf("Session roster: %d paired retail/C cases passed (UI, enqueue, socket and transport-reset boundaries controlled)\n",g_cases);return 0;
}
