// Paired RenderNode/QuadQueueNode handoff and parsed-node output.
// Boundaries: ParseDataChunks @ 0x0040b800, BuildSceneRenderList @ 0x0040ff40,
// CopyRenderNodeData @ 0x0040ffc0. The records are the production header's layouts.
#include "RETAIL.H"
#include "../src/RENDERREC.H"
#include "../src/RENDERPOOL.H"

struct RenderNode *__fastcall ParseDataChunks(DWORD *, DWORD *);
DWORD __fastcall BuildSceneRenderList(struct RenderNode *);
void __fastcall CopyRenderNodeData(struct QuadQueueNode *, struct RenderNode *);
extern struct QuadQueueNode *g_pSceneRenderListHead;
extern DWORD g_dwRenderNodeCoordShift, g_dwRenderNodeCoordSnapMask;
DWORD *g_pQuadQueueNextNode, *g_pDefaultRenderTemplate;

typedef struct RenderNode *(__fastcall *ParseFn)(DWORD *, DWORD *);
typedef DWORD (__fastcall *ListFn)(struct RenderNode *);
typedef void (__fastcall *CopyFn)(struct QuadQueueNode *, struct RenderNode *);
typedef struct Snapshot {
    struct RenderNode entries[4], fallback;
    struct QuadQueueNode spare;
    DWORD chunks[256], palette, result, head, cursor;
    DWORD trace[64];
    int events;
} Snapshot;

static BYTE *g_image;
static struct RenderNode g_entries[4], g_fallback;
static struct QuadQueueNode g_spare;
static DWORD g_chunks[256], g_palette, g_trace[64];
static int g_side, g_case, g_events, g_links, g_switchCursor;

static void Event(DWORD value)
{
    if (g_events == 64) Fail("Render-record trace overflow");
    g_trace[g_events++] = value;
}

static struct QuadQueueNode *Cursor(void)
{
    return g_side ? (struct QuadQueueNode *)g_pQuadQueueNextNode :
                   *(struct QuadQueueNode **)(g_image + 0xc5d88);
}

void __fastcall LinkRenderNode(struct RenderNode *entry, struct QuadQueueNode *node)
{
    Event(1); Event((DWORD)entry); Event((DWORD)node);
    if (++g_links == 1 && g_switchCursor) {
        if (g_side) g_pQuadQueueNextNode = (DWORD *)&g_spare;
        else *(struct QuadQueueNode **)(g_image + 0xc5d88) = &g_spare;
    }
}

DWORD RasterizeQuadQueue(void)
{
    struct QuadQueueNode *node = Cursor();
    int count = 0;
    Event(2); Event((DWORD)node);
    while (node) {
        if (++count > 4) Fail("Render-record queue did not terminate");
        Event((DWORD)node); Event(node->aPoints[0]);
        node = node->pNext;
    }
    Event(count);
    return 37;
}

void __fastcall EncodeRenderDimensions(struct RenderNode *node)
{
    Event(3); Event((DWORD)node); Event(node->dwFlags);
    Event((DWORD)node->pSource); Event(node->dwPlut);
    node->nWidth ^= 0x12340000;
    node->nHeight += 7;
}

static void Redirect(DWORD rva, void *function)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static void Reset(void)
{
    static const DWORD shifts[] = {0, 1, 15, 16, 31, 32, 63};
    static const DWORD masks[] = {0, 0xff, 0xffff, 0x7fffffff, 0xffffffff};
    static const int coordinates[] = {0, 1, -1, 0x12345678, -0x12345678, 0x7fffffff, (int)0x80000000};
    int i, j;
    memset(g_entries, 0, sizeof(g_entries));
    memset(&g_fallback, 0, sizeof(g_fallback));
    memset(&g_spare, 0, sizeof(g_spare));
    memset(g_chunks, 0, sizeof(g_chunks));
    memset(g_trace, 0, sizeof(g_trace));
    g_events = g_links = g_switchCursor = 0;
    g_palette = 0xa5a5a5a5;
    for (i = 0; i < 4; ++i) for (j = 0; j < 8; ++j)
        g_entries[i].aCorners[j] = coordinates[(g_case + i + j) % 7];
    g_dwRenderNodeCoordShift = *(DWORD *)(g_image + 0x81fa8) = shifts[(g_case >> 2) % 7];
    g_dwRenderNodeCoordSnapMask = *(DWORD *)(g_image + 0x81ff4) = masks[(g_case >> 5) % 5];
    g_pSceneRenderListHead = *(struct QuadQueueNode **)(g_image + 0x81fe0) = 0;
    g_pQuadQueueNextNode = *(DWORD **)(g_image + 0xc5d88) = 0;
    g_pDefaultRenderTemplate = *(DWORD **)(g_image + 0xb7e74) = (DWORD *)&g_fallback;
}

static struct RenderNode *BuildChunks(void)
{
    DWORD *p = g_chunks;
    struct RenderNode *node = 0;
    int mode = g_case & 3, i;
    if (!mode) {
        p[0] = 0x4141434c; p[1] = 16 + sizeof(*node) + 16;
        p[2] = 0; p[3] = sizeof(*node);
        node = (struct RenderNode *)(p + 4);
    } else {
        if (mode != 2) {
            p[0] = 0x43434220; p[1] = 12 + sizeof(*node);
            node = (struct RenderNode *)(p + 3);
            p = (DWORD *)((BYTE *)p + p[1]);
        }
        if (mode != 3) {
            p[0] = 0x504c5554; p[1] = 28;
            for (i = 0; i < 4; ++i) p[3 + i] = g_case + i;
            p += 7;
        }
        p[0] = mode == 1 ? 0x50444154 : mode == 2 ? 0x52504454 : 0x52525044;
        p[1] = 40;
        // A non-magic packed-data head leaves its offset table untouched.
        p[2] = 0;
    }
    if (node) {
        node->dwFlags = ((g_case >> 2) & 3) << 27;
        node->pSource = (DWORD *)&g_fallback;
        node->dwPlut = 0x12345678;
        node->nWidth = g_case + 1; node->nHeight = g_case + 2;
    }
    return node;
}

static void Run(int kind, Snapshot *out)
{
    struct QuadQueueNode *destination;
    struct RenderNode *node;
    DWORD *palette;
    int i, length;
    memset(out, 0, sizeof(*out));
    Reset();
    if (kind == 0) {
        switch (g_case & 3) {
        case 0: destination = &g_entries[1].queue; break;
        case 1: destination = (struct QuadQueueNode *)((BYTE *)&g_entries[0] + 0x30); break;
        case 2: destination = (struct QuadQueueNode *)((BYTE *)&g_entries[0] + 0x2c); break;
        default: destination = &g_entries[0].queue; break;
        }
        (g_side ? CopyRenderNodeData : (CopyFn)(g_image + 0xffc0))(destination, g_entries);
    } else if (kind == 1) {
        length = (g_case & 3) + 1;
        for (i = 0; i < length; ++i) {
            g_entries[i].pNext = i + 1 == length ? 0 : g_entries + i + 1;
            g_entries[i].dwPlut = (g_case & 4) && i == (g_case >> 3) % length ? RENDER_LIST_END : 0;
            if (g_case & 8) g_entries[i].dwPlut |= 1;
        }
        g_switchCursor = !!(g_case & 16);
        out->result = (g_side ? BuildSceneRenderList : (ListFn)(g_image + 0xff40))(g_entries);
    } else {
        node = BuildChunks();
        switch ((g_case >> 4) & 3) {
        case 0: palette = 0; break;
        case 1: palette = &g_palette; break;
        case 2: palette = node ? &node->dwPlut : &g_palette; break;
        default: palette = node ? &node->dwFlags : &g_palette; break;
        }
        out->result = (DWORD)(g_side ? ParseDataChunks : (ParseFn)(g_image + 0xb800))(g_chunks, palette);
    }
    memcpy(out->entries, g_entries, sizeof(g_entries));
    out->fallback = g_fallback; out->spare = g_spare;
    memcpy(out->chunks, g_chunks, sizeof(g_chunks));
    out->palette = g_palette;
    out->head = (DWORD)(g_side ? g_pSceneRenderListHead : *(struct QuadQueueNode **)(g_image + 0x81fe0));
    out->cursor = (DWORD)Cursor(); out->events = g_events;
    memcpy(out->trace, g_trace, sizeof(g_trace));
}

int main(int argc, char **argv)
{
    Snapshot pair[2];
    int kind;
    if (argc != 2) Fail("Usage: RENDERRECPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x10080, LinkRenderNode);
    Redirect(0x4d300, RasterizeQuadQueue);
    Redirect(0x4fb60, EncodeRenderDimensions);
    for (g_case = 0; g_case < 512; ++g_case) for (kind = 0; kind < 3; ++kind) {
        g_side = 0; Run(kind, pair);
        g_side = 1; Run(kind, pair + 1);
        if (memcmp(pair, pair + 1, sizeof(*pair))) {
            fprintf(stderr, "Render record case=%d kind=%d result=%lx/%lx events=%d/%d\n",
                    g_case, kind, pair[0].result, pair[1].result, pair[0].events, pair[1].events);
            Fail("Render record behavior differs");
        }
    }
    printf("PASS: 1536 paired render-record cases; coordinate aliasing, queue callbacks, chunk tags and palette aliasing\n");
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
