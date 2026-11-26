#include "RETAIL.H"
#include "../src/SCREENFLOW.H"
#include "../src/UIRENDER.H"
#include "../src/KEYCOMMAND.H"

IDirectDrawSurface *g_pMenuFrontSurface, *g_pMeterSurface, *g_pSceneSurface2, *g_pSceneSurface3, *g_pHudSurface;
HFONT g_pFontItemBold;
int g_nSplashScrollStep, g_nSelectedMusicGroup, g_dwCurrentSongIndex, g_anRacerNameLocaleIds[16];
UINT g_auMusicMessageIds[10];
BYTE g_bDemoMode;
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
extern BYTE g_bVeldaarGangRiderNamesPending, g_bCoursePackNamesPending, g_bHonestPhilGangRiderNamesPending;
extern int g_anNitroParams[6], g_nNitroCharge;
extern char g_szRelockKeySequence[12];
extern DWORD g_adwCheatNitroParams[6];
extern DRAWTEXTPARAMS g_SplashTextParams;
void ApplyCheatNitroParams(void);
void GivePlayerChain(void);
void GivePlayerClub(void);
void UnlockKeyCommands(void);
void LockKeyCommands(void);
void DespawnCopRacer(void);
void InstallPackRiderNames(void);
void AnimateSplashScreen(void);
void __fastcall DrawSplashText(int, int, int, int);
int __stdcall HandleMusicChangeMessage(int, WPARAM, LPARAM);

int g_dwCurrentScreen, g_nDialogControlBase, g_nDialogLastControl, g_dwDialogControlCount;
DWORD g_dwMainThreadId, g_dwGameMode;
BYTE g_nDialogCursorDepth, g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_abLocalPlayer[32], g_bDirtyScreenFlags, g_bHudPanelRestoreDue, g_bTrackPanelRepaintPending;
BYTE g_abBikeTypeTable[80], g_abBikeSpecDataTable[5160], g_bPoolArenaEnabled;
BYTE *g_pPlayerRacer;
DWORD g_abNetworkChatControls[28];
HINSTANCE g_hInstance;
HWND g_dwMainWindow, g_dwHudWindow, g_dwTrackNameWindow, g_ahDlgWindows[DIALOG_WINDOW_COUNT];
MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT], *g_pFocusedDialogItem;
MenuControl g_inputControls[22], g_restroomControls[13], g_jukeboxControls[9];
MenuControl g_resultsControls[16], g_manoControls[6];
// Screen-flow cases seed these records independently of the image-table probe.
MenuControl g_characterPickerControls[9], g_streetControls[3], g_klubControls[7], g_olleysControls[7];
MenuControl g_ratShowroomControls[6], g_sportShowroomControls[6], g_superShowroomControls[6], g_bikeShowcaseControls[7], g_schmoozeControls[2];
MenuControl g_quickChatControls[18], g_graphicsControls[8];
IDirectDrawSurface *g_pBackBuffer, *g_pOverlaySurface, *g_pPrimarySurface;
char **g_pLocaleStrings;
char g_szDynamicText[260], g_szLocaleDecimalSep[8];
extern MenuControl g_mainMenuControls[4], g_streetControls[3], g_klubControls[7], g_olleysControls[7];
extern MenuControl g_ratShowroomControls[6], g_sportShowroomControls[6], g_superShowroomControls[6], g_bikeShowcaseControls[7];
extern MenuControl g_SplashControl, g_WreckResultControl, g_BustResultControl, g_LoseResultControl, g_ResultMessageControl;
extern MenuControl g_quickChatControls[18], g_graphicsControls[8];
extern MenuControl g_TrackPickerKlubControl, g_TrackPickerRestroomControl, g_TrackPickerDisconnectControl;
extern const double g_dKgPerPound, g_dCmPerInch;
extern WORD g_awStartingCash[9];
extern BYTE g_abRiderStatsTable[1024], g_bChatUsedMask, g_bLoadingFinishedFlags;
extern char g_szChatArtName[260], g_aszRiderBios[8][256];
extern char g_szPlayerCharacterAkaName[80], g_szPlayerNumberName[0x70], g_szScreenArtName[260];
extern signed char g_bScreenArtVariant;
extern int g_dwPendingNextScreen, g_nNetworkChatControlCount;
extern RECT g_SplashClipRect;
HRGN g_hSplashScrollTextClipRegion;
// The Schmooze tables live beside the standings rows in MENUSCREENS.C.
DWORD g_aSchmoozeDrawFlags[24] = {
    18514, 18514, 18514,
    18512, 18514, 18514,
    18514, 18514, 18512,
    18514, 18514, 18514,
    18514, 18512, 18514,
    18512, 18512, 18514,
    18512, 18512, 18514,
    18514, 18512, 18514,
};
WORD g_aSchmoozeLines[560] = {
    506, 508, 510, 507, 509, 511, 512, 513, 514, 515, 516, 517, 5, 4,
    518, 520, 522, 519, 521, 523, 524, 525, 526, 527, 528, 529, 4, 1,
    530, 532, 534, 531, 533, 535, 536, 537, 538, 539, 540, 541, 7, 2,
    542, 544, 546, 543, 545, 547, 548, 549, 550, 551, 552, 553, 2, 3,
    554, 556, 558, 555, 557, 559, 560, 561, 562, 563, 564, 565, 1, 6,
    566, 568, 570, 567, 569, 571, 572, 573, 574, 577, 576, 575, 8, 7,
    578, 580, 582, 579, 581, 583, 584, 585, 586, 587, 588, 589, 6, 8,
    590, 592, 594, 591, 593, 595, 596, 597, 598, 599, 600, 601, 3, 5,
    602, 604, 606, 603, 605, 607, 608, 609, 610, 611, 612, 613, 5, 4,
    614, 616, 618, 615, 617, 619, 620, 621, 622, 623, 624, 625, 4, 1,
    626, 628, 630, 627, 629, 631, 632, 633, 634, 635, 636, 637, 7, 2,
    642, 640, 638, 643, 641, 639, 644, 645, 646, 647, 648, 649, 2, 3,
    650, 652, 654, 651, 653, 655, 656, 657, 658, 659, 660, 661, 1, 6,
    662, 664, 666, 663, 665, 667, 668, 669, 670, 671, 672, 673, 8, 7,
    674, 676, 678, 675, 677, 679, 680, 681, 682, 683, 684, 685, 6, 8,
    686, 688, 690, 687, 689, 691, 692, 693, 694, 695, 696, 697, 3, 5,
    698, 700, 702, 699, 701, 703, 704, 705, 706, 707, 708, 709, 5, 4,
    710, 712, 714, 711, 713, 715, 716, 717, 718, 719, 720, 721, 4, 1,
    722, 724, 726, 723, 725, 727, 728, 729, 730, 731, 732, 733, 7, 2,
    734, 736, 738, 735, 737, 739, 740, 741, 742, 743, 744, 745, 2, 3,
    746, 748, 750, 747, 749, 751, 752, 753, 754, 755, 756, 757, 1, 6,
    758, 760, 762, 759, 761, 763, 764, 765, 766, 767, 768, 769, 8, 7,
    770, 772, 774, 771, 773, 775, 776, 777, 778, 779, 780, 781, 6, 8,
    782, 784, 786, 783, 785, 787, 788, 789, 790, 791, 792, 793, 3, 5,
    794, 796, 798, 795, 797, 799, 800, 801, 802, 803, 804, 805, 5, 4,
    806, 808, 810, 807, 809, 811, 812, 813, 814, 815, 816, 817, 4, 1,
    818, 820, 822, 819, 821, 823, 824, 825, 826, 827, 828, 829, 7, 2,
    830, 832, 834, 831, 833, 835, 836, 837, 838, 839, 840, 841, 2, 3,
    842, 844, 846, 843, 845, 847, 848, 849, 850, 851, 852, 853, 1, 6,
    854, 856, 858, 855, 857, 859, 860, 861, 862, 863, 864, 865, 8, 7,
    866, 868, 870, 867, 869, 871, 872, 873, 874, 875, 876, 877, 6, 8,
    878, 880, 882, 879, 881, 883, 884, 885, 886, 887, 888, 889, 3, 5,
    890, 892, 894, 891, 893, 895, 896, 897, 898, 899, 900, 901, 5, 4,
    902, 904, 906, 903, 905, 907, 908, 909, 910, 911, 912, 913, 4, 1,
    914, 916, 918, 915, 917, 919, 920, 921, 922, 923, 924, 925, 7, 2,
    926, 928, 930, 927, 929, 931, 932, 933, 934, 935, 936, 937, 2, 3,
    938, 940, 942, 939, 941, 943, 944, 945, 946, 947, 948, 949, 1, 6,
    950, 952, 954, 951, 953, 955, 956, 957, 958, 959, 960, 961, 8, 7,
    962, 964, 966, 963, 965, 967, 968, 969, 970, 971, 972, 973, 6, 8,
    974, 976, 978, 975, 977, 979, 980, 981, 982, 983, 984, 985, 3, 5,
};
BYTE g_abSchmoozeAttitudeIndex[4] = {
    0x01, 0x00, 0x01, 0x02,
};
extern char **g_pSplashScrollStringTable, *g_szSplashScrollStringBuffer;
extern BYTE g_bSplashScrollingInProgress;
extern int g_nSplashScrollY, g_nSplashLineFirst, g_nSplashTextTickCount;
extern DWORD g_dwSplashLineFormat;
extern char g_szWeightFormat[32], g_szHeightFormatString[32], g_szHeightText[32], g_szWeightString[32];
void __cdecl _ftol(void);
void __fastcall SwitchScreen(int);
void HandleRosterFinalize(void);
int g_nNetworkState, g_nNetworkTransport;
BYTE g_bDialogTimerActive;
void __fastcall StagePendingScreen(int, int);
void __fastcall InvalidateWindowArea(HWND, IDirectDrawSurface *, const RECT *);
void __fastcall DrawDialogMessage(int, DWORD);
void __fastcall DrawControlHelpText(MenuControl *);
void __fastcall BuildStatusLineText(DWORD);
void __fastcall ShowSplashScreen(UINT);
char *__fastcall GetScreenArtName(int, int, int);
char __fastcall GetRacerResponse(BYTE);
char *GetFinishBannerName(void);
int __fastcall BikeTypeToLocaleId(BYTE);
char *__fastcall FormatHeight(int);
char *__fastcall FormatWeight(int);

#define R(a) (g_pRetail + (a) - 0x400000)
#define ACTIVE(t, s, a) (*(t *)(g_bRetail ? (void *)R(a) : (void *)&(s)))
typedef struct Binding { DWORD address; void *p; DWORD size; } Binding;
#define B(a,s) {a, &(s), sizeof(s)}
static Binding g_state[] = {
    B(0x463600,g_aOfflineKeyCommands), B(0x463680,g_aKeyCommands),
    B(0x464188,g_anRacerNameLocaleIds), B(0x465a28,g_anNitroParams), B(0x4c5f10,g_nNitroCharge),
    B(0x4c8028,g_bKeyCommandsUnlocked), B(0x4c8029,g_bHudDebugInfoEnabled), B(0x4753c8,g_bDemoMode),
    B(0x47e9dc,g_bVeldaarGangRiderNamesPending), B(0x47e9e0,g_bCoursePackNamesPending), B(0x47e9e4,g_bHonestPhilGangRiderNamesPending),
    B(0x467a6d,g_bCurrentCourseIndex), B(0x46b010,g_SplashTextParams), B(0x468f50,g_nSplashScrollStep),
    B(0x49601c,g_pFontItemBold), B(0x475404,g_pMenuFrontSurface),
    B(0x475370,g_nSelectedMusicGroup), B(0x475374,g_dwCurrentSongIndex), B(0x4c8000,g_auMusicMessageIds),
    B(0x46c44c,g_nNetworkState), B(0x46c4cc,g_nNetworkTransport), B(0x4972d0,g_bDialogTimerActive),
    B(0x46a660,g_dwCurrentScreen), B(0x4753e0,g_nDialogCursorDepth), B(0x4753f0,g_dwMainThreadId),
    B(0x4753b0,g_dwGameMode), B(0x4b8a10,g_abLocalPlayer), B(0x4c5af9,g_bIsNetworkHost), B(0x4c5b00,g_bHasJoinedNetwork),
    B(0x496130,g_bDirtyScreenFlags), B(0x496014,g_bHudPanelRestoreDue), B(0x496200,g_bTrackPanelRepaintPending),
    B(0x4753d8,g_hInstance), B(0x4753dc,g_dwMainWindow), B(0x496090,g_dwHudWindow), B(0x496010,g_dwTrackNameWindow),
    B(0x496028,g_ahDlgWindows), B(0x496020,g_nDialogControlBase), B(0x4961f0,g_nDialogLastControl), B(0x496c18,g_dwDialogControlCount),
    B(0x496c20,g_apDialogControls), B(0x4961f8,g_pFocusedDialogItem), B(0x46a390,g_aMenuScreens),
    B(0x469018,g_mainMenuControls), B(0x4691a0,g_trackPickerControls), B(0x4692f0,g_characterPickerControls),
    B(0x4694e8,g_streetControls), B(0x469590,g_klubControls), B(0x469718,g_olleysControls),
    B(0x4698a0,g_ratShowroomControls), B(0x4699f0,g_sportShowroomControls), B(0x469b40,g_superShowroomControls), B(0x469c90,g_bikeShowcaseControls),
    B(0x469e18,g_schmoozeControls), B(0x469e88,g_SplashControl), B(0x469ec0,g_LoadingControl), B(0x469ef8,g_WreckResultControl),
    B(0x469f30,g_BustResultControl), B(0x469f68,g_WinResultControl), B(0x469fa0,g_LoseResultControl), B(0x469fd8,g_ResultMessageControl),
    B(0x46a010,g_resultsControls), B(0x46c938,g_manoControls), B(0x46ca90,g_quickChatControls),
    B(0x473860,g_restroomControls), B(0x474048,g_jukeboxControls), B(0x465ae0,g_inputControls), B(0x4744a8,g_graphicsControls),
    B(0x46c458,g_abNetworkChatControls), B(0x46c4c8,g_nNetworkChatControlCount),
    B(0x475378,g_pLocaleStrings), B(0x4753f8,g_pBackBuffer), B(0x4753fc,g_pOverlaySurface), B(0x475400,g_pPrimarySurface),
    B(0x496208,g_aszRiderBios), B(0x496a0c,g_bLoadingFinishedFlags), B(0x496a18,g_szDynamicText),
    B(0x485900,g_szPlayerCharacterAkaName), B(0x485950,g_szPlayerNumberName), B(0x485ce4,g_bChatUsedMask),
    B(0x485ce8,g_bScreenArtVariant), B(0x485cf0,g_szChatArtName), B(0x495df8,g_szScreenArtName),
    B(0x49705c,g_dwPendingNextScreen), B(0x467838,g_bPoolArenaEnabled),
    B(0x496c1c,g_hSplashScrollTextClipRegion), B(0x496c88,g_pSplashScrollStringTable), B(0x496c8c,g_szSplashScrollStringBuffer),
    B(0x4c5bb0,g_bSplashScrollingInProgress), B(0x4c5bb4,g_nSplashScrollY), B(0x4c5bb8,g_nSplashLineFirst),
    B(0x4c5bbc,g_nSplashTextTickCount), B(0x4c5bc0,g_dwSplashLineFormat),
    B(0x497240,g_szLocaleDecimalSep), B(0x497250,g_szWeightFormat), B(0x497270,g_szHeightFormatString),
    B(0x497290,g_szHeightText), B(0x4972b0,g_szWeightString)
};
static Binding g_image[] = {
    {0x463460, 0, 0xc0}, B(0x4636e0,g_szRelockKeySequence), B(0x4635a0,g_adwCheatNitroParams),
    {0x004626a8, (void *)&g_dKgPerPound, sizeof(g_dKgPerPound)},
    {0x004626b0, (void *)&g_dCmPerInch, sizeof(g_dCmPerInch)},
    B(0x463c78,g_abRiderStatsTable), B(0x469000,g_awStartingCash),
    B(0x4690f8,g_TrackPickerKlubControl), B(0x469130,g_TrackPickerRestroomControl), B(0x469168,g_TrackPickerDisconnectControl),
    B(0x46a680,g_aSchmoozeDrawFlags), B(0x46a6e0,g_aSchmoozeLines),
    B(0x46ab44,g_abSchmoozeAttitudeIndex), {0x0046b0c0, 0, 4}, B(0x46b000,g_SplashClipRect)
};
#undef B
static Binding g_code[] = {
    {0x402cf0, ApplyCheatNitroParams, 1}, {0x402d00, GivePlayerChain, 1}, {0x402d30, GivePlayerClub, 1},
    {0x402e40, UnlockKeyCommands, 1}, {0x402e60, LockKeyCommands, 1},
    {0x4073a0, DespawnCopRacer, 1}, {0x402d60, InstallPackRiderNames, 1}
};
static BYTE *g_pRetail;
static int g_bRetail, g_nRand, g_nRandCalls, g_nMetric, g_nResourceMode, g_nLoadFailure, g_nHelperMutation;
static DWORD g_dwThread = 0x123;
static unsigned long g_nCases;
static BYTE g_player[0x32c], g_rider[0x32c];
static char *g_strings[1024], g_text[1024][64], *g_splashStrings[3], g_splashBuffer[32];
static MenuScreenState g_initialScreens[MENU_SCREEN_COUNT];
static KeyCommand g_initialKeys[14], g_testKeys[3];
static BYTE g_keyFlags[2];
static char g_keyPairs[6] = {-100, 110, 60, 40, 0, 0};
static char *g_drawStrings[32];
static char g_drawText[32][32];
static int g_dcFailure, g_registryFailure, g_lost, g_lostCalls, g_keyMode;
static COLORREF g_textColor;
static void *g_vtable[33];
static IDirectDrawSurface g_surface;

typedef struct Event { int kind; DWORD a[6]; char text[256]; } Event;
typedef struct Outcome { int nEvents; Event events[256]; BYTE state[24000]; DWORD nState, result; char text[260]; DWORD locale[8]; } Outcome;
static Outcome g_out, g_expected;
enum { E_THREAD,E_KILL,E_TIMER,E_POST,E_QUIT,E_FOCUS,E_ENABLE,E_INVALIDATE,E_RESTORE,E_MESSAGE,E_REFRESH,E_MOVE,E_BLIT,E_RECT,E_CURSOR,E_LOAD,E_ROSTER,E_HELP,E_RAND,E_RESOURCE,
       E_DC,E_RELEASE_DC,E_FONT,E_COLOR,E_SPLASH_DRAW,E_OFFSET,E_REG_OPEN,E_REG_SET,E_REG_CLOSE,E_COMMAND,E_SURFACE };

static DWORD Normalize(DWORD v)
{
    unsigned int i;
    if (v >= (DWORD)g_pRetail && v < (DWORD)g_pRetail + 0x100000) return v - (DWORD)g_pRetail + 0x400000;
    for (i=0;i<sizeof(g_state)/sizeof(g_state[0]);++i) {
        if (v >= (DWORD)g_state[i].p && v < (DWORD)g_state[i].p + g_state[i].size) return v - (DWORD)g_state[i].p + g_state[i].address;
    }
    for (i=0;i<sizeof(g_image)/sizeof(g_image[0]);++i) {
        if (v >= (DWORD)g_image[i].p && v < (DWORD)g_image[i].p + g_image[i].size) return v - (DWORD)g_image[i].p + g_image[i].address;
    }
    for (i=0;i<sizeof(g_code)/sizeof(g_code[0]);++i)
        if (v == (DWORD)g_code[i].p) return g_code[i].address;
    return v;
}
static void NormalizeBytes(BYTE *p, DWORD size)
{
    DWORD i;
    for(i=0;i+4<=size;i+=4) *(DWORD *)(p+i)=Normalize(*(DWORD *)(p+i));
}
static Event *Log(int kind)
{
    Event *e;
    if(g_out.nEvents==256) Fail("Event overflow");
    e=&g_out.events[g_out.nEvents++];e->kind=kind;return e;
}
static void Text(Event *e,const char *s)
{
    if(s && strlen(s)>=sizeof(e->text)) Fail("Event text overflow");
    strcpy(e->text,s?s:"<null>");
}
void __fastcall CloseDialogSession(int n) { (void)n;Fail("Control callback unexpectedly invoked"); }
int __fastcall OnThrashModeSelected(MenuControl *p) { (void)p;Fail("Unexpected mode callback");return 0; }
int __fastcall OnBigGameModeSelected(MenuControl *p) { (void)p;Fail("Unexpected mode callback");return 0; }
int __fastcall InitializeDialogState(MenuControl *p) { (void)p;Fail("Unexpected network callback");return 0; }
int __fastcall OnCourseSelected(MenuControl *p) { (void)p;Fail("Unexpected course callback");return 0; }
DWORD __fastcall PrepareResultsScreen(MenuControl *p) { (void)p;Fail("Unexpected results callback");return 0; }
DWORD __fastcall AcknowledgeRaceResult(MenuControl *p) { (void)p;Fail("Unexpected results callback");return 0; }
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *);
DWORD __fastcall CloseSplashScreen(MenuControl *p) { (void)p;Fail("Unexpected credits callback");return 0; }
// DIALDRAW.obj and MENU.obj need these beside the functions the cases reach.
BYTE g_bUnsavedChanges;
char g_szChatLog[512];
char g_szSaveFilePath[MAX_PATH], g_szDebugMsgBuffer[80], g_szEgoDebugFormat[1], g_szLevelBikeDebugFormat[1];
void __fastcall RecordDialogWidthForMode(int n,int w) { (void)n;(void)w;Fail("Unexpected dialog width"); }
void __fastcall RebindControls(MenuControl *p) { (void)p;Fail("Unexpected control rebind"); }
void __fastcall PaintDialogWindow(HWND h) { (void)h;Fail("Unexpected dialog paint"); }
char *__fastcall FormatFraction(const char *s,int n,int d) { (void)s;(void)n;(void)d;Fail("Unexpected fraction");return 0; }
void __fastcall SetGameMode(int n) { (void)n;Fail("Unexpected mode change"); }
void __fastcall CreateRiderDataPacket(int n,DWORD f) { (void)n;(void)f;Fail("Unexpected rider packet"); }
void InitializeRacerSpecs(void) { Fail("Unexpected racer spec setup"); }
void __fastcall BuildRosterStatus(int client,int status) { Event *e=Log(E_ROSTER);e->a[0]=1;e->a[1]=client;e->a[2]=status; }
void CloseBroadcastSocket(void) { Log(E_ROSTER)->a[0]=2; }
void CloseReceiveSocket(void) { Log(E_ROSTER)->a[0]=3; }
void ProcessRosterEvent(void)
{
    Log(E_ROSTER)->a[0]=4;
    if(g_nHelperMutation&2) {
        if(g_bRetail) ((void (__fastcall *)(int))R(0x421df0))(MENU_SCREEN_MANO);
        else SwitchScreen(MENU_SCREEN_MANO);
    }
}
static void __fastcall ProbeInvalidateWindowArea(HWND h,IDirectDrawSurface *p,const RECT *r)
{
    Event *e=Log(E_INVALIDATE);e->a[0]=(DWORD)h;e->a[1]=(DWORD)p;e->a[2]=(DWORD)r;
}
void __fastcall RestoreBackBuffer(const char *s,IDirectDrawSurface *p) { Event *e=Log(E_RESTORE);e->a[0]=(DWORD)p;Text(e,s); }
static void __fastcall ProbeDrawDialogMessage(int id,DWORD flags)
{
    Event *e=Log(E_MESSAGE);e->a[0]=id;e->a[1]=flags;
    if(g_nHelperMutation) {
        MenuScreenState *p=g_bRetail?(MenuScreenState *)R(0x46a390):g_aMenuScreens;
        p[0].nTextId=id;p[0].dwFlags=flags;
    }
}
void __fastcall RefreshDialogFocus(HWND h) { Log(E_REFRESH)->a[0]=(DWORD)h; }
static void __fastcall ProbeDrawControlHelpText(MenuControl *p)
{
    Event *e=Log(E_HELP);e->a[0]=Normalize((DWORD)p);e->a[1]=p->dwHelpId;e->a[2]=p->dwDrawFlags;
}
char IsMetricUnits(void) { return (char)g_nMetric; }
char **__fastcall LoadLocalizedStrings(HINSTANCE h,UINT id,char **buffer)
{
    Event *e=Log(E_LOAD);e->a[0]=(DWORD)h;e->a[1]=id;e->a[2]=Normalize((DWORD)buffer);
    e->a[3]=ACTIVE(BYTE,g_bPoolArenaEnabled,0x467838);
    if(g_nLoadFailure) return 0;
    *buffer=g_splashBuffer;return g_splashStrings;
}
int __cdecl rand(void) { Event *e=Log(E_RAND);e->a[0]=g_nRandCalls++;return (g_nRand+g_nRandCalls-1)&0x7fff; }
static DWORD WINAPI Thread(void) { Log(E_THREAD);return g_dwThread; }
static BOOL WINAPI Kill(HWND h,UINT id) { Event *e=Log(E_KILL);e->a[0]=(DWORD)h;e->a[1]=id;return 1; }
static UINT WINAPI Timer(HWND h,UINT id,UINT time,TIMERPROC cb) { Event *e=Log(E_TIMER);e->a[0]=(DWORD)h;e->a[1]=id;e->a[2]=time;e->a[3]=(DWORD)cb;return 1; }
static BOOL WINAPI Post(HWND h,UINT m,WPARAM w,LPARAM l) { Event *e=Log(E_POST);e->a[0]=(DWORD)h;e->a[1]=m;e->a[2]=w;e->a[3]=l;return 1; }
static void WINAPI Quit(int n) { Log(E_QUIT)->a[0]=n; }
static HWND WINAPI Focus(HWND h) { Log(E_FOCUS)->a[0]=(DWORD)h;return 0; }
static BOOL WINAPI Enable(HWND h,BOOL b) { Event *e=Log(E_ENABLE);e->a[0]=(DWORD)h;e->a[1]=b;return 1; }
static BOOL WINAPI Move(HWND h,int x,int y,int w,int height,BOOL repaint) { Event *e=Log(E_MOVE);e->a[0]=(DWORD)h;e->a[1]=x;e->a[2]=y;e->a[3]=w;e->a[4]=height;e->a[5]=repaint;return 1; }
static BOOL WINAPI Invalidate(HWND h,const RECT *p,BOOL erase) { Event *e=Log(E_RECT);e->a[0]=(DWORD)h;e->a[1]=(DWORD)p;e->a[2]=erase;return 1; }
static int WINAPI Cursor(BOOL b) { Log(E_CURSOR)->a[0]=b;return -1; }
static HRGN WINAPI Region(const RECT *p) { Event *e=Log(E_RECT);memcpy(e->a,p,sizeof(*p));return (HRGN)0x5555; }
static HRESULT WINAPI Blit(IDirectDrawSurface *p,DWORD x,DWORD y,IDirectDrawSurface *src,RECT *rect,DWORD flags) { Event *e=Log(E_BLIT);e->a[0]=(DWORD)p;e->a[1]=x;e->a[2]=y;e->a[3]=(DWORD)src;e->a[4]=(DWORD)rect;e->a[5]=flags;return 0; }
static int WINAPI Resource(HINSTANCE h,UINT id,LPSTR buffer,int size)
{
    const char *s; Event *e=Log(E_RESOURCE);e->a[0]=(DWORD)h;e->a[1]=id;e->a[2]=size;
    if(g_nResourceMode==3) return 0;
    if(id==4001 || id==4003) s="%d weight";
    else s=g_nResourceMode==0?"+%d%c%d":g_nResourceMode==1?"-%d:%d":"?unchanged";
    strcpy(buffer,s);return strlen(s);
}
void DespawnCopRacer(void) { Log(E_COMMAND)->a[0] = 1; }
void __fastcall HandleDialogCommand(MenuControl *p) { Log(E_COMMAND)->a[0] = Normalize((DWORD)p); }
static void __fastcall ProbeBuildStatusLineText(DWORD flags) { Log(E_COMMAND)->a[0] = flags; }
void LoadDashBackground(void) { Fail("Unexpected race-surface restore in splash probe"); }
int __fastcall IntegrateBikeLeanAngle(int a0, int a1, int a2) { Fail("Unexpected IntegrateBikeLeanAngle"); return 0; }
int __fastcall QueueAudioEvent(int a0, int a1, int a2) { Fail("Unexpected QueueAudioEvent"); return 0; }
int __fastcall SetRiderAnimNext(int a0, int a1) { Fail("Unexpected SetRiderAnimNext"); return 0; }
int __fastcall SetRiderAnimSequence(int a0, int a1) { Fail("Unexpected SetRiderAnimSequence"); return 0; }
int g_anRiderAnimMap;
int g_bJoystickEnabled;
int g_nJoySteerAxis;
int g_nJoyThrottleAxis;
int g_nRaceEndDelay;
static void KeyAction(void)
{
    Event *e = Log(E_COMMAND);
    e->a[0] = g_keyFlags[0]; e->a[1] = g_keyFlags[1];
    if (g_keyMode) g_testKeys[1].pSequence = g_keyPairs;
}
static HRESULT WINAPI GetSplashDc(IDirectDrawSurface *surface, HDC *dc)
{
    Log(E_DC)->a[0] = (DWORD)surface;
    *dc = (HDC)0x7777;
    return g_dcFailure;
}
static HRESULT WINAPI ReleaseSplashDc(IDirectDrawSurface *surface, HDC dc)
{
    Event *e = Log(E_RELEASE_DC); e->a[0] = (DWORD)surface; e->a[1] = (DWORD)dc;
    return 0;
}
static HRESULT WINAPI SurfaceLost(IDirectDrawSurface *surface)
{
    Event *e = Log(E_SURFACE); e->a[0] = (DWORD)surface; e->a[1] = 24;
    return g_lost && !g_lostCalls++;
}
static HRESULT WINAPI SurfaceRestore(IDirectDrawSurface *surface)
{
    Event *e = Log(E_SURFACE); e->a[0] = (DWORD)surface; e->a[1] = 27;
    return 0;
}
static int WINAPI BackgroundMode(HDC dc, int mode)
{
    Event *e = Log(E_FONT); e->a[0] = (DWORD)dc; e->a[1] = mode;
    return 1;
}
static HGDIOBJ WINAPI SelectFont(HDC dc, HGDIOBJ object)
{
    Event *e = Log(E_FONT); e->a[0] = (DWORD)dc; e->a[1] = (DWORD)object;
    return (HGDIOBJ)0x9999;
}
static COLORREF WINAPI TextColor(HDC dc, COLORREF color)
{
    COLORREF old = g_textColor;
    Event *e = Log(E_COLOR); e->a[0] = (DWORD)dc; e->a[1] = color;
    g_textColor = color;
    return old;
}
static int WINAPI DrawSplashLine(HDC dc, char *text, int count, RECT *rect, UINT flags, DRAWTEXTPARAMS *params)
{
    Event *e = Log(E_SPLASH_DRAW);
    e->a[0] = (DWORD)dc; e->a[1] = flags; memcpy(e->a + 2, rect, sizeof(*rect)); Text(e, text);
    if (count != -1 || params->cbSize != 20 || params->iTabLength != 35 || params->iLeftMargin != 40)
        Fail("Incorrect splash text parameters");
    params->uiLengthDrawn = strlen(text);
    return 24;
}
static BOOL WINAPI Offset(RECT *rect, int x, int y)
{
    Event *e = Log(E_OFFSET); e->a[0] = x; e->a[1] = y;
    rect->left += x; rect->right += x; rect->top += y; rect->bottom += y;
    return 1;
}
static LONG WINAPI OpenMusicKey(HKEY root, const char *path, DWORD reserved, REGSAM access, HKEY *key)
{
    Event *e = Log(E_REG_OPEN); e->a[0] = (DWORD)root; e->a[1] = reserved; e->a[2] = access; Text(e, path);
    *key = (HKEY)0x1234;
    return g_registryFailure;
}
static LONG WINAPI SetMusicValue(HKEY key, const char *name, DWORD reserved, DWORD type, const BYTE *data, DWORD size)
{
    Event *e = Log(E_REG_SET); e->a[0] = (DWORD)key; e->a[1] = reserved; e->a[2] = type;
    e->a[3] = size; e->a[4] = *(DWORD *)data; Text(e, name);
    if (size != 4) Fail("Incorrect music setting size");
    return 5;
}
static LONG WINAPI CloseMusicKey(HKEY key) { Log(E_REG_CLOSE)->a[0] = (DWORD)key; return 0; }

static void Jump(DWORD a,void *fn) { BYTE *p=R(a);p[0]=0xe9;*(DWORD *)(p+1)=(BYTE *)fn-(p+5); }
static void Redirect(void *from,void *fn)
{
    DWORD old;BYTE *p=(BYTE *)from;
    if(!VirtualProtect(p,5,PAGE_EXECUTE_READWRITE,&old))Fail("cannot patch probe boundary");
    p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);VirtualProtect(p,5,old,&old);
}
static void Import(DWORD slot,const char *name,void *fn) { *(void **)R(slot)=fn;HookImport(name,fn); }
static void Hooks(void)
{
    Jump(0x430290,BuildRosterStatus);Jump(0x4424d0,CloseBroadcastSocket);Jump(0x442500,CloseReceiveSocket);
    Jump(0x4307f0,ProcessRosterEvent);Jump(0x41fb90,ProbeInvalidateWindowArea);Jump(0x41e540,RestoreBackBuffer);
    Jump(0x41f770,ProbeDrawDialogMessage);Jump(0x421cf0,RefreshDialogFocus);Jump(0x420810,ProbeDrawControlHelpText);
    Jump(0x42f490,IsMetricUnits);Jump(0x42f5d0,LoadLocalizedStrings);Jump(0x455eb0,rand);Jump(0x455e30,sprintf);
    Jump(0x45654c,_ftol);
    Jump(0x4073a0,DespawnCopRacer);Jump(0x423200,HandleDialogCommand);Jump(0x4208d0,ProbeBuildStatusLineText);
    Redirect(InvalidateWindowArea,ProbeInvalidateWindowArea);Redirect(DrawDialogMessage,ProbeDrawDialogMessage);
    Redirect(DrawControlHelpText,ProbeDrawControlHelpText);Redirect(BuildStatusLineText,ProbeBuildStatusLineText);
    Import(0x4ca614,"SetBkMode",BackgroundMode);Import(0x4ca610,"SelectObject",SelectFont);
    Import(0x4ca5d4,"SetTextColor",TextColor);Import(0x4ca8e8,"DrawTextExA",DrawSplashLine);
    Import(0x4ca8c0,"OffsetRect",Offset);
    Import(0x4ca58c,"RegOpenKeyExA",OpenMusicKey);Import(0x4ca598,"RegSetValueExA",SetMusicValue);
    Import(0x4ca594,"RegCloseKey",CloseMusicKey);
    Import(0x4ca6b8,"GetCurrentThreadId",Thread);Import(0x4ca8ac,"KillTimer",Kill);Import(0x4ca8a8,"SetTimer",Timer);
    Import(0x4ca884,"PostMessageA",Post);Import(0x4ca8b4,"PostQuitMessage",Quit);Import(0x4ca868,"SetFocus",Focus);
    Import(0x4ca87c,"EnableWindow",Enable);Import(0x4ca834,"MoveWindow",Move);Import(0x4ca8cc,"InvalidateRect",Invalidate);
    Import(0x4ca914,"ShowCursor",Cursor);Import(0x4ca5f0,"CreateRectRgnIndirect",Region);Import(0x4ca900,"LoadStringA",Resource);
    FlushInstructionCache(GetCurrentProcess(),g_pRetail,0x100000);
}
static void ToRetail(void)
{
    unsigned int i,j;DWORD v,n;
    for(i=0;i<sizeof(g_state)/sizeof(g_state[0]);++i) {
        memcpy(R(g_state[i].address),g_state[i].p,g_state[i].size);
        for(j=0;j+4<=g_state[i].size;j+=4) {
            v=*(DWORD *)((BYTE *)g_state[i].p+j);n=Normalize(v);
            if(n!=v && n>=0x400000 && n<0x4d8000) *(DWORD *)(R(g_state[i].address)+j)=(DWORD)R(n);
        }
    }
    memcpy(R(0x4641c8),g_abBikeTypeTable,sizeof(g_abBikeTypeTable));
    memcpy(R(0x4c6b40),g_abBikeSpecDataTable,sizeof(g_abBikeSpecDataTable));
    *(BYTE **)R(0x4642d8)=g_pPlayerRacer;
    *(void **)R(0x469194)=(void *)CloseDialogSession;
}
static void Setup(int oldScreen,int variant)
{
    unsigned int i;int j,k;
    MenuControl *p;
    memset(&g_out,0,sizeof(g_out));g_nRandCalls=0;
    for(i=0;i<sizeof(g_state)/sizeof(g_state[0]);++i) memset(g_state[i].p,0,g_state[i].size);
    memcpy(g_aMenuScreens,g_initialScreens,sizeof(g_initialScreens));
    memcpy(g_aOfflineKeyCommands,g_initialKeys,sizeof(g_aOfflineKeyCommands));
    memcpy(g_aKeyCommands,g_initialKeys+8,sizeof(g_aKeyCommands));
    g_pMenuFrontSurface=&g_surface;g_pFontItemBold=(HFONT)0x8888;g_nSplashScrollStep=1;
    g_SplashTextParams.cbSize=20;g_SplashTextParams.iTabLength=35;g_SplashTextParams.iLeftMargin=40;
    g_lostCalls=0;g_textColor=0;
    for(i=0;i<10;++i) g_auMusicMessageIds[i]=0xc001+i;
    for(i=0;i<1024;++i) g_strings[i]=g_text[i];
    for(i=40;i<48;++i) g_strings[i]="%s %s %s %u";
    for(i=201;i<209;++i) g_strings[i]="Winner: %s";
    g_pLocaleStrings=g_strings;
    g_hInstance=(HINSTANCE)0x88;g_dwMainWindow=(HWND)0x100;g_dwHudWindow=(HWND)0x101;g_dwTrackNameWindow=(HWND)0x102;
    g_pBackBuffer=g_pOverlaySurface=g_pPrimarySurface=&g_surface;
    g_dwMainThreadId=0x123;g_dwCurrentScreen=oldScreen;g_dwGameMode=variant%3+1;
    g_bHasJoinedNetwork=(variant&1)?1:0;g_bIsNetworkHost=(variant&2)?1:0;
    g_nNetworkState=(variant&4)?0x123400:0x120001;g_nNetworkTransport=(variant&8)?0x184:0x185;g_bDialogTimerActive=1;
    g_nNetworkChatControlCount=2;g_abLocalPlayer[1]=(BYTE)(variant%8+1);g_abLocalPlayer[2]=(BYTE)(variant%5);
    g_abLocalPlayer[3]=(BYTE)((variant*7)&31);g_abLocalPlayer[6]=(BYTE)(variant%2);
    strcpy((char *)g_abLocalPlayer+12,(variant&4)?"Alias":"");
    for(i=0;i<80;++i) g_abBikeTypeTable[i]=(BYTE)(i%15);
    for(i=0;i<36;++i) {
        if(i==11) g_aMenuScreens[i].nCount=4;
        if(i==13) g_aMenuScreens[i].nCount=9;
        if(i==16) g_aMenuScreens[i].nCount=13;
        if(i==17) g_aMenuScreens[i].nCount=9;
        if(i==18) g_aMenuScreens[i].nCount=22;
        if(i==19) g_aMenuScreens[i].nCount=8;
        if(i==24) g_aMenuScreens[i].nTextId=0x80+variant%15;
        for(j=0;j<g_aMenuScreens[i].nCount;++j) {
            p=g_aMenuScreens[i].pControls+j;
            memset(p,0xa5,sizeof(*p));p->hWnd=0;p->pCallback=0;
            p->bEnabled=(BYTE)((j+variant)&1);p->nX=j*7;p->nY=j*11;p->nW=100+j;p->nH=20+j;
        }
        g_aMenuScreens[i].nFocus=0;
    }
    for(j=0;j<2;++j) {
        p=(MenuControl *)g_abNetworkChatControls+j;memset(p,0x5a,sizeof(*p));p->hWnd=0;p->pCallback=0;
    }
    for(j=0;j<DIALOG_WINDOW_COUNT;++j) { g_ahDlgWindows[j]=(HWND)(0x200+j);g_apDialogControls[j]=0; }
    g_dwDialogControlCount=g_aMenuScreens[oldScreen].nCount;
    g_nDialogLastControl=g_dwDialogControlCount+2;
    for(j=0;j<g_dwDialogControlCount;++j) {
        g_apDialogControls[j]=g_aMenuScreens[oldScreen].pControls+j;g_apDialogControls[j]->hWnd=g_ahDlgWindows[j];
    }
    if(g_dwDialogControlCount) g_pFocusedDialogItem=g_apDialogControls[variant%g_dwDialogControlCount];
    g_bHudPanelRestoreDue=g_bTrackPanelRepaintPending=1;g_bDirtyScreenFlags=0xed;g_nDialogControlBase=3;g_dwPendingNextScreen=1234;
    g_nSplashTextTickCount=variant%3;g_bPoolArenaEnabled=(BYTE)(variant&255);g_nSplashScrollY=-99;g_nSplashLineFirst=17;
    g_pSplashScrollStringTable=g_splashStrings;g_szSplashScrollStringBuffer=g_splashBuffer;g_szLocaleDecimalSep[0]=(char)(variant&1?0xe9:'.');
    strcpy(g_szHeightText,"old height");strcpy(g_szHeightFormatString,"?old format");strcpy(g_szWeightFormat,"%d previous");
    for(i=0;i<10;++i) {
        memset(g_abBikeSpecDataTable+i*516,0,516);g_abBikeSpecDataTable[i*516+0x165]=(BYTE)(variant%11);
        for(k=0;k<10;++k) *(int *)(g_abBikeSpecDataTable+i*516+k*12+4)=variant*4000;
    }
    memset(g_player,0,sizeof(g_player));memset(g_rider,0,sizeof(g_rider));
    *(BYTE **)(g_player+0x2fc)=g_rider;*(int *)(g_rider+0x1fc)=variant%7-2;g_pPlayerRacer=variant&8?g_player:0;
    g_bChatUsedMask=0;g_nRand=variant%8;
    if(g_bRetail) ToRetail();
}
static void Snapshot(void)
{
    unsigned int i;BYTE *p;
    for(i=0;i<sizeof(g_state)/sizeof(g_state[0]);++i) {
        p=g_out.state+g_out.nState;
        if(g_out.nState+g_state[i].size>sizeof(g_out.state)) Fail("State overflow");
        memcpy(p,g_bRetail?R(g_state[i].address):g_state[i].p,g_state[i].size);
        NormalizeBytes(p,g_state[i].size);g_out.nState+=g_state[i].size;
    }
    for(i=0;i<8;++i) g_out.locale[i]=Normalize((DWORD)g_strings[160+i]);
}
static void Compare(const char *name,int a,int b,int c)
{
    int i;
    if(memcmp(&g_out,&g_expected,sizeof(g_out))) {
        fprintf(stderr,"Mismatch %s (%d,%d,%d) case %lu, events %d/%d, result %08lx/%08lx\n",name,a,b,c,g_nCases,g_expected.nEvents,g_out.nEvents,g_expected.result,g_out.result);
        for(i=0;i<g_out.nEvents && i<g_expected.nEvents;++i) if(memcmp(&g_out.events[i],&g_expected.events[i],sizeof(Event))) {
            fprintf(stderr,"event %d kind %d/%d a=%08lx/%08lx b=%08lx/%08lx text '%s'/'%s'\n",i,g_expected.events[i].kind,g_out.events[i].kind,g_expected.events[i].a[0],g_out.events[i].a[0],g_expected.events[i].a[1],g_out.events[i].a[1],g_expected.events[i].text,g_out.events[i].text);break;
        }
        for(i=0;i<(int)g_out.nState;++i) if(g_out.state[i]!=g_expected.state[i]) { fprintf(stderr,"state byte %d %02x/%02x\n",i,g_expected.state[i],g_out.state[i]);break; }
        Fail("Retail/C comparison failed");
    }
    ++g_nCases;
}
static void StringResult(char *s)
{
    if((DWORD)s<0x10000 || (DWORD)s>0xffff0000) g_out.result=(DWORD)s;
    else { g_out.result=1;if(strlen(s)>=sizeof(g_out.text)) Fail("Result overflow");strcpy(g_out.text,s); }
}
static void CheckImage(void)
{
    unsigned int i;BYTE local[1200],retail[1200];MenuScreenState *p;
    MenuControl *pControl;
    memcpy(local,g_mainMenuControls,sizeof(g_mainMenuControls));
    memcpy(retail,R(0x469018),sizeof(g_mainMenuControls));
    pControl=(MenuControl *)retail;
    pControl[0].pCallback=(void *)OnThrashModeSelected;
    pControl[1].pCallback=(void *)OnBigGameModeSelected;
    pControl[2].pCallback=(void *)InitializeDialogState;
    if(memcmp(local,retail,sizeof(g_mainMenuControls))) Fail("Main menu image mismatch");
    memcpy(local,g_trackPickerControls,sizeof(g_trackPickerControls));
    memcpy(retail,R(0x4691a0),sizeof(g_trackPickerControls));
    pControl=(MenuControl *)retail;
    for(i=0;i<5;++i) pControl[i].pCallback=(void *)OnCourseSelected;
    if(memcmp(local,retail,sizeof(g_trackPickerControls))) Fail("Track picker image mismatch");
    memcpy(local,&g_SplashControl,sizeof(MenuControl));
    memcpy(retail,R(0x469e88),sizeof(MenuControl));
    ((MenuControl *)retail)->pCallback=(void *)CloseSplashScreen;
    if(memcmp(local,retail,sizeof(MenuControl))) Fail("Credits control image mismatch");
    if(memcmp(&g_LoadingControl,R(0x469ec0),sizeof(MenuControl))) Fail("Loading control image mismatch");
    memcpy(retail,R(0x469ef8),5*sizeof(MenuControl));
    pControl=(MenuControl *)retail;
    pControl[0].pCallback=pControl[1].pCallback=(void *)AcknowledgeRaceResult;
    pControl[2].pCallback=pControl[3].pCallback=(void *)PrepareResultsScreen;
    pControl[4].pCallback=(void *)AdvanceLevelOrGetModeScreen;
    if(memcmp(&g_WreckResultControl,pControl,sizeof(MenuControl)) || memcmp(&g_BustResultControl,pControl+1,sizeof(MenuControl)) ||
       memcmp(&g_WinResultControl,pControl+2,sizeof(MenuControl)) || memcmp(&g_LoseResultControl,pControl+3,sizeof(MenuControl)) ||
       memcmp(&g_ResultMessageControl,pControl+4,sizeof(MenuControl))) Fail("Results control image mismatch");
    for(i=0;i<sizeof(g_image)/sizeof(g_image[0]);++i) {
        memcpy(local,g_image[i].p,g_image[i].size);memcpy(retail,R(g_image[i].address),g_image[i].size);
        if(g_image[i].address==0x469168) *(void **)(retail+0x2c)=(void *)CloseDialogSession;
        if(memcmp(local,retail,g_image[i].size)) { fprintf(stderr,"Image table mismatch %08lx\n",g_image[i].address);Fail("Image mismatch"); }
    }
    memcpy(local,g_aMenuScreens,sizeof(g_aMenuScreens));memcpy(retail,R(0x46a390),sizeof(g_aMenuScreens));
    NormalizeBytes(local,sizeof(g_aMenuScreens));NormalizeBytes(retail,sizeof(g_aMenuScreens));
    if(memcmp(local,retail,sizeof(g_aMenuScreens))) Fail("Screen descriptor image mismatch");
    memcpy(local,g_aOfflineKeyCommands,sizeof(g_aOfflineKeyCommands));
    memcpy(local+sizeof(g_aOfflineKeyCommands),g_aKeyCommands,sizeof(g_aKeyCommands));
    memcpy(retail,R(0x463600),sizeof(g_initialKeys));
    memcpy(g_initialKeys,local,sizeof(g_initialKeys));
    NormalizeBytes(local,sizeof(g_initialKeys));NormalizeBytes(retail,sizeof(g_initialKeys));
    if(memcmp(local,retail,sizeof(g_initialKeys))) Fail("Key command table image mismatch");
    p=g_aMenuScreens;memcpy(g_initialScreens,p,sizeof(g_initialScreens));
}
static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr,"Exception %08lx at retail %08lx, case %lu side=%d\n",p->ExceptionRecord->ExceptionCode,p->ContextRecord->Eip-(DWORD)g_pRetail+0x400000,g_nCases,g_bRetail);
    return EXCEPTION_EXECUTE_HANDLER;
}
static void FeedKey(char key)
{
    if (g_bRetail) ((void (__fastcall *)(char))R(0x402e80))(key);
    else DispatchKeyCommand(key);
}
static void FeedSequence(const char *pairs, int variant)
{
    int i; char key;
    for (i=0;pairs[i];i+=2) {
        key=pairs[i]+pairs[i+1];
        if ((variant&4) && key>='a' && key<='z') key-='a'-'A';
        if (variant&8) FeedKey(' ');
        FeedKey(key);
    }
}
static void SnapshotKeys(void)
{
    unsigned int i; Event *e;
    Snapshot();
    if(g_out.nState+sizeof(g_player)+sizeof(g_rider)>sizeof(g_out.state)) Fail("Key snapshot overflow");
    memcpy(g_out.state+g_out.nState,g_player,sizeof(g_player));g_out.nState+=sizeof(g_player);
    memcpy(g_out.state+g_out.nState,g_rider,sizeof(g_rider));g_out.nState+=sizeof(g_rider);
    for(i=0;i<8;++i) {
        g_out.locale[i]=0;e=Log(E_COMMAND);e->a[0]=160+i;Text(e,g_strings[160+i]);
    }
}
static void TestWindowSupport(void)
{
    static const int values[] = {0,1,-1,6,17,0x7fffffff,(int)0x80000000};
    static const int positions[] = {-25,-24,-23,0,48,456};
    static const int speeds[] = {0,1,2,16,32,255};
    static const char colors[] = "GORY?g";
    int side, n, variant, i, j, kind, start;
    const char *sequence;

    for(n=0;n<256;++n) for(variant=0;variant<8;++variant) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,variant);
        memset(g_testKeys,0,sizeof(g_testKeys));
        g_keyFlags[0]=(BYTE)variant;g_keyFlags[1]=0x80;
        g_testKeys[0].pfnAction=KeyAction;g_testKeys[0].pFlag=g_keyFlags;
        g_testKeys[0].pSequence=g_keyPairs;g_testKeys[0].nOffset=(variant&1)*2;
        g_testKeys[1].pSequence=variant&2?g_keyPairs:0;
        g_testKeys[1].pFlag=variant&4?g_keyFlags+1:0;
        g_keyMode=variant&2;
        if(g_bRetail) ((void (__fastcall *)(char,KeyCommand *))R(0x402ef0))((char)n,g_testKeys);
        else ProcessKeyCommand((char)n,g_testKeys);
        g_out.result=g_testKeys[0].nOffset | (g_testKeys[1].nOffset<<8) |
            ((DWORD)g_keyFlags[0]<<16) | ((DWORD)g_keyFlags[1]<<24);
        Snapshot();if(!side)g_expected=g_out;else Compare("command matcher",n,variant,0);
    }
    for(kind=0;kind<13;++kind) for(variant=0;variant<16;++variant) for(side=0;side<2;++side) {
        if(kind==7) continue;
        g_bRetail=!side;Setup(9,variant);g_pPlayerRacer=g_player;g_bCurrentCourseIndex=(BYTE)(variant%5);
        if(g_bRetail) ToRetail();
        if(kind>0 && kind<7) FeedSequence(g_initialKeys[0].pSequence,variant);
        sequence=kind==1?g_szRelockKeySequence:g_initialKeys[kind].pSequence;
        FeedKey('!');FeedSequence(sequence,variant);FeedSequence(sequence,variant);
        SnapshotKeys();if(!side)g_expected=g_out;else Compare("encoded commands",kind,variant,0);
    }
    for(n=0;n<4;++n) for(variant=0;variant<64;++variant) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,variant);g_registryFailure=variant&1;
        g_pFocusedDialogItem=n?&g_jukeboxControls[0]:0;
        if(n) g_pFocusedDialogItem->dwFlags=(variant*0x100) | (n==1?0x400:0);
        if(g_bRetail) ToRetail();
        i=variant&2?0xc003:0xc004;
        g_out.result=g_bRetail?((int (__stdcall *)(int,WPARAM,LPARAM))R(0x424080))
            (i,values[(variant/2)%7],values[(variant/3)%7]):
            HandleMusicChangeMessage(i,values[(variant/2)%7],values[(variant/3)%7]);
        Snapshot();if(!side)g_expected=g_out;else Compare("music change",n,variant,0);
    }
    for(kind=0;kind<2;++kind) for(n=0;n<32;++n) for(variant=0;variant<24;++variant) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,variant);g_dcFailure=variant&1;g_lost=!!(variant&2);
        for(i=0;i<32;++i) { sprintf(g_drawText[i],"%cLine %d",colors[i%6],i);g_drawStrings[i]=g_drawText[i]; }
        g_drawStrings[n]=0;
        start=variant%3;g_pSplashScrollStringTable=g_drawStrings;g_nSplashLineFirst=start;
        g_nSplashScrollY=positions[variant%6];g_nSplashScrollStep=speeds[(variant/4)%6];
        g_bSplashScrollingInProgress=variant&4?1:0;g_nSplashTextTickCount=variant%5-2;
        g_dwSplashLineFormat=variant&8?0x4871:0x48f0;
        if(g_bRetail) ToRetail();
        if(kind) {
            if(g_bRetail) ((void (*)(void))R(0x424230))();else AnimateSplashScreen();
        } else {
            i=n*3-24;j=positions[variant%6];
            if(g_bRetail) ((void (__fastcall *)(int,int,int,int))R(0x424340))(i,j,640,24);
            else DrawSplashText(i,j,640,24);
        }
        Snapshot();if(!side)g_expected=g_out;else Compare("splash draw/advance",kind,n,variant);
    }
}

int main(int argc,char **argv)
{
    int old,next,v,side,mode,id,kind,n;char *s;
    int level,opponent,wanted,edge,player,threshold;
    static const int wantedValues[5]={-1,0,3,4,15};
    if(argc!=2) return 2;
    g_pRetail=MapRetail(argv[1]);SetUnhandledExceptionFilter(Crash);
    g_image[0].p=(void *)g_aKeyCommands[4].pSequence;
    // GetRacerResponse @ 0x00420bb0 reads its pooled F/N/H string with
    // MOV AL,[EDX+imm32] at 0x00420e1f. Bind the actual compiled operand,
    // retaining the existing four-byte image check and pointer normalization.
    if (memcmp((BYTE *)GetRacerResponse + 0x26f, "\x8a\x82", 2)) Fail("Schmooze literal instruction changed");
    for(n=0;n<(int)(sizeof(g_image)/sizeof(g_image[0]));++n)
        if(g_image[n].address==0x0046b0c0) g_image[n].p=*(void **)((BYTE *)GetRacerResponse+0x271);
    for(n=0;n<1024;++n) sprintf(g_text[n],"Text%d",n);
    g_vtable[7]=(void *)Blit;g_surface.lpVtbl=(IDirectDrawSurfaceVtbl *)g_vtable;
    g_vtable[17]=(void *)GetSplashDc;g_vtable[26]=(void *)ReleaseSplashDc;
    g_vtable[24]=(void *)SurfaceLost;g_vtable[27]=(void *)SurfaceRestore;
    CheckImage();Hooks();
    for(old=7;old<36;++old) for(next=0;next<36;++next) for(v=0;v<12;++v) {
        if(next==26 && old==26) continue;
        for(side=0;side<2;++side) {
            g_bRetail=!side;g_nMetric=v&1;g_nResourceMode=v%3;g_nLoadFailure=v%5==0;g_nHelperMutation=1;
            Setup(old,v);
            if(g_bRetail) ((void (__fastcall *)(int))R(0x421df0))(next);else SwitchScreen(next);
            Snapshot();if(!side) g_expected=g_out;
        }
        Compare("SwitchScreen",old,next,v);
    }
    for(old=7;old<36;++old) for(v=6;v<=14;v+=8) for(side=0;side<2;++side) {
        g_bRetail=!side;g_nHelperMutation=3;Setup(old,v);
        if(g_bRetail) ((void (__fastcall *)(int))R(0x421df0))(MENU_SCREEN_NETWORK_TRACKS);
        else SwitchScreen(MENU_SCREEN_NETWORK_TRACKS);
        Snapshot();if(!side)g_expected=g_out;else Compare("reentrant roster",old,v,0);
    }
    g_nHelperMutation=1;
    for(kind=0;kind<3;++kind) for(n=0;n<36;++n) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,3);
        if(kind==0) ACTIVE(BYTE,g_nDialogCursorDepth,0x4753e0)=255;
        g_dwThread=kind==2?0x123:0x456;
        if(g_bRetail) ((void (__fastcall *)(int))R(0x421df0))(n);else SwitchScreen(n);
        Snapshot();if(!side)g_expected=g_out;else Compare("gates",kind,n,0);
    }
    g_dwThread=0x123;
    for(id=0;id<256;++id) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,0);
        g_out.result=g_bRetail?((int (__fastcall *)(BYTE))R(0x422400))((BYTE)id):BikeTypeToLocaleId((BYTE)id);
        Snapshot();if(!side)g_expected=g_out;else Compare("bike title",id,0,0);
    }
    for(old=0;old<36;++old) for(next=7;next<36;++next) for(v=0;v<16;++v) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,v);id=0x7f+v;
        s=g_bRetail?((char *(__fastcall *)(int,int,int))R(0x41d970))(old,next,id):GetScreenArtName(old,next,id);
        StringResult(s);Snapshot();if(!side)g_expected=g_out;else Compare("art",old,next,v);
    }
    for(v=0;v<64;++v) for(n=0;n<8;++n) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,v);
        g_out.result=g_bRetail?((char (__fastcall *)(BYTE))R(0x420bb0))((BYTE)n):GetRacerResponse((BYTE)n);
        Snapshot();if(!side)g_expected=g_out;else Compare("attitude",v,n,0);
    }
    for(level=0;level<5;++level) for(opponent=0;opponent<8;++opponent) for(wanted=0;wanted<5;++wanted)
    for(edge=0;edge<6;++edge) for(player=1;player<=8;++player) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,0);
        g_abLocalPlayer[1]=(BYTE)player;g_abLocalPlayer[2]=(BYTE)level;
        g_abBikeSpecDataTable[player*516+0x165]=0;
        g_pPlayerRacer=wanted==4?0:g_player;*(int *)(g_rider+0x1fc)=wantedValues[wanted];
        threshold=(16-(wantedValues[wanted]<4?4-wantedValues[wanted]:0))*1000-level*1500;
        *(int *)(g_abBikeSpecDataTable+opponent*516+4)=threshold*(edge/3+1)+edge%3-1;
        g_nRand=player%4;
        if(g_bRetail) ToRetail();
        g_out.result=g_bRetail?((char (__fastcall *)(BYTE))R(0x420bb0))((BYTE)opponent):GetRacerResponse((BYTE)opponent);
        Snapshot();if(!side)g_expected=g_out;else Compare("attitude threshold",level,opponent,edge);
    }
    for(mode=0;mode<2;++mode) for(kind=0;kind<4;++kind) for(v=-1000;v<=1000;v+=37) for(n=0;n<2;++n) for(side=0;side<2;++side) {
        g_bRetail=!side;g_nMetric=mode;g_nResourceMode=kind;Setup(9,v<0?-v:v);
        if(n) s=g_bRetail?((char *(__fastcall *)(int))R(0x42f4a0))(v):FormatWeight(v);
        else s=g_bRetail?((char *(__fastcall *)(int))R(0x42f510))(v):FormatHeight(v);
        StringResult(s);Snapshot();if(!side)g_expected=g_out;else Compare("measurement",mode,kind,v);
    }
    for(n=-2;n<40;++n) for(v=0;v<4;++v) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,v);
        if(g_bRetail) ((void (__fastcall *)(int,int))R(0x41f6b0))(n,v-2);else StagePendingScreen(n,v-2);
        Snapshot();if(!side)g_expected=g_out;else Compare("pending",n,v,0);
    }
    for(n=0;n<2;++n) for(v=0;v<256;++v) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,v);g_nLoadFailure=v&1;
        if(g_bRetail) ((void (__fastcall *)(UINT))R(0x424140))(n?2000:1000);else ShowSplashScreen(n?2000:1000);
        Snapshot();if(!side)g_expected=g_out;else Compare("splash",n,v,0);
    }
    for(mode=1;mode<=3;++mode) for(v=0;v<16;++v) for(side=0;side<2;++side) {
        g_bRetail=!side;Setup(9,v);ACTIVE(DWORD,g_dwGameMode,0x4753b0)=mode;
        s=g_bRetail?((char *(__cdecl *)(void))R(0x41c060))():GetFinishBannerName();
        StringResult(s);Snapshot();if(!side)g_expected=g_out;else Compare("banner",mode,v,0);
    }
    TestWindowSupport();
    printf("PASS: %lu paired native retail/C screen-chain cases; image tables and descriptors verified\n",g_nCases);
    return 0;
}
