// Paired archive record access: ReadChunkPayloadBytes @ 0x00415610 and
// GetFamilyChunkHeader @ 0x00415ad0. The I/O slot and logical view can be distinct.
#include "RETAIL.H"
#include "../src/ARCHIVE.H"
#include <io.h>

int __fastcall ReadChunkPayloadBytes(struct IndexedArchive *, struct ResourceEntry *, DWORD **, char);
DWORD *__fastcall GetFamilyChunkHeader(int);
extern DWORD g_aFamilyHeaderScratch[4];
DWORD g_nResourceOpenError;
int g_nArchivePageTouch;

typedef int (__fastcall *ChunkFn)(struct IndexedArchive *, struct ResourceEntry *, DWORD **, char);
typedef DWORD *(__fastcall *HeaderFn)(int);
typedef struct Snapshot {
    struct ArchiveSlot slot, fileSlot;
    struct ResourceEntry entry;
    struct IndexedArchive archive;
    struct ResourceDirectory directory;
    int result, touch, ioPosition, events;
    DWORD buffer[64], header[4], trace[16];
} Snapshot;

static BYTE *g_image, g_payload[512];
static struct IndexedArchive g_archive;
static struct ResourceDirectory g_directory;
static struct ResourceEntry g_entry;
static struct ArchiveSlot g_slot, g_fileSlot;
static DWORD g_buffer[64], g_trace[16];
static int g_case, g_side, g_kind, g_events, g_ioPosition;

static void Event(DWORD value)
{
    if (g_events == 16) Fail("Archive trace overflow");
    g_trace[g_events++] = value;
}

struct ResourceEntry *__fastcall FindResourceEntry(DWORD tag, int id,
    struct IndexedArchive **archive, struct ResourceDirectory **directory)
{
    if (tag != 0x46414d20 || id != (g_case & 31) + 17) Fail("Wrong family lookup");
    Event(1);
    *archive = &g_archive; *directory = &g_directory;
    return g_case & 0x800 ? 0 : &g_entry;
}

struct ArchiveSlot *__fastcall AcquireArchiveIoSlot(struct IndexedArchive *archive,
    struct ArchiveSlot **slot)
{
    if (archive != &g_archive) Fail("Wrong archive argument");
    Event(2);
    *slot = &g_slot;
    if (g_case & 0x1000) return 0;
    return g_case & 0x80 ? &g_slot : &g_fileSlot;
}

static int ExpectedHandle(void)
{
    return g_case & 0x80 ? g_slot.nHandle : g_fileSlot.nHandle;
}

static long __cdecl Seek(int handle, long offset, int origin)
{
    if (handle != ExpectedHandle() || offset != g_entry.nOffset || origin != SEEK_SET)
        Fail("Wrong archive seek");
    Event(3); Event(handle); Event(offset);
    g_ioPosition = offset;
    return offset;
}

static int __cdecl Read(int handle, void *buffer, unsigned size)
{
    int result;
    void *expected = g_kind ? (g_side ? (void *)g_aFamilyHeaderScratch : g_image + 0x82330) : g_buffer;
    if (handle != ExpectedHandle() || buffer != expected || size != (g_kind ? 16U : (unsigned)g_entry.nSize))
        Fail("Wrong archive read");
    Event(4); Event(handle); Event(size);
    switch ((g_case >> 8) & 3) {
    case 0: result = size; break;
    case 1: result = size / 2; break;
    case 2: result = -1; break;
    default: result = 0; break;
    }
    if (result > 0) {
        if (g_ioPosition < 0 || g_ioPosition + result > (int)sizeof(g_payload)) Fail("Fixture read bounds");
        memcpy(buffer, g_payload + g_ioPosition, result);
        g_ioPosition += result;
    }
    return result;
}

static void Redirect(void *from, void *to)
{
    DWORD protection;
    BYTE *p = (BYTE *)from;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &protection)) Fail("Cannot hook archive probe");
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)to - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, protection, &protection);
}

static void Reset(void)
{
    static const int sizes[] = {0, 1, 15, 16, 17, 32};
    static const int offsets[] = {0, 32, 255};
    int i;
    memset(&g_archive, 0, sizeof(g_archive));
    memset(&g_directory, 0, sizeof(g_directory));
    memset(&g_entry, 0, sizeof(g_entry));
    memset(&g_slot, 0, sizeof(g_slot));
    memset(&g_fileSlot, 0, sizeof(g_fileSlot));
    memset(g_buffer, 0xa5, sizeof(g_buffer));
    memset(g_aFamilyHeaderScratch, 0x6b, sizeof(g_aFamilyHeaderScratch));
    memset(g_image + 0x82330, 0x6b, sizeof(g_aFamilyHeaderScratch));
    memset(g_trace, 0, sizeof(g_trace)); g_events = 0;
    for (i = 0; i < (int)sizeof(g_payload); ++i) g_payload[i] = (BYTE)(i * 31 + g_case);
    g_entry.nSize = sizes[(g_case / 3) % 6];
    g_entry.nOffset = offsets[(g_case / 18) % 3];
    g_slot.dwBacking = g_case % 3;
    g_slot.image.pImage = g_payload;
    g_slot.image.nViewOffset = g_slot.nFileOffset = g_entry.nOffset + ((g_case & 0x40) ? 0 : 7);
    g_slot.image.pCursor = g_payload + g_slot.image.nViewOffset;
    g_slot.nHandle = 101; g_fileSlot.nHandle = 202;
    g_ioPosition = g_slot.nFileOffset;
    g_nResourceOpenError = *(DWORD *)(g_image + 0xc5d84) = 0x400 + g_case % 7;
    g_nArchivePageTouch = *(int *)(g_image + 0xc5d80) = 0x12345;
}

static void Run(Snapshot *snapshot)
{
    DWORD *buffer = g_buffer, *header;
    void *scratch = g_side ? (void *)g_aFamilyHeaderScratch : g_image + 0x82330;
    memset(snapshot, 0, sizeof(*snapshot));
    Reset();
    if (g_kind) {
        header = g_side ? GetFamilyChunkHeader((g_case & 31) + 17) :
            ((HeaderFn)(g_image + 0x15ad0))((g_case & 31) + 17);
        snapshot->result = !header ? 0 : header == scratch ? 1 : (BYTE *)header - g_payload + 0x1000;
    } else {
        snapshot->result = (g_side ? ReadChunkPayloadBytes : (ChunkFn)(g_image + 0x15610))(
            &g_archive, &g_entry, &buffer, (char)(g_case >> 3));
        if (buffer != g_buffer) Fail("Chunk reader changed the output pointer");
    }
    snapshot->slot = g_slot; snapshot->fileSlot = g_fileSlot;
    snapshot->entry = g_entry; snapshot->archive = g_archive;
    snapshot->directory = g_directory;
    snapshot->touch = g_side ? g_nArchivePageTouch : *(int *)(g_image + 0xc5d80);
    snapshot->ioPosition = g_ioPosition; snapshot->events = g_events;
    memcpy(snapshot->buffer, g_buffer, sizeof(g_buffer));
    memcpy(snapshot->header, scratch, sizeof(snapshot->header));
    memcpy(snapshot->trace, g_trace, sizeof(g_trace));
}

int main(int argc, char **argv)
{
    Snapshot pair[2];
    if (argc != 2) Fail("Usage: ARCHIVEPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    // Route mapped retail's provider/CRT calls to the same test boundaries.
    // No reference or game executable on disk is patched.
    Redirect(g_image + 0x15470, FindResourceEntry);
    Redirect(g_image + 0x156d0, AcquireArchiveIoSlot);
    Redirect(g_image + 0x59780, Seek); Redirect(g_image + 0x5ad90, Read);
    Redirect(_lseek, Seek); Redirect(_read, Read);
    for (g_case = 0; g_case < 8192; ++g_case) for (g_kind = 0; g_kind < 2; ++g_kind) {
        g_side = 0; Run(pair);
        g_side = 1; Run(pair + 1);
        if (memcmp(pair, pair + 1, sizeof(*pair))) {
            fprintf(stderr, "Archive case=%d kind=%d results=%d/%d events=%d/%d\n",
                    g_case, g_kind, pair[0].result, pair[1].result, pair[0].events, pair[1].events);
            Fail("Archive record behavior differs");
        }
    }
    printf("PASS: 16384 paired archive cases; separate slots, backing modes, cache hits, short/error reads\n");
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
