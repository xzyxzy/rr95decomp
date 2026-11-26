#include "RETAIL.H"

static BYTE g_info[0x1b0], g_entropy[0x40], g_marker[0x60];
static BYTE g_state[2][0x250];
static BYTE g_input[4][96], g_output[8][128], g_pixels[2][8][128];
static BYTE *g_inputRows[4], *g_outputRows[8];
static int g_side, g_case, g_calls, g_components, g_change;
static BYTE g_restartResult;
static int g_expectedDiscarded;

typedef BYTE (__fastcall *RestartFunction)(BYTE *);
typedef void (__fastcall *UpsampleFunction)(BYTE *, void *, BYTE **, BYTE ***);

/* process_restart @ 0x00426350 calls the marker reader after discarding bits.
 * Both mapped images receive the same callback and input storage; no code bytes
 * or import slots are patched by this probe. */
static BYTE __fastcall ReadRestartMarker(BYTE *info)
{
    ++g_calls;
    if (info != g_info || *(int *)(g_entropy + 0x0c) ||
        *(int *)(g_marker + 0x58) != g_expectedDiscarded)
        Fail("JPEG restart callback observed incorrect bit-buffer cleanup");
    if (g_change) {
        *(int *)(info + 0x120) = (g_components + 2) % 5;
        *(DWORD *)(info + 0xfc) = 37;
    }
    return g_restartResult;
}

static int CheckRestart(BYTE **images, DWORD rebuiltRva)
{
    static const int bits[] = { -9, -8, -1, 0, 1, 7, 8, 9, 15, 16, 31 };
    int bit, result, seed;
    BYTE returned[2];

    for (g_components = -1; g_components <= 4; ++g_components)
    for (bit = 0; bit < (int)(sizeof(bits) / sizeof(bits[0])); ++bit)
    for (result = 0; result < 3; ++result)
    for (g_change = 0; g_change < 2; ++g_change)
    for (seed = 0; seed < 8; ++seed) {
        g_restartResult = (BYTE)result;
        g_expectedDiscarded = 100 + seed + bits[bit] / 8;
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_info, 0x35, sizeof(g_info));
            memset(g_entropy, 0x61 + seed, sizeof(g_entropy));
            memset(g_marker, 0xa7, sizeof(g_marker));
            *(BYTE **)(g_info + 0x190) = g_marker;
            *(BYTE **)(g_info + 0x194) = g_entropy;
            *(int *)(g_info + 0x120) = g_components;
            *(DWORD *)(g_info + 0xfc) = 1 + seed * 17;
            *(int *)(g_entropy + 0x0c) = bits[bit];
            *(int *)(g_marker + 0x58) = 100 + seed;
            *(RestartFunction *)(g_marker + 8) = ReadRestartMarker;
            g_calls = 0;
            returned[g_side] = ((RestartFunction)(images[g_side] +
                                   (g_side ? rebuiltRva : 0x26350)))(g_info);
            if (g_calls != 1 || returned[g_side] != (result != 0))
                Fail("JPEG restart return or callback count differs");
            memcpy(g_state[g_side], g_info, sizeof(g_info));
            memcpy(g_state[g_side] + sizeof(g_info), g_entropy, sizeof(g_entropy));
            memcpy(g_state[g_side] + sizeof(g_info) + sizeof(g_entropy), g_marker, sizeof(g_marker));
        }
        if (memcmp(g_state[0], g_state[1], sizeof(g_state[0])))
            Fail("JPEG restart state differs between original and rebuilt images");
        ++g_case;
    }
    return g_case;
}

/* h2v2_upsample @ 0x0042a400 expands each input row and copies its partner.
 * Guard bytes include the space beyond an odd-width first row's rounded pair. */
static int CheckUpsample(BYTE **images, DWORD rebuiltRva)
{
    static const DWORD widths[] = { 0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 65 };
    int height, width, alignment, seed, row, byte, offset, written;
    int cases = 0;
    BYTE fill;
    BYTE **outputRows;

    for (height = -1; height <= 4; ++height)
    for (width = 0; width < (int)(sizeof(widths) / sizeof(widths[0])); ++width)
    for (alignment = 0; alignment < 4; ++alignment)
    for (seed = 0; seed < 8; ++seed) {
        fill = (BYTE)(0xc1 + seed);
        offset = 16 + alignment;
        for (row = 0; row < 4; ++row) {
            for (byte = 0; byte < (int)sizeof(g_input[row]); ++byte)
                g_input[row][byte] = (BYTE)(row * 53 + byte * 7 + seed * 19);
            g_inputRows[row] = g_input[row] + alignment;
        }
        for (row = 0; row < 8; ++row) g_outputRows[row] = g_output[row] + offset;
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_info, 0, sizeof(g_info));
            *(DWORD *)(g_info + 0x5c) = widths[width];
            *(int *)(g_info + 0x110) = height;
            memset(g_output, fill, sizeof(g_output));
            outputRows = g_outputRows;
            ((UpsampleFunction)(images[g_side] + (g_side ? rebuiltRva : 0x2a400)))
                (g_info, 0, g_inputRows, &outputRows);
            if (outputRows != g_outputRows) Fail("JPEG upsampler changed its output table");
            memcpy(g_pixels[g_side], g_output, sizeof(g_output));
            for (row = 0; row < 8; ++row) {
                written = height > 0 && row < (height + 1) / 2 * 2 ?
                    ((row & 1) ? widths[width] : (widths[width] + 1) & ~1) : 0;
                for (byte = 0; byte < (int)sizeof(g_output[row]); ++byte)
                    if ((byte < offset || byte >= offset + written) && g_output[row][byte] != fill)
                        Fail("JPEG upsampler crossed a row boundary");
            }
        }
        if (memcmp(g_pixels[0], g_pixels[1], sizeof(g_pixels[0])))
            Fail("JPEG upsampled pixels differ between original and rebuilt images");
        ++cases;
        ++g_case;
    }
    return cases;
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr, "JPEG state fault %08lx at %08lx, side %d, case %d\n",
            info->ExceptionRecord->ExceptionCode,
            (DWORD)info->ExceptionRecord->ExceptionAddress, g_side, g_case);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    BYTE *images[2];
    int restarts, upsampled;

    if (argc != 5) Fail("Usage: JPEGSTATEPROBE original.exe rebuilt.exe restart-rva upsample-rva");
    images[0] = MapRetail(argv[1]);
    images[1] = MapTestImage(argv[2], 0);
    SetUnhandledExceptionFilter(Crash);
    restarts = CheckRestart(images, strtoul(argv[3], 0, 16));
    upsampled = CheckUpsample(images, strtoul(argv[4], 0, 16));
    printf("JPEG restart state: %d paired cases passed, including suspension and callback changes\n", restarts);
    printf("JPEG 2x2 upsampling: %d paired cases passed, including odd widths and row guards\n", upsampled);
    VirtualFree(images[1], 0, MEM_RELEASE);
    VirtualFree(images[0], 0, MEM_RELEASE);
    return 0;
}
