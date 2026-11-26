// Isolated lookup probe. Map an in-memory copy of the secondary executable; never run its
// entry point or open a file. Both sides work on the same test records. The secondary
// procedures read their own globals inside the private copy, the reconstructions read the
// game's, and every case gives both the same values. Nothing either side calls is replaced:
// the five-level lookup runs the linked TryAcquireMafLock and ReleaseMafLock, and the other
// four procedures call nothing.
#include "../../../tests/RETAIL.H"

void *__fastcall GetMafGroupLeafItem(DWORD dwEntry, DWORD dwTable, DWORD dwGroup, DWORD dwLeaf, DWORD dwItem);
DWORD __fastcall GetMafBankSize(int nBank);
void __fastcall GetTileEventSpan(void *pTile, void *pSpan);
void __fastcall BindTdprFrame(void *pShape, int nFrame, void *pFrame);
void *__fastcall GetAnimHeadRecord(void *pChunks, int nIndex);

extern int g_nMafStreamCount;
extern DWORD g_adwMafBankLock[4];
extern void *g_pMafStreamBank[4];
extern DWORD g_adwMafBankSize[4];
extern DWORD g_adwReciprocalTable[1024];

typedef void *(__fastcall *LeafItemFn)(DWORD, DWORD, DWORD, DWORD, DWORD);
typedef DWORD (__fastcall *BankSizeFn)(int);
typedef void (__fastcall *SpanFn)(void *, void *);
typedef void (__fastcall *BindFn)(void *, int, void *);
typedef void *(__fastcall *HeadFn)(void *, int);

// The secondary image's procedures and its globals.
#define ANN_LEAF_ITEM 0x004659c0
#define ANN_BANK_SIZE 0x00466090
#define ANN_EVENT_SPAN 0x00461ec0
#define ANN_BIND_TDPR 0x0041c5f0
#define ANN_HEAD_RECORD 0x0041c6d0
#define ANN_STREAM_COUNT 0x005a29e0
#define ANN_BANK_LOCK 0x005ce1f4
#define ANN_STREAM_BANK 0x005ce204
#define ANN_BANK_SIZES 0x005ce2c0
#define ANN_RECIPROCAL 0x00602660

#define KINDS 5
#define POOL_DWORDS 0x40000
#define TILES 600
#define TILE_BYTES 0x40
#define FRAMES 8
#define RECORD_BYTES 0x48
#define NODE_BYTES 0xa8
#define CHUNK_HEAD 12
#define TAG_TDPR 0x52504454

static BYTE *g_ann;
#define ANN(type, address) ((type *)(g_ann + (address) - 0x00400000))

// A mismatch names the procedure it is in; the verifier requires each negative control to fail in its own.
static const char *const g_names[KINDS] = {"GetMafGroupLeafItem", "GetMafBankSize", "GetTileEventSpan",
                                           "BindTdprFrame", "GetAnimHeadRecord"};
static int g_side, g_kind, g_case, g_cases;
static int g_counts[KINDS], g_found, g_lockedOut, g_wide, g_signedOnly, g_bound;

struct Snapshot {
    DWORD result;
    DWORD adwState[12];
    BYTE abRecord[RECORD_BYTES];
    BYTE abNode[CHUNK_HEAD + NODE_BYTES];
    DWORD dwHash;
};
static struct Snapshot g_results[2];

static DWORD Hash(const void *pData, DWORD nSize, DWORD value)
{
    const BYTE *p = (const BYTE *)pData;
    while (nSize--) value = value * 33 + *p++;
    return value;
}

static DWORD g_seed;
static DWORD Next(void)
{
    g_seed = g_seed * 1103515245 + 12345;
    return g_seed >> 8;
}

// The rest of what the lookup objects and their real data owners name.
// None of the five procedures reaches any of it.
static void Unreached(void) { Fail("A procedure outside the five ran"); }
void __fastcall PoolAlloc(unsigned int nBytes) { Unreached(); }
void __fastcall SeekResource(int a, int b) { Unreached(); }
void __fastcall BuildAssetPath(int a, int b, int c) { Unreached(); }
void __fastcall FixupPackedImagePointers(int a) { Unreached(); }
void __fastcall MaskTo16Bit(int a) { Unreached(); }
void __fastcall ParseDataChunks(int a, int b) { Unreached(); }
void __fastcall GetFamilyChunkHeader(int a) { Unreached(); }
void __fastcall ComputeVectorAngle(int a, int b) { Unreached(); }
void __fastcall ReleaseGameResources(int a) { Unreached(); }
void __fastcall ResetPooledAlloc(int a) { Unreached(); }
void __fastcall AllocPooledBuffer(int a, int b, int c, int d) { Unreached(); }
void __fastcall FreePooledBuffer(int a) { Unreached(); }
void __fastcall LoadIndexedArchive(int a, int b, int c, int d) { Unreached(); }
void __fastcall FreeAssetCache(int a) { Unreached(); }
void __fastcall LoadTaggedChunkIntoBuffer(int a, int b, int c) { Unreached(); }

// Kind 0: four banks of nested count-prefixed arrays. A bank's root holds its table count, then the tables.
static DWORD g_pool[POOL_DWORDS];
static int g_poolUsed;
static DWORD *g_banks[4];

static DWORD *Array(DWORD nCount)
{
    DWORD *p;
    if (g_poolUsed + nCount + 1 > POOL_DWORDS) Fail("Lookup pool overflow");
    p = g_pool + g_poolUsed + 1;
    p[-1] = nCount;
    g_poolUsed += nCount + 1;
    return p;
}

static void BuildBanks(void)
{
    static const DWORD tables[4] = {3, 1, 0, 5};
    static const DWORD entries[5] = {3, 64, 1, 0, 4};
    static const DWORD groups[4] = {2, 0, 4, 1};
    static const DWORD leaves[3] = {1, 3, 0};
    static const DWORD items[4] = {2, 5, 0, 1};
    DWORD b, t, e, g, l, i, n = 0;
    for (b = 0; b < 4; ++b) {
        DWORD *pRoot = Array(tables[b] ? tables[b] : 1) - 1;
        pRoot[0] = tables[b];
        g_banks[b] = pRoot;
        for (t = 0; t < (tables[b] ? tables[b] : 1); ++t) {
            DWORD *pTable = Array(entries[(b + t) % 5]);
            pRoot[1 + t] = (DWORD)pTable;
            for (e = 0; e < pTable[-1]; ++e) {
                DWORD *pEntry = Array(groups[(b + t + e) % 4]);
                pTable[e] = (DWORD)pEntry;
                for (g = 0; g < pEntry[-1]; ++g) {
                    DWORD *pGroup = Array(leaves[(t + e + g) % 3]);
                    pEntry[g] = (DWORD)pGroup;
                    for (l = 0; l < pGroup[-1]; ++l) {
                        DWORD *pLeaf = Array(items[(e + g + l) % 4]);
                        pGroup[l] = (DWORD)pLeaf;
                        for (i = 0; i < pLeaf[-1]; ++i) {
                            ++n;
                            pLeaf[i] = n % 7 ? 0x70000000 + n : 0;
                        }
                    }
                }
            }
        }
    }
}

// Four more banks whose every count, at all five levels, has its high bit set over three real elements.
// An index with its own high bit set is then below the count as an unsigned value, so only the signed
// test turns it away. Without that test the index, scaled by four, wraps onto one of the real elements.
#define WIDE_REAL 3
static DWORD *g_wideBanks[4];

static DWORD *WideArray(DWORD nBank, DWORD nLevel)
{
    static const DWORD counts[4] = {0x80000001, 0x80000002, 0x80000003, 0xffffffff};
    DWORD *p = Array(WIDE_REAL);
    p[-1] = counts[(nBank + nLevel) % 4];
    return p;
}

static void BuildWideBanks(void)
{
    DWORD b, t, e, g, l, i, n = 0;
    for (b = 0; b < 4; ++b) {
        DWORD *pTables = WideArray(b, 0);
        g_wideBanks[b] = pTables - 1;
        for (t = 0; t < WIDE_REAL; ++t) {
            DWORD *pTable = WideArray(b, 1);
            pTables[t] = (DWORD)pTable;
            for (e = 0; e < WIDE_REAL; ++e) {
                DWORD *pEntry = WideArray(b, 2);
                pTable[e] = (DWORD)pEntry;
                for (g = 0; g < WIDE_REAL; ++g) {
                    DWORD *pGroup = WideArray(b, 3);
                    pEntry[g] = (DWORD)pGroup;
                    for (l = 0; l < WIDE_REAL; ++l) {
                        DWORD *pLeaf = WideArray(b, 4);
                        pGroup[l] = (DWORD)pLeaf;
                        for (i = 0; i < WIDE_REAL; ++i) {
                            ++n;
                            pLeaf[i] = n % 7 ? 0x71000000 + n : 0;
                        }
                    }
                }
            }
        }
    }
}

// Whether a lookup in a wide bank reaches an index that is below its count as an unsigned value and negative.
static int StoppedBySignAlone(const DWORD *pBank, const DWORD *pIndexes)
{
    const DWORD *p = pBank + 1;
    int i;
    for (i = 0; i < 5; ++i) {
        if (pIndexes[i] >= p[-1]) return 0;
        if ((int)pIndexes[i] < 0) return 1;
        p = (const DWORD *)p[pIndexes[i]];
    }
    return 0;
}

static const int g_streamCounts[] = {4, 5, 3, 2, 1, 0, -1};
static const DWORD g_lockSets[][4] = {{0, 0, 0, 0}, {1, 1, 1, 1}, {2, 0, 1, 0}, {0xffffffff, 1, 0, 2}, {0, 1, 0, 1}};
static const DWORD g_entryIndexes[] = {0, 1, 2, 3, 4, 62, 63};
static const DWORD g_entryHigh[] = {0, 0xffffff00, 0x12345600};
static const DWORD g_tableIndexes[] = {0, 1, 2, 3, 4, 5, 0xffffffff, 0x80000000, 0x7fffffff};
static const DWORD g_groupIndexes[] = {0, 1, 2, 3, 4, 0xffffffff, 0x80000001};
static const DWORD g_leafIndexes[] = {0, 1, 2, 3, 0xffffffff, 0x80000000};
static const DWORD g_itemIndexes[] = {0, 1, 2, 4, 5, 0xffffffff, 0x7fffffff};
static const DWORD g_wideIndexes[] = {0, 1, 2, 0x80000000, 0x80000001, 0x80000002, 0xffffffff};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define ENTRY_SETS (4 * COUNT(g_entryIndexes) * COUNT(g_entryHigh))
#define FULL_INDEXES (COUNT(g_tableIndexes) * COUNT(g_groupIndexes) * COUNT(g_leafIndexes) * COUNT(g_itemIndexes))
#define FULL_CASES (2 * COUNT(g_lockSets) * ENTRY_SETS * FULL_INDEXES)
#define SHORT_CASES (COUNT(g_streamCounts) * COUNT(g_lockSets) * ENTRY_SETS * 3 * 2 * 2 * 2)
#define WIDE_INDEXES (COUNT(g_wideIndexes) * COUNT(g_wideIndexes) * COUNT(g_wideIndexes) * COUNT(g_wideIndexes))
#define WIDE_CASES (2 * COUNT(g_lockSets) * 4 * WIDE_REAL * WIDE_INDEXES)

static void RunLeafItem(struct Snapshot *s)
{
    static const DWORD shortTables[] = {0, 1, 0xffffffff};
    DWORD c = g_case, dwEntry, dwTable, dwGroup, dwLeaf, dwItem, nBank, i;
    DWORD **ppBanks = g_banks;
    int nCount;
    const DWORD *pLocks;
    if (c < FULL_CASES) {
        dwItem = g_itemIndexes[c % COUNT(g_itemIndexes)]; c /= COUNT(g_itemIndexes);
        dwLeaf = g_leafIndexes[c % COUNT(g_leafIndexes)]; c /= COUNT(g_leafIndexes);
        dwGroup = g_groupIndexes[c % COUNT(g_groupIndexes)]; c /= COUNT(g_groupIndexes);
        dwTable = g_tableIndexes[c % COUNT(g_tableIndexes)]; c /= COUNT(g_tableIndexes);
        nCount = g_streamCounts[c % 2]; c /= 2;
    } else if (c < FULL_CASES + SHORT_CASES) {
        c -= FULL_CASES;
        dwItem = c % 2; c /= 2;
        dwLeaf = c % 2; c /= 2;
        dwGroup = c % 2; c /= 2;
        dwTable = shortTables[c % 3]; c /= 3;
        nCount = g_streamCounts[c % COUNT(g_streamCounts)]; c /= COUNT(g_streamCounts);
    } else {
        c -= FULL_CASES + SHORT_CASES;
        ppBanks = g_wideBanks;
        dwItem = g_wideIndexes[c % COUNT(g_wideIndexes)]; c /= COUNT(g_wideIndexes);
        dwLeaf = g_wideIndexes[c % COUNT(g_wideIndexes)]; c /= COUNT(g_wideIndexes);
        dwGroup = g_wideIndexes[c % COUNT(g_wideIndexes)]; c /= COUNT(g_wideIndexes);
        dwTable = g_wideIndexes[c % COUNT(g_wideIndexes)]; c /= COUNT(g_wideIndexes);
        nCount = g_streamCounts[c % 2]; c /= 2;
    }
    if (ppBanks == g_wideBanks) {
        dwEntry = c % WIDE_REAL; c /= WIDE_REAL;
    } else {
        dwEntry = g_entryIndexes[c % COUNT(g_entryIndexes)]; c /= COUNT(g_entryIndexes);
        dwEntry |= g_entryHigh[c % COUNT(g_entryHigh)]; c /= COUNT(g_entryHigh);
    }
    nBank = c % 4; c /= 4;
    dwEntry |= nBank << 6;
    pLocks = g_lockSets[c % COUNT(g_lockSets)];
    if (g_side) {
        g_nMafStreamCount = nCount;
        for (i = 0; i < 4; ++i) {
            g_adwMafBankLock[i] = pLocks[i];
            g_pMafStreamBank[i] = ppBanks[i];
        }
        s->result = (DWORD)GetMafGroupLeafItem(dwEntry, dwTable, dwGroup, dwLeaf, dwItem);
        s->adwState[0] = g_nMafStreamCount;
        memcpy(s->adwState + 1, g_adwMafBankLock, 16);
        memcpy(s->adwState + 5, g_pMafStreamBank, 16);
    } else {
        *ANN(int, ANN_STREAM_COUNT) = nCount;
        for (i = 0; i < 4; ++i) {
            ANN(DWORD, ANN_BANK_LOCK)[i] = pLocks[i];
            ANN(DWORD *, ANN_STREAM_BANK)[i] = ppBanks[i];
        }
        s->result = (DWORD)((LeafItemFn)ANN(BYTE, ANN_LEAF_ITEM))(dwEntry, dwTable, dwGroup, dwLeaf, dwItem);
        s->adwState[0] = *ANN(int, ANN_STREAM_COUNT);
        memcpy(s->adwState + 1, ANN(DWORD, ANN_BANK_LOCK), 16);
        memcpy(s->adwState + 5, ANN(DWORD, ANN_STREAM_BANK), 16);
        g_found += s->result != 0;
        g_lockedOut += (int)nBank < nCount && pLocks[nBank] == 1;
        if (ppBanks == g_wideBanks) {
            DWORD adwIndexes[5];
            adwIndexes[0] = dwTable;
            adwIndexes[1] = dwEntry & 0x3f;
            adwIndexes[2] = dwGroup;
            adwIndexes[3] = dwLeaf;
            adwIndexes[4] = dwItem;
            ++g_wide;
            g_signedOnly += (int)nBank < nCount && pLocks[nBank] != 1 && StoppedBySignAlone(ppBanks[nBank], adwIndexes);
        }
    }
}

// Kind 1: the bank size accessor. Each side also counts the indexes from -4 to 11 at which it does not
// return the dword that far from its own table.
static void RunBankSize(struct Snapshot *s)
{
    DWORD *pSizes = g_side ? g_adwMafBankSize : ANN(DWORD, ANN_BANK_SIZES);
    BankSizeFn pfn = g_side ? GetMafBankSize : (BankSizeFn)ANN(BYTE, ANN_BANK_SIZE);
    int i;
    g_seed = 0x1357 + g_case / 4;
    for (i = 0; i < 4; ++i) pSizes[i] = g_case / 4 ? Next() << 8 ^ Next() : i * 0x55555555;
    s->result = pfn(g_case % 4);
    memcpy(s->adwState, pSizes, 16);
    for (i = -4; i < 12; ++i) s->adwState[4] += pfn(i) != pSizes[i];
    if (!g_side && s->adwState[4]) Fail("Secondary accessor does not index its table");
}

// Kind 2: the tile event span. A tile here is its first 0x40 bytes; a segment its first three dwords.
static BYTE g_tiles[TILES][TILE_BYTES];
static DWORD g_segments[TILES][3];
#define SPAN_CRAFTED (8 * 8 * 3)
#define SPAN_RANDOM 60000

static void LinkTiles(int nMode, int nRing)
{
    int i, n, p;
    for (i = 0; i < TILES; ++i) {
        DWORD *pTile = (DWORD *)g_tiles[i];
        switch (nMode) {
        case 0: n = i + 1 < TILES ? i + 1 : i; p = i ? i - 1 : 0; break;
        case 1: n = i < nRing ? (i + 1) % nRing : i; p = i < nRing ? (i + nRing - 1) % nRing : i; break;
        default: n = (i * 211 + 17) % TILES; p = (i * 127 + 5) % TILES; break;
        }
        memset(pTile, 0, TILE_BYTES);
        pTile[0] = 0x11110000 + i;
        pTile[1] = 0x22220000 + i;
        pTile[2] = (DWORD)g_tiles[(i * 7 + 3) % TILES];
        pTile[3] = (DWORD)g_tiles[(i * 11 + 1) % TILES];
        pTile[4] = (DWORD)g_tiles[n];
        pTile[5] = (DWORD)g_tiles[(i * 13 + 2) % TILES];
        pTile[6] = (DWORD)g_tiles[(i * 5 + 4) % TILES];
        pTile[7] = (DWORD)g_tiles[(i * 3 + 9) % TILES];
        pTile[8] = (DWORD)g_tiles[p];
        pTile[9] = (DWORD)g_tiles[(i * 17 + 6) % TILES];
        pTile[10] = (DWORD)g_segments[i];
        g_segments[i][0] = 0x33330000 + i;
        g_segments[i][1] = 0x44440000 + i;
        g_segments[i][2] = 0x100 * i + 0x4000;
    }
}

static void RunEventSpan(struct Snapshot *s)
{
    static const int steps[] = {0, 1, 2, 126, 127, 128, 129, 200};
    static const int rings[] = {5, 127, 128, 129, 300};
    static const int rarity[] = {2, 16, 128, 200, 0};
    int c = g_case, i, nStart, nLast, nFirst;
    if (c < SPAN_CRAFTED) {
        // One last tile a chosen number of steps on, one first tile a chosen number back from where the walk stops.
        LinkTiles(0, 0);
        nStart = 250 + c % 3 * 7; c /= 3;
        nFirst = steps[c % 8]; c /= 8;
        nLast = steps[c];
        for (i = 0; i < TILES; ++i) {
            g_tiles[i][0x37] = (BYTE)(i * 37) & ~0x18;
            *(DWORD *)(g_tiles[i] + 0x38) = 0x01010101 * (BYTE)(i + 1);
        }
        g_tiles[nStart + nLast][0x37] |= 0x10;
        if (nLast > 127) nLast = 127;
        g_tiles[nStart + nLast - nFirst][0x37] |= 0x08;
    } else {
        c -= SPAN_CRAFTED;
        g_seed = 0x2468ace1 + c;
        nStart = Next() % TILES;
        LinkTiles(c % 3, rings[c / 3 % 5]);
        if (c % 3 == 1) nStart %= rings[c / 3 % 5];
        nLast = rarity[c / 15 % 5];
        nFirst = rarity[c / 75 % 5];
        for (i = 0; i < TILES; ++i) {
            BYTE bFlags = (BYTE)Next() & ~0x18;
            if (nLast && !(Next() % nLast)) bFlags |= 0x10;
            if (nFirst && !(Next() % nFirst)) bFlags |= 0x08;
            g_tiles[i][0x37] = bFlags;
            *(DWORD *)(g_tiles[i] + 0x38) = Next() << 8 ^ Next();
        }
    }
    memset(s->abRecord, 0xa5, sizeof(s->abRecord));
    (g_side ? GetTileEventSpan : (SpanFn)ANN(BYTE, ANN_EVENT_SPAN))(g_tiles[nStart], s->abRecord);
    s->dwHash = Hash(g_tiles, sizeof(g_tiles), Hash(g_segments, sizeof(g_segments), 5381));
    if (!g_side) g_bound += *(DWORD *)s->abRecord != *(DWORD *)(s->abRecord + 4);
}

// Kind 3: the TDPR binder.
static DWORD g_shape[6], g_chunks[FRAMES][8], *g_frameTable[FRAMES];
static POINT g_points[FRAMES], *g_pointTable[FRAMES];
static BYTE g_cel[CHUNK_HEAD + NODE_BYTES], g_plut[0x20];

static void RunBindTdpr(struct Snapshot *s)
{
    static const DWORD tags[] = {TAG_TDPR, 0x50444154, 0x52525044, 0, TAG_TDPR ^ 0x01000000, 0x43434220};
    static const int widths[] = {0, 1, 2, 16, 255, 256, 1000, 1023};
    static const int heights[] = {1023, 0, 512, 3, 64, 1, 257, 999};
    int c = g_case, i, nFrame, nPoints;
    nFrame = c % FRAMES; c /= FRAMES;
    nPoints = c % 2; c /= 2;
    for (i = 0; i < FRAMES; ++i) {
        g_chunks[i][0] = TAG_TDPR;
        g_chunks[i][1] = 0x20;
        g_chunks[i][2] = (i * 97 + 5) % 1024;
        g_chunks[i][3] = (i * 61 + 900) % 1024;
        g_chunks[i][4] = 0x77000000 + i;
        g_frameTable[i] = g_chunks[i];
        g_points[i].x = 0x1000 + i;
        g_points[i].y = -0x2000 - i;
        g_pointTable[i] = &g_points[i];
    }
    g_chunks[nFrame][2] = widths[c % 8]; c /= 8;
    g_chunks[nFrame][3] = heights[c % 8]; c /= 8;
    g_chunks[nFrame][0] = tags[c];
    g_shape[0] = 0x4f465353;
    g_shape[1] = (DWORD)g_frameTable;
    g_shape[2] = nPoints ? (DWORD)g_pointTable : 0;
    g_shape[3] = 0x0c0c0c0c;
    g_shape[4] = (DWORD)g_cel;
    g_shape[5] = (DWORD)g_plut;
    memset(g_cel, 0x3c, sizeof(g_cel));
    memset(g_plut, 0xc3, sizeof(g_plut));
    memset(s->abRecord, 0xa5, sizeof(s->abRecord));
    (g_side ? BindTdprFrame : (BindFn)ANN(BYTE, ANN_BIND_TDPR))(g_shape, nFrame, s->abRecord);
    memcpy(s->abNode, g_cel, sizeof(g_cel));
    s->dwHash = Hash(g_shape, sizeof(g_shape), Hash(g_chunks, sizeof(g_chunks), Hash(g_plut, sizeof(g_plut),
                Hash(g_points, sizeof(g_points), Hash(g_frameTable, sizeof(g_frameTable), 5381)))));
    if (!g_side) g_bound += *(DWORD *)s->abRecord != 0;
}

// Kind 4: the head record accessor.
static DWORD g_animBuffer[0x80];

static void RunHeadRecord(struct Snapshot *s)
{
    static const int versions[] = {1, 2, 3, 4, 0, 5, -1};
    static const int sizes[] = {0x40, 0x100, 0, -0x40};
    static const DWORD counts[] = {0, 1, 2, 7, 0xffffffff, 0x7fffffff, 0x80000000};
    static const DWORD indexes[] = {0xfffffffe, 0xffffffff, 0, 1, 2, 6, 7, 8, 0x7fffffff, 0x80000000, 0x04000000};
    DWORD *pCans = g_animBuffer + 0x20, *pNext, adwPair[2];
    int c = g_case, nIndex, i;
    for (i = 0; i < 0x80; ++i) g_animBuffer[i] = 0x66000000 + i;
    nIndex = indexes[c % 11]; c /= 11;
    pCans[0] = 0x43414e53;
    pCans[1] = sizes[c % 4]; c /= 4;
    pNext = (DWORD *)((BYTE *)pCans + (int)pCans[1]);
    pNext[2] = counts[c % 7]; c /= 7;
    pCans[2] = versions[c];
    adwPair[0] = (DWORD)pCans;
    adwPair[1] = 0x0badf00d;
    s->result = (DWORD)(g_side ? GetAnimHeadRecord : (HeadFn)ANN(BYTE, ANN_HEAD_RECORD))(adwPair, nIndex);
    s->adwState[0] = adwPair[0];
    s->adwState[1] = adwPair[1];
    s->dwHash = Hash(g_animBuffer, sizeof(g_animBuffer), 5381);
    if (!g_side) g_bound += s->result != 0;
}

static void Run(struct Snapshot *s)
{
    memset(s, 0, sizeof(*s));
    switch (g_kind) {
    case 0: RunLeafItem(s); break;
    case 1: RunBankSize(s); break;
    case 2: RunEventSpan(s); break;
    case 3: RunBindTdpr(s); break;
    case 4: RunHeadRecord(s); break;
    }
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Lookup probe crash in %s: side=%d case=%d pc=%p code=%lx\n",
            g_names[g_kind], g_side, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    static const int counts[KINDS] = {FULL_CASES + SHORT_CASES + WIDE_CASES, 4 * 8, SPAN_CRAFTED + SPAN_RANDOM,
                                      FRAMES * 2 * 8 * 8 * 6, 11 * 4 * 7 * 7};
    DWORD dwPool;
    int i;
    if (argc != 2) Fail("Usage: LOOKUPPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_ann = MapTestImage(argv[1], 0);
    BuildBanks();
    BuildWideBanks();
    dwPool = Hash(g_pool, sizeof(g_pool), 5381);
    g_seed = 0x0f1e2d3c;
    for (i = 0; i < 1024; ++i) {
        g_adwReciprocalTable[i] = Next() << 8 ^ Next();
        ANN(DWORD, ANN_RECIPROCAL)[i] = g_adwReciprocalTable[i];
    }
    for (g_kind = 0; g_kind < KINDS; ++g_kind) {
        for (g_case = 0; g_case < counts[g_kind]; ++g_case) {
            g_side = 0; Run(g_results);
            g_side = 1; Run(g_results + 1);
            if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
                fprintf(stderr, "Lookup mismatch in %s case=%d results=%lx/%lx hash=%lx/%lx\n",
                        g_names[g_kind], g_case, g_results[0].result, g_results[1].result,
                        g_results[0].dwHash, g_results[1].dwHash);
                Fail("Secondary binary and lookup hypothesis disagree");
            }
            ++g_counts[g_kind];
            ++g_cases;
        }
    }
    if (Hash(g_pool, sizeof(g_pool), 5381) != dwPool) Fail("A lookup wrote to the bank arrays");
    printf("PASS: %d paired secondary/reconstruction cases: %d five-level lookups (%d found, %d locked out, "
           "%d of %d under high-bit counts stopped by a signed test alone), %d bank sizes, %d event spans, "
           "%d TDPR bindings, %d head records; %d spans, bindings and records took a non-trivial path.\n",
           g_cases, g_counts[0], g_found, g_lockedOut, g_signedOnly, g_wide, g_counts[1], g_counts[2],
           g_counts[3], g_counts[4], g_bound);
    return 0;
}
