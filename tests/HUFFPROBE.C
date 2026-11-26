#include "RETAIL.H"

typedef DWORD (__fastcall *ReadFn)(void *, DWORD *, DWORD *);
typedef void (__fastcall *WriteFn)(void *, DWORD *, DWORD *);
typedef int (__fastcall *DecodeFn)(ReadFn, WriteFn, void *, DWORD *);
int __fastcall explode(ReadFn, WriteFn, void *, DWORD *);

typedef struct Stream {
    BYTE *pInput;
    DWORD nInputSize;
    DWORD nInputPos;
    BYTE *pOutput;
    DWORD nOutputSize;
    DWORD nChunkLimit;
    DWORD nReads;
    DWORD nWrites;
    DWORD dwReadTrace;
    DWORD dwWriteTrace;
} Stream;

static BYTE g_aWork[2][0x3134 + 32];
static BYTE g_aOutput[2][0x40000];

static DWORD __fastcall ReadInput(void *pOutput, DWORD *pnSize, DWORD *pUser)
{
    Stream *pStream = (Stream *)pUser;
    DWORD nRead;
    ++pStream->nReads;
    pStream->dwReadTrace = pStream->dwReadTrace * 31 + *pnSize;
    if (pStream->nInputPos == pStream->nInputSize) return 0;
    nRead = pStream->nInputSize - pStream->nInputPos;
    if (nRead > *pnSize) nRead = *pnSize;
    if (nRead > pStream->nChunkLimit) nRead = pStream->nChunkLimit;
    memcpy(pOutput, pStream->pInput + pStream->nInputPos, nRead);
    pStream->nInputPos += nRead;
    *pnSize = nRead;
    return nRead;
}

static void __fastcall WriteOutput(void *pInput, DWORD *pnSize, DWORD *pUser)
{
    Stream *pStream = (Stream *)pUser;
    if (*pnSize > sizeof(g_aOutput[0]) - pStream->nOutputSize) Fail("Decoder output overflow");
    memcpy(pStream->pOutput + pStream->nOutputSize, pInput, *pnSize);
    pStream->nOutputSize += *pnSize;
    ++pStream->nWrites;
    pStream->dwWriteTrace = pStream->dwWriteTrace * 31 + *pnSize;
}

int main(int argc, char **argv)
{
    BYTE *pImage;
    BYTE *pInput;
    BYTE *pExpected = 0;
    DWORD nInputSize;
    DWORD nExpectedSize = 0;
    int nExpectedResult;
    Stream aStream[2];
    int aResult[2];
    DecodeFn aDecoder[2];
    DWORD aLimits[] = {5, 7, 31, 2048};
    unsigned int nCase, i, j;

    if (argc != 5) Fail("Usage: HUFFPROBE retail.exe input.bin expected.bin|- result|-1");
    pImage = MapRetail(argv[1]);
    pInput = LoadFile(argv[2], &nInputSize);
    if (strcmp(argv[3], "-")) pExpected = LoadFile(argv[3], &nExpectedSize);
    nExpectedResult = atoi(argv[4]);
    aDecoder[0] = (DecodeFn)(pImage + 0x555e0);
    aDecoder[1] = explode;
    for (nCase = 0; nCase < 8; ++nCase) {
        memset(g_aWork, 0x6b, sizeof(g_aWork));
        memset(aStream, 0, sizeof(aStream));
        for (i = 0; i < 2; ++i) {
            memset(g_aWork[i] + 16, nCase < 4 ? 0 : 0xa5, 0x3134);
            aStream[i].pInput = pInput;
            aStream[i].nInputSize = nInputSize;
            aStream[i].pOutput = g_aOutput[i];
            aStream[i].nChunkLimit = aLimits[nCase % 4];
            aResult[i] = aDecoder[i](ReadInput, WriteOutput, g_aWork[i] + 16, (DWORD *)&aStream[i]);
            for (j = 0; j < 16; ++j) {
                if (g_aWork[i][j] != 0x6b || g_aWork[i][0x3144 + j] != 0x6b) {
                    Fail("Decoder wrote outside its workspace");
                }
            }
        }
        if (aResult[0] != aResult[1] || aStream[0].nOutputSize != aStream[1].nOutputSize ||
            memcmp(g_aOutput[0], g_aOutput[1], aStream[0].nOutputSize) ||
            aStream[0].nReads != aStream[1].nReads || aStream[0].nWrites != aStream[1].nWrites ||
            aStream[0].dwReadTrace != aStream[1].dwReadTrace ||
            aStream[0].dwWriteTrace != aStream[1].dwWriteTrace ||
            aStream[0].nInputPos != aStream[1].nInputPos) {
            fprintf(stderr, "case %u: original result=%d bytes=%lu; C result=%d bytes=%lu\n",
                    nCase, aResult[0], aStream[0].nOutputSize, aResult[1], aStream[1].nOutputSize);
            Fail("Retail and C decoders differ");
        }
        if (nExpectedResult >= 0 && aResult[1] != nExpectedResult) Fail("Unexpected decoder result");
        if (pExpected && (nExpectedSize != aStream[1].nOutputSize ||
                         memcmp(pExpected, g_aOutput[1], nExpectedSize))) {
            Fail("Decoder output differs from generated plaintext");
        }
    }
    printf("PASS: %s (8 runs, result=%d, output=%lu)\n", argv[2], aResult[1], aStream[1].nOutputSize);
    free(pInput);
    free(pExpected);
    VirtualFree(pImage, 0, MEM_RELEASE);
    return 0;
}
