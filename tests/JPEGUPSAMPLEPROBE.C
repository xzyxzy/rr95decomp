#include "RETAIL.H"
#include <setjmp.h>

static BYTE g_info[0x1b0], g_upsample[0xc0], g_memory[0x14], g_error[0x20];
static BYTE g_components[10][0x54], g_initState[2][0xc0], g_infoState[2][0x1b0];
static BYTE g_input[3][6][96], g_output[2][256], g_pixels[2][2][256];
static BYTE *g_inputRows[3][6], **g_planes[3], *g_outputRows[2];
static BYTE *g_sampleTables[10][1];
static BYTE g_range[1024];
static int g_red[256], g_blue[256], g_crGreen[256], g_cbGreen[256];
static DWORD g_rvas[2][11];
static DWORD g_allocations[2][10][2];
static BYTE *g_images[2];
static int g_side, g_case, g_calls, g_smallCalls, g_mutate, g_errors[2];
static DWORD g_methodsSeen;
static jmp_buf g_errorJump;
static BYTE g_convert[8];
static BYTE *g_sepInputRows[10][16], **g_sepPlanes[10], *g_sepOutputRows[16];
static DWORD g_inGroup, g_outRow, g_convertTrace[2][3], g_methodTrace[2][10][2];
static DWORD g_counters[2][2];
static int g_methodCalls, g_convertCalls, g_changeOutput;

enum {
    UPS_MERGED, UPS_INIT, UPS_START, UPS_SEPARATE, UPS_NOOP, UPS_FULL,
    UPS_H2V1_FANCY, UPS_H2V1, UPS_H2V2_FANCY, UPS_H2V2, UPS_INTEGER
};

typedef void (__fastcall *MergedFunction)(BYTE *, BYTE ***, DWORD, BYTE **);
typedef void (__fastcall *InitFunction)(BYTE *);
typedef void *(__fastcall *SmallFunction)(BYTE *, int, unsigned int);
typedef BYTE **(__fastcall *ArrayFunction)(BYTE *, int, DWORD, DWORD);
typedef void (__fastcall *SeparateFunction)(BYTE *, BYTE ***, DWORD *, DWORD, BYTE **, DWORD *, DWORD);
typedef void (__fastcall *ComponentFunction)(BYTE *, BYTE *, BYTE **, BYTE ***);
typedef void (__fastcall *ConvertFunction)(BYTE *, BYTE ***, DWORD, BYTE **, int);

/* h2v2_merged_upsample @ 0x004299a0 -- ECX = cinfo, EDX = component rows.
 * The clamp table includes negative indices and values above 255. Input groups
 * and guarded rows are shared between the two independently relocated images. */
static int CheckMerged(void)
{
    static const DWORD widths[] = { 0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 65 };
    int width, alignment, seed, group, plane, row, byte, value, offset, cases = 0;
    BYTE fill;

    for (byte = 0; byte < 1024; ++byte) {
        value = byte - 384;
        g_range[byte] = (BYTE)(value < 0 ? 0 : value > 255 ? 255 : value);
    }
    for (byte = 0; byte < 256; ++byte) {
        value = byte - 128;
        g_red[byte] = value * 2;
        g_blue[byte] = value * 2;
        g_crGreen[byte] = value * -46802;
        g_cbGreen[byte] = value * -22554 + 32768;
    }
    for (width = 0; width < (int)(sizeof(widths) / sizeof(widths[0])); ++width)
    for (alignment = 0; alignment < 4; ++alignment)
    for (seed = 0; seed < 8; ++seed)
    for (group = 0; group < 3; ++group) {
        fill = (BYTE)(0xd1 + seed);
        offset = 16 + alignment;
        for (plane = 0; plane < 3; ++plane) {
            g_planes[plane] = g_inputRows[plane];
            for (row = 0; row < 6; ++row) {
                for (byte = 0; byte < 96; ++byte)
                    g_input[plane][row][byte] = (BYTE)(plane * 79 + row * 53 + byte * 17 + seed * 37);
                g_inputRows[plane][row] = g_input[plane][row] + alignment;
            }
        }
        for (row = 0; row < 2; ++row) g_outputRows[row] = g_output[row] + offset;
        memset(g_info, 0x35, sizeof(g_info));
        memset(g_upsample, 0x71, sizeof(g_upsample));
        *(DWORD *)(g_info + 0x5c) = widths[width];
        *(BYTE **)(g_info + 0x11c) = g_range + 384;
        *(BYTE **)(g_info + 0x19c) = g_upsample;
        *(int **)(g_upsample + 0x10) = g_red;
        *(int **)(g_upsample + 0x14) = g_blue;
        *(int **)(g_upsample + 0x18) = g_crGreen;
        *(int **)(g_upsample + 0x1c) = g_cbGreen;
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_output, fill, sizeof(g_output));
            ((MergedFunction)(g_images[g_side] + g_rvas[g_side][UPS_MERGED]))
                (g_info, g_planes, group, g_outputRows);
            memcpy(g_pixels[g_side], g_output, sizeof(g_output));
            for (row = 0; row < 2; ++row)
            for (byte = 0; byte < 256; ++byte)
                if ((byte < offset || byte >= offset + (int)widths[width] * 3) &&
                    g_output[row][byte] != fill)
                    Fail("JPEG merged upsampler crossed an output row boundary");
        }
        if (memcmp(g_pixels[0], g_pixels[1], sizeof(g_pixels[0])))
            Fail("JPEG merged pixels differ between original and rebuilt images");
        ++cases;
        ++g_case;
    }
    return cases;
}

/* jinit_upsampler @ 0x00429f10 allocates a 0xa0-byte private object and then
 * optional sample arrays. These callbacks replace only the supplied memory
 * manager fields, never code bytes or imports in either executable. */
static void *__fastcall AllocateSmall(BYTE *info, int pool, unsigned int size)
{
    if (info != g_info || pool != 1 || size != 0xa0 || g_smallCalls++)
        Fail("JPEG upsampler private allocation differs");
    return g_upsample + 16;
}

static BYTE **__fastcall AllocateSamples(BYTE *info, int pool, DWORD width, DWORD height)
{
    int index = g_calls++;
    if (info != g_info || pool != 1 || index >= 10)
        Fail("JPEG upsampler sample allocation differs");
    g_allocations[g_side][index][0] = width;
    g_allocations[g_side][index][1] = height;
    if (g_mutate && index == 0) {
        *(DWORD *)(info + 0x5c) = 13;
        *(int *)(info + 0x110) = 2;
        *(int *)(info + 0x20) = 3;
    }
    return g_sampleTables[index];
}

static void __fastcall UpsampleError(BYTE *info)
{
    if (info != g_info) Fail("JPEG upsampler error context differs");
    g_errors[g_side] = *(int *)(g_error + 0x14);
    longjmp(g_errorJump, 1);
}

static void NormalizeMethods(BYTE *state)
{
    static const int offsets[] = { 0, 4, 0x34, 0x38, 0x3c, 0x40, 0x44,
                                  0x48, 0x4c, 0x50, 0x54, 0x58 };
    int slot, method;
    DWORD *value;
    for (slot = 0; slot < (int)(sizeof(offsets) / sizeof(offsets[0])); ++slot) {
        value = (DWORD *)(state + 16 + offsets[slot]);
        if (*value == 0x71717171) continue;
        for (method = UPS_START; method <= UPS_INTEGER; ++method)
            if (*value == (DWORD)(g_images[g_side] + g_rvas[g_side][method])) break;
        if (method > UPS_INTEGER) Fail("JPEG initializer selected an unknown method");
        g_methodsSeen |= 1u << method;
        *value = method;
    }
}

static int CheckInitialization(void)
{
    static const int counts[] = { 0, 1, 3, 10 };
    static const int scales[] = { 1, 2, 4, 8 };
    static const DWORD widths[] = { 0, 1, 2, 3, 15, 16, 17, 65 };
    static const int h[] = { 4, 4, 2, 2, 1, 3, 4, 2 };
    static const int v[] = { 4, 4, 4, 2, 1, 3, 2, 1 };
    int count, scale, fancy, scenario, width, component, kind, mixed, cases = 0;
    int smallCalls[2], sampleCalls[2], byte;

    for (count = 0; count < 4; ++count)
    for (scale = 0; scale < 4; ++scale)
    for (fancy = 0; fancy < 3; ++fancy)
    for (scenario = 0; scenario < 9; ++scenario)
    for (width = 0; width < 8; ++width)
    for (mixed = 0; mixed < 2; ++mixed)
    for (g_mutate = 0; g_mutate < 2; ++g_mutate) {
        memset(g_allocations, 0, sizeof(g_allocations));
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_info, 0, sizeof(g_info));
            memset(g_upsample, 0x71, sizeof(g_upsample));
            memset(g_components, 0, sizeof(g_components));
            memset(g_memory, 0, sizeof(g_memory));
            memset(g_error, 0, sizeof(g_error));
            *(InitFunction *)g_error = UpsampleError;
            *(SmallFunction *)g_memory = AllocateSmall;
            *(ArrayFunction *)(g_memory + 8) = AllocateSamples;
            *(BYTE **)g_info = g_error;
            *(BYTE **)(g_info + 4) = g_memory;
            *(int *)(g_info + 0x20) = counts[count];
            g_info[0x48] = (BYTE)fancy;
            *(DWORD *)(g_info + 0x5c) = widths[width];
            *(BYTE **)(g_info + 0xc4) = g_components[0];
            g_info[0x108] = (BYTE)(scenario == 8);
            *(int *)(g_info + 0x10c) = 4;
            *(int *)(g_info + 0x110) = 4;
            *(int *)(g_info + 0x114) = scales[scale];
            for (component = 0; component < 10; ++component) {
                kind = (scenario + (mixed ? component : 0)) % 8;
                *(int *)(g_components[component] + 8) = h[kind];
                *(int *)(g_components[component] + 0x0c) = v[kind];
                *(int *)(g_components[component] + 0x24) = scales[scale];
                *(DWORD *)(g_components[component] + 0x28) = widths[width];
                g_components[component][0x30] = (BYTE)(kind != 1);
            }
            g_calls = g_smallCalls = g_errors[g_side] = 0;
            if (!setjmp(g_errorJump))
                ((InitFunction)(g_images[g_side] + g_rvas[g_side][UPS_INIT]))(g_info);
            smallCalls[g_side] = g_smallCalls;
            sampleCalls[g_side] = g_calls;
            memcpy(g_initState[g_side], g_upsample, sizeof(g_upsample));
            memcpy(g_infoState[g_side], g_info, sizeof(g_info));
            NormalizeMethods(g_initState[g_side]);
            for (byte = 0; byte < 16; ++byte)
                if (g_upsample[byte] != 0x71 || g_upsample[0xb0 + byte] != 0x71)
                    Fail("JPEG initializer crossed its private object boundary");
        }
        if (smallCalls[0] != 1 || smallCalls[1] != 1 || sampleCalls[0] != sampleCalls[1] ||
            g_errors[0] != g_errors[1] ||
            memcmp(g_initState[0], g_initState[1], sizeof(g_initState[0])) ||
            memcmp(g_infoState[0], g_infoState[1], sizeof(g_infoState[0])) ||
            memcmp(g_allocations[0], g_allocations[1], sizeof(g_allocations[0])))
            Fail("JPEG upsampler initialization differs between original and rebuilt images");
        ++cases;
        ++g_case;
    }
    return cases;
}

/* sep_upsample @ 0x0042a150 -- ECX = cinfo, EDX = component rows.
 * Supplied callbacks expose component-row selection and the output limit without
 * running color conversion or dereferencing deliberately wrapped availability. */
static void __fastcall UpsampleComponent(BYTE *info, BYTE *component, BYTE **input, BYTE ***output)
{
    int index = g_methodCalls++;
    if (info != g_info || index >= 10 || component != g_components[index] ||
        output != (BYTE ***)(g_upsample + 16 + 0x0c + index * 4))
        Fail("JPEG separate upsampler passed incorrect component arguments");
    g_methodTrace[g_side][index][0] = (DWORD)input;
    g_methodTrace[g_side][index][1] = (DWORD)output;
    *output = g_sampleTables[index];
}

static void __fastcall ConvertRows(BYTE *info, BYTE ***input, DWORD row, BYTE **output, int count)
{
    if (info != g_info || input != (BYTE ***)(g_upsample + 16 + 0x0c) || g_convertCalls++)
        Fail("JPEG separate upsampler passed incorrect converter arguments");
    g_convertTrace[g_side][0] = row;
    g_convertTrace[g_side][1] = (DWORD)output;
    g_convertTrace[g_side][2] = count;
    if (g_changeOutput) {
        g_outRow += 2;
        *(int *)(info + 0x110) = 1;
    }
}

static int CheckSeparate(void)
{
    static const int counts[] = { 0, 1, 3, 10 };
    static const DWORD available[] = { 0, 1, 2, 3, 4, 8, 0xffffffff };
    int count, height, buffered, remaining, limit, initial, component, row, cases = 0;
    int methodCalls[2];
    BYTE *state = g_upsample + 16;

    for (count = 0; count < 4; ++count)
    for (height = 1; height <= 4; height *= 2)
    for (buffered = 0; buffered < 3; ++buffered)
    for (remaining = 0; remaining < 6; ++remaining)
    for (limit = 0; limit < 7; ++limit)
    for (initial = 0; initial < 3; ++initial)
    for (g_changeOutput = 0; g_changeOutput < 2; ++g_changeOutput) {
        memset(g_methodTrace, 0, sizeof(g_methodTrace));
        memset(g_convertTrace, 0, sizeof(g_convertTrace));
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_info, 0, sizeof(g_info));
            memset(g_upsample, 0x71, sizeof(g_upsample));
            memset(g_components, 0, sizeof(g_components));
            memset(g_convert, 0, sizeof(g_convert));
            *(int *)(g_info + 0x20) = counts[count];
            *(BYTE **)(g_info + 0xc4) = g_components[0];
            *(int *)(g_info + 0x110) = height;
            *(BYTE **)(g_info + 0x19c) = state;
            *(BYTE **)(g_info + 0x1a0) = g_convert;
            *(ConvertFunction *)(g_convert + 4) = ConvertRows;
            *(int *)(state + 0x5c) = buffered == 0 ? 0 : buffered == 1 ? height - 1 : height;
            *(DWORD *)(state + 0x60) = remaining;
            for (component = 0; component < 10; ++component) {
                g_sepPlanes[component] = g_sepInputRows[component];
                for (row = 0; row < 16; ++row)
                    g_sepInputRows[component][row] = g_input[0][row % 6];
                *(BYTE ***)(state + 0x0c + component * 4) = g_sampleTables[component];
                *(ComponentFunction *)(state + 0x34 + component * 4) = UpsampleComponent;
                *(int *)(state + 0x64 + component * 4) = component % 4 + 1;
            }
            g_inGroup = 2;
            g_outRow = initial * 2;
            g_methodCalls = g_convertCalls = 0;
            ((SeparateFunction)(g_images[g_side] + g_rvas[g_side][UPS_SEPARATE]))
                (g_info, g_sepPlanes, &g_inGroup, 4, g_sepOutputRows, &g_outRow, available[limit]);
            if (g_convertCalls != 1 || g_methodCalls != (buffered == 2 ? counts[count] : 0))
                Fail("JPEG separate upsampler callback count differs");
            methodCalls[g_side] = g_methodCalls;
            g_counters[g_side][0] = g_inGroup;
            g_counters[g_side][1] = g_outRow;
            memcpy(g_initState[g_side], g_upsample, sizeof(g_upsample));
            memcpy(g_infoState[g_side], g_info, sizeof(g_info));
        }
        if (methodCalls[0] != methodCalls[1] ||
            memcmp(g_counters[0], g_counters[1], sizeof(g_counters[0])) ||
            memcmp(g_methodTrace[0], g_methodTrace[1], sizeof(g_methodTrace[0])) ||
            memcmp(g_convertTrace[0], g_convertTrace[1], sizeof(g_convertTrace[0])) ||
            memcmp(g_initState[0], g_initState[1], sizeof(g_initState[0])) ||
            memcmp(g_infoState[0], g_infoState[1], sizeof(g_infoState[0])))
            Fail("JPEG separate upsampler state differs between original and rebuilt images");
        ++cases;
        ++g_case;
    }
    return cases;
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr, "JPEG upsample fault %08lx at %08lx, side %d, case %d\n",
            info->ExceptionRecord->ExceptionCode,
            (DWORD)info->ExceptionRecord->ExceptionAddress, g_side, g_case);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    static const DWORD originals[] = { 0x299a0, 0x29f10, 0x2a130, 0x2a150, 0x2a250,
        0x2a240, 0x2a490, 0x2a390, 0x2a5a0, 0x2a400, 0x2a260 };
    int index, merged, initialized, separate;

    if (argc != 14) Fail("Usage: JPEGUPSAMPLEPROBE original.exe rebuilt.exe eleven-function-rvas");
    g_images[0] = MapRetail(argv[1]);
    g_images[1] = MapTestImage(argv[2], 0);
    for (index = 0; index < 11; ++index) {
        g_rvas[0][index] = originals[index];
        g_rvas[1][index] = strtoul(argv[index + 3], 0, 16);
    }
    SetUnhandledExceptionFilter(Crash);
    merged = CheckMerged();
    initialized = CheckInitialization();
    if (g_methodsSeen != 0x7fc) Fail("JPEG initializer did not exercise every method");
    separate = CheckSeparate();
    printf("JPEG merged 2x2 upsampling: %d paired cases passed, including clipping and row guards\n", merged);
    printf("JPEG upsampler initialization: %d paired cases passed, including methods, errors and callback changes\n", initialized);
    printf("JPEG separate upsampling: %d paired cases passed, including output limits and callback changes\n", separate);
    VirtualFree(g_images[1], 0, MEM_RELEASE);
    VirtualFree(g_images[0], 0, MEM_RELEASE);
    return 0;
}
