#include "RETAIL.H"
#include <io.h>
#include <process.h>
#include <stddef.h>

DWORD *__fastcall LoadPreparedArchive(const char *, BYTE);
void __fastcall SortEntriesByOffset(BYTE **, int);
int __fastcall SeekResource(DWORD, int);
DWORD *__fastcall LoadSpriteSheetMip(const char *, BYTE, DWORD *);
DWORD *__fastcall OpenAndLinkArchive(const char *, int, char);
int __fastcall CloseAndUnlinkArchive(DWORD *);
DWORD *__fastcall FindResourceEntry(DWORD, int, DWORD **, DWORD **);
DWORD *__fastcall AcquireArchiveIoSlot(DWORD *, DWORD **);
void __fastcall AllocMafScratchBuffer(char);
void LoadRootMafFamily(void);
void LoadRace(void);
void __fastcall InitializeMafStreams(BYTE *);
extern int g_nViewWidth;
extern DWORD g_dwNetworkPaceDeadline;
extern struct Rider *g_pNearestRider;
extern signed char g_abNetPaceCorrections[16];
extern BYTE *g_pMafStreamConfig;
extern unsigned g_dwMafLoaderThreadId;
extern DWORD g_dwMafRequestWrite, g_dwMafRequestRead, g_adwMafBankSize[4], g_adwMafBankLock[4], g_dwMafLoaderLock;
extern int g_anMafBankFamily[4];
DWORD g_nResourceOpenError, g_dwFrameCounter, g_dwMafArchiveMode;
int g_nArchivePageTouch, g_nViewHeight, g_nMafStreamCount;
BYTE g_bHiRes, g_bPreferVxdAllocation, g_bInset, g_bIsNetworkHost, g_bHasJoinedNetwork;
DWORD g_dwRenderNodeCoordShift, g_aBikerSheetAlloc[3], g_dwRenderNodeCoordSnapMask, *g_pBikerSpriteFrameSheet, *g_pIndexedArchiveList, g_adwReciprocalTable[1024];
BYTE g_abFlatColorTextureChunk[48];
char g_szFontBadloc[] = "Badloc";
CRITICAL_SECTION g_RaceStateCritSec;
HGDIOBJ g_pFontBadlocMedium, g_pFontGapArrow, g_pFontNewCourier, g_pFontChat, g_pFontBadlocSmall;
void *g_pMafStreamBank[4];
DWORD g_aMafBankAlloc[4][3];
HANDLE g_hMafLoaderThread;

#define ARENA 0x10000
#define ALLOC_BASE 0x800
#define ALLOC_LIMIT 0xe000
#define EVENTS 512
#define FILE_HANDLE ((HANDLE)0x4d1b)
typedef struct Region { void *p; DWORD rva, size; } Region;
#define REGION(symbol, rva) {(void *)&symbol, rva, sizeof(symbol)}
static Region g_regions[] = {
    REGION(g_nResourceOpenError, 0xc5d84), REGION(g_nArchivePageTouch, 0xc5d80), REGION(g_bIsNetworkHost, 0xc5af9),
    REGION(g_bHasJoinedNetwork, 0xc5b00), REGION(g_RaceStateCritSec, 0xb88a0), REGION(g_dwNetworkPaceDeadline, 0x9bdd0),
    REGION(g_abNetPaceCorrections, 0xc1200), REGION(g_pNearestRider, 0xb8a30), REGION(g_dwFrameCounter, 0xb7ecc),
    REGION(g_nViewWidth, 0x6667c), REGION(g_nViewHeight, 0x66678), REGION(g_bHiRes, 0x75380),
    REGION(g_bInset, 0x75390), REGION(g_pFontBadlocMedium, 0xc11ec), REGION(g_pFontGapArrow, 0xc11f0),
    REGION(g_pFontNewCourier, 0xc11f4), REGION(g_pFontChat, 0xc11f8), REGION(g_pFontBadlocSmall, 0xc1210),
    REGION(g_pMafStreamConfig, 0x7533c), REGION(g_dwMafLoaderThreadId, 0x755ec), REGION(g_dwMafRequestWrite, 0x755f0),
    REGION(g_dwMafRequestRead, 0x755f4), REGION(g_nMafStreamCount, 0x755f8), REGION(g_bPreferVxdAllocation, 0x753cc),
    REGION(g_dwMafArchiveMode, 0x9e54c), REGION(g_pMafStreamBank, 0x9e550), REGION(g_adwMafBankSize, 0x9e560),
    REGION(g_aMafBankAlloc, 0x9e598), REGION(g_adwMafBankLock, 0x9e630), REGION(g_dwMafLoaderLock, 0x9e640),
    REGION(g_anMafBankFamily, 0xb7f10), REGION(g_hMafLoaderThread, 0xb7f24)
};
#define REGIONS (sizeof(g_regions) / sizeof(*g_regions))
#define G(type, symbol, rva) (*(type *)(g_side ? (BYTE *)&symbol : g_image + (rva)))
typedef struct Event { DWORD kind, a, b, c, d, state; } Event;
typedef struct Snapshot { DWORD result; BYTE globals[320]; BYTE arena[ARENA]; } Snapshot;

unsigned __stdcall MafStreamThread(void *pParam);
static struct { void *p; DWORD rva; } g_symbols[] = {
    // LoadRace passes the pooled literals.
    {"Badloc", 0x6b28c}, {"Wingdings", 0x6b200}, {"Arial", 0x6b20c},
    {"Small Fonts", 0x6e12c}, {"New Courier", 0x6e138}, {(void *)MafStreamThread, 0x4ae90}
};
static BYTE *g_image;
static BYTE g_arena[ARENA], g_file[0x2000];
static Snapshot g_snapshots[2];
static Event g_events[2][EVENTS];
static int g_side, g_cases, g_count[2], g_kind, g_seed, g_n, g_keys, g_order, g_version, g_prefix, g_bias, g_entries;
static int g_layout, g_nodeFail, g_found, g_slotFail, g_resident, g_same, g_openFail, g_readFail, g_course;
static int g_allocs, g_blocks, g_reads, g_fonts, g_mode;
static DWORD g_fail, g_blockFail, g_fileSize, g_sizeField, g_used, g_fill, g_offset, g_error, g_tag, g_length, g_frames;
static BYTE g_flag, g_view, g_countByte, g_archive, g_serial, g_ipx, g_hiRes, g_wide;
static int g_id, g_width, g_height;
static BOOL (WINAPI *g_ReadFile)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
static BOOL (WINAPI *g_CloseHandle)(HANDLE);
static void (WINAPI *g_EnterCriticalSection)(LPCRITICAL_SECTION);

static DWORD Hash(const void *data, DWORD size)
{
    const BYTE *p = (const BYTE *)data;
    DWORD h = 2166136261UL;
    while (size--) h = (h ^ *p++) * 16777619UL;
    return h;
}
static DWORD Next(DWORD *r)
{
    *r = *r * 1664525 + 1013904223;
    return *r;
}
static DWORD Token(const void *p)
{
    DWORD a = (DWORD)p;
    unsigned int i;
    if (!p) return 0;
    if (a - (DWORD)g_arena < ARENA) return 0x10000000 + a - (DWORD)g_arena;
    if (g_side) {
        for (i = 0; i < REGIONS; ++i) if (a - (DWORD)g_regions[i].p < g_regions[i].size) return g_regions[i].rva + a - (DWORD)g_regions[i].p;
        for (i = 0; i < sizeof(g_symbols) / sizeof(*g_symbols); ++i) if (p == g_symbols[i].p) return g_symbols[i].rva;
    } else if (a - (DWORD)g_image < 0xd0000) return a - (DWORD)g_image;
    return 0xf0f0f0f0;
}
static DWORD State(void)
{
    DWORD h = 2166136261UL;
    unsigned int i;
    for (i = 0; i < REGIONS; ++i) h = (h ^ Hash(g_side ? g_regions[i].p : g_image + g_regions[i].rva, g_regions[i].size)) * 16777619UL;
    return h;
}
static Event *Trace(DWORD kind, DWORD a, DWORD b, DWORD c)
{
    Event *e;
    if (g_count[g_side] == EVENTS) Fail("Load trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->a = a; e->b = b; e->c = c; e->state = State();
    return e;
}
static BYTE *Allocate(DWORD nBytes)
{
    BYTE *p = 0;
    DWORD i;
    if (!((g_fail >> g_allocs) & 1) && nBytes <= ALLOC_LIMIT - g_used) {
        p = g_arena + g_used; for (i = 0; i < nBytes; ++i) p[i] = (BYTE)(Next(&g_fill) >> 24); g_used += (nBytes + 3) & ~3;
    }
    ++g_allocs;
    return p;
}
DWORD *__fastcall PoolAlloc(unsigned int nBytes)
{
    BYTE *p = Allocate(nBytes);
    Trace(1, nBytes, g_allocs, Token(p));
    return (DWORD *)p;
}
// Allocations use the shared arena; malformed file pointers are opaque values.
// Do not classify a coincidental address inside the mapped retail image as a symbol.
void __fastcall PoolFree(void *pAllocation) { Trace(2, (DWORD)pAllocation, 0, 0); }
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord)
{
    BYTE *p = Allocate(dwSize);
    Trace(3, dwSize, bFlags | g_allocs << 8, Token(p))->d = Token(ppBuffer) ^ Token(pRecord) << 1;
    *ppBuffer = (DWORD *)p;
    pRecord[0] = 0x7e000000 + g_allocs; pRecord[1] = dwSize ^ 0x5a5a5a5a; pRecord[2] = (DWORD)p;
    if (p && g_kind == 3) ((DWORD *)p)[10] = g_frames;
    return (DWORD)p ^ 0x13579bdf;
}
void __fastcall FreePooledBuffer(DWORD *pRecord) { Trace(4, Token(pRecord), pRecord[0], pRecord[2]); }
static int __cdecl Read(int fd, void *pBuffer, unsigned int nBytes)
{
    unsigned int i;
    Trace(5, fd, Token(pBuffer), nBytes);
    for (i = 0; i < nBytes && i < g_fileSize; ++i) ((BYTE *)pBuffer)[i] = g_file[i];
    return i;
}
static DWORD *__fastcall ProbeOpenAndLinkArchive(const char *pszPath, int nMode, char bPreferVxd)
{
    Trace(6, Token(pszPath), nMode, (BYTE)bPreferVxd)->d = Hash(pszPath, strlen(pszPath));
    return g_nodeFail ? 0 : (DWORD *)g_arena;
}
static int __fastcall ProbeCloseAndUnlinkArchive(DWORD *pCache)
{
    Trace(7, Token(pCache), 0, 0);
    return 0x33;
}
DWORD GetArchiveBlockPrefixSize(void)
{
    Trace(8, g_prefix, 0, 0);
    return g_prefix;
}
DWORD __fastcall GetArchiveBlockAddress(DWORD dwBase, DWORD dwOffset)
{
    DWORD result = (g_blockFail >> g_blocks++) & 1 ? 0 : dwBase + dwOffset + g_bias;
    Trace(9, dwBase - (DWORD)g_arena, dwOffset, result ? result - (DWORD)g_arena : 0);
    return result;
}
static DWORD *__fastcall ProbeFindResourceEntry(DWORD dwTag, int nId, DWORD **ppArchive, DWORD **ppDirectory)
{
    Trace(10, dwTag, nId, ppArchive != ppDirectory);
    if (!g_found) return 0;
    *ppArchive = (DWORD *)(g_arena + 0x100); *ppDirectory = (DWORD *)(g_arena + 0x140);
    return (DWORD *)(g_arena + 0x180);
}
static DWORD *__fastcall ProbeAcquireArchiveIoSlot(DWORD *pArchive, DWORD **ppSlot)
{
    Trace(11, Token(pArchive), 0, 0);
    *ppSlot = (DWORD *)(g_arena + 0x200);
    return g_slotFail ? 0 : (DWORD *)(g_arena + 0x280);
}
static long __cdecl Seek(int fd, long nOffset, int nOrigin)
{
    Trace(12, fd, nOffset, nOrigin)->d = ((DWORD *)(g_arena + 0x280))[12];
    return nOffset;
}
HANDLE __fastcall OpenAssetFile(const char *pszPath)
{
    Trace(13, Token(pszPath), 0, 0)->d = Hash(pszPath, strlen(pszPath));
    return g_openFail ? INVALID_HANDLE_VALUE : FILE_HANDLE;
}
static BOOL WINAPI FileRead(HANDLE hFile, LPVOID pBuffer, DWORD nBytes, LPDWORD pRead, LPOVERLAPPED pOverlapped)
{
    DWORD i, call;
    if (hFile != FILE_HANDLE) return g_ReadFile(hFile, pBuffer, nBytes, pRead, pOverlapped);
    call = g_reads++;
    Trace(14, Token(pBuffer), nBytes, call)->d = (DWORD)pOverlapped ^ (pRead ? 0x100 : 0);
    if (pRead) *pRead = nBytes;
    if ((g_readFail >> call) & 1) return FALSE;
    if (!call) *(DWORD *)pBuffer = g_length;
    else {
        for (i = 0; i < nBytes && i < 0x1000; ++i) ((BYTE *)pBuffer)[i] = (BYTE)(i * 29 + g_seed * 7 + 3);
        if (nBytes >= 16) ((DWORD *)pBuffer)[3] = g_frames;
    }
    return TRUE;
}
static BOOL WINAPI FileClose(HANDLE hFile)
{
    if (hFile != FILE_HANDLE) return g_CloseHandle(hFile);
    Trace(15, (DWORD)hFile, 0, 0);
    return TRUE;
}
int __fastcall ReleaseMafLock(DWORD *pValue)
{
    Trace(16, Token(pValue), *pValue, 0);
    *pValue = 0;
    return 0;
}
static void __fastcall ProbeAllocMafScratchBuffer(char bAllocate) { Trace(17, (BYTE)bAllocate, 0, 0); }
static void ProbeLoadRootMafFamily(void) { Trace(18, 0, 0, 0); }
static unsigned long __cdecl BeginThread(void *pSecurity, unsigned nStack, unsigned (__stdcall *pStart)(void *),
                                         void *pArgument, unsigned nFlags, unsigned *pThreadId)
{
    Trace(19, Token((void *)pStart), (DWORD)pSecurity ^ nStack << 8 ^ nFlags << 16, Token(pThreadId))->d = (DWORD)pArgument;
    *pThreadId = 0x1d;
    return 0x7ead;
}
void ShutdownSubsystems(void) { Trace(20, 0, 0, 0); }
void SavePoolRaceMark(void) { Trace(21, 0, 0, 0); }
void InitializeGlobalAssets(void) { Trace(22, 0, 0, 0); }
DWORD *LoadCourseData(void)
{
    Trace(23, g_course, 0, 0);
    return g_course ? (DWORD *)(g_arena + 0x500) : 0;
}
void __fastcall ConfigureScaledViewport(int nWidth, int nHeight) { Trace(24, nWidth, nHeight, 0); }
void ResetNetworkGlobals(void) { Trace(25, 0, 0, 0); }
void ResetRenderBuckets(void) { Trace(26, 0, 0, 0); }
void __fastcall PrepareRace(DWORD *pCourseTree) { Trace(27, Token(pCourseTree), 0, 0); }
void ResetEntityIds(void) { Trace(28, 0, 0, 0); }
static HFONT WINAPI Font(int nHeight, int nWidth, int nEscapement, int nOrientation, int nWeight, DWORD bItalic,
                         DWORD bUnderline, DWORD bStrike, DWORD nCharset, DWORD nPrecision, DWORD nClip,
                         DWORD nQuality, DWORD nPitch, LPCSTR pszFace)
{
    DWORD args[12];
    args[0] = nWidth; args[1] = nEscapement; args[2] = nOrientation; args[3] = nWeight; args[4] = bItalic;
    args[5] = bUnderline; args[6] = bStrike; args[7] = nCharset; args[8] = nPrecision; args[9] = nClip;
    args[10] = nQuality; args[11] = nPitch;
    Trace(29, nHeight, Hash(args, sizeof(args)), Token(pszFace))->d = Hash(pszFace, strlen(pszFace));
    return (HFONT)(0xf000 + g_fonts++);
}
static void WINAPI Enter(LPCRITICAL_SECTION pLock)
{
    if (pLock != &g_RaceStateCritSec && pLock != (LPCRITICAL_SECTION)(g_image + 0xb88a0)) {
        g_EnterCriticalSection(pLock);
        return;
    }
    Trace(30, Token(pLock), 0, 0);
}
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension)
{
    Fail("Unexpected asset path request");
    return 0;
}
void __fastcall FreeBikerSheetBuffer(DWORD *pRecord) { Fail("Unexpected biker sheet release"); }
int LoadBikerFrameTables(void) { Fail("Unexpected frame-table load"); return 0; }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected pooled allocation reset"); }
void __fastcall CloseMappedFile(const void *pView, HANDLE hFile, HANDLE hMap) { Fail("Unexpected mapped file close"); }
void __fastcall ReleaseArchiveFile(DWORD *pData) { Fail("Unexpected archive file release"); }
void __fastcall FixupPackedImagePointers(DWORD *pData) { Fail("Unexpected data fixup"); }
void __fastcall MaskTo16Bit(DWORD *pRecord) { Fail("Unexpected record mask"); }
DWORD *__fastcall GetFamilyChunkHeader(int nFamily)
{
    Fail("Unexpected family header request");
    return 0;
}
int __fastcall ReadChunkPayloadBytes(DWORD *pArchive, DWORD *pEntry, DWORD **ppBuffer, char bNewBuffer)
{
    Fail("Unexpected chunk payload read");
    return 0;
}
void *__fastcall ResizeHeapBuffer(void *pBuffer, unsigned int nSize)
{
    Fail("Unexpected buffer resize");
    return 0;
}
int __fastcall DecompressAssetBlock(void *pSource, DWORD nPacked, DWORD nLength, void *pOutput, DWORD nFlags)
{
    Fail("Unexpected block decompression");
    return 0;
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Redirect(void *pAddress, void *pFunction)
{
    DWORD old;
    BYTE *p = (BYTE *)pAddress;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot patch probe boundary");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}
static void Import(DWORD rva, const char *pszName, void *pFunction)
{
    *(void **)(g_image + rva) = pFunction;
    HookImport(pszName, pFunction);
}
static int SortKey(int k, DWORD *r)
{
    static const int extremes[] = {0, 1, -1, 0x7fffffff, (int)0x80000000, 0x40000000, -0x40000000, 2};
    DWORD v = Next(r);
    switch (g_keys) {
    case 0: return (int)v;
    case 1: return (int)((v >> 16) % 8);
    case 2: return k * 3;
    case 3: return -k * 5;
    case 4: return 0x42;
    case 5: return extremes[(v >> 16) & 7];
    default: return k < g_n / 2 ? k : g_n - k;
    }
}
static void MakeArchive(void)
{
    static const int sizes[] = {0, -1, 0x7fffffff, 1, -0x100, (int)0x80000000, 0x10, 3};
    DWORD r = g_seed * 2654435761UL + g_layout * 40503UL + g_entries * 977UL + 11, v;
    DWORD *entry;
    int i, j, t, count = g_entries > 0 ? g_entries : 0, order[128], offset, size, delta;
    for (i = 0; i < (int)sizeof(g_file); i += 4) *(DWORD *)(g_file + i) = Next(&r);
    *(DWORD *)(g_file + 8) = g_version;
    *(int *)(g_file + 0x38 + g_bias) = g_entries;
    delta = 0x40 + g_bias * 2 + count * 32;
    for (i = 0; i < count; ++i) order[i] = i;
    for (i = count - 1; i > 0; --i) { j = Next(&r) % (i + 1); t = order[i]; order[i] = order[j]; order[j] = t; }
    for (i = 0; i < count; ++i) {
        entry = (DWORD *)(g_file + 0x40 + g_bias + order[i] * 32);
        v = Next(&r) >> 28;
        size = g_layout == 4 ? sizes[v & 7] : (int)(Next(&r) >> 24);
        switch (g_layout) {
        case 1: offset = delta + (v < 6 ? 0 : v < 10 ? g_prefix + (int)v - 5 : v < 13 ? (int)v - 9 : -(int)v); break;
        case 2: offset = (int)Next(&r); break;
        case 3: offset = 0x40 + g_bias * 2 + count * 32 + (int)(v & 3) * 16; break;
        default: offset = delta;
        }
        entry[2] = offset; entry[3] = size;
        delta = offset + size + g_prefix;
    }
    g_fileSize = 0x40 + g_bias + count * 32 + (g_seed & 3) * 4;
}
static void Seed(void)
{
    unsigned int i, j;
    DWORD r = g_seed * 0x9e3779b1UL + g_kind * 0x85ebca6bUL + g_cases * 0x27d4eb2fUL + 1;
    DWORD *p;
    BYTE *storage;
    g_count[g_side] = 0; memset(g_events[g_side], 0, sizeof(g_events[g_side]));
    g_allocs = g_blocks = g_reads = g_fonts = 0; g_used = ALLOC_BASE; g_fill = r ^ 0x5bd1e995;
    memset(g_arena, 0xcd, sizeof(g_arena));
    for (i = 0; i < ALLOC_BASE; i += 4) *(DWORD *)(g_arena + i) = Next(&r);
    for (i = 0; i < REGIONS; ++i) {
        storage = g_side ? (BYTE *)g_regions[i].p : g_image + g_regions[i].rva;
        for (j = 0; j < g_regions[i].size; ++j) storage[j] = (BYTE)(Next(&r) >> 24);
    }
    switch (g_kind) {
    case 0:
        for (i = 0; i < (unsigned int)g_n; ++i) {
            j = g_order == 0 ? i : g_order == 1 ? g_n - 1 - i : (i * 7 + g_seed) % g_n;
            ((BYTE **)(g_arena + 0x800))[i] = g_arena + 0x2000 + j * 32;
            *(int *)(g_arena + 0x2000 + j * 32 + 8) = SortKey(j, &r);
        }
        g_used = ALLOC_LIMIT;
        break;
    case 1:
        p = (DWORD *)(g_arena + 0x40);
        ((DWORD *)g_arena)[1] = (DWORD)p; p[9] = 0x2460 + g_seed; p[11] = g_sizeField;
        strcpy((char *)g_arena + 0x700, "Data/Sound/Race.SMP");
        break;
    case 2:
        ((DWORD *)(g_arena + 0x180))[2] = g_offset;
        p = (DWORD *)(g_arena + 0x200);
        p[0] = g_resident == 0 ? 0 : g_resident == 1 ? 1 : 0x80000000;
        p[3] = (DWORD)(g_arena + 0x400) - g_offset; p[5] = g_same & 2 ? g_offset : g_offset ^ 0x10;
        g_arena[0x400] = g_view;
        p = (DWORD *)(g_arena + 0x280);
        p[9] = 0x31 + g_seed; p[12] = g_same & 1 ? g_offset : g_offset + 1;
        G(DWORD, g_nResourceOpenError, 0xc5d84) = g_error;
        break;
    case 3:
        strcpy((char *)g_arena + 0x700, "Data/Bikers/Template.MIP");
        break;
    case 5:
        p = (DWORD *)(g_arena + 0x500);
        p[4] = g_course == 1 ? 0 : (DWORD)(g_arena + 0x540);
        ((DWORD *)(g_arena + 0x540))[3] = g_course == 2 ? 0 : (DWORD)(g_arena + 0x600);
        G(BYTE, g_bIsNetworkHost, 0xc5af9) = g_serial; G(BYTE, g_bHasJoinedNetwork, 0xc5b00) = g_ipx;
        G(BYTE, g_bHiRes, 0x75380) = g_hiRes; G(BYTE, g_bInset, 0x75390) = g_wide;
        G(int, g_nViewWidth, 0x6667c) = g_width; G(int, g_nViewHeight, 0x66678) = g_height;
    case 4:
        g_arena[0x60c] = g_countByte;
        G(DWORD, g_dwMafArchiveMode, 0x9e54c) = g_archive == 2 ? 0x80000000 : g_archive;
        G(BYTE, g_bPreferVxdAllocation, 0x753cc) = g_flag;
        for (i = 0; i < 4; ++i) {
            j = Next(&r);
            (g_side ? g_adwMafBankSize : (DWORD *)(g_image + 0x9e560))[i] = g_mode == 1 && i == 2 ? 0xffffffff : (j >> 22) + (i & 1);
        }
        break;
    }
}
static void Run(Snapshot *s)
{
    unsigned int i, offset = 0;
    BYTE *path = g_arena + 0x700;
    Seed(); memset(s, 0, sizeof(*s));
    switch (g_kind) {
    case 0: if (g_side) SortEntriesByOffset((BYTE **)(g_arena + 0x800), g_n);
        else ((void (__fastcall *)(BYTE **, int))(g_image + 0x151d0))((BYTE **)(g_arena + 0x800), g_n); break;
    case 1: s->result = (DWORD)(g_side ? LoadPreparedArchive((char *)path, g_flag) :
        ((DWORD *(__fastcall *)(const char *, BYTE))(g_image + 0x14f90))((char *)path, g_flag)); break;
    case 2: s->result = g_side ? SeekResource(g_tag, g_id) : ((int (__fastcall *)(DWORD, int))(g_image + 0x158f0))(g_tag, g_id); break;
    case 3: s->result = (DWORD)(g_side ? LoadSpriteSheetMip((char *)path, g_flag, (DWORD *)(g_arena + 0x780)) :
        ((DWORD *(__fastcall *)(const char *, BYTE, DWORD *))(g_image + 0x32f90))((char *)path, g_flag, (DWORD *)(g_arena + 0x780))); break;
    case 4: if (g_side) InitializeMafStreams(g_arena + 0x600); else ((void (__fastcall *)(BYTE *))(g_image + 0x4a4d0))(g_arena + 0x600); break;
    case 5: if (g_side) LoadRace(); else ((void (*)(void))(g_image + 0x42990))(); break;
    }
    for (i = 0; i < REGIONS; ++i) {
        if (offset + g_regions[i].size > sizeof(s->globals)) Fail("Load snapshot capacity");
        memcpy(s->globals + offset, g_side ? g_regions[i].p : g_image + g_regions[i].rva, g_regions[i].size);
        offset += g_regions[i].size;
    }
    memcpy(s->arena, g_arena, sizeof(g_arena));
}
static void Check(int kind)
{
    Snapshot *s = g_snapshots;
    unsigned int i;
    g_kind = kind; g_side = 0; Run(s); g_side = 1; Run(s + 1);
    if (memcmp(s, s + 1, sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], sizeof(g_events[0]))) {
        fprintf(stderr, "Load mismatch kind=%d case=%d seed=%d n=%d keys=%d order=%d version=%d prefix=%d bias=%d entries=%d layout=%d fail=%lx blocks=%lx size=%lx node=%d flag=%x\n",
            kind, g_cases, g_seed, g_n, g_keys, g_order, g_version, g_prefix, g_bias, g_entries, g_layout, g_fail,
            g_blockFail, g_sizeField, g_nodeFail, g_flag);
        fprintf(stderr, "found=%d slot=%d resident=%d same=%d offset=%lx view=%x error=%lx tag=%lx id=%d open=%d read=%d length=%lx frames=%lx\n",
            g_found, g_slotFail, g_resident, g_same, g_offset, g_view, g_error, g_tag, g_id, g_openFail, g_readFail, g_length, g_frames);
        fprintf(stderr, "count=%x archive=%d mode=%d course=%d serial=%x ipx=%x hires=%x wide=%x width=%d height=%d results=%lx/%lx events=%d/%d\n",
            g_countByte, g_archive, g_mode, g_course, g_serial, g_ipx, g_hiRes, g_wide, g_width, g_height,
            s[0].result, s[1].result, g_count[0], g_count[1]);
        for (i = 0; i < sizeof(*s); ++i) if (((BYTE *)s)[i] != ((BYTE *)(s + 1))[i]) {
            fprintf(stderr, "snapshot %u (%s +%x): %x/%x\n", i, i < offsetof(Snapshot, arena) ? "globals" : "arena",
                i < offsetof(Snapshot, arena) ? i - offsetof(Snapshot, globals) : i - offsetof(Snapshot, arena),
                ((BYTE *)s)[i], ((BYTE *)(s + 1))[i]); break;
        }
        for (i = 0; i < EVENTS; ++i) if (memcmp(&g_events[0][i], &g_events[1][i], sizeof(Event))) {
            fprintf(stderr, "event %u: %lu %lx %lx %lx %lx %lx / %lu %lx %lx %lx %lx %lx\n", i,
                g_events[0][i].kind, g_events[0][i].a, g_events[0][i].b, g_events[0][i].c, g_events[0][i].d, g_events[0][i].state,
                g_events[1][i].kind, g_events[1][i].a, g_events[1][i].b, g_events[1][i].c, g_events[1][i].d, g_events[1][i].state); break;
        }
        Fail("Retail and C loader behavior differ");
    }
    ++g_cases;
}
static void Reset(void)
{
    g_fail = g_blockFail = 0; g_nodeFail = g_found = g_slotFail = g_openFail = g_readFail = g_course = g_mode = 0;
}
int main(int argc, char **argv)
{
    static const int counts[] = {1, 2, 3, 4, 5, 8, 13, 14, 40, 41, 121, 122};
    static const int prefixes[] = {16, 8, 0, 12};
    static const BYTE flags[] = {0, 1, 0x80, 0xff};
    static const DWORD blockFails[] = {0, 2, 4, 8, 0x20};
    static const DWORD offsets[] = {0, 0x30, 0x12345, 0x7fffffff, 0x80000000, 0xffffffff};
    static const BYTE views[] = {0, 0x41, 0x7f, 0x80, 0xff};
    static const DWORD errors[] = {0, 3, 0xffffffff};
    static const DWORD tags[] = {0, 0x424e4b20, 0xffffffff, 0x12345678};
    static const int ids[] = {0, 7, -1, 0x7fffffff};
    static const DWORD lengths[] = {0, 4, 0x10, 0x1c, 0x40, 0x100, 0xffffffe4, 0x7fffffff, 0xffffffff};
    static const DWORD frames[] = {0, 1, 2, 7, 40, 0xffffffff, 0x80000000};
    static const BYTE countBytes[] = {0, 1, 2, 3, 4, 5, 0x7f, 0x80, 0xff};
    static const int widths[] = {320, 0, -1};
    static const int heights[] = {240, 0, 0x7fffffff};
    int i, j, k, p, b;
    HMODULE hKernel = GetModuleHandle("kernel32.dll");
    if (argc != 2) Fail("Usage: LOADPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    if (*(int *)(g_image + 0x6667c) != 320 || strcmp((char *)g_image + 0x6b28c, g_szFontBadloc) ||
        strcmp((char *)g_image + 0x6b200, "Wingdings") || strcmp((char *)g_image + 0x6b20c, "Arial") ||
        strcmp((char *)g_image + 0x6e12c, "Small Fonts") || strcmp((char *)g_image + 0x6e138, "New Courier") ||
        g_image[0x151d0] != 0x83 || g_image[0x14f90] != 0x83) Fail("Loader image state differs from retail");
    g_ReadFile = (BOOL (WINAPI *)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED))GetProcAddress(hKernel, "ReadFile");
    g_CloseHandle = (BOOL (WINAPI *)(HANDLE))GetProcAddress(hKernel, "CloseHandle");
    g_EnterCriticalSection = (void (WINAPI *)(LPCRITICAL_SECTION))GetProcAddress(hKernel, "EnterCriticalSection");
    if (!g_ReadFile || !g_CloseHandle || !g_EnterCriticalSection) Fail("Cannot resolve forwarded imports");
    Hook(0x14910, PoolAlloc); Hook(0x14980, PoolFree); Hook(0x14c00, AllocPooledBuffer); Hook(0x14c70, FreePooledBuffer);
    Hook(0x14db0, ProbeOpenAndLinkArchive); Hook(0x14f10, ProbeCloseAndUnlinkArchive); Hook(0x149a0, GetArchiveBlockPrefixSize);
    Hook(0x149b0, GetArchiveBlockAddress); Hook(0x5ad90, Read); Hook(0x15470, ProbeFindResourceEntry);
    Hook(0x156d0, ProbeAcquireArchiveIoSlot); Hook(0x59780, Seek); Hook(0x4c420, OpenAssetFile);
    Hook(0x4a1c0, ReleaseMafLock); Hook(0x4a5a0, ProbeAllocMafScratchBuffer); Hook(0x4a380, ProbeLoadRootMafFamily); Hook(0x58240, BeginThread);
    Hook(0x1e210, ShutdownSubsystems); Hook(0x14a00, SavePoolRaceMark); Hook(0x41770, InitializeGlobalAssets);
    Hook(0x41940, LoadCourseData); Hook(0x4fcb0, ConfigureScaledViewport); Hook(0x40440, ResetNetworkGlobals);
    Hook(0x44e30, ResetRenderBuckets); Hook(0x4b250, PrepareRace); Hook(0x4f460, ResetEntityIds);
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd0000);
    Redirect(_read, Read); Redirect(_lseek, Seek); Redirect(_beginthreadex, BeginThread);
    Redirect(OpenAndLinkArchive, ProbeOpenAndLinkArchive); Redirect(CloseAndUnlinkArchive, ProbeCloseAndUnlinkArchive);
    Redirect(FindResourceEntry, ProbeFindResourceEntry); Redirect(AcquireArchiveIoSlot, ProbeAcquireArchiveIoSlot);
    Redirect(AllocMafScratchBuffer, ProbeAllocMafScratchBuffer); Redirect(LoadRootMafFamily, ProbeLoadRootMafFamily);
    Import(0xca6b4, "ReadFile", FileRead); Import(0xca6a8, "CloseHandle", FileClose);
    Import(0xca5e8, "CreateFontA", Font); Import(0xca698, "EnterCriticalSection", Enter);
    for (g_n = 1; g_n <= 130; g_n = g_n < 45 ? g_n + 1 : g_n < 120 ? 120 : g_n + 1)
        for (g_keys = 0; g_keys < 7; ++g_keys) for (g_order = 0; g_order < 3; ++g_order) for (g_seed = 0; g_seed < 3; ++g_seed) Check(0);
    for (i = 0; i < 6; ++i) for (g_keys = 0; g_keys < 7; ++g_keys) for (g_order = 0; g_order < 3; ++g_order) {
        g_n = i == 0 ? 363 : i == 1 ? 364 : i == 2 ? 365 : i == 3 ? 1000 : i == 4 ? 1093 : 1094; g_seed = i; Check(0);
    }
    for (g_version = 0; g_version < 4; ++g_version) for (p = 0; p < 4; ++p) for (b = 0; b < 3; ++b)
        for (i = 0; i < 12; ++i) for (g_layout = 0; g_layout < 5; ++g_layout) {
            g_prefix = prefixes[p];
            if (!((g_version == 1 && g_prefix == 16) || (g_version == 2 && g_prefix == 8)) && (g_layout || i > 2 || b)) continue;
            g_bias = b == 0 ? g_prefix : b == 1 ? 0 : 4; g_entries = counts[i];
            for (g_seed = 0; g_seed < 8; ++g_seed) {
                g_flag = flags[(g_seed + i) & 3]; g_blockFail = blockFails[(g_seed + g_layout + i) % 5];
                MakeArchive(); g_sizeField = g_fileSize; Check(1);
            }
        }
    g_blockFail = 0; g_layout = 0;
    for (k = 0; k < 7; ++k) for (g_version = 1; g_version < 3; ++g_version) for (g_seed = 0; g_seed < 4; ++g_seed) {
        g_prefix = g_version == 1 ? 16 : 8; g_bias = g_prefix; g_entries = k == 3 ? 0 : k == 4 ? -1 : 1 + g_seed * 3;
        g_nodeFail = k == 0; g_fail = k == 1 ? 1 : k == 2 || k == 3 ? 2 : 0; g_flag = flags[g_seed];
        MakeArchive(); g_sizeField = k == 5 ? 0x7fffffff : k == 6 ? 0xffffffff : g_fileSize; Check(1);
    }
    Reset();
    for (g_found = 0; g_found < 2; ++g_found) for (g_slotFail = 0; g_slotFail < 2; ++g_slotFail)
        for (g_resident = 0; g_resident < 3; ++g_resident) for (g_same = 0; g_same < 4; ++g_same)
            for (i = 0; i < 6; ++i) for (j = 0; j < 5; ++j) {
                g_offset = offsets[i]; g_view = views[j]; g_error = errors[(i + j) % 3];
                g_tag = tags[(i + g_same) & 3]; g_id = ids[(j + g_resident) & 3]; g_seed = i + j; Check(2);
            }
    Reset();
    for (k = 0; k < 7; ++k) for (i = 0; i < 9; ++i) for (j = 0; j < 7; ++j) for (g_seed = 0; g_seed < 3; ++g_seed) {
        g_openFail = k == 1; g_readFail = k == 2 ? 1 : k == 3 ? 2 : k == 4 ? 3 : 0; g_fail = k == 5;
        g_length = lengths[i]; g_frames = frames[j]; g_flag = flags[(g_seed + k) & 3]; Check(3);
    }
    Reset();
    for (i = 0; i < 9; ++i) for (g_archive = 0; g_archive < 3; ++g_archive) for (k = 0; k < 6; ++k) for (g_seed = 0; g_seed < 3; ++g_seed) {
        g_countByte = countBytes[i]; g_flag = flags[(g_seed + k) & 3]; g_mode = k == 5;
        g_fail = k == 0 || k == 5 ? 0 : 1 << (k - 1); Check(4);
    }
    Reset();
    for (k = 0; k < 6; ++k) for (g_hiRes = 0; g_hiRes < 2; ++g_hiRes) for (g_wide = 0; g_wide < 2; ++g_wide)
        for (g_course = 0; g_course < 4; ++g_course) for (i = 0; i < 3; ++i) for (g_seed = 0; g_seed < 2; ++g_seed) {
            g_serial = k & 1 ? (k == 5 ? 0x80 : 1) : 0; g_ipx = k >= 2 && k != 5 ? (k == 4 ? 0x40 : 1) : 0;
            g_width = widths[i]; g_height = heights[(i + g_seed) % 3]; g_archive = (BYTE)(g_seed + i) % 3;
            g_countByte = countBytes[(k + i + g_course) % 9]; g_flag = flags[(i + g_seed) & 3];
            g_mode = i == 2 && g_seed; g_fail = g_course == 3 && i == 1 ? 1 << g_seed : 0; Check(5);
        }
    printf("Loader: %d paired retail/C cases passed (archive, file, pool, GDI and thread boundaries controlled)\n", g_cases);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
int __fastcall ReleaseGameResources(int nCode) { Fail("Unexpected MAF archive load"); return 0; }
char g_szDataPath[1], g_szRscExtension[1], g_szFamiliesFileName[1];
BYTE g_abFloorLog2[257];
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pParent) { Fail("Unexpected MAF chunk parse"); return 0; }
DWORD __fastcall TryAcquireMafLock(DWORD *pValue, DWORD dwValue) { Fail("Unexpected MAF lock"); return 0; }
