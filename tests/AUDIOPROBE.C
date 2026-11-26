#include "RETAIL.H"
#include "../src/SOUND.H"
#include "../src/MIDIPLAY.H"

extern int g_bRaceSfxReady;
void PauseAudioStreams(void);
void ResumeAudioStreams(void);

void __fastcall ShutdownAudioOutput(int);
extern DWORD g_dwAweDeviceOpen, g_dwAweDevice;
extern MidiState **g_pMidiSong;
IUnknown *g_pDirectSound, *g_pRacePrimaryBuffer;
void *g_pRacePrimaryFormat;
DWORD g_aMixerRows[7][6];
DWORD g_adwRaceMixLevels[10];
int g_anCameraFrame[10];
BYTE g_abLocalPlayer[32];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
HWND g_dwMainWindow;
void *g_pPlayerRacer, *g_pCopRacer, *g_pSegmentTable[128];
signed char g_abSurfaceZoneDrag[4];
void __fastcall StopAudioStream(SoundEffect *pTrack) { Fail("Unexpected engine mixer call"); }
int __fastcall CheckAudioStreamStatus(SoundEffect *pTrack) { Fail("Unexpected engine mixer call"); return 0; }
void __fastcall ControlAudioStream(SoundEffect *pTrack, int nFrequency, int nVolume, int nPan) { Fail("Unexpected engine mixer call"); }
void __fastcall PlayAudioStream(SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags) { Fail("Unexpected engine mixer call"); }
int __fastcall ComputeVectorAngle(int nX, int nY) { Fail("Unexpected engine mixer call"); return 0; }
int GetRandomInt(void) { Fail("Unexpected engine mixer call"); return 0; }
int __fastcall InitializeAudioPlayback(HWND hWindow) { Fail("Unexpected race audio startup"); return 0; }
int __fastcall HandleMusicPlayback(HWND hWindow, int nCourse) { Fail("Unexpected race audio startup"); return 0; }
SoundEffect *__fastcall LoadSoundEffect(char *pszFilename) { Fail("Unexpected effect load"); return 0; }
char *__fastcall BuildAssetPath(const char *pszDir, const char *pszName, const char *pszExt) { Fail("Unexpected effect load"); return 0; }

enum { BUFFER_STOP = 1, BUFFER_RELEASE, GLOBAL_HANDLE, GLOBAL_UNLOCK, GLOBAL_FREE,
       LOCAL_FREE, MIDI_RESET, MIDI_UNPREPARE, MIDI_CLOSE, AWE_CALL, OWNER_FREE,
       MIDI_OPEN, MIDI_PROPERTY, MIDI_PREPARE, MIDI_OUT, MIDI_RESTART, MIDI_PAUSE, BUFFER_PLAY };
typedef struct Event { DWORD kind, a, b, c, d; } Event;
typedef struct Snapshot {
    DWORD result;
    MidiState midi;
    SoundStreamTable streams;
    SoundEffect tracks[69];
    IUnknown *output;
    void *samples;
    MidiState **owner;
    DWORD ownerPlaying;
    BYTE headers[1024];
} Snapshot;

static BYTE *g_image;
static int g_side, g_recording, g_count[2], g_resetFailure, g_callbackFlags;
static Event g_events[2][800];
static IUnknown g_buffers[70];
static void (WINAPI *g_vtable[19])(void);
static SoundEffect g_tracks[69];
static MidiState g_midi;
static MidiState *g_owner[2];
static BYTE g_headers[1024];
static BYTE g_samples[16];
static int g_signature, g_open, g_headerCount, g_hasHeaders, g_tablePattern;
static DWORD g_flags;
static int g_device, g_mute, g_releaseStreams, g_output, g_sampleBlock, g_loaded, g_hasOwner, g_awe;
static int g_live, g_failKind, g_prepareCalls, g_outputCalls, g_failAt, g_errorHandle;
static int g_soundEnabled, g_callbackMessage;
static DWORD g_startFlags;

static void Trace(DWORD kind, DWORD a, DWORD b, DWORD c, DWORD d)
{
    Event *e;
    if (!g_recording) return;
    if (g_count[g_side] == 800) Fail("Audio trace overflow");
    e = &g_events[g_side][g_count[g_side]++];
    e->kind = kind; e->a = a; e->b = b; e->c = c; e->d = d;
}

// Keep released fixtures readable so the paired post-call snapshots can inspect them.
void __cdecl free(void *p) { Trace(OWNER_FREE, (DWORD)p, 0, 0, 0); }

static ULONG WINAPI BufferRelease(IUnknown *p)
{
    Trace(BUFFER_RELEASE, (DWORD)p, 0, 0, 0);
    return 0x43;
}
static HRESULT WINAPI BufferStop(IUnknown *p)
{
    Trace(BUFFER_STOP, (DWORD)p, 0, 0, 0);
    return 0x123;
}
static HGLOBAL WINAPI Handle(LPCVOID p)
{
    Trace(GLOBAL_HANDLE, (DWORD)p, 0, 0, 0);
    return (HGLOBAL)p;
}
static BOOL WINAPI Unlock(HGLOBAL h)
{
    Trace(GLOBAL_UNLOCK, (DWORD)h, 0, 0, 0);
    return 0;
}
static HGLOBAL WINAPI GlobalRelease(HGLOBAL h)
{
    Trace(GLOBAL_FREE, (DWORD)h, 0, 0, 0);
    return 0;
}
static HLOCAL WINAPI LocalRelease(HLOCAL h)
{
    Trace(LOCAL_FREE, (DWORD)h, ((MidiState *)h)->dwSignature, 0, 0);
    return 0;
}
static MMRESULT WINAPI MidiReset(HMIDIOUT h)
{
    Trace(MIDI_RESET, (DWORD)h, g_midi.dwFlags, 0, 0);
    if (g_callbackFlags) g_midi.dwFlags |= 0x80;
    return g_resetFailure ? 9 : 0;
}
static MMRESULT WINAPI MidiUnprepare(HMIDIOUT h, MIDIHDR *p, UINT n)
{
    if (n != 0x40 || (BYTE *)p < g_headers || (BYTE *)p + n > g_headers + sizeof(g_headers)) {
        Fail("Incorrect MIDI header walk");
    }
    Trace(MIDI_UNPREPARE, (DWORD)h, (DWORD)p, n, p->dwBufferLength);
    return 5;
}
static MMRESULT WINAPI MidiClose(HMIDISTRM h)
{
    Trace(MIDI_CLOSE, (DWORD)h, g_midi.dwFlags, 0, 0);
    return 7;
}
DWORD WINAPI AweManager(DWORD a, DWORD b, DWORD c, DWORD d)
{
    Trace(AWE_CALL, a, b, c, d);
    return 0x13;
}

static HRESULT WINAPI BufferPlay(IUnknown *p, DWORD reserved1, DWORD reserved2, DWORD flags)
{
    Trace(BUFFER_PLAY, (DWORD)p, reserved1, reserved2, flags);
    return 0x456;
}

static MMRESULT WINAPI MidiOpen(HMIDISTRM *stream, UINT *device, DWORD count,
                                DWORD callback, DWORD instance, DWORD flags)
{
    DWORD normalized = 0;
    if (callback == (DWORD)MidiStreamProc || callback == (DWORD)(g_image + 0x34060)) normalized = 0x434060;
    else Fail("Incorrect MIDI completion callback");
    if (*device != MIDI_MAPPER || count != 1 || instance || flags != CALLBACK_FUNCTION)
        Fail("Incorrect MIDI stream-open arguments");
    Trace(MIDI_OPEN, normalized, *device, count, flags);
    if (g_failKind != MIDI_OPEN || g_errorHandle) *stream = (HMIDISTRM)0x7654;
    return g_failKind == MIDI_OPEN ? 9 : 0;
}

static MMRESULT WINAPI MidiProperty(HMIDISTRM stream, BYTE *property, DWORD flags)
{
    MIDIPROPTIMEDIV *division = (MIDIPROPTIMEDIV *)property;
    Trace(MIDI_PROPERTY, (DWORD)stream, flags, division->cbStruct, division->dwTimeDiv);
    return g_failKind == MIDI_PROPERTY ? 9 : 0;
}

static MMRESULT WINAPI MidiPrepare(HMIDIOUT stream, MIDIHDR *header, UINT size)
{
    Trace(MIDI_PREPARE, (DWORD)stream, (DWORD)header, size, header->dwBufferLength);
    if (size != sizeof(MIDIHDR)) Fail("Incorrect prepared MIDI header size");
    return g_failKind == MIDI_PREPARE && ++g_prepareCalls == g_failAt ? 9 : 0;
}

static MMRESULT WINAPI MidiOut(HMIDISTRM stream, MIDIHDR *header, UINT size)
{
    Trace(MIDI_OUT, (DWORD)stream, (DWORD)header, size, g_midi.dwFlags);
    if (size != sizeof(MIDIHDR)) Fail("Incorrect output MIDI header size");
    return g_failKind == MIDI_OUT && ++g_outputCalls == g_failAt ? 9 : 0;
}

static MMRESULT WINAPI MidiRestart(HMIDISTRM stream)
{
    Trace(MIDI_RESTART, (DWORD)stream, g_midi.dwFlags, 0, 0);
    return g_failKind == MIDI_RESTART ? 9 : 0;
}

static MMRESULT WINAPI MidiPause(HMIDISTRM stream)
{
    Trace(MIDI_PAUSE, (DWORD)stream, g_midi.dwFlags, 0, 0);
    return g_failKind == MIDI_PAUSE ? 9 : 0;
}

static void Initialize(void)
{
    int i;
    BYTE *p;
    SoundStreamTable *table;
    memset(&g_midi, 0x5a, sizeof(g_midi));
    g_midi.dwSignature = g_signature ? MIDI_STATE_SIGNATURE : MIDI_FREED_SIGNATURE;
    g_midi.hStream = g_open ? (HMIDISTRM)0x7654 : 0;
    g_midi.dwFlags = g_flags;
    g_midi.nHeaders = g_headerCount;
    g_midi.pHeaders = g_hasHeaders ? (MIDIHDR *)g_headers : 0;
    memset(g_headers, 0, sizeof(g_headers));
    g_prepareCalls = g_outputCalls = 0;
    p = g_headers;
    for (i = 0; i < g_headerCount; ++i) {
        ((MIDIHDR *)p)->dwBufferLength = 12 + i * 4;
        ((MIDIHDR *)p)->dwUser = (DWORD)&g_midi;
        p += 0x40 + 12 + i * 4;
    }
    ((MIDIHDR *)g_headers)->dwUser = (DWORD)&g_midi;
    g_owner[0] = &g_midi;
    g_owner[1] = (MidiState *)0x12345678;
    table = g_side ? &g_SoundEffectTable : (SoundStreamTable *)(g_image + 0xc4060);
    memset(table, 0, sizeof(*table));
    table->bMidiLoaded = (BYTE)g_loaded;
    memset(g_tracks, 0x5a, sizeof(g_tracks));
    for (i = 0; i < 69; ++i) {
        g_tracks[i].pSoundBuffer = (i % 3) ? &g_buffers[i] : 0;
        if (g_tablePattern == 2 || (g_tablePattern == 1 && (i == 0 || i == 34 || i == 68))) {
            table->apTracks[i] = &g_tracks[i];
        }
        if (g_live) {
            table->apTracks[i] = &g_tracks[i];
            g_tracks[i].pSoundBuffer = &g_buffers[i];
            g_tracks[i].dwLooping = (i + g_tablePattern) % 4;
            g_tracks[i].dwPaused = (i + g_tablePattern) % 3;
            g_tracks[i].dwPlayFlags = i * 17;
        }
    }
    if (g_side) {
        g_bRaceSfxReady = g_soundEnabled;
        g_pDirectSound = g_device ? &g_buffers[0] : 0;
        g_pRacePrimaryBuffer = g_output ? &g_buffers[69] : 0;
        g_pRacePrimaryFormat = g_sampleBlock ? g_samples : 0;
        g_aMixerRows[0][5] = g_mute;
        g_dwAweDeviceOpen = g_awe;
        g_dwAweDevice = 0x1357;
        g_pMidiSong = g_hasOwner ? g_owner : 0;
    } else {
        *(int *)(g_image + 0x97690) = g_soundEnabled;
        *(IUnknown **)(g_image + 0x677d4) = g_device ? &g_buffers[0] : 0;
        *(IUnknown **)(g_image + 0xc80a4) = g_output ? &g_buffers[69] : 0;
        *(void **)(g_image + 0xc8088) = g_sampleBlock ? g_samples : 0;
        *(DWORD *)(g_image + 0x6304c) = g_mute;
        *(DWORD *)(g_image + 0x6d900) = g_awe;
        *(DWORD *)(g_image + 0x97654) = 0x1357;
        *(MidiState ***)(g_image + 0x6d904) = g_hasOwner ? g_owner : 0;
    }
}

static void Run(int kind, Snapshot *out)
{
    DWORD result = 0;
    Initialize();
    g_count[g_side] = 0;
    g_recording = 1;
    switch (kind) {
    case 0:
        result = g_side ? StopMidiStream(&g_midi) :
            ((DWORD (__fastcall *)(MidiState *))(g_image + 0x33f70))(&g_midi);
        break;
    case 1:
        result = g_side ? FreeMidiState(&g_midi) :
            ((DWORD (__fastcall *)(MidiState *))(g_image + 0x33dd0))(&g_midi);
        break;
    case 2:
        if (g_side) ShutdownMidiMusic();
        else ((void (*)(void))(g_image + 0x33cf0))();
        break;
    case 3:
        if (g_side) ShutdownAudioOutput(g_releaseStreams);
        else ((void (__fastcall *)(int))(g_image + 0x361f0))(g_releaseStreams);
        break;
    case 4:
        result = g_side ? ReleaseSoundBuffer(&g_tracks[g_output]) :
            ((DWORD (__fastcall *)(SoundEffect *))(g_image + 0x14140))(&g_tracks[g_output]);
        break;
    case 5:
        if (g_side) ReleaseSoundEffectStreams();
        else ((void (*)(void))(g_image + 0x140b0))();
        break;
    case 6:
        result = g_side ? StartMidiStream(&g_midi, g_startFlags) :
            ((int (__fastcall *)(MidiState *, DWORD))(g_image + 0x33e30))(&g_midi, g_startFlags);
        break;
    case 7:
        result = g_side ? HandleStreamPause(&g_midi) :
            ((DWORD (__fastcall *)(MidiState *))(g_image + 0x34010))(&g_midi);
        break;
    case 8:
        if (g_side) MidiStreamProc(0, g_callbackMessage, 0, (DWORD)g_headers, 0);
        else ((void (CALLBACK *)(HMIDIOUT, UINT, DWORD, DWORD, DWORD))(g_image + 0x34060))
            (0, g_callbackMessage, 0, (DWORD)g_headers, 0);
        break;
    case 9:
        if (g_side) PauseMidiStream();
        else ((void (*)(void))(g_image + 0x33d70))();
        break;
    case 10:
        if (g_side) ResumeMidiStream();
        else ((void (*)(void))(g_image + 0x33da0))();
        break;
    case 11:
        if (g_side) PauseAudioStreams();
        else ((void (*)(void))(g_image + 0x36260))();
        break;
    case 12:
        if (g_side) ResumeAudioStreams();
        else ((void (*)(void))(g_image + 0x362a0))();
        break;
    case 13:
        if (g_side) { PauseAudioStreams(); ResumeAudioStreams(); }
        else {
            ((void (*)(void))(g_image + 0x36260))();
            ((void (*)(void))(g_image + 0x362a0))();
        }
        break;
    }
    g_recording = 0;
    memset(out, 0, sizeof(*out));
    out->result = result;
    out->midi = g_midi;
    out->streams = g_side ? g_SoundEffectTable : *(SoundStreamTable *)(g_image + 0xc4060);
    memcpy(out->tracks, g_tracks, sizeof(g_tracks));
    out->output = g_side ? g_pRacePrimaryBuffer : *(IUnknown **)(g_image + 0xc80a4);
    out->samples = g_side ? g_pRacePrimaryFormat : *(void **)(g_image + 0xc8088);
    out->owner = g_side ? g_pMidiSong : *(MidiState ***)(g_image + 0x6d904);
    out->ownerPlaying = (DWORD)g_owner[1];
    memcpy(out->headers, g_headers, sizeof(g_headers));
}

static void Check(int kind)
{
    Snapshot states[2];
    g_side = 0; Run(kind, &states[0]);
    g_side = 1; Run(kind, &states[1]);
    if (memcmp(states, states + 1, sizeof(Snapshot)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) {
        fprintf(stderr, "Audio mismatch kind=%d signature=%d open=%d headers=%d reset=%d flags=%lu\n",
                kind, g_signature, g_open, g_headerCount, g_resetFailure, g_flags);
        Fail("Retail and C audio cleanup differ");
    }
}

int main(int argc, char **argv)
{
    int i, j, kind, nCases = 0;
    static const int failures[] = {0, MIDI_OPEN, MIDI_PROPERTY, MIDI_PREPARE, MIDI_OUT, MIDI_RESTART, MIDI_PAUSE};
    if (argc != 2) Fail("Usage: AUDIOPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    g_vtable[2] = (void (WINAPI *)(void))BufferRelease;
    g_vtable[12] = (void (WINAPI *)(void))BufferPlay;
    g_vtable[18] = (void (WINAPI *)(void))BufferStop;
    for (i = 0; i < 70; ++i) g_buffers[i].lpVtbl = (IUnknownVtbl *)g_vtable;
    HookImport("GlobalHandle", Handle); *(void **)(g_image + 0xca674) = Handle;
    HookImport("GlobalUnlock", Unlock); *(void **)(g_image + 0xca678) = Unlock;
    HookImport("GlobalFree", GlobalRelease); *(void **)(g_image + 0xca67c) = GlobalRelease;
    HookImport("LocalFree", LocalRelease); *(void **)(g_image + 0xca694) = LocalRelease;
    HookImport("midiOutReset", MidiReset); *(void **)(g_image + 0xca980) = MidiReset;
    HookImport("midiOutUnprepareHeader", MidiUnprepare); *(void **)(g_image + 0xca984) = MidiUnprepare;
    HookImport("midiStreamClose", MidiClose); *(void **)(g_image + 0xca988) = MidiClose;
    HookImport("midiStreamOpen", MidiOpen); *(void **)(g_image + 0xca978) = MidiOpen;
    HookImport("midiStreamProperty", MidiProperty); *(void **)(g_image + 0xca974) = MidiProperty;
    HookImport("midiOutPrepareHeader", MidiPrepare); *(void **)(g_image + 0xca970) = MidiPrepare;
    HookImport("midiStreamOut", MidiOut); *(void **)(g_image + 0xca96c) = MidiOut;
    HookImport("midiStreamRestart", MidiRestart); *(void **)(g_image + 0xca960) = MidiRestart;
    HookImport("midiStreamPause", MidiPause); *(void **)(g_image + 0xca97c) = MidiPause;
    *(void **)(g_image + 0xca5b4) = AweManager;
    g_image[0x55d90] = 0xe9;
    *(DWORD *)(g_image + 0x55d91) = (DWORD)free - (DWORD)(g_image + 0x55d95);
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd0000);
    g_hasHeaders = g_device = g_output = g_loaded = g_hasOwner = 1;
    for (kind = 0; kind < 3; ++kind)
        for (g_signature = 0; g_signature < 2; ++g_signature)
        for (g_open = 0; g_open < 2; ++g_open)
        for (g_headerCount = 0; g_headerCount < 4; ++g_headerCount)
        for (g_resetFailure = 0; g_resetFailure < 2; ++g_resetFailure)
        for (g_callbackFlags = 0; g_callbackFlags < 2; ++g_callbackFlags)
        for (i = 0; i < 4; ++i) {
            g_flags = i == 3 ? 0xffffffff : i * 5;
            Check(kind); ++nCases;
        }
    g_signature = g_hasHeaders = 1; g_open = 0; g_headerCount = 0;
    for (g_loaded = 0; g_loaded < 2; ++g_loaded)
        for (g_hasOwner = 0; g_hasOwner < 2; ++g_hasOwner)
        for (g_awe = 0; g_awe < 2; ++g_awe)
        for (g_hasHeaders = 0; g_hasHeaders < 2; ++g_hasHeaders) {
            Check(2); ++nCases;
        }
    g_loaded = g_hasOwner = g_awe = 1;
    for (g_device = 0; g_device < 2; ++g_device)
        for (i = 0; i < 3; ++i)
        for (g_releaseStreams = 0; g_releaseStreams < 2; ++g_releaseStreams)
        for (g_output = 0; g_output < 2; ++g_output)
        for (g_sampleBlock = 0; g_sampleBlock < 2; ++g_sampleBlock)
        for (g_tablePattern = 0; g_tablePattern < 3; ++g_tablePattern) {
            g_mute = i == 2 ? 0x100 : i;
            if (g_device && !(BYTE)g_mute && g_releaseStreams && !g_output) continue;
            Check(3); ++nCases;
        }
    for (g_output = 0; g_output < 2; ++g_output) { Check(4); ++nCases; }
    g_output = 1;
    for (g_tablePattern = 0; g_tablePattern < 3; ++g_tablePattern) { Check(5); ++nCases; }
    g_live = g_hasHeaders = 1;
    g_callbackFlags = 0;
    for (kind = 6; kind <= 10; ++kind)
        for (g_signature = 0; g_signature < 2; ++g_signature)
        for (g_open = 0; g_open < 2; ++g_open)
        for (g_headerCount = 0; g_headerCount < 4; ++g_headerCount)
        for (g_hasOwner = 0; g_hasOwner < 2; ++g_hasOwner)
        for (j = 0; j < sizeof(failures) / sizeof(failures[0]); ++j)
        for (i = 0; i < 16; ++i) {
            g_flags = i | 0x80;
            g_startFlags = (i & 1) ? 0xffffffff : 0;
            g_failKind = failures[j];
            g_failAt = i % 4 + 1;
            g_resetFailure = !!(i & 2);
            g_errorHandle = !!(i & 4);
            g_callbackMessage = i & 8 ? MOM_DONE : MOM_OPEN;
            Check(kind); ++nCases;
        }
    for (kind = 11; kind <= 13; ++kind)
        for (g_soundEnabled = 0; g_soundEnabled < 3; ++g_soundEnabled)
        for (g_tablePattern = 0; g_tablePattern < 12; ++g_tablePattern) {
            Check(kind); ++nCases;
        }
    printf("%d paired retail/C audio lifecycle cases passed\n", nCases);
    return 0;
}
