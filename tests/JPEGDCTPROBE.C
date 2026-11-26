#include "RETAIL.H"

static BYTE g_info[0x1b0], g_error[0x84], g_idct[0x54];
static BYTE g_components[4][0x54], g_quant[4][0x84], g_tables[4][0x120];
static BYTE g_savedComponents[sizeof(g_components)], g_savedQuant[sizeof(g_quant)];
static BYTE g_result[2][sizeof(g_idct) + sizeof(g_tables)];
static int g_side, g_case;

typedef void (__fastcall *StartPassFunction)(BYTE *);

static void __fastcall UnexpectedError(BYTE *info)
{
    fprintf(stderr, "JPEG IDCT setup error %ld, side %d, case %d\n",
            *(DWORD *)(g_error + 0x14), g_side, g_case);
    Fail("Valid IDCT setup reached error_exit");
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr, "JPEG IDCT setup fault %08lx at %08lx, side %d, case %d\n",
            info->ExceptionRecord->ExceptionCode,
            (DWORD)info->ExceptionRecord->ExceptionAddress, g_side, g_case);
    return EXCEPTION_EXECUTE_HANDLER;
}

/* start_pass @ 0x004256a0 selects a method for each component and builds its
 * dequantization table. Both mapped images receive the same input storage;
 * only the six stored function addresses are normalized before comparison.
 */
int main(int argc, char **argv)
{
    static const DWORD originalRvas[7] = {
        0x256a0, 0x2c080, 0x2be30, 0x2b9b0, 0x2b240, 0x2ad90, 0x2a900
    };
    static const int sizes[4] = {1, 2, 4, 8};
    BYTE *images[2];
    DWORD rvas[2][7];
    int count, scale, method, state, seed, component, word, byte, index;
    int size, selected, localMethod, written;
    BYTE fill;

    if (argc != 10) Fail("Usage: JPEGDCTPROBE original.exe rebuilt.exe start-pass-rva and six IDCT-rvas");
    images[0] = MapRetail(argv[1]);
    images[1] = MapTestImage(argv[2], 0);
    for (index = 0; index < 7; ++index) {
        rvas[0][index] = originalRvas[index];
        rvas[1][index] = strtoul(argv[3 + index], 0, 16);
    }
    SetUnhandledExceptionFilter(Crash);
    memset(g_info, 0, sizeof(g_info));
    memset(g_error, 0, sizeof(g_error));
    *(BYTE **)g_info = g_error;
    *(StartPassFunction *)g_error = UnexpectedError;
    *(BYTE **)(g_info + 0xc4) = (BYTE *)g_components;
    *(BYTE **)(g_info + 0x198) = g_idct;

    for (count = 0; count <= 4; ++count)
    for (scale = 0; scale < 4; ++scale)
    for (method = 0; method < 3; ++method)
    for (state = 0; state < 8; ++state)
    for (seed = 0; seed < 32; ++seed) {
        *(int *)(g_info + 0x20) = count;
        *(int *)(g_info + 0x44) = method;
        memset(g_components, 0, sizeof(g_components));
        memset(g_quant, 0, sizeof(g_quant));
        fill = (BYTE)(0x35 + seed * 17);
        for (component = 0; component < 4; ++component) {
            *(int *)(g_components[component] + 0x24) = sizes[(scale + component) & 3];
            g_components[component][0x30] = (BYTE)(state & 1);
            *(BYTE **)(g_components[component] + 0x4c) = (state & 2) ? g_quant[component] : 0;
            *(BYTE **)(g_components[component] + 0x50) = g_tables[component] + 16;
            for (word = 0; word < 64; ++word)
                ((WORD *)g_quant[component])[word] = seed == 0 ? 1 : seed == 1 ? 255 :
                    seed == 2 ? 65535 : (WORD)(seed * 7919 + component * 131 + word * 97);
        }
        memcpy(g_savedComponents, g_components, sizeof(g_components));
        memcpy(g_savedQuant, g_quant, sizeof(g_quant));
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_idct, fill, sizeof(g_idct));
            memset(g_tables, fill, sizeof(g_tables));
            for (component = 0; component < 4; ++component) {
                size = sizes[(scale + component) & 3];
                *(int *)(g_idct + 0x2c + component * 4) = (state & 4) ? (size == 8 ? method : 0) : -1;
            }
            ((StartPassFunction)(images[g_side] + rvas[g_side][0]))(g_info);
            if (memcmp(g_components, g_savedComponents, sizeof(g_components)) ||
                memcmp(g_quant, g_savedQuant, sizeof(g_quant)))
                Fail("JPEG IDCT setup changed its component or quantization inputs");
            for (component = 0; component < 4; ++component) {
                size = sizes[(scale + component) & 3];
                localMethod = size == 8 ? method : 0;
                written = component < count && (state & 3) == 3 && !(state & 4) ?
                    (localMethod == 2 ? 256 : 128) : 0;
                if (component < count) {
                    selected = size == 1 ? 1 : size == 2 ? 2 : size == 4 ? 3 : 4 + method;
                    if (*(BYTE **)(g_idct + 4 + component * 4) != images[g_side] + rvas[g_side][selected])
                        Fail("JPEG IDCT setup selected the wrong method");
                    *(DWORD *)(g_idct + 4 + component * 4) = rvas[0][selected];
                }
                for (byte = 0; byte < (int)sizeof(g_tables[component]); ++byte)
                    if ((byte < 16 || byte >= 16 + written) && g_tables[component][byte] != fill)
                        Fail("JPEG IDCT setup crossed a table boundary or rebuilt a skipped table");
            }
            memcpy(g_result[g_side], g_idct, sizeof(g_idct));
            memcpy(g_result[g_side] + sizeof(g_idct), g_tables, sizeof(g_tables));
        }
        if (memcmp(g_result[0], g_result[1], sizeof(g_result[0])))
            Fail("JPEG IDCT method state or multiplier bytes differ between original and rebuilt images");
        ++g_case;
    }
    printf("JPEG IDCT setup: %d paired cases passed, including all scales, three methods, skipped and reused tables\n", g_case);
    VirtualFree(images[1], 0, MEM_RELEASE);
    VirtualFree(images[0], 0, MEM_RELEASE);
    return 0;
}
