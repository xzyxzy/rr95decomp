#include "RETAIL.H"
#include "../src/ANIMCHAN.H"
#include <limits.h>

typedef struct ImageBinding { DWORD original, rebuilt, size; } ImageBinding;
#include "FLOWMAP.H"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define I(p, o) (*(int *)((BYTE *)(p) + (o)))
#define U(p, o) (*(DWORD *)((BYTE *)(p) + (o)))
#define P(p, o) (*(BYTE **)((BYTE *)(p) + (o)))
#define B(p, o) (((BYTE *)(p))[(o)])

typedef struct Fixture {
    BYTE bikes[5][0x400], riders[5][0x300], states[5][0x220], stats[5][0x40];
    BYTE tiles[8][0x164], tracks[8][0x40], descriptors[8][0x40];
    AnimFrame frames[50][4];
    AnimFrame *sequences[50];
    DWORD cel[8];
    BYTE ring[3][0x2f8], strip[0x410], chunks[16][0x400], actors[4][0x468];
} Fixture;

typedef struct Region { DWORD rva, size; } Region;
static Region g_watch[] = {
    {0x642dc, 4}, {0x642e0, 1}, {0x64188, 64}, {0x6dce0, 4}, {0xc3cec, 4},
    {0xc3b30, 0x180}, {0xc2490, 0x180}, {0x9bc98, 16}, {0x98118, 0xc90},
    {0x98da8, 0x8}, {0x98db0, 0x8}, {0x98db8, 0x18}, {0x98dd0, 0x80}, {0x98e50, 0x80}, {0x98ed0, 0x80},
    {0x98f50, 0x180}, {0x990d0, 0x8}, {0x990d8, 0x180}, {0x99258, 0x8}, {0x99260, 0x80}, {0x992e0, 0x40},
    {0x99320, 0x8}, {0x99328, 0x80}, {0x993a8, 0x8}, {0x993b0, 0x80}, {0x99430, 0x260}, {0x99690, 0x20},
    {0x996b0, 0x80}, {0x99730, 0x400}, {0x99b30, 0x80}, {0x99bb0, 0x80}, {0x99c30, 0x80}, {0x99cb0, 0x80},
    {0x99d30, 0x40}, {0x99d70, 0x8}, {0x99d78, 0xc00}, {0x9a978, 0x180}, {0x9aaf8, 0x40}, {0x9ab38, 0x80},
    {0x9abb8, 0x20}, {0x9abd8, 0x80}, {0x9ac58, 0x80}, {0x9acd8, 0x80},
    {0xc3df8, 4}, {0xc3e10, 120}, {0xc7f70, 128}, {0x97698, 280},
    {0x6d984, 4}, {0x6d988, 4}, {0x6d98c, 4}, {0x6cf24, 1},
    {0x9763e, 1}, {0x9763f, 4}, {0x97643, 1},
    {0xc56c0, 0xc0}, {0xc4d60, 0xc0}, {0xc3810, 0x180}, {0xc7ff0, 1},
    {0x9e0b8, 40}, {0x9e0e0, 40}, {0x9e108, 4}, {0x9e10c, 4}, {0x9e110, 4},
    {0x9e114, 1}, {0x9e115, 1}, {0x9e116, 1}, {0x9e117, 1}, {0x9e118, 1}, {0x9e119, 1},
    {0x85950, 0x70}, {0x82320, 4}, {0x82328, 4}, {0x8232c, 4}
};
static BYTE *g_images[2], *g_initial[2];
static DWORD g_imageSizes[2];
static DWORD g_courseChunks[7][8][256], g_savedCourseChunks[7][8][256];
static Fixture g_work, g_savedWork;
static DWORD g_savedGlobals[0x4000], g_values[12], g_savedValues[12];
static DWORD g_random, g_randomCalls, g_hash, g_calls;
static int g_side, g_seed, g_cases, g_faults, g_stage, g_failPair, g_actorCount;
static BYTE g_arena[0x80000], g_savedArena[0x80000];
static BYTE g_savedTile[0x20000], g_currentTile[0x20000];
static Region g_tileWatch[] = {
    {0x76cdc, 1}, {0x76ce0, 4}, {0x76ce8, 4}, {0x9e810, 1}, {0xb6e54, 1},
    {0xb6e58, 4}, {0xb6e5c, 4}, {0xb6e50, 4}, {0x9f240, 4},
    {0x9e820, 512}, {0x9f250, 0x17c00}, {0x9ee30, 0x410}, {0x9ea20, 0x410},
    {0xb6e60, 8}, {0xb6e68, 4}, {0xc1278, 4}, {0x8232c, 4}
};
static const char *g_label;
static char *g_hudNames[512];
static char g_hudText[512][80];

typedef void (__fastcall *ActorFn)(BYTE *);
typedef BYTE *(__fastcall *TreeFn)(BYTE *, int);
typedef BYTE *(__fastcall *NextTreeFn)(BYTE *, int, BYTE *);
typedef void (__fastcall *SpawnFn)(BYTE *, DWORD);

static void Check(int value, const char *message)
{
    if (!value) {
        fprintf(stderr, "Racer flow %s case=%d seed=%d side=%d stage=%d\n", g_label, g_cases, g_seed, g_side, g_stage);
        Fail(message);
    }
}

static BYTE *Address(DWORD rva)
{
    int i;
    if (!g_side) return g_images[0] + rva;
    for (i = 0; i < COUNT(g_bindings); ++i)
        if (g_bindings[i].original == rva) return g_images[1] + g_bindings[i].rebuilt;
    for (i = COUNT(g_bindings) - 1; i >= 0; --i)
        if (rva >= g_bindings[i].original && rva - g_bindings[i].original < g_bindings[i].size)
            return g_images[1] + g_bindings[i].rebuilt + rva - g_bindings[i].original;
    fprintf(stderr, "Missing image binding for 0x%08lx\n", rva + 0x400000);
    Fail("Missing image binding");
    return 0;
}

static DWORD Canonical(DWORD value)
{
    DWORD rva;
    int i;
    if (value >= (DWORD)g_images[0] && value - (DWORD)g_images[0] < g_imageSizes[0])
        return value - (DWORD)g_images[0] + 0x400000;
    if (value < (DWORD)g_images[1]) return value;
    rva = value - (DWORD)g_images[1];
    if (rva >= g_imageSizes[1]) return value;
    for (i = 0; i < COUNT(g_bindings); ++i)
        if (g_bindings[i].rebuilt == rva) return g_bindings[i].original + 0x400000;
    for (i = 0; i < COUNT(g_bindings); ++i)
        if (rva >= g_bindings[i].rebuilt && rva - g_bindings[i].rebuilt < g_bindings[i].size)
            return 0x400000 + g_bindings[i].original + rva - g_bindings[i].rebuilt;
    return value;
}

static void Normalize(void *data, DWORD size)
{
    DWORD i;
    for (i = 0; i + 4 <= size; i += 4) U(data, i) = Canonical(U(data, i));
}

static void Equal(const void *a, const void *b, DWORD size, DWORD address)
{
    DWORD i;
    if (!memcmp(a, b, size)) return;
    for (i = 0; i < size; ++i) if (B(a, i) != B(b, i)) {
        fprintf(stderr, "Difference at 0x%08lx+0x%lx: retail=%02x C=%02x\n", address, i, B(a, i), B(b, i));
        break;
    }
    Check(0, "Retail/C state mismatch");
}

static void Hook(DWORD rva, void *target)
{
    BYTE *p = Address(rva);
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (BYTE *)target - p - 5;
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static void BindKernelImports(BYTE *image)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(image + ((IMAGE_DOS_HEADER *)image)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(image + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names, *slots;
    HMODULE module;
    for (; dll->Name; ++dll) {
        module = GetModuleHandle((char *)(image + dll->Name));
        if (!module) continue;
        names = (DWORD *)(image + (DWORD)dll->OriginalFirstThunk);
        slots = (DWORD *)(image + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) {
            if (*names & IMAGE_ORDINAL_FLAG) *slots = (DWORD)GetProcAddress(module, (const char *)(*names & 0xffff));
            else *slots = (DWORD)GetProcAddress(module, (const char *)(image + *names + 2));
        }
    }
}

static int ProbeRandom(void)
{
    ++g_randomCalls;
    g_random = g_random * 214013UL + 2531011UL;
    return (g_random >> 16) & 0x7fff;
}

static void __fastcall ObserveFinish(BYTE *rider, DWORD frame)
{
    g_hash = g_hash * 33 + (DWORD)rider;
    g_hash = g_hash * 33 + frame;
    ++g_calls;
    ++I(Address(0xc3df8), 0);
}

static BYTE *__fastcall ObservePair(BYTE *bike, BYTE *rider, BYTE *track, int lane, int kind, char racer, BYTE slot)
{
    int i;
    for (i = 0; i < 26; ++i) {
        g_hash = g_hash * 33 + Canonical(U(bike, i * 4));
        g_hash = g_hash * 33 + Canonical(U(rider, i * 4));
    }
    Check(lane == 0 && kind == 2 && racer == 15 && slot == 15, "Wrong cop creation arguments");
    g_hash = g_hash * 33 + (DWORD)track;
    ++g_calls;
    return g_failPair ? 0 : g_work.bikes[2];
}

static void __fastcall ObservePacket(int client, DWORD tag, const void *data, DWORD size)
{
    DWORD i;
    Check(client == 0 && tag == 12 && size == 24, "Wrong cop announcement packet");
    for (i = 0; i < size; ++i) g_hash = g_hash * 33 + B(data, i);
    ++g_calls;
}

static BYTE *__fastcall ObserveActor(void *pool, BYTE *record, int lane, int offset, BYTE *tile)
{
    BYTE *actor = g_work.actors[g_actorCount++ & 3];
    int i;
    for (i = 0; i < 26; ++i) g_hash = g_hash * 33 + Canonical(U(record, i * 4));
    g_hash = g_hash * 33 + lane;
    g_hash = g_hash * 33 + offset;
    g_hash = g_hash * 33 + Canonical((DWORD)tile);
    ++g_calls;
    I(actor, 0x1c) = offset;
    I(actor, 0x28) = lane;
    P(actor, 0x2c) = tile;
    return g_failPair ? 0 : actor;
}

static BYTE *__fastcall ObserveSmallEntity(void *pool, BYTE *record, int lane, int offset, BYTE *tile)
{
    int i;
    for (i = 0; i < 7; ++i) g_hash = g_hash * 33 + Canonical(U(record, i * 4));
    g_hash = g_hash * 33 + lane;
    g_hash = g_hash * 33 + offset;
    ++g_calls;
    return 0;
}

static void __fastcall ObserveTraffic(int *record, BYTE *tile)
{
    g_hash = g_hash * 33 + (DWORD)record;
    g_hash = g_hash * 33 + Canonical((DWORD)tile);
    ++g_calls;
}

static void Reset(void)
{
    BYTE *image = g_images[g_side];
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(image + ((IMAGE_DOS_HEADER *)image)->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    BYTE *bike, *rider, *tile, *track;
    AnimChannel *channel;
    int i, j;
    for (i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (section[i].Characteristics & IMAGE_SCN_MEM_WRITE)
            memcpy(image + section[i].VirtualAddress, g_initial[g_side] + section[i].VirtualAddress, section[i].Misc.VirtualSize);
    memset(&g_work, 0, sizeof(g_work));
    memset(g_values, 0, sizeof(g_values));
    g_random = g_seed + 97;
    g_randomCalls = g_hash = g_calls = 0;
    g_failPair = 0;
    g_actorCount = 0;
    for (i = 0; i < 50; ++i) {
        g_work.sequences[i] = g_work.frames[i];
        for (j = 0; j < 4; ++j) {
            g_work.frames[i][j].bTicks = 5;
            g_work.frames[i][j].bTransition = 2;
            g_work.frames[i][j].pFlagList = g_work.cel;
        }
    }
    for (i = 0; i < 8; ++i) {
        tile = g_work.tiles[i];
        track = g_work.tracks[i];
        P(track, 0x10) = g_work.descriptors[i];
        I(track, 0x14) = 64;
        P(track, 8) = g_work.tracks[(i + 1) % 8];
        I(g_work.descriptors[i], 0x30) = i + 1;
        I(g_work.descriptors[i], 8) = i * 256;
        P(tile, 0) = track;
        I(tile, 4) = i * 256;
        P(tile, 8) = P(tile, 12) = P(tile, 16) = g_work.tiles[(i + 1) % 8];
        P(tile, 0x18) = P(tile, 0x1c) = P(tile, 0x20) = g_work.tiles[(i + 7) % 8];
        P(tile, 0x28) = g_work.descriptors[i];
        I(tile, 0x2c) = 512;
        I(tile, 0x30) = 256;
        B(tile, 0x36) = 3;
        I(tile, 0xe0) = -100; I(tile, 0xe4) = 100;
        I(tile, 0xe8) = -200; I(tile, 0xec) = 200;
        I(tile, 0xf0) = -300; I(tile, 0xf8) = 300;
        I(tile, 0x100) = -400; I(tile, 0x108) = 400;
        I(tile, 0x110) = -500; I(tile, 0x118) = 500;
        I(tile, 0x140) = -64; I(tile, 0x144) = 64;
        I(tile, 0xf4) = -96; I(tile, 0xfc) = 96;
        I(tile, 0x104) = -128; I(tile, 0x10c) = 128;
        I(tile, 0x114) = -256; I(tile, 0x11c) = 256;
        I(tile, 0x14c) = -150; I(tile, 0x150) = -250;
        I(tile, 0x158) = 150; I(tile, 0x15c) = 250;
    }
    for (i = 0; i < 3; ++i) {
        bike = g_work.bikes[i]; rider = g_work.riders[i];
        P(bike, 0x2fc) = rider; P(rider, 0x1c4) = bike;
        P(bike, 0) = g_work.bikes[i == 2 ? 4 : i + 1];
        P(bike, 4) = g_work.bikes[i == 0 ? 3 : i - 1];
        P(rider, 0) = g_work.riders[i == 2 ? 4 : i + 1];
        P(rider, 4) = g_work.riders[i == 0 ? 3 : i - 1];
        P(rider, 0x1d8) = g_work.states[i]; P(rider, 0x1e0) = g_work.stats[i];
        B(bike, 0x328) = (BYTE)i;
        I(bike, 0x324) = 2;
        I(bike, 0xc4) = 4; I(rider, 0xc4) = 8;
        I(bike, 0x18) = I(rider, 0x18) = 1;
        I(bike, 0x1c) = I(rider, 0x1c) = 512;
        P(bike, 0x2c) = P(rider, 0x2c) = g_work.tiles[2];
        P(bike, 0x140) = P(rider, 0x140) = g_work.tiles[2];
        P(bike, 0x13c) = P(rider, 0x13c) = g_work.tiles[1];
        P(bike, 0x40) = P(rider, 0x40) = g_work.tiles[1];
        P(bike, 0x304) = g_work.tracks[2];
        I(bike, 0x308) = 512;
        I(bike, 0x160) = 74; I(rider, 0x160) = 74;
        I(bike, 0x174) = 512; I(bike, 0x178) = 640; I(bike, 0x17c) = 512;
        I(bike, 0x188) = 1;
        I(bike, 0x1d0) = 65536; I(bike, 0x2f0) = 30000;
        I(bike, 0x260) = 32768; I(bike, 0x264) = 500; I(bike, 0x268) = 600;
        I(bike, 0x27c) = -20000; I(bike, 0x280) = -500; I(bike, 0x284) = 1000;
        I(bike, 0x29c) = 30000; I(bike, 0x2a8) = 100; I(bike, 0x2ac) = 50; I(bike, 0x2b0) = 32;
        I(g_work.stats[i], 0x30) = 400; I(g_work.stats[i], 0x34) = 60000;
        I(g_work.stats[i], 0x38) = 50000; I(g_work.stats[i], 0x3c) = 40000;
        I(rider, 0x1f8) = 80000; I(rider, 0x1fc) = 8;
        B(g_work.states[i], 0x165) = (BYTE)i;
        P(g_work.states[i], 0x168) = g_work.bikes[0];
        I(g_work.states[i], 0x1a4) = 150;
        B(g_work.states[i], 0x1d0) = B(g_work.states[i], 0x1d1) = 3;
        for (j = 0; j < 2; ++j) {
            channel = (AnimChannel *)((j ? rider : bike) + 0x70);
            channel->ppSequences = g_work.sequences;
            channel->pFrame = g_work.frames[2];
            channel->bSeq = 2; channel->bNextSeq = 0xff; channel->dwDeadline = 0xffffffff;
        }
    }
    P(Address(0x642d8), 0) = g_work.bikes[0];
    P(Address(0x642dc), 0) = 0;
    I(Address(0x642d4), 0) = 3;
    I(Address(0xb7ecc), 0) = 12345;
    B(Address(0x753c8), 0) = 0;
    I(Address(0xc5d7c), 0) = 1;
    B(Address(0xc5b00), 0) = B(Address(0xc5af9), 0) = 0;
    I(Address(0xb6e58), 0) = 90000;
    I(Address(0x9f240), 0) = 0;
    I(Address(0xb6e50), 0) = 0x20000;
    P(Address(0xc1270), 0) = g_work.tracks[0];
    for (i = 0; i < 16; ++i) B(Address(0xc4fb0), i) = 0xff;
    for (i = 0; i < 3; ++i) {
        P(Address(0xc7f70), i * 4) = g_work.bikes[i];
        P(Address(0xc7f70), (16 + i) * 4) = g_work.riders[i];
    }
}

static int Catch(EXCEPTION_POINTERS *info)
{
    g_values[8] = info->ExceptionRecord->ExceptionCode;
    if (g_values[8] != EXCEPTION_INT_DIVIDE_BY_ZERO && g_values[8] != EXCEPTION_INT_OVERFLOW) {
        fprintf(stderr, "Unexpected exception %08lx at %08lx accessing %08lx\n", g_values[8],
                Canonical((DWORD)info->ExceptionRecord->ExceptionAddress),
                info->ExceptionRecord->NumberParameters > 1 ? info->ExceptionRecord->ExceptionInformation[1] : 0);
        Check(0, "Unexpected execution fault");
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static void Compare(void)
{
    BYTE *snapshot = (BYTE *)g_savedGlobals;
    BYTE current[0x4000];
    int i;
    DWORD size;
    g_values[9] = g_randomCalls;
    g_values[10] = g_hash;
    g_values[11] = g_calls;
    Normalize(&g_work, sizeof(g_work));
    Normalize(g_values, sizeof(g_values));
    if (!g_side) {
        memcpy(&g_savedWork, &g_work, sizeof(g_work));
        memcpy(g_savedValues, g_values, sizeof(g_values));
    } else {
        Equal(&g_savedWork, &g_work, sizeof(g_work), 0);
        Equal(g_savedValues, g_values, sizeof(g_values), 0xffffffff);
    }
    for (i = 0; i < COUNT(g_watch); ++i) {
        size = g_watch[i].size;
        Check(size <= sizeof(current), "Snapshot block too large");
        memcpy(current, Address(g_watch[i].rva), size);
        Normalize(current, size);
        if (!g_side) memcpy(snapshot, current, size);
        else Equal(snapshot, current, size, g_watch[i].rva + 0x400000);
        snapshot += size;
    }
    Check(snapshot <= (BYTE *)(g_savedGlobals + COUNT(g_savedGlobals)), "Snapshot buffer too small");
    if (g_side) {
        ++g_cases;
        if (g_values[8]) ++g_faults;
    }
}

static void TestGearAndPublication(void)
{
    static const int limits[] = {INT_MIN, INT_MAX, -1, 0, 1, 6, 7, 0xff0000, 0xff0001};
    int n, i;
    BYTE *bike, *entity;
    g_label = "gear clamps and complete tag-1/tag-2 position publication";
    for (n = 0; n < 8192; ++n) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset(); bike = g_work.bikes[1];
        I(bike, 0x23c) = limits[n % COUNT(limits)];
        I(bike, 0xec) = n % 20001 - 10000;
        for (i = 0; i < 7; ++i) {
            I(bike, 0x1d4 + i * 16) = i * 1000 + (n & 1);
            I(bike, 0x1d8 + i * 16) = i * 1000 - 500;
        }
        ((ActorFn)Address(0x391d0))(bike);
        B(Address(0xc5b00), 0) = (BYTE)(n & 1);
        B(Address(0xc5af9), 0) = (BYTE)((n >> 1) & 1);
        entity = n & 4 ? bike : g_work.riders[1];
        if (n & 8) P(bike, 0x2c) = 0;
        I(entity, 0x5c) = limits[(n / 7) % COUNT(limits)];
        I(entity, 0x60) = limits[(n / 11) % COUNT(limits)];
        I(entity, 0x28) = -n; I(entity, 0x1c) = n * 100; I(entity, 0x20) = -n * 37;
        memset(Address(0xc3b30), 0xa5, 0x180); memset(Address(0xc2490), 0xa5, 0x180);
        B(Address(0x98cd8), 1) = (BYTE)(n & 16);
        ((ActorFn)Address(0x3c7e0))(entity);
        Compare();
    }
}

static void TestSearchAndFinish(void)
{
    int n, i;
    BYTE *rider;
    g_label = "recursive course lookup and finish publication";
    for (n = 0; n < 2048; ++n) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset(); rider = g_work.riders[1];
        I(g_work.tracks[7], 0) = 3;
        if (n & 1) {
            I(g_work.tracks[2], 0) = 1;
            P(g_work.tracks[2], 8) = g_work.tracks[3];
            P(g_work.tracks[2], 12) = g_work.tracks[5];
        }
        if (n & 2) {
            I(g_work.tracks[4], 0) = 2;
            P(g_work.tracks[4], 16) = g_work.tracks[6];
        }
        i = (n / 4) % 12 - 2;
        g_values[0] = (DWORD)((TreeFn)Address(0x77b0))(g_work.tracks[0], i);
        g_values[1] = (DWORD)((NextTreeFn)Address(0x7820))(g_work.tracks[0], i, g_work.bikes[1]);
        if (n & 4) P(Address(0x642dc), 0) = g_work.bikes[1];
        if (n & 8) B(rider, 0xc0) = 0x10;
        I(Address(0xc3df8), 0) = n % 14;
        ((ActorFn)Address(0x37800))(rider);
        ((ActorFn)Address(0x37800))(rider);
        Compare();
    }
}

static void TestStandings(void)
{
    static const int maximums[] = {0, 1, 2, 4, 15, 16, 17};
    static const int divisors[] = {-1, 0, 1, 7};
    static const int distances[] = {-1200, 0, 299, 300, 12000};
    int finished, maximum, flags, pattern, n = 0, i;
    BYTE *rider, *table, *boundary;
    typedef void (__fastcall *StandingsFn)(int);

    g_label = "projected standings, insertion order and the 15-entry boundary";
    for (finished = 0; finished <= 15; ++finished)
    for (maximum = 0; maximum < COUNT(maximums); ++maximum)
    for (flags = 0; flags < 4; ++flags)
    for (pattern = 0; pattern < 8; ++pattern, ++n)
    for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset();
        I(Address(0xc3df8), 0) = finished;
        I(Address(0x642d4), 0) = maximums[maximum];
        B(Address(0xc5af9), 0) = (BYTE)(flags & 1);
        B(Address(0xc3dfc), 0) = (BYTE)(flags >> 1);
        table = Address(0xc3e10);
        boundary = Address(0xc3e88);
        memset(boundary, 0xa5, 8);
        for (i = 0; i < 15; ++i) {
            P(table, i * 8) = g_work.riders[(i + 1) % 3];
            I(table, i * 8 + 4) = pattern & 1 ? 20000 - i * 100 : i * 100;
            rider = g_work.riders[(i + pattern) % 3];
            P(Address(0xc7f70), (16 + i) * 4) =
                (pattern & 2) && i % 4 == 1 ? 0 : rider;
        }
        for (i = 0; i < 3; ++i) {
            B(g_work.riders[i], 0xc0) = (pattern & 4) && i == 1 ? 0x10 : 0;
            I(g_work.bikes[i], 0x30c) = divisors[(n + i) % COUNT(divisors)];
            I(g_work.bikes[i], 0x310) = distances[(n + i * 3) % COUNT(distances)];
            I(g_work.riders[i], 0x1c) += i * 91 + pattern * 17;
        }
        ((StandingsFn)Address(0x37990))(n * 37 - 10000);
        for (i = 0; i < 8; ++i)
            Check(boundary[i] == 0xa5, "Standings wrote past the fifteenth finish entry");
        if (!(flags & 1) && (flags & 2) && finished >= 4)
            Check(g_calls == 0, "Standings published after the result was decided");
        Compare();
    }
    printf("Race standings: %d paired cases passed, including full tables, insertion order and skipped riders\n", n);
    fflush(stdout);
}

static void SetupDynamics(int n)
{
    static const int speeds[] = {-10000, -1, 0, 1, 299, 300, 301, 1799, 1800, 2499, 2500, 3999, 4000, 7000, 7001, 8000, 8001, 9500, 9501, 12000, 25000};
    static const int steering[] = {-65537, -32768, -4097, -1, 0, 1, 4096, 32767, 65537};
    BYTE *bike = g_work.bikes[1], *rider = g_work.riders[1];
    int i;
    I(bike, 0xec) = I(rider, 0xec) = speeds[n % COUNT(speeds)];
    I(bike, 0xf0) = I(rider, 0xf0) = n % 1401 - 700;
    I(bike, 0x148) = 600; I(bike, 0x14c) = 500;
    I(bike, 0x294) = 256; I(bike, 0x160) = n & 1 ? 74 : 0;
    I(bike, 0x288) = steering[(n / 3) % COUNT(steering)];
    I(bike, 0x28c) = steering[(n / 7) % COUNT(steering)];
    I(bike, 0x290) = 200; I(bike, 0x29c) = n & 32 ? 4096 : 32768;
    I(bike, 0x298) = n % 40 - 4;
    I(bike, 0x114) = (n / 5) % 1001 - 400;
    I(bike, 0x15c) = (n / 11) % 100;
    I(bike, 0x25c) = 192; I(bike, 0x2b8) = 256; I(bike, 0x2bc) = 512;
    I(bike, 0x130) = n % 3 - 1;
    I(bike, 0x18) = I(rider, 0x18) = 1;
    B(bike, 0x164) = (BYTE)(n / 17);
    B(bike, 0x278) = (BYTE)(n & 31);
    I(bike, 0x2f4) = (n / 19) % 4;
    I(bike, 0x324) = (n / 23) % 4 - 1;
    I(bike, 0x28) = (n / 29) % 5 * 80 * 256 - 160 * 256;
    I(Address(0x6dce0), 0) = (n / 31) % 30;
    B(Address(0xc1200), 0) = (BYTE)(n / 37);
    B(Address(0xc4fb0), 1) = n % 3 ? 0xff : 0;
    B(Address(0xc5b00), 0) = (BYTE)(n & 1);
    B(Address(0xc5af9), 0) = (BYTE)((n >> 1) & 1);
    if (n & 4) P(Address(0x642d8), 0) = bike;
    B(Address(0xb8a10), 2) = (BYTE)(n % 5);
    for (i = 0; i < 7; ++i) {
        I(bike, 0x1d4 + i * 16) = i * 4000;
        I(bike, 0x1d8 + i * 16) = i * 4000 - 1000;
    }
    I(g_work.states[1], 0x1d8) = I(bike, 0x28);
    I(g_work.states[1], 0x1dc) = 520;
    I(g_work.states[1], 0x1ec) = 0;
    I(g_work.states[1], 0x1f4) = n * 256;
    I(g_work.states[1], 0x1f8) = -n * 256;
    I(g_work.states[1], 0x200) = 2;
    I(g_work.states[1], 0x1fc) = 512;
}

static void TestDynamics(void)
{
    static const DWORD functions[] = {0x38c70, 0x395e0, 0x3a580, 0x6890, 0x60b0};
    int n, stage;
    BYTE *bike, *entity;
    g_label = "steering, integration, rider physics and active/hidden movement";
    for (stage = 0; stage < COUNT(functions); ++stage) {
        g_stage = stage;
        for (n = 0; n < 4096; ++n) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = n; Reset(); SetupDynamics(n);
            bike = g_work.bikes[1]; entity = stage == 3 ? g_work.riders[1] : bike;
            if (stage == 4) {
                B(bike, 0x300) = (BYTE)(n & 1);
                I(bike, 0x314) = n % 25001;
                I(bike, 0x318) = n % 3 - 1;
                if (n & 2) {
                    P(g_work.tracks[2], 0x18) = g_work.tiles[2];
                    P(g_work.tracks[2], 0x1c) = g_work.tiles[3];
                }
            }
            __try { ((ActorFn)Address(functions[stage]))(entity); }
            __except (Catch(GetExceptionInformation())) {}
            Compare();
        }
        printf("Dynamics stage %d passed\n", stage); fflush(stdout);
    }
}

static void TestPoseAndCop(void)
{
    static const int speeds[] = {-1801, -1, 0, 299, 300, 1799, 1800, 2499, 2500, 6999, 7000, 7001, 8000, 8001, 9500, 9501};
    static const BYTE sequences[] = {0xff, 0, 1, 2, 3, 4, 5, 6, 8, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37};
    int n, i;
    BYTE *bike, *rider;
    g_label = "pose selection, landing, bust gates and complete cop templates";
    for (n = 0; n < 8192; ++n) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset(); bike = g_work.bikes[1]; rider = g_work.riders[1];
        I(bike, 0xec) = speeds[n % COUNT(speeds)];
        I(rider, 0xec) = speeds[(n / 3) % COUNT(speeds)];
        I(bike, 0x2f4) = (n / 5) % 4;
        I(bike, 0x324) = 2;
        B(rider, 0x80) = sequences[(n / 7) % COUNT(sequences)];
        ((AnimChannel *)(rider + 0x70))->pFrame = g_work.frames[B(rider, 0x80) < 50 ? B(rider, 0x80) : 2];
        I(rider, 0x20) = n & 1 ? 4095 : 4096;
        I(bike, 0x114) = n & 2 ? 30 : 31;
        I(bike, 0x100) = n & 4 ? -4096 : -4097;
        B(bike, 0x278) = n & 8 ? 0x20 : 0;
        I(bike, 0xf4) = n & 16 ? 99 : 100;
        if (n & 32) P(Address(0x642d8), 0) = bike;
        if (n & 64) B(bike, 0xc0) = 0x10;
        B(Address(0xc7ff0), 0) = (BYTE)((n / 17) % 6);
        B(rider, 0x88) = (BYTE)((n / 19) % 5);
        I(Address(0xb7ef4), 0) = 512 + (n / 23) % 4000;
        __try { ((ActorFn)Address(0x7f30))(bike); }
        __except (Catch(GetExceptionInformation())) {}
        Compare();
    }
    g_label = "offline cop creation, existing-cop gate and allocation failure";
    for (n = 0; n < 2048; ++n) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset();
        if (n & 1) P(Address(0x642dc), 0) = g_work.bikes[2];
        g_failPair = !!(n & 2);
        B(Address(0x642e0), 0) = (BYTE)(n % 8);
        B(Address(0xb8a10), 2) = (BYTE)((n / 7) % 5);
        B(g_work.states[0], 0x165) = (BYTE)((n / 11) % 10);
        B(g_work.states[2], 0x165) = 9;
        I(g_work.riders[0], 0x1fc) = (n / 13) % 20 - 3;
        for (i = 0; i < 10; ++i) I(g_work.states[2], 0x7c + i * 12) = i * 37 + n;
        for (i = 0; i < 5; ++i) I(g_work.states[2], 0x1bc + i * 4) = i * 100 + n;
        __try { ((SpawnFn)Address(0x6b80))(g_work.tiles[2], n); }
        __except (Catch(GetExceptionInformation())) {}
        Compare();
    }
}

static void TestNetworkCop(void)
{
    int n;
    CRITICAL_SECTION *lock;
    g_label = "IPX/serial cop announcement, pending transitions and name advancement";
    for (n = 0; n < 2048; ++n) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset();
        B(Address(0xc5b00), 0) = (BYTE)(n & 1);
        B(Address(0xc5af9), 0) = (BYTE)((n >> 1) & 1);
        B(Address(0x6cf24), 0) = (BYTE)((n >> 2) & 1);
        B(Address(0x642e0), 0) = (BYTE)((n / 7) % 8);
        I(Address(0xc5d7c), 0) = n & 8 ? 4 : 1;
        if (n & 16) P(Address(0x642dc), 0) = g_work.bikes[2];
        lock = (CRITICAL_SECTION *)Address(0xb88c0);
        InitializeCriticalSection(lock);
        __try { ((SpawnFn)Address(0x6b80))(g_work.tiles[2], n * 0x12345UL); }
        __except (Catch(GetExceptionInformation())) {}
        DeleteCriticalSection(lock);
        Compare();
    }
}

static void TestStateMachines(void)
{
    static const BYTE sequences[] = {0, 2, 3, 8, 10, 11, 12, 13, 18, 19, 24, 25, 28, 29, 33, 34, 35, 37};
    static const int speeds[] = {-1, 0, 299, 300, 1000, 7000, 8000, 12000};
    static const DWORD functions[] = {0x7bd0, 0x7d40};
    int n, stage, i;
    BYTE *bike, *rider, *state, *packet;
    g_label = "full state dispatch and opponent callback, repeated calls and queued combat";
    for (stage = 0; stage < COUNT(functions); ++stage) {
        g_stage = stage;
        for (n = 0; n < 8192; ++n) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = n; Reset(); bike = g_work.bikes[1]; rider = g_work.riders[1]; state = g_work.states[1];
            I(bike, 0x324) = (n / 5) % 4 - 1;
            I(bike, 0x2f4) = n % 4;
            I(bike, 0xec) = I(rider, 0xec) = speeds[(n / 7) % COUNT(speeds)];
            I(bike, 0x288) = n % 1000 - 500;
            I(bike, 0x160) = n & 1 ? 74 : 0;
            I(state, 0x160) = (n / 11) % 10;
            I(state, 0x188) = (n / 13) % 61;
            I(state, 0x194) = n % 2 ? 0 : 32768;
            I(state, 0x198) = 768;
            I(state, 0x19c) = 100;
            I(state, 0x1a4) = 150;
            I(rider, 0x1c8) = I(rider, 0x1d4) = (n / 17) % 4;
            U(rider, 0x1cc) = U(rider, 0x1d0) = n & 2 ? 0xffffffff : 0;
            B(rider, 0x80) = sequences[(n / 19) % COUNT(sequences)];
            ((AnimChannel *)(rider + 0x70))->pFrame = g_work.frames[B(rider, 0x80)];
            B(Address(0xc4fb0), 1) = n % 3 ? 0xff : 0;
            if (n & 4) P(Address(0x642dc), 0) = bike;
            if (n & 8) P(Address(0x642d8), 0) = bike;
            B(Address(0xb8a10), 2) = (BYTE)(n % 5);
            packet = Address(0xc3810) + 24;
            U(packet, 5) = (n & 0xe0) | ((n / 23) & 0x7800);
            B(packet, 9) = 1;
            for (i = 0; i < 3; ++i) {
                I(g_work.states[i], 0x1d4) = 64;
                I(g_work.stats[i], 0x38) = 1000;
                I(g_work.stats[i], 0x3c) = 998;
                I(g_work.bikes[i], 0x148) = 600;
                I(g_work.bikes[i], 0x14c) = 500;
                I(g_work.bikes[i], 0x294) = 256;
            }
            __try {
                ((ActorFn)Address(functions[stage]))(rider);
                ((ActorFn)Address(functions[stage]))(rider);
            } __except (Catch(GetExceptionInformation())) {}
            Compare();
        }
        printf("State-machine stage %d passed\n", stage); fflush(stdout);
    }
}

static void CompareTile(void)
{
    DWORD used = 0, size;
    int i;
    Compare();
    for (i = 0; i < COUNT(g_tileWatch); ++i) {
        size = g_tileWatch[i].size;
        Check(used + size <= sizeof(g_currentTile), "Tile snapshot overflow");
        memcpy(g_currentTile + used, Address(g_tileWatch[i].rva), size);
        Normalize(g_currentTile + used, size);
        used += size;
    }
    if (!g_side) memcpy(g_savedTile, g_currentTile, used);
    else Equal(g_savedTile, g_currentTile, used, 0xf0000000);
}

static int *SetupTileBinding(int n)
{
    int i, j, side;
    BYTE *segment, *tile;
    int *channel, *type;
    for (i = 0; i < 3; ++i) {
        segment = g_work.ring[i];
        P(segment, 0) = g_work.ring[(i + 1) % 3];
        P(segment, 4) = g_work.ring[(i + 2) % 3];
        ((ActorFn)Address(0x55260))(segment);
        I(segment, 8) = 512 + (i - 1) * 256;
        B(segment, 0x1c) = (BYTE)((n / (i + 2)) % 2 + 1);
        B(segment, 0x1d) = (BYTE)((n / (i + 3)) % 2);
        I(segment, 0x2c) = n % 7 - 1;
        P(segment, 0x10) = segment + 0x194;
        P(segment, 0x14) = segment + ((n & 1) ? 0x194 : 0x30);
        P(segment, 0x18) = segment + ((n & 2) ? 0x194 : 0x30);
        for (side = 0; side < 2; ++side) {
            tile = segment + (side ? 0x194 : 0x30);
            for (j = 0; j < 4; ++j) {
                P(tile, 8 + j * 4) = g_work.ring[(i + 1) % 3] + (side ? 0x194 : 0x30);
                P(tile, 0x18 + j * 4) = g_work.ring[(i + 2) % 3] + (side ? 0x194 : 0x30);
            }
        }
    }
    for (i = 0; i < 128; ++i) P(Address(0x9e820), i * 4) = g_work.ring[1];
    I(g_work.strip, 4) = (n / 3) & 1;
    B(g_work.strip, 10) = (BYTE)(n & 1);
    B(g_work.strip, 11) = (BYTE)(n % 7 - 1);
    I(g_work.strip, 0x1c) = (n / 5) % 2 + 1;
    I(g_work.strip, 0x20) = (n / 7) & 1;
    I(g_work.strip, 0x24) = (n / 11) & 1;
    I(g_work.strip, 0x0c) = (n % 401) - 200;
    I(Address(0xb6e58), 0) = 0;
    B(Address(0xb8a10), 2) = (BYTE)(n % 5);
    P(g_work.tracks[1], 8) = P(g_work.tracks[1], 12) = g_work.tracks[6];
    P(g_work.tracks[6], 0x1c) = g_work.chunks[14];
    I(g_work.chunks[15], 16) = 80;
    for (side = 0; side < 2; ++side) {
        channel = (int *)(g_work.strip + 0x28 + side * 500);
        channel[1] = (int)g_work.tracks[1];
        channel[2] = 512;
        channel[3] = n % 81 - 40;
        channel[4] = (int)g_work.chunks[0];
        channel[9] = (257 + n % 768) * 256 + n % 3;
        channel[10] = (257 + (n / 3) % 768) * 256;
        channel[12] = n % 201 - 100;
        channel[14] = (int)g_work.chunks[0];
        channel[18] = (int)g_work.chunks[1];
        channel[19] = (n % 150) << 16;
        channel[20] = ((n / 3) % 150) << 16;
        channel[21] = (n % 33) << 16;
        channel[22] = ((n / 7) % 33) << 16;
        channel[23] = n & 2 ? (int)g_work.chunks[2] : 0;
        channel[24] = (n % 10) * 256;
        channel[26] = (n / 11) % 8;
        channel[27] = (int)g_work.chunks[3];
        I(g_work.chunks[3], 0) = 0; I(g_work.chunks[3], 4) = 9;
        B(g_work.chunks[3], 9) = (BYTE)((n / 13) % 7);
        channel[33] = n & 16 ? (int)g_work.chunks[4] : 0;
        channel[41] = 100;
        B(channel + 33, 0x19) = 5;
        B(channel + 33, 0x1d) = (BYTE)(n % 3);
        type = channel + 45;
        type[1] = n % 3 == 0 ? 0x524d544e : n % 3 == 1 ? 0x52424c44 : 0x5248494c;
        type[2] = (int)g_work.chunks[5];
        type[8] = (int)g_work.chunks[6]; type[9] = (int)g_work.chunks[7];
        type[10] = 30; type[11] = 40;
        type[12] = n % 5 ? 50 : -50; type[13] = n % 7 ? 70 : -70;
        type[14] = 80; type[15] = 90;
        type[16] = (int)g_work.chunks[8];
        for (j = 0; j < 3; ++j) {
            type[33 + j * 2] = 20 * (j + 1); type[34 + j * 2] = 10 * (j + 1);
            type[41 + j * 2] = 30 * (j + 1); type[42 + j * 2] = 15 * (j + 1);
        }
    }
    return (int *)(g_work.strip + 0x28);
}

static void TestTileEventsAndBindings(void)
{
    typedef void (__fastcall *EventsFn)(int *, BYTE *);
    typedef void (__fastcall *BindFn)(BYTE *, int *, char);
    typedef void (__fastcall *SegmentFn)(DWORD, int *);
    int n, i, stage;
    int *state;
    DWORD *table;
    g_label = "hazard records, bounded boxes, actor templates and tile geometry binding";
    for (stage = 0; stage < 3; ++stage) {
        g_stage = stage;
        for (n = 0; n < 4096; ++n) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = n; Reset(); state = SetupTileBinding(n);
            __try {
            if (stage == 0) {
                table = (DWORD *)g_work.chunks[10];
                table[2] = n % 7;
                for (i = 0; i < 7; ++i) {
                    table[4 + i * 2] = (i == 6 ? 3 : 2) * 0x10000 | (i + 1) * 0x100 | (n + i) % 16;
                    if (n & (1 << i)) table[4 + i * 2] |= 0x80000000UL;
                    table[5 + i * 2] = (n + i * 257) & 0xfff;
                    table[5 + i * 2] |= ((n / 17) % 256) << 16;
                    table[5 + i * 2] |= (i * 7) << 24;
                }
                state[0] = (int)table; state[1] = 512; state[2] = (n / 7) % 9 - 1;
                g_failPair = !!(n & 256);
                ((EventsFn)Address(0x520d0))(state, g_work.ring[1] + 0x30);
                ((EventsFn)Address(0x520d0))(state, g_work.ring[1] + 0x30);
            } else if (stage == 1) {
                ((BindFn)Address(0x54240))(g_work.ring[1] + 0x30, state, (char)(n & 1));
            } else {
                ((SegmentFn)Address(0x54c80))(512, (int *)g_work.strip);
            }
            } __except (Catch(GetExceptionInformation())) {}
            CompareTile();
        }
        printf("Tile binding stage %d passed\n", stage); fflush(stdout);
    }
}

static BYTE *SetupInitializationCourse(int tag, int lane)
{
    int n, i, j, length;
    DWORD *node, *sgs;
    BYTE *p;

    memset(g_work.tracks, 0, sizeof(g_work.tracks));
    memset(g_work.descriptors, 0, sizeof(g_work.descriptors));
    memset(g_courseChunks, 0, sizeof(g_courseChunks));
    for (n = 0; n < 7; ++n) {
        node = (DWORD *)g_work.tracks[n];
        sgs = (DWORD *)g_work.descriptors[n];
        length = n == 2 || n == 3 ? 192 : 32;
        node[4] = (DWORD)sgs;
        node[5] = sgs[0] = length;
        sgs[1] = (DWORD)g_courseChunks[n][0];
        sgs[4] = (DWORD)g_courseChunks[n][3];
        sgs[5] = (DWORD)g_courseChunks[n][5];
        sgs[6] = (DWORD)g_courseChunks[n][4];
        sgs[9] = (DWORD)g_courseChunks[n][7];
        g_courseChunks[n][0][2] = length;
        for (i = 0; i <= length; ++i) {
            p = (BYTE *)g_courseChunks[n][0] + 16 + i * 2;
            p[0] = n == 2 ? (BYTE)-4 : n == 3 ? 5 : 0;
            p[1] = (BYTE)(i % 5 - 2);
        }
        p = (BYTE *)g_courseChunks[n][3];
        *(int *)p = tag;
        if (tag == 0x5248494c) {
            g_courseChunks[n][3][2] = 1;
            g_courseChunks[n][3][6] = length;
            p[28] = 11; p[29] = 12;
            for (j = 0; j < 8; ++j) {
                BYTE *range = p + 32 + j * 8;
                range[0] = 10 + j * 10; range[1] = 15 + j * 10;
                range[2] = 2; range[3] = (BYTE)-4; range[4] = 5;
                range[5] = 3; range[6] = 2; range[7] = 8;
            }
        } else if (tag == 0x524d544e || tag == 0x52445744) {
            g_courseChunks[n][3][3] = g_courseChunks[n][3][4] = 1;
            for (i = 0; i < 2; ++i) {
                BYTE *range = p + 24 + i * 16;
                range[5] = 2; range[6] = 10; range[7] = 2; range[8] = 15;
                range[9] = 3; range[10] = 2; range[11] = 12;
                *(int *)(range + 12) = 200 + i * 50;
            }
        }
        for (j = 4; j <= 5; ++j) {
            p = (BYTE *)g_courseChunks[n][j];
            *(int *)(p + 8) = 1;
            *(int *)(p + 20) = length;
            p[24] = p[26] = 5 + n;
            p[25] = p[27] = 8 + n;
            if (j == 5) {
                p[28] = p[30] = 12;
                p[29] = p[31] = 16;
                p[32] = 0x32; p[33] = 0x43;
            }
        }
        g_courseChunks[n][7][2] = 1;
        g_courseChunks[n][7][3] = length;
        g_courseChunks[n][7][5] = 17;
        g_courseChunks[n][7][6] = length;
        g_courseChunks[n][7][7] = 0x0106;
    }
    // MarkTileNode @ 0x00454040 needs a fork or terminal at each linear run's end.
    // RLAN and RSLD records remain present even without scenery or MAF requests.
    P(g_work.tracks[0], 8) = g_work.tracks[1];
    P(g_work.tracks[0], 12) = g_work.tracks[6];
    I(g_work.tracks[1], 0) = 1;
    P(g_work.tracks[1], 8) = g_work.tracks[2];
    P(g_work.tracks[1], 12) = g_work.tracks[3];
    P(g_work.tracks[1], 16) = g_work.tracks[0];
    I(g_work.tracks[1], 24) = lane | ((1 - lane) << 8);
    P(g_work.tracks[2], 8) = P(g_work.tracks[3], 8) = g_work.tracks[4];
    P(g_work.tracks[2], 12) = P(g_work.tracks[3], 12) = g_work.tracks[1];
    I(g_work.tracks[4], 0) = 2;
    P(g_work.tracks[4], 8) = g_work.tracks[2];
    P(g_work.tracks[4], 12) = g_work.tracks[3];
    P(g_work.tracks[4], 16) = g_work.tracks[5];
    I(g_work.tracks[4], 24) = lane | ((1 - lane) << 8);
    P(g_work.tracks[5], 8) = g_work.tracks[6];
    P(g_work.tracks[5], 12) = g_work.tracks[4];
    I(g_work.tracks[6], 0) = 3;
    return g_work.tracks[0];
}

static void TestTileInitialization(void)
{
    typedef void (__fastcall *InitFn)(DWORD *, int);
    static const int positions[] = {-256, 0, 256, 0x3000, 0x7f00, 0x8000};
    static const int tags[] = {0x52424c44, 0x52445744, 0x524d544e, 0x5248494c};
    BYTE *node;
    DWORD used, savedUsed = 0;
    int n;
    g_label = "complete tile initialization with real arena, ring, stream and rejoin edges";
    for (n = 0; n < COUNT(positions) * COUNT(tags) * 2; ++n) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = n; Reset();
        memset(g_arena, 0, sizeof(g_arena));
        P(Address(0x82318), 0) = g_arena + sizeof(g_arena);
        P(Address(0x8231c), 0) = P(Address(0x8232c), 0) = g_arena;
        B(Address(0x67838), 0) = 1;
        node = SetupInitializationCourse(tags[(n / COUNT(positions)) % COUNT(tags)],
                                         n / (COUNT(positions) * COUNT(tags)));
        P(Address(0x642d8), 0) = 0;
        __try { ((InitFn)Address(0x552e0))((DWORD *)node, positions[n % COUNT(positions)]); }
        __except (Catch(GetExceptionInformation())) {}
        Check(!g_values[8], "Tile initialization faulted");
        used = P(Address(0x8232c), 0) - g_arena;
        Check(used < sizeof(g_arena), "Tile init exceeded test arena");
        Normalize(g_arena, used);
        if (!g_side) {
            savedUsed = used;
            memcpy(g_savedArena, g_arena, used);
            memcpy(g_savedCourseChunks, g_courseChunks, sizeof(g_courseChunks));
        } else {
            Check(used == savedUsed, "Tile allocation size differs");
            Equal(g_savedArena, g_arena, used, 0xe0000000);
            Equal(g_savedCourseChunks, g_courseChunks, sizeof(g_courseChunks), 0xd0000000);
        }
        Check(B(Address(0x76cdc), 0) && B(Address(0xb6e54), 0), "Tile ready flags not published");
        CompareTile();
    }
    printf("Tile initialization: %d paired cases passed\n", n); fflush(stdout);
}

static void TestHudState(void)
{
    static const DWORD functions[] = {0x46880,0x468e0,0x469d0,0x46a40,0x46a80,0x46ae0,0x46b00,0x46b40,0x46b80,0x46bf0,0x1c1b0,0x2fb10,0x14a40};
    static const int values[] = {INT_MIN,INT_MAX,-257,-256,-255,-1,0,1,2,31,32,43,44,255,256,10000};
    typedef BYTE *(__fastcall *NameFn)(BYTE *);
    typedef BYTE *(__fastcall *ClientFn)(int);
    typedef BYTE *(__cdecl *PlayerNameFn)(void);
    int n, i, stage;
    BYTE *bike, *rider, *stats;

    for(i=0;i<512;++i) {
        memset(g_hudText[i],'A'+i%26,sizeof(g_hudText[i]));
        g_hudText[i][i%79]=0;g_hudNames[i]=g_hudText[i];
    }
    g_label="HUD state, signed gauges, bounded names and arena-mark traversal";
    for(stage=0;stage<COUNT(functions);++stage) {
        g_stage=stage;
        for(n=0;n<1024;++n) for(g_side=0;g_side<2;++g_side) {
            g_seed=n;Reset();bike=g_work.bikes[1];rider=g_work.riders[1];stats=g_work.stats[1];
            P(Address(0x642d8),0)=bike;P(Address(0x75378),0)=(BYTE *)g_hudNames;
            P(Address(0xb8a30),0)=n&1?g_work.riders[2]:0;
            B(Address(0x67a98),0)=(BYTE)(n%3);B(Address(0x97248),0)=n&2?'1':'0';
            I(bike,0xec)=values[n%COUNT(values)];I(bike,0x108)=values[(n/3)%COUNT(values)];
            I(bike,0x44)=values[(n/5)%COUNT(values)];I(bike,0x2dc)=values[(n/7)%COUNT(values)];
            I(bike,0x2f0)=I(stats,0x3c)=values[(n/11)%COUNT(values)];
            I(bike,0x2ec)=I(stats,0x34)=values[(n/13)%COUNT(values)];
            I(g_work.stats[2],0x3c)=values[(n/17)%COUNT(values)];
            I(g_work.stats[2],0x34)=values[(n/19)%COUNT(values)];
            I(bike,0x324)=I(g_work.bikes[2],0x324)=n&4?-1:1;
            B(g_work.states[1],0x165)=(BYTE)(n%16);B(g_work.states[2],0x165)=(BYTE)((n/3)%16);
            for(i=0;i<16;++i) I(Address(0x64188),i*4)=100+i;
            for(i=0;i<8;++i) sprintf((char *)Address(0x97300)+i*32+12,"Peer%d",i);
            B(rider,0xc0)=(BYTE)(n&0x10);B(bike,0xc0)=(BYTE)(n&0x20);
            B(Address(0xc5d78),0)=(BYTE)n;
            I(Address(0x65a28),8)=values[(n/23)%COUNT(values)];
            I(Address(0x65a28),12)=n%7-1;I(Address(0x65a28),16)=n%3-1;
            I(Address(0xc5f10),0)=values[(n/29)%COUNT(values)];
            B(Address(0x9e116),0)=(BYTE)n;
            memset(Address(0x9e0b8),0xa5,40);memset(Address(0x9e0e0),0x5a,40);
            I(Address(0x753b0),0)=n%4;B(Address(0x753c8),0)=(BYTE)(n&8);
            B(Address(0xb8a10),0)=(BYTE)(n%8);B(Address(0xb8a10),1)=(BYTE)(n%9);
            if(n&16) strcpy((char *)Address(0xb8a10)+12,"Alias");else B(Address(0xb8a10),12)=0;
            P(Address(0x82328),0)=g_arena+16;
            P(Address(0x8232c),0)=g_arena+16+(n%121)*4096;
            P(Address(0x82320),0)=g_arena+16+((n/3)%121)*4096;
            __try {
                if(stage==9) g_values[0]=(DWORD)((NameFn)Address(functions[stage]))(rider);
                else if(stage==10) g_values[0]=(DWORD)((PlayerNameFn)Address(functions[stage]))();
                else if(stage==11) g_values[0]=(DWORD)((ClientFn)Address(functions[stage]))(n%8);
                else ((void (*)(void))Address(functions[stage]))();
            } __except(Catch(GetExceptionInformation())) {}
            Compare();
        }
    }
    printf("HUD state stages passed\n");fflush(stdout);
}

static int CatchPoolRead(EXCEPTION_POINTERS *info)
{
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;
    g_values[0] = info->ExceptionRecord->ExceptionCode;
    g_values[1] = info->ExceptionRecord->ExceptionInformation[0];
    g_values[2] = info->ExceptionRecord->ExceptionInformation[1];
    return EXCEPTION_EXECUTE_HANDLER;
}

static void TestPoolReads(void)
{
    static const int ends[] = {0, 1, 7, 124, 126};
    BYTE *pages, *blocked;
    DWORD oldProtect;
    int end, page, n = 0;

    g_label = "arena page reads before cursor advance and inclusive wrap";
    pages = (BYTE *)VirtualAlloc(0, 128 * 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    Check(pages != 0, "Cannot allocate pool-read fixture");
    for (end = 0; end < COUNT(ends); ++end) for (page = 0; page < 127; ++page, ++n) {
        blocked = pages + page * 4096;
        Check(VirtualProtect(blocked, 4096, PAGE_NOACCESS, &oldProtect), "Cannot protect pool-read page");
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = n; g_stage = end; Reset();
            P(Address(0x82328), 0) = pages;
            P(Address(0x8232c), 0) = pages + ends[end] * 4096;
            P(Address(0x82320), 0) = pages;
            __try {
                ((void (*)(void))Address(0x14a40))();
            } __except(CatchPoolRead(GetExceptionInformation())) {}
            Check(!!g_values[0] == (page <= ends[end] && page < 125), "Missing or extra arena page read");
            if (g_values[0]) {
                Check(g_values[1] == 0 && g_values[2] == (DWORD)blocked, "Wrong arena read address or access kind");
                Check(P(Address(0x82320), 0) == blocked, "Arena cursor advanced before its page read");
            }
            Compare();
        }
        Check(VirtualProtect(blocked, 4096, oldProtect, &oldProtect), "Cannot restore pool-read page");
    }
    Check(VirtualFree(pages, 0, MEM_RELEASE), "Cannot release pool-read fixture");
    printf("Arena reads: %d paired cases passed\n", n); fflush(stdout);
}

int main(int argc, char **argv)
{
    IMAGE_NT_HEADERS *nt;
    Check(argc == 3 || (argc == 4 && (!strcmp(argv[3], "tile-init") || !strcmp(argv[3], "pool-scan"))),
          "Usage: FLOWPROBE retail.exe rebuilt.exe [tile-init|pool-scan]");
    g_images[0] = MapRetail(argv[1]);
    g_images[1] = MapTestImage(argv[2], 0);
    for (g_side = 0; g_side < 2; ++g_side) {
        BindKernelImports(g_images[g_side]);
        Hook(0x41750, ProbeRandom);
        Hook(0x37860, ObserveFinish);
        Hook(0x5990, ObservePair);
        Hook(0x30530, ObservePacket);
        Hook(0x387a0, ObserveActor);
        Hook(0x38930, ObserveSmallEntity);
        Hook(0x1ec70, ObserveTraffic);
        nt = (IMAGE_NT_HEADERS *)(g_images[g_side] + ((IMAGE_DOS_HEADER *)g_images[g_side])->e_lfanew);
        g_imageSizes[g_side] = nt->OptionalHeader.SizeOfImage;
        g_initial[g_side] = (BYTE *)malloc(g_imageSizes[g_side]);
        Check(g_initial[g_side] != 0, "Cannot save initial image");
        memcpy(g_initial[g_side], g_images[g_side], nt->OptionalHeader.SizeOfImage);
    }
    if (argc == 3) {
        TestGearAndPublication();
        TestSearchAndFinish();
        TestStandings();
        TestDynamics();
        TestPoseAndCop();
        TestNetworkCop();
        TestStateMachines();
        TestTileEventsAndBindings();
        TestHudState();
    }
    if (argc == 3 || !strcmp(argv[3], "pool-scan")) TestPoolReads();
    if (argc == 3 || !strcmp(argv[3], "tile-init")) TestTileInitialization();
    printf("Racer flow: %d paired retail/linked-C cases passed (%d matching arithmetic faults)\n", g_cases, g_faults);
    return 0;
}
