// Paired comparison of the six reconstructed link-state and transfer-progress
// accessors with the secondary image's copies. The secondary image is mapped
// privately and only those six procedures run. None of them calls anything in
// the secondary image, so no jump is redirected; each side works on its own
// copy of the same eight globals, loaded with the same bytes before every call.
// The reconstruction's two callees are retail's own GetPacketDataOffset and
// ClearNetworkFlag, linked as built, so its state write lands in the same
// g_adwLinkState the comparison reads.
#include "../../../tests/RETAIL.H"
#include <stddef.h>
#include "../../../src/NETXMIT.H"
#include "../../../src/HELLOFRAME.H"

extern DWORD g_dwLastPeerHelloId;

DWORD GetLastPeerHelloId(void);
void __fastcall SetHelloFrameId(const DWORD *pId);
void __fastcall SetNetworkFlag(int nClient);
int IsLinkStateTwo(void);
int __fastcall GetReceivedDataSize(int nClient);
int __fastcall GetUnconfirmedDataSize(int nClient);

#define IMAGE_BASE 0x00400000
#define CLIENTS NETWORK_CLIENT_COUNT
#define RING_ENTRIES (NETWORK_CLIENT_COUNT * XMIT_RING_SIZE)

// The retail functions beside the accessors transmit through this. No accessor may reach it.
DWORD __fastcall SendNetworkPacket(int nClient, BYTE *pPacket, DWORD dwSize)
{
    Fail("An accessor transmitted a packet");
    return 0;
}

struct State {
    DWORD adwLinkState[CLIENTS];
    struct HelloFrame hello;
    DWORD dwLastPeerHelloId;
    DWORD adwRecvWindowBase[CLIENTS];
    DWORD adwSendMsgActive[CLIENTS];
    DWORD adwSendWindowBase[CLIENTS];
    DWORD adwSendQueueTail[CLIENTS];
    struct XmitQueueEntry aRings[RING_ENTRIES];
};

struct Global {
    DWORD dwSecondary;
    void *pOurs;
    DWORD nOffset;
    DWORD nSize;
};

#define GLOBAL(address, ours, member) \
    {address, ours, offsetof(struct State, member), sizeof(((struct State *)0)->member)}
static const struct Global g_globals[] = {
    GLOBAL(0x005d5190, g_adwLinkState, adwLinkState),
    GLOBAL(0x005d51b0, g_abHelloFrame, hello),
    GLOBAL(0x005d51fc, &g_dwLastPeerHelloId, dwLastPeerHelloId),
    GLOBAL(0x005cefb8, g_adwRecvWindowBase, adwRecvWindowBase),
    GLOBAL(0x005ce8d8, g_adwSendMsgActive, adwSendMsgActive),
    GLOBAL(0x005cef78, g_adwSendWindowBase, adwSendWindowBase),
    GLOBAL(0x005cfe98, g_adwSendQueueTail, adwSendQueueTail),
    GLOBAL(0x005cf478, g_adwSendQueueRings, aRings),
};
#define GLOBALS (sizeof(g_globals) / sizeof(g_globals[0]))

// Each secondary relocation site inside the six procedures, and the address it must hold.
static const DWORD g_sites[][2] = {
    {0x00478c41, 0x005d51fc},
    {0x00478cb3, 0x005d51b4}, {0x00478cb9, 0x005d5190},
    {0x00478cd3, 0x005d5190},
    {0x00478ce4, 0x005d5190},
    {0x00475973, 0x005cefb8},
    {0x00475f19, 0x005ce8d8}, {0x00475f25, 0x005cef78}, {0x00475f38, 0x005cfe98}, {0x00475f42, 0x005cf484},
};
#define SITES (sizeof(g_sites) / sizeof(g_sites[0]))

// The secondary data around the eight globals. Nothing outside them may change.
static const DWORD g_windows[][2] = {{0x005ce800, 0x005d0000}, {0x005d5100, 0x005d5300}};
#define WINDOW_BYTES (0x1800 + 0x200)

enum { GET_PEER_ID, SET_FRAME_ID, SET_FLAG, IS_STATE_TWO, GET_RECEIVED, GET_UNCONFIRMED, ROUTINES };

struct Routine {
    const char *pszName;
    DWORD dwSecondary;
    void *pOurs;
    int bReturns;
};

static struct Routine g_routines[ROUTINES] = {
    {"GetLastPeerHelloId", 0x00478c40, 0, 1},
    {"SetHelloFrameId", 0x00478cb0, 0, 0},
    {"SetNetworkFlag", 0x00478cd0, 0, 0},
    {"IsLinkStateTwo", 0x00478ce0, 0, 1},
    {"GetReceivedDataSize", 0x00475970, 0, 1},
    {"GetUnconfirmedDataSize", 0x00475f10, 0, 1},
};

struct Snapshot {
    DWORD dwResult;
    DWORD dwStack;
    DWORD dwSaved;
    struct State state;
};

static BYTE *g_ann;
static struct State g_input;
static struct Snapshot g_results[2];
static BYTE g_before[WINDOW_BYTES], g_tracked[WINDOW_BYTES];
static DWORD g_dwId, g_dwSeed = 0x19960923;
static int g_side, g_routine, g_case, g_cases, g_counts[ROUTINES], g_active, g_idle, g_stateTwo;
static int g_firstFrames, g_foreignSlots, g_cleared;

static BYTE *Secondary(DWORD dwAddress)
{
    return g_ann + dwAddress - IMAGE_BASE;
}

static DWORD Random(void)
{
    g_dwSeed = g_dwSeed * 1664525 + 1013904223;
    return g_dwSeed ^ (g_dwSeed >> 15);
}

static void Load(int nSide)
{
    unsigned int i;
    for (i = 0; i < GLOBALS; ++i) {
        memcpy(nSide ? (BYTE *)g_globals[i].pOurs : Secondary(g_globals[i].dwSecondary),
               (BYTE *)&g_input + g_globals[i].nOffset, g_globals[i].nSize);
    }
}

static void Store(int nSide, struct State *pState)
{
    unsigned int i;
    for (i = 0; i < GLOBALS; ++i) {
        memcpy((BYTE *)pState + g_globals[i].nOffset,
               nSide ? (BYTE *)g_globals[i].pOurs : Secondary(g_globals[i].dwSecondary), g_globals[i].nSize);
    }
}

static void Window(BYTE *pOut)
{
    unsigned int i;
    for (i = 0; i < sizeof(g_windows) / sizeof(g_windows[0]); ++i) {
        memcpy(pOut, Secondary(g_windows[i][0]), g_windows[i][1] - g_windows[i][0]);
        pOut += g_windows[i][1] - g_windows[i][0];
    }
}

static void MarkTracked(void)
{
    unsigned int i, k;
    DWORD nBase = 0, nAt;
    for (i = 0; i < sizeof(g_windows) / sizeof(g_windows[0]); ++i) {
        for (k = 0; k < GLOBALS; ++k) {
            if (g_globals[k].dwSecondary >= g_windows[i][0] && g_globals[k].dwSecondary < g_windows[i][1]) {
                if (g_globals[k].dwSecondary + g_globals[k].nSize > g_windows[i][1]) Fail("A global leaves its window");
                nAt = nBase + g_globals[k].dwSecondary - g_windows[i][0];
                memset(g_tracked + nAt, 1, g_globals[k].nSize);
            }
        }
        nBase += g_windows[i][1] - g_windows[i][0];
    }
    for (k = 0, nAt = 0; k < WINDOW_BYTES; ++k) nAt += g_tracked[k];
    if (nAt != sizeof(struct State)) Fail("The tracked globals overlap or lie outside the windows");
}

// Registers a callee must keep are loaded with markers, EAX with a fixed value, and the
// stack pointer is compared across the call, so a procedure that pops arguments shows.
static void Invoke(void *pfn, DWORD dwEcx, DWORD dwEdx, struct Snapshot *pOut)
{
    DWORD dwResult, dwBefore, dwAfter, dwEbx, dwEsi, dwEdi;
    __asm {
        push ebx
        push esi
        push edi
        mov dwBefore, esp
        mov ecx, dwEcx
        mov edx, dwEdx
        mov ebx, 0x0b0b0b0b
        mov esi, 0x51515151
        mov edi, 0xd1d1d1d1
        mov eax, 0xeaeaeaea
        call dword ptr pfn
        mov dwAfter, esp
        mov esp, dwBefore
        mov dwResult, eax
        mov dwEbx, ebx
        mov dwEsi, esi
        mov dwEdi, edi
        pop edi
        pop esi
        pop ebx
    }
    pOut->dwResult = dwResult;
    pOut->dwStack = dwAfter - dwBefore;
    pOut->dwSaved = (dwEbx == 0x0b0b0b0b) | (dwEsi == 0x51515151) << 1 | (dwEdi == 0xd1d1d1d1) << 2;
}

static void Run(int nSide, DWORD dwEcx, DWORD dwEdx)
{
    struct Snapshot *pOut = g_results + nSide;
    unsigned int i;
    g_side = nSide;
    memset(pOut, 0, sizeof(*pOut));
    Load(nSide);
    if (!nSide) Window(g_before);
    Invoke(nSide ? g_routines[g_routine].pOurs : (void *)Secondary(g_routines[g_routine].dwSecondary),
           dwEcx, dwEdx, pOut);
    if (!g_routines[g_routine].bReturns) pOut->dwResult = 0;
    Store(nSide, &pOut->state);
    if (!nSide) {
        static BYTE after[WINDOW_BYTES];
        Window(after);
        for (i = 0; i < WINDOW_BYTES; ++i) {
            if (!g_tracked[i] && after[i] != g_before[i]) Fail("The secondary procedure wrote outside the eight globals");
        }
    }
}

static int Offset(int nFragment)
{
    return nFragment ? nFragment * 71 - 8 : 0;
}

// What the secondary procedure is claimed to do, stated independently of the reconstruction.
static void Oracle(DWORD dwEcx)
{
    struct State expected = g_input;
    const struct Snapshot *pOut = g_results;
    DWORD dwResult = 0;
    switch (g_routine) {
    case GET_PEER_ID:
        dwResult = g_input.dwLastPeerHelloId;
        break;
    case SET_FRAME_ID:
        expected.hello.dwId = g_dwId;
        expected.adwLinkState[0] = 0;
        // Only a state that was not zero shows the store, on either side.
        g_cleared += g_input.adwLinkState[0] != 0;
        break;
    case SET_FLAG:
        expected.adwLinkState[dwEcx] = 1;
        break;
    case IS_STATE_TWO:
        dwResult = g_input.adwLinkState[0] == 2;
        g_stateTwo += dwResult;
        break;
    case GET_RECEIVED:
        dwResult = Offset(g_input.adwRecvWindowBase[dwEcx]);
        g_firstFrames += !g_input.adwRecvWindowBase[dwEcx];
        break;
    case GET_UNCONFIRMED:
        if (g_input.adwSendMsgActive[dwEcx] == 1) {
            dwResult = g_input.aRings[dwEcx * XMIT_RING_SIZE + g_input.adwSendQueueTail[dwEcx]].dwSize -
                       Offset(g_input.adwSendWindowBase[dwEcx]);
            ++g_active;
            g_firstFrames += !g_input.adwSendWindowBase[dwEcx];
            g_foreignSlots += g_input.adwSendQueueTail[dwEcx] >= XMIT_RING_SIZE;
        } else {
            ++g_idle;
        }
        break;
    }
    if (pOut->dwResult != dwResult || memcmp(&pOut->state, &expected, sizeof(expected)) ||
        pOut->dwStack || pOut->dwSaved != 7) {
        fprintf(stderr, "Secondary %s case %d: result %08lx, expected %08lx, stack %ld, saved %lu\n",
                g_routines[g_routine].pszName, g_case, pOut->dwResult, dwResult, pOut->dwStack, pOut->dwSaved);
        Fail("The secondary procedure does not do what the notes say");
    }
}

static void Case(DWORD dwEcx, DWORD dwEdx)
{
    unsigned int i;
    Run(0, dwEcx, dwEdx);
    Run(1, dwEcx, dwEdx);
    if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
        const BYTE *p = (const BYTE *)&g_results[0].state, *q = (const BYTE *)&g_results[1].state;
        for (i = 0; i < sizeof(struct State) && p[i] == q[i]; ++i) {}
        fprintf(stderr, "Link-state mismatch %s case=%d ecx=%08lx returns=%08lx/%08lx stack=%ld/%ld saved=%lu/%lu "
                "first state difference at %d of %d\n", g_routines[g_routine].pszName, g_case, dwEcx,
                g_results[0].dwResult, g_results[1].dwResult, g_results[0].dwStack, g_results[1].dwStack,
                g_results[0].dwSaved, g_results[1].dwSaved, (int)i, (int)sizeof(struct State));
        Fail("Secondary binary and link-state hypothesis disagree");
    }
    Oracle(dwEcx);
    ++g_counts[g_routine];
    ++g_cases;
    ++g_case;
}

static void Scramble(void)
{
    DWORD *p = (DWORD *)&g_input;
    unsigned int i;
    for (i = 0; i < sizeof(g_input) / sizeof(DWORD); ++i) p[i] = Random();
    // A random tail would index outside the ring table.
    for (i = 0; i < CLIENTS; ++i) g_input.adwSendQueueTail[i] &= XMIT_RING_SIZE - 1;
}

static const DWORD g_values[] = {0, 1, 2, 3, 4, 0xff, 0x100, 0x101, 0x102, 0xffff, 0x10000, 0x10001, 0x10002,
                                 0x01000000, 0x02000000, 0x7fffffff, 0x80000000, 0x80000001, 0x80000002,
                                 0xfffffffe, 0xffffffff};
#define VALUES (sizeof(g_values) / sizeof(g_values[0]))
// Fragment ordinals: the first frame, the window's edges, the byte wrap, and the last ordinal whose
// offset fits in 31 and in 32 bits with the one after each.
static const DWORD g_bases[] = {0, 1, 2, 3, 30, 31, 32, 33, 0x9f, 0xa0, 0xff, 0x100, 0x1ff, 0x01cd8568, 0x01cd8569,
                                0x039b0ad1, 0x039b0ad2, 0x7fffffff, 0x80000000, 0xffffffff};
#define BASES (sizeof(g_bases) / sizeof(g_bases[0]))
static const DWORD g_actives[] = {1, 0, 2, 3, 0x101, 0x10001, 0x80000001, 0xffffffff};
#define ACTIVES (sizeof(g_actives) / sizeof(g_actives[0]))

static DWORD Value(int n)
{
    return n < (int)VALUES ? g_values[n] : Random();
}

static void Cases(void)
{
    int i, k, n, nClient;
    for (g_routine = 0; g_routine < ROUTINES; ++g_routine) {
        g_case = 0;
        switch (g_routine) {
        case GET_PEER_ID:
            for (i = 0; i < 4096; ++i) {
                Scramble();
                g_input.dwLastPeerHelloId = Value(i % (VALUES * 2));
                Case(Random(), Random());
            }
            break;
        case SET_FRAME_ID:
            for (i = 0; i < 4096; ++i) {
                Scramble();
                g_dwId = Value(i % (VALUES * 2));
                g_input.adwLinkState[0] = Value((i / (VALUES * 2)) % (VALUES + 3));
                if (i & 1) g_input.hello.dwId = g_dwId;
                Case((DWORD)&g_dwId, Random());
            }
            break;
        case SET_FLAG:
            for (i = 0; i < 4096; ++i) {
                Scramble();
                nClient = i % CLIENTS;
                g_input.adwLinkState[nClient] = Value((i / CLIENTS) % (VALUES + 3));
                Case(nClient, Random());
            }
            break;
        case IS_STATE_TWO:
            for (i = 0; i < 4096; ++i) {
                Scramble();
                g_input.adwLinkState[0] = i % 3 == 2 ? 2 : Value((i / 3) % (VALUES * 2));
                // The other clients disagree with client 0 about being in state two.
                for (k = 1; k < CLIENTS; ++k) {
                    if (g_input.adwLinkState[0] != 2) g_input.adwLinkState[k] = (i >> 4) & 1 ? 2 : Random();
                    else if (g_input.adwLinkState[k] == 2) g_input.adwLinkState[k] = 1;
                }
                Case(Random(), Random());
            }
            break;
        case GET_RECEIVED:
            for (i = 0; i < 4096; ++i) {
                Scramble();
                nClient = i % CLIENTS;
                g_input.adwRecvWindowBase[nClient] = (i / CLIENTS) % (BASES * 2) < BASES ?
                    g_bases[(i / CLIENTS) % BASES] : Random() >> (i % 29);
                Case(nClient, Random());
            }
            break;
        case GET_UNCONFIRMED:
            for (nClient = 0; nClient < CLIENTS; ++nClient) {
                for (k = 0; k < (int)ACTIVES + 8; ++k) {
                    for (i = 0; i < (int)BASES + 6; ++i) {
                        // Every slot of the client's own ring, then slots past it that are still in the table.
                        for (n = 0; n < XMIT_RING_SIZE + 4; ++n) {
                            Scramble();
                            g_input.adwSendMsgActive[nClient] = k < (int)ACTIVES ? g_actives[k] : (k & 1 ? 1 : Random());
                            g_input.adwSendWindowBase[nClient] = i < (int)BASES ? g_bases[i] : Random() >> (n + i);
                            g_input.adwSendQueueTail[nClient] = n < XMIT_RING_SIZE ? n :
                                XMIT_RING_SIZE + Random() % (RING_ENTRIES - XMIT_RING_SIZE * (nClient + 1) + 1);
                            if (nClient * XMIT_RING_SIZE + g_input.adwSendQueueTail[nClient] >= RING_ENTRIES) {
                                g_input.adwSendQueueTail[nClient] = XMIT_RING_SIZE - 1;
                            }
                            Case(nClient, Random());
                        }
                    }
                }
            }
            break;
        }
    }
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Link-state probe crash: side=%d routine=%d case=%d pc=%p code=%lx\n",
            g_side, g_routine, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    unsigned int i;
    if (argc != 2) Fail("Usage: LINKSTATEPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_routines[GET_PEER_ID].pOurs = (void *)GetLastPeerHelloId;
    g_routines[SET_FRAME_ID].pOurs = (void *)SetHelloFrameId;
    g_routines[SET_FLAG].pOurs = (void *)SetNetworkFlag;
    g_routines[IS_STATE_TWO].pOurs = (void *)IsLinkStateTwo;
    g_routines[GET_RECEIVED].pOurs = (void *)GetReceivedDataSize;
    g_routines[GET_UNCONFIRMED].pOurs = (void *)GetUnconfirmedDataSize;
    g_ann = MapTestImage(argv[1], 0);
    for (i = 0; i < SITES; ++i) {
        if (*(DWORD *)Secondary(g_sites[i][0]) != (DWORD)Secondary(g_sites[i][1])) {
            Fail("Secondary link-state landmarks differ");
        }
    }
    if (sizeof(struct State) != 2800 || sizeof(struct HelloFrame) != sizeof(g_abHelloFrame)) {
        Fail("The tracked globals changed size");
    }
    MarkTracked();
    Cases();
    if (g_stateTwo < 1000 || g_active < 5000 || g_idle < 5000 || g_firstFrames < 500 || g_foreignSlots < 500 ||
        g_cleared < 3000) {
        Fail("A branch was not exercised");
    }
    printf("PASS: %d paired secondary/link-state cases: %d GetLastPeerHelloId, %d SetHelloFrameId (%d clearing a "
           "nonzero state), %d SetNetworkFlag, %d IsLinkStateTwo (%d true), %d GetReceivedDataSize, "
           "%d GetUnconfirmedDataSize (%d active, %d idle); "
           "%d at fragment zero, %d reading a slot past the client's own ring.\n",
           g_cases, g_counts[0], g_counts[1], g_cleared, g_counts[2], g_counts[3], g_stateTwo, g_counts[4],
           g_counts[5], g_active, g_idle, g_firstFrames, g_foreignSlots);
    return 0;
}
