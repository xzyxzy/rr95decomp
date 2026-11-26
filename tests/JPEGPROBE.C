#include "RETAIL.H"

void __fastcall LoadImageFile(const char *, const char *, void *);

static BYTE *g_retail;
static BYTE g_frames[2][0x96000 + 32];
static const char *g_path;
static int g_side;

static void Redirect(DWORD rva, void *function)
{
    BYTE *entry = g_retail + rva;
    entry[0] = 0xe9;
    *(DWORD *)(entry + 1) = (BYTE *)function - entry - 5;
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr, "JPEG fault %08lx at %08lx, side %d, image %s\n",
            info->ExceptionRecord->ExceptionCode,
            (DWORD)info->ExceptionRecord->ExceptionAddress - (DWORD)g_retail + 0x400000,
            g_side, g_path ? g_path : "(null)");
    return EXCEPTION_EXECUTE_HANDLER;
}

static void CompareImage(const char *path, int seed)
{
    unsigned int i;
    BYTE fill = (BYTE)(seed * 37 + 11);

    g_path = path;
    memset(g_frames, fill, sizeof(g_frames));
    for (g_side = 0; g_side < 2; ++g_side) {
        if (g_side) LoadImageFile(path, "unused-name", g_frames[g_side] + 16);
        else ((void (__fastcall *)(const char *, const char *, void *))(g_retail + 0x1e430))
                 (path, "unused-name", g_frames[g_side] + 16);
        for (i = 0; i < 16; ++i)
            if (g_frames[g_side][i] != fill || g_frames[g_side][0x96010 + i] != fill)
                Fail("JPEG loader crossed a frame boundary");
    }
    if (memcmp(g_frames[0], g_frames[1], sizeof(g_frames[0]))) {
        for (i = 0; i < sizeof(g_frames[0]); ++i) if (g_frames[0][i] != g_frames[1][i]) {
            fprintf(stderr, "JPEG mismatch %s at byte %u: retail=%02x C=%02x\n",
                    path ? path : "(null)", i, g_frames[0][i], g_frames[1][i]);
            break;
        }
        Fail("JPEG output differs from retail");
    }
}

int main(int argc, char **argv)
{
    FILE *manifest;
    char path[2048];
    size_t length;
    int cases = 0;

    if (argc != 3) Fail("Usage: JPEGPROBE retail.exe images.txt");
    g_retail = MapRetail(argv[1]);
    SetUnhandledExceptionFilter(Crash);
    Redirect(0x55db0, malloc);
    Redirect(0x55d90, free);
    Redirect(0x576d0, fopen);
    Redirect(0x575f0, fclose);
    Redirect(0x57760, fread);
    Redirect(0x57a80, getenv);
    Redirect(0x57a30, sscanf);
    FlushInstructionCache(GetCurrentProcess(), g_retail, 0xd8000);
    CompareImage(0, cases++);
    CompareImage("missing-jpeg-fixture.rri", cases++);
    manifest = fopen(argv[2], "rt");
    if (!manifest) Fail("Cannot open JPEG manifest");
    while (fgets(path, sizeof(path), manifest)) {
        length = strlen(path);
        while (length && (path[length - 1] == '\n' || path[length - 1] == '\r')) path[--length] = 0;
        if (!length) continue;
        CompareImage(path, cases++);
    }
    fclose(manifest);
    printf("JPEG loader: %d paired retail/C cases passed, including full frame and boundary bytes\n", cases);
    VirtualFree(g_retail, 0, MEM_RELEASE);
    return 0;
}
