#include "RETAIL.H"
#include "../src/ROSTERUI.H"
#include <stdarg.h>

HWND g_dwMainWindow = (HWND)0x1234, g_hActiveDialog;
int g_nNetworkTransport;
char g_szIntFormat[] = "%d", g_szEmpty[1];
static char g_text[512][48], *g_strings[512];
char **g_pLocaleStrings = g_strings;
static BYTE *g_retail;
static int g_side, g_kind, g_case, g_count, g_allocCount, g_freeCount, g_testing;
static int g_events[4096], g_freed[32];
static DWORD g_heap[16][32];
static RosterNode g_nodes[3];
static IpxHostNode g_hosts[3];
static RosterPacket g_packet;
static IpxHostRecord g_host;
static NM_LISTVIEW g_notify;
static LV_DISPINFO g_display;
static char g_displayText[64], g_name[64];
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail + (a) - 0x400000)))

static void Event(int value)
{
    if (g_count == 4096) Fail("Roster trace overflow");
    g_events[g_count++] = value;
}
static int Text(const char *text)
{
    unsigned hash = 0;
    if ((DWORD)text < 0x1000) return (int)text;
    while (*text) hash = hash * 33 + (BYTE)*text++;
    return hash;
}
static void Bytes(const void *data, unsigned size)
{
    unsigned i;
    for (i = 0; i < size; ++i) Event(((const BYTE *)data)[i]);
}
void *malloc(size_t size)
{
    if (!g_testing) return HeapAlloc(GetProcessHeap(), 0, size);
    Event(1); Event(size);
    if (g_case % 11 == 0) return 0;
    if (g_allocCount == 16 || size > sizeof(g_heap[0])) Fail("Unexpected roster allocation");
    return g_heap[g_allocCount++];
}
void free(void *data)
{
    if (!g_testing) { if (data) HeapFree(GetProcessHeap(), 0, data); return; }
    Event(2); Event((int)data);
    if (g_freeCount == 32) Fail("Unexpected roster free count");
    g_freed[g_freeCount++] = (int)data;
}
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Import(const char *name, void *function)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_retail + ((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_retail + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; dll->Name; ++dll) {
        DWORD *names = (DWORD *)(g_retail + (DWORD)dll->OriginalFirstThunk);
        DWORD *slots = (DWORD *)(g_retail + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) if (!(*names & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail + *names + 2), name)) {
            *slots = (DWORD)function; HookImport(name, function); return;
        }
    }
    Fail("Roster import absent");
}
static HWND WINAPI Item(HWND hWnd, int id) { Event(3); Event((int)hWnd); Event(id); return (HWND)(0x2000 + id); }
static BOOL WINAPI Enable(HWND hWnd, BOOL enabled) { Event(4); Event((int)hWnd); Event(enabled); return TRUE; }
static UINT WINAPI Timer(HWND hWnd, UINT id, UINT delay, TIMERPROC callback)
{
    Event(5); Event((int)hWnd); Event(id); Event(delay);
    if ((void *)callback != (g_side ? (void *)RosterTimerCallback : (void *)(g_retail + 0x16e80))) Fail("Roster timer callback differs");
    return 77;
}
static BOOL WINAPI Kill(HWND hWnd, UINT id) { Event(6); Event((int)hWnd); Event(id); return TRUE; }
static HWND WINAPI Focus(HWND hWnd) { Event(7); Event((int)hWnd); return 0; }
static BOOL WINAPI Radio(HWND hWnd, int first, int last, int id)
{ Event(8); Event((int)hWnd); Event(first); Event(last); Event(id); return TRUE; }
static LRESULT WINAPI Message(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    LV_COLUMN *column;
    LV_ITEM *item;
    LV_FINDINFO *find;
    const char *text;
    Event(9); Event((int)hWnd); Event(message); Event(wParam);
    switch (message) {
    case LVM_INSERTCOLUMN:
        column = (LV_COLUMN *)lParam;
        Event(column->mask); Event(column->fmt); Event(column->cx); Event(column->iSubItem); Event(Text(column->pszText));
        return wParam;
    case LVM_FINDITEM:
        find = (LV_FINDINFO *)lParam; Event(find->flags); Event(find->lParam);
        return g_case % 7 == 0 ? -1 : g_case % 3;
    case LVM_INSERTITEM:
    case LVM_SETITEM:
        item = (LV_ITEM *)lParam; Event(item->mask); Event(item->iSubItem); Event(item->pszText == (char *)0x25 ? 0x25 : Text(item->pszText));
        if (message == LVM_INSERTITEM) { Event(item->iItem); Event(item->lParam); }
        return 1;
    case LVM_SORTITEMS:
        if ((void *)lParam != (g_side ? (void *)CompareRosterEntries : (void *)(g_retail + 0x18000))) Fail("Roster sort callback differs");
        return TRUE;
    case CB_ADDSTRING: Event(Text((const char *)lParam)); return g_case % 3;
    case CB_FINDSTRING: Event(Text((const char *)lParam)); return g_case % 5 == 0 ? -1 : g_case % 3;
    case CB_DELETESTRING: Event(lParam); return (g_case / 3) % 4;
    case WM_SETTEXT: Event(Text((const char *)lParam)); return TRUE;
    case WM_GETTEXT:
        if ((int)hWnd == 0x2000 + HOST_NETWORK) text = g_host.szNetwork;
        else if ((int)hWnd == 0x2000 + HOST_NODE) text = g_host.szNode;
        else text = g_host.szName;
        if (!wParam) return 0;
        strncpy((char *)lParam, text, wParam - 1); ((char *)lParam)[wParam - 1] = 0;
        return strlen((const char *)lParam);
    default: Event(lParam); return 1;
    }
}
static LRESULT WINAPI ItemMessage(HWND hWnd, int id, UINT message, WPARAM wParam, LPARAM lParam)
{
    Event(10); Event((int)hWnd); Event(id);
    return Message((HWND)(0x2000 + id), message, wParam, lParam);
}
static BOOL WINAPI WindowText(HWND hWnd, LPCSTR text) { Event(11); Event((int)hWnd); Event(Text(text)); return TRUE; }
static BOOL WINAPI Move(HWND hWnd, int x, int y, int width, int height, BOOL repaint)
{ Event(12); Event((int)hWnd); Event(x); Event(y); Event(width); Event(height); Event(repaint); return TRUE; }
static BOOL WINAPI Show(HWND hWnd, int show) { Event(13); Event((int)hWnd); Event(show); return TRUE; }
static BOOL WINAPI End(HWND hWnd, int result) { Event(14); Event((int)hWnd); Event(result); return TRUE; }
static int WINAPI Box(HWND hWnd, LPCSTR text, LPCSTR caption, UINT type)
{ Event(15); Event((int)hWnd); Event(Text(text)); Event(Text(caption)); Event(type); return g_case & 1 ? IDOK : IDCANCEL; }
static int WINAPI Dialog(HINSTANCE instance, LPCSTR resource, HWND parent, DLGPROC callback, LPARAM param)
{
    Event(16); Event((int)instance); Event((int)resource); Event((int)parent); Event(param);
    if ((void *)callback != (g_side ? (void *)HostEntryDialogProc : (void *)(g_retail + 0x178b0))) Fail("Host editor callback differs");
    if (g_case & 1) {
        memcpy(g_side ? (void *)&g_CurrentIpxHostEdit : (void *)(g_retail + 0x82b88), &g_host, sizeof(g_host));
        return IDOK;
    }
    return IDCANCEL;
}
void __fastcall SetControlFont(HWND hWnd) { Event(17); Event((int)hWnd); }
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{ Event(18); Event(Text(caption)); Event(Text(format)); }
char CloseBroadcastSocket(void) { Event(19); return 1; }
char __fastcall ReceiveBroadcastPacket(char *data, int size)
{
    Event(20); Event(size);
    if (size != sizeof(g_packet)) Fail("Roster receive width differs");
    memcpy(data, &g_packet, size); return (char)(g_case % 4 ? 0x80 : 0);
}
void __fastcall DecodeHexString(char *out, const char *text, int count)
{
    int i; unsigned value;
    Event(21); Event(Text(text)); Event(count);
    for (i = 0; i < count; ++i) { sscanf(text + i * 2, "%2x", &value); out[i] = (char)value; }
}
char *__stdcall FormatNetworkAddress(struct sockaddr address) { Event(22); Bytes(&address, 16); return g_name; }

static LONG WINAPI OpenKey(HKEY key, LPCSTR name, DWORD reserved, REGSAM access, PHKEY out)
{
    unsigned index;
    Event(23); Event((int)key); Event(Text(name)); Event(reserved); Event(access);
    if (key == HKEY_LOCAL_MACHINE) {
        if (g_case % 7 == 1) return ERROR_ACCESS_DENIED;
        *out = (HKEY)0x100; return 0;
    }
    if (key == (HKEY)0x100) {
        if (g_case % 7 == 2) return ERROR_ACCESS_DENIED;
        *out = (HKEY)0x200; return 0;
    }
    if (sscanf(name, "Entry%u", &index) != 1) Fail("Unexpected host registry key");
    if (g_case % 7 == 3 || ((g_kind == 16 || g_kind == 20) && index >= (unsigned)(g_case % 3))) return ERROR_FILE_NOT_FOUND;
    *out = (HKEY)(0x300 + index); return 0;
}
static LONG WINAPI CreateKey(HKEY key, LPCSTR name, DWORD reserved, LPSTR className, DWORD options, REGSAM access,
                             LPSECURITY_ATTRIBUTES security, PHKEY out, LPDWORD disposition)
{
    Event(24); Event((int)key); Event(Text(name)); Event(reserved); Event(Text(className));
    Event(options); Event(access); Event((int)security); Event((int)disposition);
    if (g_case % 7 == 4) return ERROR_ACCESS_DENIED;
    *out = key == (HKEY)0x100 ? (HKEY)0x200 : (HKEY)0x333;
    return 0;
}
static LONG WINAPI Query(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size)
{
    const char *text;
    Event(25); Event((int)key); Event(Text(name)); Event((int)reserved); Event((int)type); Event(*size);
    memset(data, 0, *size);
    if (!strcmp(name, "Reconnect")) text = "Entry0001";
    else if (!strcmp(name, "Name")) text = "Paired host";
    else if (!strcmp(name, "Net")) text = "01234567";
    else if (!strcmp(name, "Node")) text = "0123456789ab";
    else { Fail("Unexpected host registry value"); return 0; }
    strcpy((char *)data, text); *size = strlen(text) + 1;
    return 0;
}
static LONG WINAPI EnumKey(HKEY key, DWORD index, LPSTR name, LPDWORD size, LPDWORD reserved,
                           LPSTR className, LPDWORD classSize, PFILETIME time)
{
    Event(26); Event((int)key); Event(index); Event(*size); Event((int)reserved);
    Event((int)className); Event((int)classSize); Event((int)time);
    if (index >= (DWORD)(g_case % 4)) return ERROR_NO_MORE_ITEMS;
    memset(name, 0, *size); sprintf(name, "Entry%04lu", index); *size = strlen(name); return 0;
}
static LONG WINAPI SetValue(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE *data, DWORD size)
{
    Event(27); Event((int)key); Event(Text(name)); Event(reserved); Event(type); Event(size); Bytes(data, size);
    return g_case & 4 ? ERROR_ACCESS_DENIED : 0;
}
static LONG WINAPI CloseKey(HKEY key) { Event(28); Event((int)key); return 0; }
static LONG WINAPI DeleteKey(HKEY key, LPCSTR name) { Event(29); Event((int)key); Event(Text(name)); return 0; }

static struct Result {
    int result, count, events[4096], allocCount, freeCount, freed[32];
    int radio, enabled, selected, listWindow, editorWindow, hostCount, nodeCount;
    IpxHostRecord selectedHost, hosts[16];
    RosterPacket selectedPacket, nodes[16];
    char display[64], inputNetwork[10], inputNode[14];
} g_result[2];
static void HostCopy(IpxHostRecord *out, const IpxHostRecord *in)
{
    memset(out, 0, sizeof(*out));
    strcpy(out->szKey, in->szKey); strcpy(out->szName, in->szName);
    strcpy(out->szNetwork, in->szNetwork); strcpy(out->szNode, in->szNode);
}
static void Reset(void)
{
    static const char *nets[] = {"", "0", "1", "aBcD", "ffffffff", "12345678", "xyz", "-1", "12 3", "00"};
    static const char *nodes[] = {"", "0", "1", "123456789abc", "aBcDeF", "xyz", "+1", "ffff"};
    int i, j;
    g_testing = 0; g_count = g_allocCount = g_freeCount = 0;
    memset(g_events, 0, sizeof(g_events)); memset(g_freed, 0, sizeof(g_freed)); memset(g_heap, 0xcd, sizeof(g_heap));
    memset(g_nodes, 0, sizeof(g_nodes)); memset(g_hosts, 0, sizeof(g_hosts));
    for (i = 0; i < 3; ++i) {
        for (j = 0; j < 16; ++j) g_nodes[i].packet.abAddress[j] = (BYTE)(i * 31 + j);
        sprintf(g_nodes[i].packet.szName, "Rider%d", i);
        g_nodes[i].packet.bLevel = (BYTE)(g_case + i); g_nodes[i].packet.bFreeSlots = (BYTE)(8 - i);
        g_nodes[i].packet.bStatus = (BYTE)((g_case + i) % 4); g_nodes[i].packet.bMode = (BYTE)(i % 3); g_nodes[i].packet.bCars = (BYTE)(i % 2);
        g_nodes[i].pNext = i == 2 ? 0 : &g_nodes[i + 1];
        sprintf(g_hosts[i].host.szKey, "Entry%04d", i); sprintf(g_hosts[i].host.szName, "Host%d", i);
        strcpy(g_hosts[i].host.szNetwork, "12345678"); strcpy(g_hosts[i].host.szNode, "abcdef012345");
        g_hosts[i].pNext = i == 2 ? 0 : &g_hosts[i + 1];
    }
    g_packet = g_nodes[0].packet;
    for (j = 0; j < 16; ++j) g_packet.abAddress[j] = (BYTE)((g_case % 5) * 31 + j);
    strcpy(g_packet.szName, "Update"); g_packet.bStatus = (BYTE)(g_case % 4);
    g_host = g_hosts[0].host;
    sprintf(g_host.szName, "Host%d", g_case % 4);
    if (g_kind == 7 || g_kind == 19) {
        strcpy(g_host.szNetwork, nets[g_case % 10]); strcpy(g_host.szNode, nodes[(g_case / 10) % 8]);
        if (g_case % 17 == 0) g_host.szName[0] = 0;
    }
    strcpy(g_name, g_host.szName);
    g_pIpxHostHead = g_case % 5 == 0 ? 0 : g_hosts;
    g_pRosterHead = g_case % 5 == 0 ? 0 : g_nodes;
    g_pSelectedRosterNode = g_case & 1 ? &g_nodes[1] : 0;
    g_bHaveIpxHosts = (BYTE)(g_case % 3); g_nRosterHostFindMode = g_case % 3 == 0 ? 0 : (g_case & 1 ? ROSTER_MANUAL : ROSTER_DISCOVER);
    g_CurrentIpxHostEdit = g_hosts[1].host; g_hRosterListView = (HWND)0x3456; g_hActiveDialog = (HWND)0x4567;
    memset(&g_SelectedHostEntry, 0x56, sizeof(g_SelectedHostEntry)); g_nNetworkTransport = g_case & 2 ? ROSTER_IPX : SESSION_UDP;
    *(void **)(g_retail + 0x82b70) = g_pIpxHostHead; g_retail[0x82b74] = g_bHaveIpxHosts;
    *(void **)(g_retail + 0x82b78) = g_pSelectedRosterNode; *(void **)(g_retail + 0x82b7c) = g_pRosterHead;
    *(int *)(g_retail + 0x82b80) = g_nRosterHostFindMode; memcpy(g_retail + 0x82b88, &g_CurrentIpxHostEdit, sizeof(g_CurrentIpxHostEdit));
    *(HWND *)(g_retail + 0x82bf0) = g_hRosterListView; *(HWND *)(g_retail + 0xba17c) = g_hActiveDialog;
    memcpy(g_retail + 0xc5ac0, &g_SelectedHostEntry, sizeof(g_SelectedHostEntry));
    *(int *)(g_retail + 0x6c4cc) = g_nNetworkTransport;
    *(HWND *)(g_retail + 0x753dc) = g_dwMainWindow; *(char ***)(g_retail + 0x75378) = g_pLocaleStrings;
    memset(&g_notify, 0, sizeof(g_notify)); g_notify.hdr.hwndFrom = (HWND)0x5678;
    g_notify.iSubItem = g_case % 6; g_notify.uChanged = g_case & 4 ? LVIF_STATE : LVIF_TEXT;
    g_notify.lParam = g_case & 1 ? (LPARAM)&g_nodes[1] : 0;
    memset(&g_display, 0, sizeof(g_display)); memset(g_displayText, 0, sizeof(g_displayText));
    g_display.hdr.code = LVN_GETDISPINFO; g_display.item.mask = g_case & 8 ? LVIF_TEXT : 0;
    g_display.item.iSubItem = g_case % 7; g_display.item.lParam = (LPARAM)&g_nodes[0];
    g_display.item.pszText = g_displayText;
    g_testing = 1;
}
static int Invoke(void)
{
    static DWORD addresses[] = {0x416690,0x4167c0,0x4167f0,0x417fd0,0x417fa0,0x418000,0x417590,0x417ba0,0x416c20,0x416eb0,0x416fb0,0x416890,0x416820,0x416e80,0x416910,0x416b40,0x416cb0,0x4175e0,0x417710,0x4178b0,0x417220,0x417d60,0x417d60};
    static int commands[] = {IDOK,IDCANCEL,ROSTER_DISCOVER,ROSTER_MANUAL,HOST_COMBO,HOST_ADD,HOST_EDIT,HOST_DELETE,777};
    static UINT notifications[] = {LVN_COLUMNCLICK,LVN_DELETEALLITEMS,LVN_ITEMCHANGED,NM_DBLCLK,0};
    void *f = g_retail + addresses[g_kind] - 0x400000;
    HWND h = (HWND)0x1234;
    int index = g_case % 3, result = 0;
    IpxHostRecord *host;
    UINT message;
    switch (g_kind) {
    case 0: if (g_side) ProcessRosterEntry(&g_packet); else ((void (__fastcall *)(const RosterPacket *))f)(&g_packet); break;
    case 1: result = (int)(g_side ? CreateRosterNode(&g_packet) : ((RosterNode *(__fastcall *)(const RosterPacket *))f)(&g_packet)); break;
    case 2: if (g_side) RemoveRosterNode(g_nodes+index,index?g_nodes+index-1:0); else ((void (__fastcall *)(RosterNode *,RosterNode *))f)(g_nodes+index,index?g_nodes+index-1:0); break;
    case 3: if (g_side) FreeRosterList(); else ((void (*)(void))f)(); break;
    case 4: if (g_side) FreeIpxHostList(); else ((void (*)(void))f)(); break;
    case 5: result = g_side ? CompareRosterEntries((LPARAM)&g_nodes[0],(LPARAM)&g_nodes[1],g_case%6) : ((int (CALLBACK *)(LPARAM,LPARAM,LPARAM))f)((LPARAM)&g_nodes[0],(LPARAM)&g_nodes[1],g_case%6); break;
    case 6: result = (int)(g_side ? FindIpxHostEntry(g_name) : ((IpxHostNode *(__fastcall *)(const char *))f)(g_name)); break;
    case 7: result = g_side ? ValidateIpxAddress(&g_host) : ((char (__fastcall *)(IpxHostRecord *))f)(&g_host); break;
    case 8: if (g_side) UpdateRosterControls(h,(BYTE)(g_case%3)); else ((void (__fastcall *)(HWND,BYTE))f)(h,(BYTE)(g_case%3)); break;
    case 9: if (g_side) UpdateRosterButtons(h,ROSTER_DISCOVER+index); else ((void (__fastcall *)(HWND,int))f)(h,ROSTER_DISCOVER+index); break;
    case 10: result = (int)(g_side ? CreateRosterListView(h,g_nNetworkTransport) : ((HWND (__fastcall *)(HWND,int))f)(h,g_nNetworkTransport)); break;
    case 11: result = g_side ? InitRosterDialog(h,0xabcdef,g_nNetworkTransport) : ((BOOL (__fastcall *)(HWND,WPARAM,int))f)(h,0xabcdef,g_nNetworkTransport); break;
    case 12:
        message = index == 0 ? WM_INITDIALOG : (index == 1 ? WM_NOTIFY : WM_COMMAND);
        result = g_side ? RosterDialogProc(h,message,0xabcd0000|IDCANCEL,index==0?g_nNetworkTransport:(LPARAM)&g_display) :
            ((DLGPROC)f)(h,message,0xabcd0000|IDCANCEL,index==0?g_nNetworkTransport:(LPARAM)&g_display);
        break;
    case 13: if (g_side) RosterTimerCallback(h,1,2,3); else ((TIMERPROC)f)(h,1,2,3); break;
    case 14: if (g_side) LoadIpxHosts(h); else ((void (__fastcall *)(HWND))f)(h); break;
    case 15:
        host = index==0 ? 0 : (index==1 ? &g_host : (g_side ? &g_CurrentIpxHostEdit : (IpxHostRecord *)(g_retail+0x82b88)));
        if (g_side) SaveRosterConfig(h,host); else ((void (__fastcall *)(HWND,const IpxHostRecord *))f)(h,host);
        break;
    case 16: result = g_side ? CreateIpxHostEntry(h,&g_host,(char)(g_case&1)) : ((LRESULT (__fastcall *)(HWND,IpxHostRecord *,char))f)(h,&g_host,(char)(g_case&1)); break;
    case 17: if (g_side) SaveIpxHostEntry(g_name); else ((void (__fastcall *)(const char *))f)(g_name); break;
    case 18: if (g_side) DeleteRosterEntry(h,g_name); else ((void (__fastcall *)(HWND,const char *))f)(h,g_name); break;
    case 19:
        message = g_case%4 < 2 ? WM_INITDIALOG : WM_COMMAND;
        result = g_side ? HostEntryDialogProc(h,message,g_case%4==2?IDOK:IDCANCEL,g_case&1) : ((DLGPROC)f)(h,message,g_case%4==2?IDOK:IDCANCEL,g_case&1);
        break;
    case 20:
        index = commands[g_case%9];
        result = g_side ? HandleRosterCommand(h,index,0xabcdef,g_case&8?CBN_SELENDOK:CBN_SELCHANGE) :
            ((BOOL (__fastcall *)(HWND,int,LPARAM,int))f)(h,index,0xabcdef,g_case&8?CBN_SELENDOK:CBN_SELCHANGE);
        break;
    case 21:
        g_notify.hdr.code = notifications[g_case%5];
        result = g_side ? HandleRosterNotify(h,0xabcdef,&g_notify.hdr) : ((BOOL (__fastcall *)(HWND,WPARAM,NMHDR *))f)(h,0xabcdef,&g_notify.hdr);
        break;
    case 22: result = g_side ? HandleRosterNotify(h,0xabcdef,&g_display.hdr) : ((BOOL (__fastcall *)(HWND,WPARAM,NMHDR *))f)(h,0xabcdef,&g_display.hdr); break;
    }
    return result;
}
static void Capture(int value)
{
    struct Result *out = &g_result[g_side];
    RosterNode *node;
    IpxHostNode *host;
    g_testing = 0;
    memset(out, 0, sizeof(*out)); out->result=value; out->count=g_count;
    memcpy(out->events,g_events,sizeof(g_events)); out->allocCount=g_allocCount; out->freeCount=g_freeCount;
    memcpy(out->freed,g_freed,sizeof(g_freed));
    out->radio=ACTIVE(int,g_nRosterHostFindMode,0x482b80); out->enabled=ACTIVE(BYTE,g_bHaveIpxHosts,0x482b74);
    out->selected=(int)ACTIVE(RosterNode *,g_pSelectedRosterNode,0x482b78);
    out->listWindow=(int)ACTIVE(HWND,g_hRosterListView,0x482bf0); out->editorWindow=(int)ACTIVE(HWND,g_hActiveDialog,0x4ba17c);
    HostCopy(&out->selectedHost,g_side?&g_CurrentIpxHostEdit:(IpxHostRecord *)(g_retail+0x82b88));
    memcpy(&out->selectedPacket,g_side?(void *)&g_SelectedHostEntry:(void *)(g_retail+0xc5ac0),sizeof(g_SelectedHostEntry));
    for(node=ACTIVE(RosterNode *,g_pRosterHead,0x482b7c);node;node=node->pNext) {
        if(out->nodeCount==16)Fail("Roster list cycle");out->nodes[out->nodeCount++]=node->packet;
    }
    for(host=ACTIVE(IpxHostNode *,g_pIpxHostHead,0x482b70);host;host=host->pNext) {
        if(out->hostCount==16)Fail("Host list cycle");HostCopy(&out->hosts[out->hostCount++],&host->host);
    }
    strcpy(out->display,g_display.item.pszText); strcpy(out->inputNetwork,g_host.szNetwork); strcpy(out->inputNode,g_host.szNode);
}
static void Tables(void)
{
    if(memcmp(g_aIpxRosterLayout,g_retail+0x67bb8,sizeof(g_aIpxRosterLayout)) ||
       memcmp(g_aTcpIpRosterLayout,g_retail+0x67c98,sizeof(g_aTcpIpRosterLayout)) ||
       memcmp(g_aHostEntryLayout,g_retail+0x67d78,sizeof(g_aHostEntryLayout)) ||
       memcmp(g_anRosterStatusLocaleIds,g_retail+0x67b90,sizeof(g_anRosterStatusLocaleIds)) ||
       memcmp(g_anRosterCarsLocaleIds,g_retail+0x67ba0,sizeof(g_anRosterCarsLocaleIds)) ||
       memcmp(g_anRosterAiBikersLocaleIds,g_retail+0x67ba8,sizeof(g_anRosterAiBikersLocaleIds))) Fail("Roster image tables differ");
}
static void Resources(const char *original, const char *rebuilt)
{
    HMODULE images[2]; HRSRC resources[2]; HGLOBAL data[2]; DWORD sizes[2]; int i,j;
    static int ids[]={ROSTER_DIALOG,HOST_ENTRY_DIALOG};
    images[0]=LoadLibraryEx(original,0,LOAD_LIBRARY_AS_DATAFILE); images[1]=LoadLibraryEx(rebuilt,0,LOAD_LIBRARY_AS_DATAFILE);
    if(!images[0]||!images[1])Fail("Cannot map dialog resources");
    for(i=0;i<2;++i) {
        for(j=0;j<2;++j) {
            resources[j]=FindResource(images[j],MAKEINTRESOURCE(ids[i]),RT_DIALOG);
            if(!resources[j])Fail("Roster dialog resource missing");
            sizes[j]=SizeofResource(images[j],resources[j]); data[j]=LoadResource(images[j],resources[j]);
        }
        if(sizes[0]!=sizes[1] || memcmp(LockResource(data[0]),LockResource(data[1]),sizes[0]))Fail("Roster dialog resource differs");
        printf("RT_DIALOG %d: %lu exact bytes\n",ids[i],sizes[0]);
    }
    FreeLibrary(images[0]);FreeLibrary(images[1]);
}
int main(int argc, char **argv)
{
    int i,tests=0;
    if(argc!=3)Fail("Usage: ROSTERPROBE original.exe rebuilt.exe");
    Resources(argv[1],argv[2]); g_retail=MapRetail(argv[1]); Tables();
    for(i=0;i<512;++i) { sprintf(g_text[i],i%3?"Text-%d":"+Text-%d",i);g_strings[i]=g_text[i]; }
    g_strings[0x19c]="Hosts: %s";g_strings[0x132]="Delete %s?";
    Patch(0x455db0,malloc);Patch(0x455d90,free);Patch(0x455e30,sprintf);Patch(0x4562e0,strtol);
    Patch(0x423220,SetControlFont);Patch(0x443120,ShowErrorMessage);Patch(0x4424d0,CloseBroadcastSocket);
    Patch(0x442530,ReceiveBroadcastPacket);Patch(0x441a50,DecodeHexString);Patch(0x442900,FormatNetworkAddress);
    Import("GetDlgItem",Item);Import("EnableWindow",Enable);Import("SetTimer",Timer);Import("KillTimer",Kill);
    Import("SetFocus",Focus);Import("CheckRadioButton",Radio);Import("SendMessageA",Message);Import("SendDlgItemMessageA",ItemMessage);
    Import("SetWindowTextA",WindowText);Import("MoveWindow",Move);Import("ShowWindow",Show);Import("EndDialog",End);
    Import("MessageBoxA",Box);Import("DialogBoxParamA",Dialog);
    Import("RegOpenKeyExA",OpenKey);Import("RegCreateKeyExA",CreateKey);Import("RegQueryValueExA",Query);
    Import("RegEnumKeyExA",EnumKey);Import("RegSetValueExA",SetValue);Import("RegCloseKey",CloseKey);Import("RegDeleteKeyA",DeleteKey);
    for(g_kind=0;g_kind<23;++g_kind)for(g_case=0;g_case<1024;++g_case) {
        for(g_side=0;g_side<2;++g_side) { Reset();Capture(Invoke()); }
        if(memcmp(g_result,g_result+1,sizeof(g_result[0]))) {
            fprintf(stderr,"Roster kind=%d case=%d results=%d/%d events=%d/%d\n",g_kind,g_case,g_result[0].result,g_result[1].result,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count||i<g_result[1].count;++i)if(g_result[0].events[i]!=g_result[1].events[i])
                fprintf(stderr,"event %d: %d/%d\n",i,g_result[0].events[i],g_result[1].events[i]);
            Fail("Native roster paired state differs");
        }
        ++tests;
    }
    printf("PASS: %d paired native roster cases, 39 geometry records and two exact dialog resources\n",tests);
    return 0;
}
