#include "RETAIL.H"

static BYTE g_info[0x1b0], g_memory[0x20], g_huffman[0x120];
static BYTE g_storage[0x5f4], g_result[2][0x5f4], g_savedHuffman[0x120];
static BYTE *g_derived;
static int g_side, g_case, g_allocations;
static DWORD g_random;

typedef void (__fastcall *DerivedFunction)(BYTE *, BYTE *, BYTE **);
typedef void *(__fastcall *AllocateFunction)(BYTE *, int, unsigned int);

static DWORD RandomValue(void)
{
    g_random = g_random * 1664525UL + 1013904223UL;
    return g_random;
}

/* jpeg_make_d_derived_tbl @ 0x00425930 -- ECX = cinfo, EDX = Huffman table,
 * pointer-to-derived-table on stack, RET 4. The supplied allocator exposes the
 * allocation contract without replacing code or imports in either image. */
static void *__fastcall AllocateTable(BYTE *info, int pool, unsigned int size)
{
    if (info != g_info || pool != 1 || size != 0x5d4 || g_allocations++)
        Fail("JPEG derived-table allocation differs");
    return g_storage + 16;
}

static void MakeTable(int seed)
{
    int length, slots = 1, total = 0, maximum, count, byte;

    g_random = seed * 131071UL + 1;
    memset(g_huffman, 0, sizeof(g_huffman));
    for (length = 1; length <= 16; ++length) {
        slots *= 2;
        maximum = slots - 1;
        if (maximum > 256 - total) maximum = 256 - total;
        if (maximum > 255) maximum = 255;
        count = maximum ? RandomValue() % (maximum + 1) : 0;
        if ((seed & 7) == 0) count = 0;
        else if ((seed & 7) == 1) count = length == 1 + (seed >> 3) % 16 ? 1 : 0;
        else if ((seed & 7) == 2) count = length == 8 ? 255 : length == 9 ? 1 : 0;
        else if ((seed & 7) == 3) count = length == 16 ? 255 : 0;
        g_huffman[length] = (BYTE)count;
        slots -= count;
        total += count;
    }
    for (byte = 0; byte < 256; ++byte) g_huffman[0x11 + byte] = (BYTE)(RandomValue() >> 24);
    memcpy(g_savedHuffman, g_huffman, sizeof(g_huffman));
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr, "JPEG Huffman fault %08lx at %08lx, side %d, case %d\n",
            info->ExceptionRecord->ExceptionCode,
            (DWORD)info->ExceptionRecord->ExceptionAddress, g_side, g_case);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    BYTE *images[2];
    DWORD rebuiltRva;
    int seed, reuse, byte;
    BYTE fill;

    if (argc != 4) Fail("Usage: JPEGHUFFPROBE original.exe rebuilt.exe derived-table-rva");
    images[0] = MapRetail(argv[1]);
    images[1] = MapTestImage(argv[2], 0);
    rebuiltRva = strtoul(argv[3], 0, 16);
    SetUnhandledExceptionFilter(Crash);
    memset(g_info, 0, sizeof(g_info));
    memset(g_memory, 0, sizeof(g_memory));
    *(BYTE **)(g_info + 4) = g_memory;
    *(AllocateFunction *)g_memory = AllocateTable;

    for (seed = 0; seed < 4096; ++seed)
    for (reuse = 0; reuse < 2; ++reuse) {
        MakeTable(seed);
        fill = (BYTE)(0x31 + seed);
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_storage, fill, sizeof(g_storage));
            g_derived = reuse ? g_storage + 16 : 0;
            g_allocations = 0;
            ((DerivedFunction)(images[g_side] + (g_side ? rebuiltRva : 0x25930)))
                (g_info, g_huffman, &g_derived);
            if (g_derived != g_storage + 16 || g_allocations != !reuse ||
                *(BYTE **)(g_derived + 0xd0) != g_huffman ||
                *(DWORD *)(g_derived + 0x88) != 0xfffff)
                Fail("JPEG derived-table pointer, backlink or sentinel differs");
            for (byte = 0; byte < 16; ++byte)
                if (g_storage[byte] != fill || g_storage[0x5e4 + byte] != fill)
                    Fail("JPEG derived-table write crossed its allocation boundary");
            if (memcmp(g_huffman, g_savedHuffman, sizeof(g_huffman)))
                Fail("JPEG derived-table builder changed its source table");
            memcpy(g_result[g_side], g_storage, sizeof(g_storage));
        }
        if (memcmp(g_result[0], g_result[1], sizeof(g_result[0])))
            Fail("JPEG derived Huffman tables differ between original and rebuilt images");
        ++g_case;
    }
    printf("JPEG derived Huffman tables: %d paired cases passed, including empty, full, long-code and reused tables\n", g_case);
    VirtualFree(images[1], 0, MEM_RELEASE);
    VirtualFree(images[0], 0, MEM_RELEASE);
    return 0;
}
