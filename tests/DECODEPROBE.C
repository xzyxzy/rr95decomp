// Paired decoder context callbacks and wrapper chain: 0x0040e3c0..0x0040e530.
#include "RETAIL.H"
#include "../src/DECODECTX.H"

typedef DWORD (__fastcall *ReadFn)(void *, DWORD *, DWORD *);
typedef void (__fastcall *WriteFn)(void *, DWORD *, DWORD *);
typedef int (__fastcall *InitFn)(struct DecodeContext *, DWORD);
typedef int (__fastcall *BlockFn)(void *, DWORD, DWORD, void *, DWORD);
DWORD __fastcall ReadDecompressorInput(void *, DWORD *, DWORD *);
void __fastcall DecompressChunk(void *, DWORD *, DWORD *);
int __fastcall InitializeDecompressor(struct DecodeContext *, DWORD);
int __fastcall DecompressAssetBlock(void *, DWORD, DWORD, void *, DWORD);
extern DWORD g_dwDecompressReadCount, g_dwDecompressReadWrapPoint;

static BYTE *g_image;
static BYTE g_output[2][0x40000];
static int g_cases;

static DWORD UpdateCrc(const BYTE *pBytes, DWORD nSize, DWORD dwCrc)
{
    int bit;
    while (nSize--) {
        dwCrc ^= *pBytes++;
        for (bit = 0; bit < 8; ++bit)
            dwCrc = (dwCrc >> 1) ^ ((dwCrc & 1) ? 0xedb88320UL : 0);
    }
    return dwCrc;
}

static void CompareContexts(struct DecodeContext a, struct DecodeContext b)
{
    // Each run owns a different destination buffer; all scalar fields must agree.
    a.pOutput = b.pOutput = 0;
    if (memcmp(&a, &b, sizeof(a))) Fail("Decoder contexts differ");
}

static void TestCallbacks(void)
{
    ReadFn reads[2];
    WriteFn writes[2];
    struct DecodeContext contexts[2];
    BYTE input[64];
    DWORD sizes[2], results[2], counts[2];
    DWORD limits[] = {0, 1, 7, 0x2000};
    DWORD left, request, limit, crc, i, side;

    reads[0] = (ReadFn)(g_image + 0xe3c0); reads[1] = ReadDecompressorInput;
    writes[0] = (WriteFn)(g_image + 0xe440); writes[1] = DecompressChunk;
    for (i = 0; i < sizeof(input); ++i) input[i] = (BYTE)(i * 29 + 3);
    for (left = 0; left <= 32; ++left) for (request = 0; request <= 40; ++request)
    for (limit = 0; limit < sizeof(limits) / sizeof(limits[0]); ++limit) {
        for (side = 0; side < 2; ++side) {
            struct DecodeContext *p = contexts + side;
            memset(g_output[side], 0xa5, 64);
            memset(p, 0x5c, sizeof(*p));
            p->pInput = input; p->pOutput = g_output[side];
            p->dwInputOffset = 7; p->dwInputLeft = left;
            sizes[side] = request;
            g_dwDecompressReadCount = *(DWORD *)(g_image + 0x81bbc) = 5;
            g_dwDecompressReadWrapPoint = *(DWORD *)(g_image + 0x81bc0) = limits[limit];
            results[side] = reads[side](g_output[side] + 3, sizes + side, (DWORD *)p);
            counts[side] = side ? g_dwDecompressReadCount : *(DWORD *)(g_image + 0x81bbc);
        }
        CompareContexts(contexts[0], contexts[1]);
        if (sizes[0] != sizes[1] || results[0] != results[1] || counts[0] != counts[1] ||
            memcmp(g_output[0], g_output[1], 64)) Fail("Decoder input callback differs");
        if (results[1] != (request < left ? request : left) ||
            contexts[1].dwInputOffset != 7 + results[1] ||
            contexts[1].dwInputLeft != left - results[1]) Fail("Wrong decoder input bounds");
        ++g_cases;
    }
    for (request = 0; request <= 32; ++request) for (crc = 0; crc < 3; ++crc) {
        DWORD initialCrc = crc == 0 ? 0 : crc == 1 ? 0xffffffff : 0x12345678;
        for (side = 0; side < 2; ++side) {
            struct DecodeContext *p = contexts + side;
            memset(g_output[side], 0xa5, 64);
            memset(p, 0x5c, sizeof(*p));
            p->pInput = input; p->pOutput = g_output[side];
            p->dwOutputOffset = 5; p->dwWritten = 9;
            p->dwOutputSize = 9 + request; p->dwCrc = initialCrc;
            sizes[side] = request;
            writes[side](input + 2, sizes + side, (DWORD *)p);
        }
        CompareContexts(contexts[0], contexts[1]);
        if (sizes[0] != sizes[1] || memcmp(g_output[0], g_output[1], 64))
            Fail("Decoder output callback differs");
        if (contexts[1].dwOutputOffset != 5 + request || contexts[1].dwWritten != 9 + request ||
            contexts[1].dwCrc != UpdateCrc(input + 2, request, initialCrc) ||
            memcmp(g_output[1] + 5, input + 2, request)) Fail("Wrong decoder write or CRC");
        ++g_cases;
    }
    printf("PASS: %d paired decoder callback cases\n", g_cases);
}

static void TestBlock(const char *inputPath, const char *expectedPath, DWORD expectedCrc, int expectedResult)
{
    BYTE *input, *expected = 0;
    DWORD inputSize, expectedSize = 0;
    struct DecodeContext contexts[2];
    InitFn init[2];
    BlockFn block[2];
    int results[2], corrupt, side;
    DWORD counts[2], wraps[2], crc;

    input = LoadFile(inputPath, &inputSize);
    if (strcmp(expectedPath, "-")) expected = LoadFile(expectedPath, &expectedSize);
    init[0] = (InitFn)(g_image + 0xe4d0); init[1] = InitializeDecompressor;
    block[0] = (BlockFn)(g_image + 0xe530); block[1] = DecompressAssetBlock;
    for (corrupt = 0; corrupt < 2; ++corrupt) {
        crc = expectedCrc ^ corrupt;
        for (side = 0; side < 2; ++side) {
            struct DecodeContext *p = contexts + side;
            memset(g_output[side], 0xa5, sizeof(g_output[side]));
            memset(p, 0x5c, sizeof(*p));
            p->pInput = input; p->pOutput = g_output[side];
            p->dwInputLeft = inputSize; p->dwOutputSize = sizeof(g_output[side]);
            results[side] = init[side](p, crc);
            counts[side] = side ? g_dwDecompressReadCount : *(DWORD *)(g_image + 0x81bbc);
            wraps[side] = side ? g_dwDecompressReadWrapPoint : *(DWORD *)(g_image + 0x81bc0);
        }
        CompareContexts(contexts[0], contexts[1]);
        if (results[0] != results[1] || counts[0] != counts[1] || wraps[0] != wraps[1] ||
            memcmp(g_output[0], g_output[1], sizeof(g_output[0]))) Fail("Decoder initializer differs");
        if (results[1] != (expectedResult ? expectedResult : corrupt ? 3 : 0))
            Fail("Wrong decoder error/CRC result");
        if (expected && (contexts[1].dwWritten != expectedSize ||
                         memcmp(g_output[1], expected, expectedSize))) Fail("Decoded plaintext differs");
        for (side = 0; side < 2; ++side) {
            memset(g_output[side], 0xa5, sizeof(g_output[side]));
            results[side] = block[side](input, inputSize, crc, g_output[side], sizeof(g_output[side]));
        }
        if (results[0] != results[1] || results[1] != (expectedResult ? expectedResult : corrupt ? 3 : 0) ||
            memcmp(g_output[0], g_output[1], sizeof(g_output[0]))) Fail("Decoder wrapper differs");
        if (expected && memcmp(g_output[1], expected, expectedSize)) Fail("Wrapper plaintext differs");
    }
    printf("PASS: %s (initializer and wrapper, valid and mismatched CRC)\n", inputPath);
    free(input); free(expected);
}

int main(int argc, char **argv)
{
    BYTE *pPuts;
    if (argc != 2 && argc != 6) Fail("Usage: DECODEPROBE retail.exe [input expected|- crc result]");
    g_image = MapRetail(argv[1]);
    // The mapped retail CRT is not initialized. Route its puts @ 0x004560c0
    // to the probe's CRT; no game/reference file is modified.
    pPuts = g_image + 0x560c0;
    pPuts[0] = 0xe9;
    *(DWORD *)(pPuts + 1) = (DWORD)puts - (DWORD)(pPuts + 5);
    FlushInstructionCache(GetCurrentProcess(), pPuts, 5);
    if (argc == 2) TestCallbacks();
    else TestBlock(argv[2], argv[3], strtoul(argv[4], 0, 16), atoi(argv[5]));
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
