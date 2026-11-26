import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
from types import SimpleNamespace

from test_huffman import DECOMP, EXPECTED_HASH

sys.path.insert(0, str(DECOMP / 'tools/filecheck'))
from pecoff import EXTERNAL, Image, Obj


# The native mixer/cheat prefix includes the complete command tables and strings.
NATIVE_DATA_PREFIX = (0x00463030, 0x004636ec)
NATIVE_CHEAT_DEFINITIONS = (
    (0x004635a0, 'g_adwCheatNitroParams', 0x00, 0x18),
    (0x004635b8, 'g_anCoursePackNameBase', 0x18, 0x18),
    (0x004635d0, 'g_apszHonestPhilGangNames', 0x30, 0x18),
    (0x004635e8, 'g_apszVeldaarGangNames', 0x48, 0x18),
    (0x00463600, 'g_aOfflineKeyCommands', 0x60, 0x80),
    (0x00463680, 'g_aKeyCommands', 0xe0, 0x60),
    (0x004636e0, 'g_szRelockKeySequence', 0x140, 0x0c),
)
NATIVE_CHEAT_STRING_ADDRESSES = (
    0x00463460, 0x00463474, 0x00463484, 0x00463490, 0x004634a8,
    0x004634b4, 0x004634c8, 0x004634d8, 0x004634e8, 0x004634f8, 0x00463514,
    0x00463520, 0x00463528, 0x00463530, 0x00463538, 0x00463540, 0x00463548,
    0x00463550, 0x00463558, 0x0046356c, 0x0046357c, 0x00463584, 0x00463594,
)
NATIVE_DATA_ADDRESSES = (
    0x00463030, 0x00463034, 0x00463038, 0x004630e0,
    0x0046341c, 0x00463420, 0x00463460, 0x004635a0,
    0x004635b8, 0x004635d0, 0x004635e8, 0x00463600,
    0x00463680, 0x004636e0,
)

# Native source boundaries and DCL's library position now place every matched
# function and pre-runtime import thunk at retail's address. Check the complete
# ranges rather than retaining only the formerly recovered islands.
NATIVE_CODE_RANGES = (
    (0x00401000, 0x00455c40, 1420),
    (0x00455d90, 0x00461640, 238),
)
NATIVE_IMPORT_THUNKS = (0x00455586, 0x00455d80, 48)
NATIVE_CODE_ADJACENCIES = (
    (0x0042fc00, 0x0042fc40),
    (0x0043b6e0, 0x0043b6f0),
    (0x0043c770, 0x0043c7d0),
    (0x0043c7d0, 0x0043c7e0),
    (0x0043caa0, 0x0043cbb0),
    (0x0043cbb0, 0x0043cc40),
    (0x00440340, 0x004403a0),
    (0x004403a0, 0x00440410),
)

# MUSICTHREAD's 128-dword curve starts at 0x004636f0. Its three loads index [eax*4+0x004638ec] by
# -(volume * 128 / 100), so volume 100 reads the dword before the curve, which in this build is the
# linker's alignment fill between CHEATS's and MUSICTHREAD's blocks.
NATIVE_MUSIC_RANGE = (0x004636f0, 0x00463ad0)
MUSIC_CURVE_SIZE = 0x200
MUSIC_CURVE_BASE = 0x004638ec
MUSIC_CURVE_LOADS = (0x0040363f, 0x0040399b, 0x00403a21)
NATIVE_READONLY_DEFINITIONS = (
    (0x004626a8, 'LOCLIB', 'g_dKgPerPound', 8),
    (0x004626b0, 'LOCLIB', 'g_dCmPerInch', 8),
)


# These four records follow the racer pool pointers in RACERS's complete
# trailing allocation. All five callback fields remain relocatable.
NATIVE_RACER_TEMPLATES = (
    (0x00463ad8, 'g_adwAiBikeTemplate'),
    (0x00463b40, 'g_adwAiRiderTemplate'),
    (0x00463ba8, 'g_adwHumanBikeTemplate'),
    (0x00463c10, 'g_adwHumanRiderTemplate'),
)

# These eight definitions now share RACERS' complete trailing allocation.
# Pools/templates/stats/identity precede them; the three path literals follow
# with their native alignment. Shared name IDs retain public linkage.
NATIVE_RACE_SETUP_RANGE = (0x00464088, 0x004642d0)
NATIVE_RACE_SETUP_DEFINITIONS = (
    (0x00464088, 'RACERS', 'g_aAiStartGrid', 0x5b8, 0x80),
    (0x00464108, 'RACERS', 'g_aAiStartGridLevel5', 0x638, 0x80),
    (0x00464188, 'RACERS', 'g_anRacerNameLocaleIds', 0x6b8, 0x40),
    (0x004641c8, 'RACERS', 'g_abBikeTypeTable', 0x6f8, 0x50),
    (0x00464218, 'RACERS', 'g_aHumanStartGrid', 0x748, 0x40),
    (0x00464258, 'RACERS', 'g_aHumanStartGridOver4', 0x788, 0x40),
    (0x00464298, 'RACERS', 'g_pHumanStartGrid', 0x7c8, 0x04),
    (0x004642a0, 'RACERS', 'g_anAiThrottlePercent', 0x7d0, 0x14),
)

# Native four-byte string COMDATs, not eight-byte-aligned named arrays.
NATIVE_ASSET_LITERALS = (
    (0x004642b4, b'Data/\0', '??_C@_05MGPL@Data?1?$AA@'),
    (0x004642bc, b'BikeSpec\0', '??_C@_08OHJH@BikeSpec?$AA@'),
    (0x004642c8, b'.RSC\0', '??_C@_04POFJ@?4RSC?$AA@'),
)
NATIVE_ASSET_LITERAL_REFS = (
    (0x00405e32, 0x004642bc), (0x00405e38, 0x004642b4), (0x00405e3f, 0x004642c8),
    (0x00441778, 0x004642b4), (0x0044177e, 0x004642c8),
    (0x00448fa0, 0x004642c8), (0x00448faa, 0x004642b4), (0x00448fcf, 0x004642b4),
    (0x0044a3d8, 0x004642b4), (0x0044a3dd, 0x004642c8),
)

# RIVALAI's speed percentages precede its two attack lookups. The following
# nitro parameters and four cross-street run lengths retain native placement.
# The earlier dispatch table is still eight bytes late; do not fill that gap.
NATIVE_AI_RANGE = (0x004659b0, 0x00465a44)
NATIVE_AI_DEFINITIONS = (
    (0x004659b0, 'RIVALAI', 'g_anOpponentSpeedTable', 0x00, 0x50),
    (0x00465a00, 'RIVALAI', 'g_anAttackDamageScale', 0x50, 0x10),
    (0x00465a10, 'RIVALAI', 'g_anAttackChanceByLevel', 0x60, 0x14),
    (0x00465a28, 'AISTATE', 'g_anNitroParams', 0x00, 0x18),
    (0x00465a40, 'ROADSIDESPRITE', 'g_abCrossStreetRunLengths', 0x00, 0x04),
)
# ROADSIDESPRITE's six-point arch outline starts eight-byte aligned after the run lengths, and ROADEDGE's portal
# segment follows its last point, so DECOMPRESS's two literals sit at retail. SetupTileView and
# EmitTunnelPortalQuads address only the arch's inner values, from 0x00465a54; pin every operand into the stretch.
NATIVE_TUNNEL_ARCH_DEFINITIONS = (
    (0x00465a48, 'g_aptTunnelArchProfile', 0x08, 0x30),
    (0x00465a78, 'g_nTunnelPortalSegmentZ', 0x38, 0x04),
)
NATIVE_TUNNEL_ARCH_REFS = (
    (0x0040d4b5, 0x00465a58), (0x0040d4e1, 0x00465a58), (0x0040d50a, 0x00465a60), (0x0040d534, 0x00465a60),
    (0x0040d5c1, 0x00465a60), (0x0040d5e9, 0x00465a60), (0x0040d60c, 0x00465a58), (0x0040d62f, 0x00465a58),
    (0x0040d726, 0x00465a78), (0x0040d744, 0x00465a5c), (0x0040d74a, 0x00465a54), (0x0040d751, 0x00465a78),
    (0x0040d767, 0x00465a58), (0x00444b22, 0x00465a58), (0x00444b56, 0x00465a68), (0x00444b68, 0x00465a54),
    (0x00444b96, 0x00465a74), (0x0040e460, 0x00465a7c), (0x0040e560, 0x00465ac0),
)
# The polygon clipper's block in HUDDRAW holds the back-buffer lock byte, both start-corner maps and the mask in
# retail order, and FillFlatColorQuad's five next-corner literals end HUDDRAW's literals, after its own path strings.
NATIVE_POLYGON_DEFINITIONS = (
    (0x00475620, 'g_bBackBufferDDLocked', 0x00, 1),
    (0x00475628, 'g_abTopEdgeStartCorner', 0x08, 16),
    (0x00475638, 'g_abTopEdgeStartCornerReversed', 0x18, 16),
    (0x00475648, 'g_dwFlatPolygonMask', 0x28, 4),
)
NATIVE_POLYGON_LITERALS = (0x0047564c, 0x00475658, 0x00475664, 0x00475670, 0x0047567c)
NATIVE_POLYGON_REFS = (
    (0x00423736, 0x00475648), (0x00423749, 0x00475648), (0x00423757, 0x00475648), (0x0042376a, 0x00475648),
    (0x0044c78b, 0x00475620), (0x0044c7a5, 0x00475620), (0x0044d137, 0x00475638), (0x0044d141, 0x00475628),
    (0x0044d31f, 0x00475620), (0x0044d34f, 0x00475620), (0x0044d365, 0x00475620), (0x0044d459, 0x00475648),
    (0x0044d6c8, 0x0047567c), (0x0044d6e3, 0x00475670), (0x0044d6fe, 0x00475664), (0x0044d718, 0x00475658),
    (0x0044d722, 0x0047564c),
)
# Definitions moved next to their retail predecessors, in retail order. Every matched data entry in
# each interval sits at its retail address; the last interval lands because the game data ends at
# retail's 0x00476d10, so DCL and the C runtime keep their own alignment after it.
NATIVE_PLACEMENT_RANGES = (
    (0x004642d0, 0x004642dc, 4),
    (0x004642e8, 0x004643f8, 8),
    (0x00464410, 0x00466664, 38),
    (0x00466674, 0x00467608, 41),
    (0x00467614, 0x00467764, 21),
    (0x00467aa0, 0x00467e30, 26),
    (0x00467e34, 0x00467ec0, 8),
    (0x004688c0, 0x00468ec8, 87),
    (0x00468ee0, 0x00468f30, 7),
    (0x00468f58, 0x0046d640, 280),
    (0x0046d648, 0x0046dd18, 124),
    (0x0046ddac, 0x0046e0dc, 14),
    (0x0046e0e4, 0x00475438, 198),
    (0x00475488, 0x004754b0, 3),
    (0x004754d0, 0x00478e88, 210),
)

# Byte-identical retail images over the stretches placed in retail object and literal order: the pace, cop and
# AI-dispatch run, the input image's tail with the TAPI head and text, RACESTART to ROOTWINDOW's font names, the
# serial unit through the MIDI image, the copyright through the HUD, and the process data through the runtime's
# start. Each range stops short of a displaced entry or holder.
NATIVE_PLACED_IMAGES = (
    (0x004642e8, 0x00464410),
    (0x00464410, 0x00466666),
    (0x00466674, 0x0046776b),
    (0x00467ab1, 0x004688c0),
    (0x004688c0, 0x00468ed9),
    (0x00468ee0, 0x00468f4c),
    (0x00468f58, 0x0046d648),
    (0x0046d648, 0x0046d990),
    (0x0046ddac, 0x0046df58),
    (0x0046df65, 0x0046e078),
    (0x0046e0e4, 0x00475358),
    (0x00475488, 0x00478e9f),
)

# Existing viewport storage no longer trails the tile pool, and HUDDRAW owns
# its earlier mask/corner map. These recovered images include traffic callback
# pointers, all five lookup tables and the version literal's relocated pointer.
# They include the zero placeholder at 0x00475760 and exclude the pending-light
# id at 0x00475764.
NATIVE_LATE_IMAGES = (
    (0x00475698, 0x00475764),
    (0x00475768, 0x00476d10),
)

# Results controls precede the shared MENU state, while the Badloc literal
# follows ROOTWINDOW's other font names. Both complete images are native.
NATIVE_MENU_IMAGES = (
    (0x0046a668, 0x0046b024),
    (0x0046b214, 0x0046b294),
)

NATIVE_SCREEN_TABLE_IMAGE = (0x00468f50, 0x0046b024)
NATIVE_SCREEN_TABLE_DEFINITIONS = (
    (0x00468f50, 'g_nSplashScrollStep', 4),
    (0x00468f58, 'g_adwTrackLengths', 25 * 4),
    (0x00468fc0, 'g_adwBikePrices', 15 * 4),
    (0x00469000, 'g_awStartingCash', 9 * 2),
    (0x00469018, 'g_mainMenuControls', 4 * 0x38),
    (0x004690f8, 'g_TrackPickerKlubControl', 0x38),
    (0x00469130, 'g_TrackPickerRestroomControl', 0x38),
    (0x00469168, 'g_TrackPickerDisconnectControl', 0x38),
    (0x004691a0, 'g_trackPickerControls', 6 * 0x38),
    (0x004692f0, 'g_characterPickerControls', 9 * 0x38),
    (0x004694e8, 'g_streetControls', 3 * 0x38),
    (0x00469590, 'g_klubControls', 7 * 0x38),
    (0x00469718, 'g_olleysControls', 7 * 0x38),
    (0x004698a0, 'g_ratShowroomControls', 6 * 0x38),
    (0x004699f0, 'g_sportShowroomControls', 6 * 0x38),
    (0x00469b40, 'g_superShowroomControls', 6 * 0x38),
    (0x00469c90, 'g_bikeShowcaseControls', 7 * 0x38),
    (0x00469e18, 'g_schmoozeControls', 2 * 0x38),
    (0x00469e88, 'g_SplashControl', 0x38),
    (0x00469ec0, 'g_LoadingControl', 0x38),
    (0x00469ef8, 'g_WreckResultControl', 0x38),
    (0x00469f30, 'g_BustResultControl', 0x38),
    (0x00469f68, 'g_WinResultControl', 0x38),
    (0x00469fa0, 'g_LoseResultControl', 0x38),
    (0x00469fd8, 'g_ResultMessageControl', 0x38),
    (0x0046a010, 'g_resultsControls', 16 * 0x38),
    (0x0046a390, 'g_aMenuScreens', 36 * 0x14),
    (0x0046a660, 'g_dwCurrentScreen', 4),
    (0x0046a668, 'g_DialogTextParams', 20),
    (0x0046a680, 'g_aSchmoozeDrawFlags', 24 * 4),
    (0x0046a6e0, 'g_aSchmoozeLines', 560 * 2),
    (0x0046ab40, 'g_dwChatCount', 4),
    (0x0046ab44, 'g_abSchmoozeAttitudeIndex', 4),
    (0x0046ab48, 'g_aRaceResults', 15 * 0x4c),
    (0x0046afc0, 'g_szEmptyTimeText', 13),
    (0x0046afd0, 'g_hSpaceDownButton', 4),
    (0x0046afd4, 'g_hReturnDownButton', 4),
    (0x0046afd8, 'g_hEscapeDownButton', 4),
    (0x0046afdc, 'g_bOpponentListScroll', 1),
    (0x0046afe0, 'g_bReshowDialogOnPaint', 1),
    (0x0046afe4, 'g_nMenuJoyRepeatX', 4),
    (0x0046afe8, 'g_nMenuJoyRepeatY', 4),
    (0x0046afec, 'g_bAttractRaceTurn', 1),
    (0x0046aff0, 'g_nAttractCourse', 4),
    (0x0046aff4, 'g_pChatCursor', 4),
    (0x0046aff8, 'g_bChatEntryActive', 1),
    (0x0046affc, 'g_bChatEscapeConsumed', 1),
    (0x0046b000, 'g_SplashClipRect', 16),
    (0x0046b010, 'g_SplashTextParams', 20),
)

NATIVE_RESTROOM_IMAGE = (0x00473598, 0x00474682)
NATIVE_RESTROOM_DEFINITIONS = (
    (0x00473598, 'g_pRestroomEnableMasks', 8 * 4),
    (0x004735b8, 'g_bSaveDialogUsed', 1),
    (0x004735c0, 'g_popupGameMode', 4 * 0x38),
    (0x004736a0, 'g_popupPlayerLevel', 6 * 0x38),
    (0x004737f0, 'g_popupPlayerName', 2 * 0x38),
    (0x00473860, 'g_restroomControls', 13 * 0x38),
    (0x00473b38, 'g_popupSongsHammerbox', 3 * 0x38),
    (0x00473be0, 'g_popupSongsMonsterMagnet', 2 * 0x38),
    (0x00473c50, 'g_popupSongsPaw', 4 * 0x38),
    (0x00473d30, 'g_popupSongsSoundgarden', 5 * 0x38),
    (0x00473e48, 'g_popupSongsSwervedriver', 3 * 0x38),
    (0x00473ef0, 'g_popupSongsTherapy', 3 * 0x38),
    (0x00473f98, 'g_apszJukeboxClips', 8),
    (0x00473fa0, 'g_popupVideos', 3 * 0x38),
    (0x00474048, 'g_jukeboxControls', 9 * 0x38),
    (0x00474240, 'g_popupRaceResolution', 4 * 0x38),
    (0x00474320, 'g_popupBikerResolution', 3 * 0x38),
    (0x004743c8, 'g_popupVideoMode', 4 * 0x38),
    (0x004744a8, 'g_graphicsControls', 8 * 0x38),
    (0x00474668, 'g_nRestroomControlCount', 4),
    (0x0047466c, 'g_nJukeboxControlCount', 4),
    (0x00474670, 'g_nGraphicsControlCount', 4),
    (0x00474674, 'g_szSaveFileExtension', 4),
    (0x00474678, 'g_szMusicVideoLabelFormat', 10),
)

# Settings, process words, surface/session slots, dial-up table and startup
# defaults form one native image. Check individual widths and the owner as well as
# the full image, so widened flags or synthetic padding cannot stand in for it.
NATIVE_VIDEO_STATE_IMAGE = (0x00475370, 0x004754d0)
NATIVE_SETTINGS_DEFINITIONS = (
    (0x00475370, 'g_nSelectedMusicGroup', 4),
    (0x00475374, 'g_dwCurrentSongIndex', 4),
    (0x00475378, 'g_pLocaleStrings', 4),
    (0x0047537c, 'g_bDataNotOnCdRom', 1),
    (0x00475380, 'g_bHiRes', 1),
    (0x00475384, 'g_bHiResBikers', 1),
    (0x00475388, 'g_bHiResCars', 1),
    (0x0047538c, 'g_dwVideoMode', 4),
    (0x004753cc, 'g_bPreferVxdAllocation', 1),
    (0x004753d0, 'g_bMapFamiliesArchive', 1),
    (0x004753d4, 'g_bReadWholeFamiliesArchive', 1),
    (0x004753d8, 'g_hInstance', 4),
    (0x004753dc, 'g_dwMainWindow', 4),
    (0x004753e0, 'g_nDialogCursorDepth', 1),
    (0x004753e8, 'g_liPerfFrequency', 8),
    (0x004753f0, 'g_dwMainThreadId', 4),
    (0x004753f4, 'g_dwMusicThreadId', 4),
    (0x004753f8, 'g_pBackBuffer', 4),
    (0x004753fc, 'g_pOverlaySurface', 4),
    (0x00475400, 'g_pPrimarySurface', 4),
    (0x00475404, 'g_pMenuFrontSurface', 4),
    (0x00475408, 'g_pPrimaryDDSurface', 4),
    (0x0047540c, 'g_pAttachedBackBuffer', 4),
    (0x00475410, 'g_pBackBufferDDSurface', 4),
    (0x00475414, 'g_pMeterSurface', 4),
    (0x00475418, 'g_pSceneSurface2', 4),
    (0x0047541c, 'g_pSceneSurface3', 4),
    (0x00475420, 'g_pHudSurface', 4),
    (0x00475424, 'g_pScreenPalette', 4),
    (0x00475428, 'g_dwSessionCounter', 1),
    (0x0047542c, 'g_bCheckDialup', 1),
    (0x00475430, 'g_dwDefaultNetworkTimeout', 4),
    (0x00475434, 'g_bShowSplashOnce', 1),
    (0x00475438, 'g_aDialupDialogLayout', 80),
    (0x00475488, 'g_bIntroPending', 1),
    (0x00475490, 'g_szTextDllPath', 25),
    (0x004754b0, 'g_abGameConfig', 32),
)

# Three native course/cache words and the zero word between them, now in
# COURSETREE's complete 0x40-byte allocation with the unknown gap and terminators.
NATIVE_COURSE_CACHE_DEFINITIONS = (
    (0x00475330, 'g_pCourseSgsChunk', 0x00, 0),
    (0x00475334, 'g_pCourseNodChunk', 0x04, 0),
    (0x00475338, 'DAT_00475338', 0x08, 0),
    (0x0047533c, 'g_pMafStreamConfig', 0x0c, 0),
)
# The terminator nodes follow the course/cache slots and their unchanged zero gap.
# LINK drops the tree builders and keeps these unreferenced nodes: address, name, offset, type and flags.
COURSE_TERMINATOR_NODES = (
    (0x00475360, 'g_BranchStartNode', 0x30, (3, 0)),
    (0x00475368, 'g_BranchEndNode', 0x38, (4, 0)),
)

# The light-resource allocation includes its internal alignment gaps, both
# relocatable set callbacks and TRAFFICLIGHT's light template after them.
NATIVE_LIGHT_RESOURCE_DEFINITIONS = (
    ('g_pTrafficLightPool', 0x00, 4), ('g_pTrafficLightSetPool', 0x04, 4),
    ('g_pTrafficLightPoleShape', 0x08, 4), ('g_apTrafficLightLampShape', 0x10, 12),
    ('g_aTrafficLightKindFlags', 0x20, 16), ('g_adwTrafficLightSetTemplate', 0x30, 28),
    ('g_adwTrafficLightTemplate', 0x50, 28),
)

# The former mixed holder is partitioned by proven readers/writers. Check the
# actual owner, full allocation (including internal gaps), PDB widths and retail
# addresses, not only the final EXE hash. All these initializers are relocation-free.
NATIVE_OWNER_ALLOCATIONS = (
    ('FIXMATH', 0x00475768, 0x1491, (
        ('g_anQuarterSine', 0x0000, 0x1000), ('g_abArcTanTable', 0x1000, 257),
        ('g_abTangentBelow45', 0x1108, 128), ('g_anTangentFrom45', 0x1188, 129 * 4),
        ('g_abFloorLog2', 0x1390, 257),
    )),
    ('RACEINPUT', 0x00476c00, 0xb4, (
        ('g_aControlActions', 0, 19 * 8), ('g_bJoystickEnabled', 0x98, 1),
        ('g_adwJoyHatAngles', 0xa0, 16), ('DAT_00476cb0', 0xb0, 4),
    )),
    ('DISPCEL', 0x00476cb4, 1, (('g_bRenderPoolReady', 0, 1),)),
    ('TRAFFIC', 0x00475760, 6, (('DAT_00475760', 0, 4), ('g_wPendingLightId', 4, 2))),
    ('TILESTATE', 0x00476cb8, 0x34, (
        ('g_adwTilePlacementTemplate', 0, 7 * 4), ('g_bForkBranchLatched', 0x1c, 1),
        ('g_nMafPrefetchMargin', 0x20, 4), ('g_bTileRenderingReady', 0x24, 1),
        ('g_pTileTreeRoot', 0x28, 4), ('g_nLatchedForkBranch', 0x2c, 4), ('g_pTilePool', 0x30, 4),
    )),
    ('COURSE', 0x0046e0dc, 7, (('g_szGlobalArchiveName', 0, 7),)),
    # BIKEMOVE's racer, cop-name, pace and rejoin state opens the allocation its cop templates continue.
    ('BIKEMOVE', 0x004642d0, 0x3c, (
        ('DAT_004642d0', 0, 4), ('g_nMaxRacerCount', 4, 4),
        ('g_pPlayerRacer', 8, 4), ('g_pCopRacer', 12, 4),
        ('g_bCopNameIndex', 0x10, 1), ('g_nNextPaceFrame', 0x14, 4),
        ('g_anPaceDeltaAhead', 0x18, 12), ('g_anPaceDeltaBehind', 0x28, 12),
        ('g_nRejoinSpeedAheadPercent', 0x34, 4), ('g_nRejoinSpeedBehindPercent', 0x38, 4),
    )),
)

# Complete measured allocations, including compiler alignment gaps and the shared
# biker extension now held with LEVELRENDER's depth/rail tables. All initializers
# are relocation-free.
NATIVE_JOINED_ALLOCATIONS = (
    ('ROADSIDESPRITE', 0x00465a40, 0x3c, 8, (
        ('g_abCrossStreetRunLengths', 0, 4), ('g_aptTunnelArchProfile', 8, 48),
        ('g_nTunnelPortalSegmentZ', 0x38, 4),
    )),
    ('GAMETICK', 0x00475610, 8, 4, (
        ('g_nTwoTickCountdown', 0, 4), ('g_nThreeTickCountdown', 4, 4),
    )),
    ('LEVELRENDER', 0x0046f090, 0x44b0, 8, (
        ('g_szBikerFileExt', 0, 5), ('g_anPerspectiveScale', 8, 0x4400),
        ('g_bNearForkBranch', 0x4408, 1), ('g_bDepthRampReady', 0x440c, 1),
        ('g_anDepthRampBase', 0x4410, 34 * 4),
        ('g_abRailedPaintOrderRight', 0x4498, 8), ('g_abRailedPaintOrderCentered', 0x44a0, 8),
        ('g_abRailedPaintOrderLeft', 0x44a8, 8),
    )),
)

# Drive-root template, loader-thread id and the complete request-ring/stream
# image are native. MAF's loader-thread id and request-ring words share one
# .data allocation, followed by GAMETICK's tick countdowns and SCENEPROJ's
# sprite width, in retail order.
NATIVE_MAF_STATE_IMAGE = (0x004755e8, 0x0047561c)
NATIVE_MAF_STATE_DEFINITIONS = (
    (0x004755e8, 'CDPATH', 'g_szDriveRootTemplate', 0, 4, 4),
    (0x004755ec, 'MAF', 'g_dwMafLoaderThreadId', 0, 4, 0x22),
    (0x004755f0, 'MAF', 'g_dwMafRequestWrite', 0x04, 4, 0x22),
    (0x004755f4, 'MAF', 'g_dwMafRequestRead', 0x08, 4, 0x22),
    (0x004755f8, 'MAF', 'g_nMafStreamCount', 0x0c, 4, 0x22),
    (0x004755fc, 'MAF', 'g_nMafSeekError', 0x10, 4, 0x22),
    (0x00475600, 'MAF', 'g_pMafRootFamily', 0x14, 4, 0x22),
    (0x00475604, 'MAF', 'g_pMafScratchBuffer', 0x18, 4, 0x22),
    (0x00475608, 'MAF', 'g_szMafLoaderEventName', 0x1c, 6, 0x22),
    (0x00475610, 'GAMETICK', 'g_nTwoTickCountdown', 0x00, 4, 8),
    (0x00475614, 'GAMETICK', 'g_nThreeTickCountdown', 0x04, 4, 8),
    (0x00475618, 'SCENEPROJ', 'g_nAutoScaleSpriteWidth', 0x00, 4, 4),
)

# Existing displaced objects retain their true widths, initial contents and
# native COFF allocation. None becomes padding for the process-word recovery.
PROCESS_DISPLACED_DEFINITIONS = (
    (0x00466674, 'VIEWWIDTH', 'g_nViewportBaseWidth', 0, 4, 12),
    (0x00466678, 'VIEWWIDTH', 'g_nViewHeight', 4, 4, 12),
    (0x0046667c, 'VIEWWIDTH', 'g_nViewWidth', 8, 4, 12),
    (0x00466680, 'RENDERLIST', 'g_dwRaceLoopActive', 0, 4, 12),
    (0x004754d0, 'GAMEFREE', 'g_wDotPath', 0x160, 2, 0x162),
)

# Native audio flags/queue words and sample literals, scheduler words, and the
# complete rider animation image through the traffic prefix. The zero placeholders
# at 0x0046d990, 0x0046dcc0 and 0x0046dcd4 match retail.
NATIVE_SOUND_ANIMATION_IMAGES = (
    (0x0046d978, 0x0046dce4),
    (0x004746b8, 0x00474d98),
)
NATIVE_SOUND_DEFINITIONS = (
    (0x0046d978, 'g_bNitroEngineLoop', 1),
    (0x0046d97c, 'g_bPlayerInTunnel', 1),
    (0x0046d980, 'g_dwFinishYellSounded', 4),
    (0x0046d984, 'g_dwAudioQueueCount', 4),
    (0x0046d988, 'g_dwAudioQueueWriteCursor', 4),
    (0x0046d98c, 'g_dwAudioQueueReadCursor', 4),
    (0x0046d990, 'DAT_0046d990', 4),
    (0x0046d994, 'g_bRiderSlideLooping', 4),
    (0x0046d998, 'g_bSirenActive', 4),
    (0x0046d99c, 'g_bSirenFast', 4),
    (0x0046d9a0, 'g_nSirenPhaseFrames', 4),
    (0x0046d9a4, 'g_bSirenPhaseEnding', 4),
    (0x0046d9a8, 'g_nLastPlayerMountState', 4),
)
NATIVE_SCHEDULER_DEFINITIONS = (
    (0x0046dcc0, 'OBJSCHED', 'DAT_0046dcc0', 0, 4, 32),
    (0x0046dcc4, 'OBJSCHED', 'g_nVisibleEntityCount', 4, 4, 32),
    (0x0046dcc8, 'OBJSCHED', 'g_pEntityList', 8, 4, 32),
    (0x0046dccc, 'OBJSCHED', 'g_nFrameTally', 12, 4, 32),
    (0x0046dcd0, 'OBJSCHED', 'g_nLastFrameTally', 16, 4, 32),
    (0x0046dcd4, 'OBJSCHED', 'DAT_0046dcd4', 20, 4, 32),
    (0x0046dcd8, 'OBJSCHED', 'DAT_0046dcd8', 24, 4, 32),
    (0x0046dcdc, 'OBJSCHED', 'DAT_0046dcdc', 28, 4, 32),
    (0x0046dce0, 'BIKEPHYSICS', 'g_nBalanceLossTicks', 0, 4, 0xcc),
)
# All six 256-byte maps are native. Their initial inter-map zero image is
# supplied by existing independent state words, not by widened arrays.
NATIVE_INPUT_IMAGES = ((0x00465ae0, 0x00465fe8), (0x00465fe8, 0x00466610), (0x00466610, 0x00466672))
INPUT_DATA_DEFINITIONS = (
    (0x00465ae0, 'INPUT', 'g_inputControls', 0x000, 22 * 0x38, 0xb92),
    (0x00465fb0, 'INPUT', 'g_nInputControlCount', 0x4d0, 4, 0xb92),
    (0x00465fb8, 'INPUT', 'g_aControlBindings', 0x4d8, 40, 0xb92),
    (0x00465fe0, 'INPUT', 'g_abJoystickPresent', 0x500, 2, 0xb92),
    (0x00465fe8, 'INPUT', 'g_aKeymapEnglish', 0x508, 256, 0xb92),
    (0x004660f0, 'INPUT', 'g_aKeymapGerman', 0x610, 256, 0xb92),
    (0x004661f8, 'INPUT', 'g_aKeymapFrench', 0x718, 256, 0xb92),
    (0x00466300, 'INPUT', 'g_aKeymapItalian', 0x820, 256, 0xb92),
    (0x00466408, 'INPUT', 'g_aKeymapSpanish', 0x928, 256, 0xb92),
    (0x00466510, 'INPUT', 'g_aKeymapFinnish', 0xa30, 256, 0xb92),
    (0x00466618, 'INPUT', 'g_aKeyboardDefaultBindings', 0xb38, 22, 0xb92),
    (0x00466630, 'INPUT', 'g_aJoystickDefaultBindings', 0xb50, 22, 0xb92),
    (0x00466648, 'INPUT', 'g_szControlRegistryValue', 0xb68, 9, 0xb92),
    (0x00466654, 'INPUT', 'g_szIntFormat', 0xb74, 3, 0xb92),
    (0x00466658, 'INPUT', 'g_szArrowDown', 0xb78, 2, 0xb92),
    (0x0046665c, 'INPUT', 'g_szArrowUp', 0xb7c, 2, 0xb92),
    (0x00466660, 'INPUT', 'g_szArrowRight', 0xb80, 2, 0xb92),
    (0x00466664, 'INPUT', 'g_szArrowLeft', 0xb84, 2, 0xb92),
    (0x00466668, 'INPUT', 'g_szSpace', 0xb88, 2, 0xb92),
    (0x0046666c, 'INPUT', 'g_szBindingSeparator', 0xb8c, 3, 0xb92),
    (0x00466670, 'INPUT', 'g_szHotkeyPrefix', 0xb90, 2, 0xb92),
)
# The racer index and the course index in the byte after it: one two-byte object in RACEFADE, the only storage for
# both. RACESELECT.H aliases the two names to its elements.
RACE_SELECTION = (0x00467a6c, 'RACEFADE', 'g_abRaceSelection', 2)

NATIVE_TAPI_IMAGES = ((0x004666dc, 0x00467308), (0x00467358, 0x00467544),
                      (0x00467548, 0x00467607), (0x00467608, 0x00467611), (0x00467618, 0x0046762b))
NATIVE_TAPI_DEFINITIONS = (
    (0x004666dc, 'TAPISESSION', 'g_bTelephonyInit', 0x14, 4, 0xf4d),
    (0x004666e0, 'TAPISESSION', 'g_nLineInitBusy', 0x18, 4, 0xf4d),
    (0x004666e4, 'TAPISESSION', 'g_nTelephonyActive', 0x1c, 4, 0xf4d),
    (0x004666e8, 'TAPISESSION', 'g_hCall', 0x20, 4, 0xf4d),
    (0x004666ec, 'TAPISESSION', 'g_hLine', 0x24, 4, 0xf4d),
    (0x004666f0, 'TAPISESSION', 'g_dwLineDeviceId', 0x28, 4, 0xf4d),
    (0x004666f4, 'TAPISESSION', 'g_dwLineApiVersion', 0x2c, 4, 0xf4d),
    (0x004666f8, 'TAPISESSION', 'g_nCallState', 0x30, 4, 0xf4d),
    (0x00466700, 'TAPISESSION', 'g_szPhoneAddress', 0x38, 1024, 0xf4d),
    (0x00466b00, 'TAPISESSION', 'g_szDisplayableNumber', 0x438, 1024, 0xf4d),
    (0x00466f00, 'TAPISESSION', 'g_szDialableNumber', 0x838, 1024, 0xf4d),
    (0x00467300, 'TAPISESSION', 'g_nCallConnected', 0xc38, 4, 0xf4d),
    (0x00467304, 'TAPISESSION', 'g_hLineDevConfig', 0xc3c, 4, 0xf4d),
    (0x00467308, 'TAPISESSION', 'g_aDialTokens', 0xc40, 80, 0xf4d),
    (0x00467358, 'TAPISESSION', 'g_aDialDialogLayout', 0xc90, 384, 0xf4d),
    (0x004674d8, 'TAPISESSION', 'g_aAnswerDialogLayout', 0xe10, 96, 0xf4d),
    (0x00467538, 'TAPISESSION', 'DAT_00467538', 0xe70, 4, 0xf4d),
    (0x0046753c, 'TAPISESSION', 'g_nUseCanonicalNumber', 0xe74, 4, 0xf4d),
    (0x00467540, 'TAPISESSION', 'g_nNetworkDialogAccepted', 0xe78, 4, 0xf4d),
    (0x00467548, 'TAPISESSION', 'g_aPhonebookDialogLayout', 0xe80, 176, 0xf4d),
    (0x004675f8, 'TAPISESSION', 'g_szDataModemClass', 0xf30, 15, 0xf4d),
    (0x00467608, 'TAPISESSION', 'g_szTapiAppName', 0xf40, 9, 0xf4d),
    (0x00467614, 'TAPISESSION', 'g_szEmpty', 0xf4c, 1, 0xf4d),
)
TAPI_TEXT_DEFINITIONS = (
    (0x004676ac, 'TAPIKEY', 'g_szRegTapi', 0, 5, 5),
)

# Eleven song literals, two state words, three tables and five path/name literals
# form one native MIDI image. The sound-bank clown slot intentionally repeats
# Grunge5; it must not become the Klown entry used by the two song tables.
NATIVE_MIDI_IMAGE = (0x0046d894, 0x0046d978)
NATIVE_MIDI_DEFINITIONS = (
    (0x0046d900, 'g_dwAweDeviceOpen', 0x00, 4),
    (0x0046d904, 'g_pMidiSong', 0x04, 4),
    (0x0046d908, 'g_apszCourseMidiNames', 0x08, 24),
    (0x0046d920, 'g_apszCourseAweMidiNames', 0x20, 24),
    (0x0046d938, 'g_apszCourseSoundBankNames', 0x38, 24),
)

# The rotations preserve these existing objects, not replacement padding.
RACE_DISPLACED_DEFINITIONS = (
    (0x0046dd28, 'BIKEPHYSICS', 'g_anRoughSteerScale', 0x48, 128, 0xcc),
    (0x0046dda8, 'BIKEPHYSICS', 'DAT_0046dda8', 0xc8, 4, 0xcc),
    (0x0046ddd4, 'RACEREPLICATION', 'g_bRacerTableReady', 0, 1, 12),
)

# Complete traffic archive/count/request/sequence image and native pooled paths.
# DAT_00474d98 stays a real zero-word placeholder; the gap after it is alignment.
NATIVE_CAR_ART_IMAGE = (0x00474d88, 0x00474f48)
NATIVE_CAR_ART_ALLOCATION = 0x19c
NATIVE_CAR_ART_DEFINITIONS = (
    (0x00474d88, 'g_nTrafficTypeCount', 0x00, 1),
    (0x00474d8c, 'g_pTrafficArchive', 0x04, 4),
    (0x00474d90, 'DAT_00474d90', 0x08, 8),
    (0x00474d98, 'DAT_00474d98', 0x10, 4),
    (0x00474da0, 'g_TrafficAnimRequestCars', 0x18, 8),
    (0x00474da8, 'g_TrafficAnimRequestCar1', 0x20, 8),
    (0x00474db0, 'g_TrafficAnimRequestCar2', 0x28, 128),
    (0x00474e30, 'g_aTrafficAnimSlotTriples', 0xa8, 180),
    (0x00474ee8, 'g_apTrafficAnimSlots', 0x160, 60),
)
NATIVE_CAR_LITERALS = (
    (0x00474f24, b'Data/Cars/\0', '??_C@_0L@NPFP@Data?1Cars?1?$AA@'),
    (0x00474f30, b'Data/Cars/Hi\0', '??_C@_0N@NFCE@Data?1Cars?1Hi?$AA@'),
    (0x00474f40, b'.CAR\0', '??_C@_04MJDO@?4CAR?$AA@'),
)
NATIVE_CAR_LITERAL_REFS = (
    (0x0044660f, 0x00474f40), (0x00446614, 0x00474f30),
    (0x00446624, 0x00474f40), (0x00446629, 0x00474f24),
)

# The intact identity table moves away without resizing it. Existing scalar
# definitions, not filler, recover the highly referenced count/pointer block
# and transport selector. The displaced racer-index byte holds the word before
# the count; RACEOWNERS defines the cop-announcement byte at its retail address.
NATIVE_SCALAR_IMAGES = ((0x004642d4, 0x004642e0), (0x0046c4cc, 0x0046c4d0))
NATIVE_SCALAR_DEFINITIONS = (
    (0x004642d4, 'BIKEMOVE', 'g_nMaxRacerCount', 4, 5852),
    (0x004642d8, 'BIKEMOVE', 'g_pPlayerRacer', 8, 5852),
    (0x004642dc, 'BIKEMOVE', 'g_pCopRacer', 12, 5852),
    (0x0046c4cc, 'SESSION', 'g_nNetworkTransport', 0x84, 0xac0),
)

# The first uninitialized block: every object's .bss in link order, all at retail's addresses. The src/bss
# placeholders hold bytes retail leaves untouched.
NATIVE_BSS_RANGE = (0x00479310, 0x0049e678, 316)
# The error-name routine's function-static buffer. LINK drops the routine and keeps its 32 uninitialized bytes,
# linked where retail leaves 32 bytes untouched after RENDERLIST's block: address, size, owning object.
ERROR_NAME_BUFFER = (0x00481ff8, 32, 'DDERRNAME.obj')
BSS_PLACEHOLDERS = (
    ('CHARPICKBSS', 'g_abUnused497058', 0x00497058, 4),
    ('UNUSED497060', 'g_abUnused497060', 0x00497060, 48),
    ('UNUSED497658', 'g_abUnused497658', 0x00497658, 16),
)

# The second uninitialized block: C communals, which LINK lays out object by object in reverse link order, all
# at retail's addresses. The src/common placeholders hold bytes retail leaves untouched; COMMON_KEEP in the
# Makefile keeps them, since -OPT:REF drops a communal that nothing references.
NATIVE_COMMON_RANGE = (0x0049e810, 0x004c80a8, 263)
COMMON_PLACEHOLDERS = (
    ('TRAFFICCOMMON5', 'g_abUnused4b7ea8', 0x004b7ea8, 8),
    ('MIDIPLAYCOMMON', 'g_abUnused4c4040', 0x004c4040, 32),
    ('UNUSED4C802C', 'g_abUnused4c802c', 0x004c802c, 4),
    ('SOUNDCOMMON', 'g_abUnused4c8040', 0x004c8040, 32),
    ('MUSICTHREADCOMMON', 'g_abUnused4c8068', 0x004c8068, 8),
    ('UNUSED4C8070', 'g_abUnused4c8070', 0x004c8070, 8),
    ('MUSICSTARTCOMMON', 'g_abUnused4c8080', 0x004c8080, 8),
    ('RACESOUNDCOMMON', 'g_abUnused4c8090', 0x004c8090, 20),
)

# Whole symbol inventories of the joined storage holders, in native memory
# order. Addresses and declared widths also fix their internal gaps.
NATIVE_JOINED_COMMON_DEFINITIONS = (
    ('TRAFFICCOMMON5', (
        ('g_bTrafficSpacingSetting', 0x004b7ea0, 1), ('g_nForwardTrafficSpeed', 0x004b7ea4, 4),
        ('g_abUnused4b7ea8', 0x004b7ea8, 8),
    )),
    ('MIDIPLAYCOMMON', (
        ('g_abUnused4c4040', 0x004c4040, 32), ('g_SoundEffectTable', 0x004c4060, 0x115),
    )),
    ('SOUNDCOMMON', (
        ('g_pMusicPrimaryFormat', 0x004c8030, 4), ('g_abUnused4c8040', 0x004c8040, 32),
    )),
    ('MUSICTHREADCOMMON', (
        ('g_pMusicPrimaryBuffer', 0x004c8060, 4), ('g_abUnused4c8068', 0x004c8068, 8),
    )),
    ('MUSICSTARTCOMMON', (
        ('g_bDirectSoundReady', 0x004c8078, 4), ('g_hMusicStreamThread', 0x004c807c, 4),
        ('g_abUnused4c8080', 0x004c8080, 8),
    )),
    ('RACESOUNDCOMMON', (
        ('g_pRacePrimaryFormat', 0x004c8088, 4), ('g_abUnused4c8090', 0x004c8090, 20),
    )),
)

NATIVE_AI_REFS = (
    (0x0040890d, 0x004659d4),  # signed distance indexes from speed table element nine
    (0x00409b0d, 0x00465a00),  # attack-kind damage scale
    (0x0040936a, 0x00465a10),  # player-level attack threshold
)

# Original address, native owner, C identifier, physical size, and COFF storage.
# Common symbols and C++ .bss definitions both have no initializer payload.
NATIVE_ZERO_DEFINITIONS = (
    (0x0047ea88, 'RACERSBSS', 'g_abHuffmanWorkspace', 0x3134, '.bss'),
    (0x00481bbc, 'RACERSBSS', 'g_dwDecompressReadCount', 4, '.bss'),
    (0x00481bc0, 'BINDUIBSS', 'g_dwDecompressReadWrapPoint', 4, '.bss'),
    (0x00481bc8, 'BINDUIBSS', 'g_aszControlLabels', 0x240, '.bss'),
    (0x00482358, 'TEXTINPUTBSS2', 'g_aFadePalette', 0x400, '.bss'),
    (0x00482758, 'RACESTARTBSS', 'g_dwSavedNetworkTimeout', 4, '.bss'),
    (0x00496020, 'ROOTWINDOWBSS', 'g_nDialogControlBase', 4, '.bss'),
    (0x00496028, 'ROOTWINDOWBSS', 'g_ahDlgWindows', 0x68, '.bss'),
    (0x00496a18, 'SCREENFLOWBSS', 'g_szDynamicText', 0x200, '.bss'),
    (0x00496c18, 'SCREENFLOWBSS', 'g_dwDialogControlCount', 4, '.bss'),
    (0x00496c1c, 'SCREENFLOWBSS', 'g_hSplashScrollTextClipRegion', 4, '.bss'),
    (0x00496c20, 'SCREENFLOWBSS', 'g_apDialogControls', 0x68, '.bss'),
    (0x00497300, 'NETMSGBSS', 'g_abSessionRoster', 0x108, '.bss'),
    (0x00497408, 'NETMSGBSS', 'g_QuickChatRegistryState', 0x1e4, '.bss'),
    (0x004977d0, 'NETPOLLBSS', 'g_bTapiRxPacketType', 1, '.bss'),
    (0x004977d8, 'NETPOLLBSS', 'g_adwSerialReceiveStage', 0x20, '.bss'),
    (0x004977f8, 'NETPOLLBSS', 'g_nActiveSerialRxFrameBytes', 4, '.bss'),
    (0x00497830, 'NETBOOTBSS', 'g_abClientCloseScheduled', 8, '.bss'),
    (0x00497838, 'NETBOOTBSS', 'g_abResendTicks', 8, '.bss'),
    (0x00497840, 'NETBOOTBSS', 'g_adwRxFrameCounts', 0x20, '.bss'),
    (0x00497860, 'NETBOOTBSS', 'g_adwRxIdleTicks', 0x20, '.bss'),
    (0x00499d30, 'NETSTAGEQUEUEBSS6', 'g_abNetStageDirtyCopState', 0x40, '.bss'),
    (0x00499d70, 'NETDIRTYBSS', 'g_abNetStageDirtyLight', 8, '.bss'),
    (0x0049bd00, 'NETSOCKBSS', 'g_adwClientSockets', 0x20, '.bss'),
    (0x0049bd20, 'NETSOCKBSS', 'g_nBroadcastSendFlags', 4, '.bss'),
    (0x0049e820, 'TILEBUILDCOMMON', 'g_pSegmentTable', 0x200, 'common'),
    (0x0049ea20, 'SEGRINGCOMMON', 'g_TileStripReverseTraversal', 0x410, 'common'),
    (0x0049ee30, 'SEGRINGCOMMON', 'g_TileStripForwardTraversal', 0x410, 'common'),
    (0x004b7f30, 'GAMECONFIGCOMMON', 'g_szGamePath', 0x100, 'common'),
    (0x004b8030, 'GAMECONFIGCOMMON', 'g_abHalfBrightPalette', 0x400, 'common'),
    (0x004b8430, 'GAMECONFIGCOMMON', 'g_szTextInputBuffer', 0x52, 'common'),
    (0x004b8490, 'GAMECONFIGCOMMON', 'g_abFullBrightPalette', 0x400, 'common'),
    (0x004c10d0, 'LEVELRENDERCOMMON2', 'g_RenderBucketTemplate', 0x90, 'common'),
    (0x004c1160, 'LEVELRENDERCOMMON2', 'g_anDepthRamp', 0x84, 'common'),
    (0x004c3e10, 'OBJSCHEDCOMMON4', 'g_aRaceFinishOrder', 0x78, 'common'),
    (0x004c3e88, 'OBJSCHEDCOMMON4', 'DAT_004c3e88', 8, 'common'),
    (0x004c3e90, 'OBJSCHEDCOMMON4', 'g_SyntheticCollisionBody', 0x1a8, 'common'),
    (0x004c4060, 'MIDIPLAYCOMMON', 'g_SoundEffectTable', 0x115, 'common'),
    (0x004c7f70, 'HUDCOMMON3', 'g_apRacers', 0x80, 'common'),
    (0x004c7ff0, 'HUDCOMMON3', 'g_bPlayerFinishPlace', 1, 'common'),
)


def check_native_placements(matches):
    from reccmp.types import EntityType

    placed = 0
    for first, last, count in NATIVE_PLACEMENT_RANGES:
        entries = [entry for address, entry in matches.items() if first <= address <= last and
                   entry.entity_type in (EntityType.DATA, EntityType.STRING, EntityType.WIDECHAR)]
        assert len(entries) == count, 'Native placement interval 0x%08x..0x%08x holds %d entries' % (first, last, len(entries))
        for entry in entries:
            assert entry.recomp_addr == entry.orig_addr, \
                'Native placement moved from 0x%08x to 0x%08x' % (entry.orig_addr, entry.recomp_addr)
        placed += count
    return placed


def check_recovered_placement_controls(matches):
    # The intro latch plus the twenty placements recovered with the zero-word
    # changes must be enforced, not merely included in a printed match total.
    addresses = (0x00475488, 0x00467614, 0x0046762c, 0x00467674,
                 0x00468ee0, 0x00468ee4, 0x00468ee8, 0x00468ef0,
                 0x0046e0e4, 0x0046e0f4, 0x0046e0fc, 0x0046e100,
                 0x0046e104, 0x0046e108, 0x0046e10c, 0x0046e110,
                 0x0046e120, 0x0046e12c, 0x0046e138, 0x0046e144, 0x0046e14c)
    for address in addresses:
        entry = matches[address]
        altered = dict(matches)
        altered[address] = SimpleNamespace(orig_addr=address, recomp_addr=entry.recomp_addr + 4,
                                           entity_type=entry.entity_type)
        try:
            check_native_placements(altered)
        except AssertionError as error:
            assert 'Native placement moved from 0x%08x' % address in str(error), str(error)
        else:
            raise AssertionError('Accepted displaced recovered data at 0x%08x' % address)
    print('PASS: all %d displaced-address controls for the recovered placements reject.' % len(addresses), flush=True)


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)

    from reccmp.compare import Compare
    from reccmp.project.detect import argparse_add_project_target_args, argparse_parse_project_target
    from reccmp.types import EntityType, ImageId

    previous = Path.cwd()
    try:
        os.chdir(DECOMP / 'build')
        parser = argparse.ArgumentParser()
        argparse_add_project_target_args(parser)
        comparison = Compare.from_target(argparse_parse_project_target(parser.parse_args(['--target', 'ROADRASH'])))
        matches = {entry.orig_addr: entry for entry in comparison._db.get_matches()}

        native_code_addresses = ()
        for first, last, count in NATIVE_CODE_RANGES:
            addresses = tuple(sorted(address for address, entry in matches.items()
                                     if entry.entity_type == EntityType.FUNCTION and first <= address <= last))
            assert len(addresses) == count and addresses[0] == first and addresses[-1] == last, \
                'Incomplete native code interval at 0x%08x..0x%08x' % (first, last)
            native_code_addresses += addresses
        first, last, count = NATIVE_IMPORT_THUNKS
        thunks = tuple(sorted(address for address, entry in matches.items()
                              if entry.entity_type == EntityType.IMPORT_THUNK and first <= address <= last))
        assert len(thunks) == count and thunks[0] == first and thunks[-1] == last, \
            'Incomplete native import-thunk interval'
        native_code_addresses += thunks
        assert (DECOMP / 'build/HUFFMAN.obj').read_bytes() in (DECOMP / 'build/DCL.lib').read_bytes(), \
            'DCL.lib must contain the unchanged decoder object'
        for address in NATIVE_DATA_ADDRESSES + native_code_addresses:
            assert address in matches, 'Unbound native address at 0x%08x' % address
            assert matches[address].recomp_addr == address, 'Native placement moved from 0x%08x to 0x%08x' % (address, matches[address].recomp_addr)
        reference = Image(retail)
        rebuilt = Image(DECOMP / 'build/debug/ROADRASH.EXE')
        reference_imports = reference.imports()
        assert sum(len(items) for _, _, items in reference_imports) == 267, 'Incomplete retail import table'
        assert rebuilt.imports() == reference_imports, 'Native import names, hints or IAT slots differ from retail'
        assert rebuilt.sections['.idata'] == reference.sections['.idata'], 'Native import section layout changed'
        assert rebuilt.raw('.idata') == reference.raw('.idata'), 'Native import section differs from retail'
        section = reference.sections['.text']
        assert rebuilt.sections['.text'] == section, 'Native text section layout changed'
        reference_fixups = {rva for rva in reference.fixups() if section.rva <= rva < section.rva + section.vsize}
        rebuilt_fixups = {rva for rva in rebuilt.fixups() if section.rva <= rva < section.rva + section.vsize}
        assert rebuilt_fixups == reference_fixups, 'Native text relocation sites differ from retail'
        assert all(a == b for offset, (a, b) in enumerate(zip(reference.raw('.text'), rebuilt.raw('.text')))
                   if section.rva + offset not in reference_fixups), 'Native text differs outside address relocations'
        for first, second in NATIVE_CODE_ADJACENCIES:
            assert first in matches and second in matches, 'Unbound code boundary at 0x%08x' % second
            actual = matches[second].recomp_addr - matches[first].recomp_addr
            assert actual == second - first, 'Code spacing at 0x%08x: 0x%x' % (first, actual)
        first, end = NATIVE_DATA_PREFIX
        assert comparison.orig_bin.read(first, end - first) == comparison.recomp_bin.read(first, end - first), \
            'Native initialized-data prefix differs from retail'
        for owner, base, extent in (('CHEATS', 0x004635a0, 0x14c),):
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            allocations = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000]
            assert len(allocations) == 1 and allocations[0].size == extent, owner + ' allocation changed'
            for address, name, offset, size in NATIVE_CHEAT_DEFINITIONS:
                if not base <= address < base + extent:
                    continue
                symbol = next(s for s in obj.symbols if s.name == '_' + name)
                assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing cheat definition: ' + name
                assert obj.sections[symbol.section - 1] is allocations[0] and symbol.value == address - base, \
                    'Cheat allocation offset differs: ' + name
                assert matches[address].recomp_addr == address and matches[address].any_size(ImageId.RECOMP) == size, \
                    'Cheat field address or extent differs: ' + name
        sequences = Obj(DECOMP / 'build/KEYSEQUENCES.obj')
        symbol = next(s for s in sequences.symbols if s.name == '_g_szKeyCommandSequences')
        sequence = sequences.sections[symbol.section - 1]
        assert symbol.value == 0 and sequence.name == '.data' and sequence.size == 0xc0, 'Sequence allocation changed'
        assert sequence.raw == comparison.orig_bin.read(0x00463460, 0xc0) == comparison.recomp_bin.read(0x00463460, 0xc0), \
            'Named sequence data, terminators or alignment bytes changed'
        assert matches[0x00463460].any_size(ImageId.RECOMP) == 0xc0, 'Named sequence array width changed'
        command = Obj(DECOMP / 'build/CHEATS.obj')
        table = next(s for s in command.sections if s.name == '.data' and not s.flags & 0x1000)
        sequence_refs = [(at, command.by_index[index].name, kind) for at, index, kind in table.relocations()
                         if command.by_index[index].name == '_g_szKeyCommandSequences']
        expected_offsets = {8: 0xb4, 40: 0x98, 56: 0x88, 72: 0x78, 88: 0x68, 104: 0x54,
                            136: 0x48, 152: 0x30, 168: 0x24, 184: 0x14, 200: 0}
        # The command tables follow the nitro words and name tables, 0x60 bytes into the allocation.
        expected_offsets = {0x60 + at: offset for at, offset in expected_offsets.items()}
        assert {at for at, _, kind in sequence_refs if kind == 6} == set(expected_offsets), 'Sequence table relocations changed'
        assert all(struct.unpack_from('<I', table.raw, at)[0] == offset for at, offset in expected_offsets.items()), \
            'Sequence table offsets changed'
        obj = Obj(DECOMP / 'build/CHEATS.obj')
        literals = [s for s in obj.sections if s.name == '.data' and s.flags & 0x1000]
        assert len(literals) == 12, 'Gang-name pooled-string inventory differs'
        for address in NATIVE_CHEAT_STRING_ADDRESSES:
            payload = reference.string(address - reference.base).encode('latin1') + b'\0'
            if address < 0x00463520:
                offset = address - 0x00463460
                assert sequence.raw[offset:offset + len(payload)] == payload, 'Encoded sequence changed'
            else:
                literal = next(s for s in literals if s.raw == payload)
                assert (literal.flags >> 20) & 0xf == 3, 'Gang name lost four-byte COMDAT alignment'
                assert address in matches and matches[address].recomp_addr == address, 'Gang name moved from retail'
        print('PASS: seven cheat/name definitions, named 192-byte sequences, all 11 sequence references and 12 pooled names.')

        first, end = NATIVE_RESTROOM_IMAGE
        obj = Obj(DECOMP / 'build/RESTROOM.obj')
        allocations = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000]
        assert len(allocations) == 1 and allocations[0].size == end - first, \
            'RESTROOM must have one complete native initialized allocation'
        section = allocations[0]
        assert section.flags & 0x00f00000 == 0x00400000, 'Restroom allocation lost eight-byte alignment'
        for address, name, size in NATIVE_RESTROOM_DEFINITIONS:
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing Restroom definition: ' + name
            assert obj.sections[symbol.section - 1] is section and symbol.value == address - first, \
                'Restroom owner or offset changed: ' + name
            assert matches[address].recomp_addr == address and matches[address].any_size(ImageId.RECOMP) == size, \
                'Restroom address or field width changed: ' + name
        expected_sites = {site + reference.base - first for site in reference.fixups()
                          if first <= site + reference.base < end}
        relocations = section.relocations()
        assert len(relocations) == 78 and all(kind == 6 for _, _, kind in relocations), \
            'Restroom callback/clip relocation inventory changed'
        actual_sites = {at + k for at, _, _ in relocations for k in range(4)}
        assert actual_sites == expected_sites, 'Restroom callback/clip relocation sites changed'
        expected = comparison.orig_bin.read(first, end - first)
        assert comparison.recomp_bin.read(first, end - first) == expected, 'Complete Restroom image differs from retail'
        assert all(a == b for at, (a, b) in enumerate(zip(section.raw, expected)) if at not in expected_sites), \
            'Restroom initializers or alignment bytes changed outside relocated pointers'
        print('PASS: 23 native Restroom definitions, one 4298-byte allocation and all 70 callback/clip relocations.')

        first, end = NATIVE_SCREEN_TABLE_IMAGE
        obj = Obj(DECOMP / 'build/MENUSCREENS.obj')
        allocations = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000]
        assert len(allocations) == 1 and allocations[0].size == end - first, \
            'MENU must have one complete native initialized allocation'
        functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                          if s.storage == EXTERNAL and s.section > 0 and s.type == 32)
        # The dialog-drawing and Schmooze/result code that joined the file follows these ten; it is checked below.
        assert functions[:10] == (('@CaptureJoystick@8', 53), ('@ReleaseJoystick@4', 18),
                             ('_PushDialogCursor', 46), ('_PopDialogCursor', 44),
                             ('@RestroomGoHome@4', 118), ('@OnRosterSpacerControl@4', 40),
                             ('@OnSelectRosterRacer@4', 138), ('_ResetCharacterCareer', 117),
                             ('@StagePendingScreen@8', 25), ('@AdvanceLevelOrGetModeScreen@4', 128)), \
            'MENU must retain all ten native-order bodies and extents'
        section = allocations[0]
        assert section.flags & 0x00f00000 == 0x00400000, 'Screen-table allocation lost eight-byte alignment'
        definitions = {s.name for s in obj.symbols if s.storage == EXTERNAL and s.section > 0
                       and obj.sections[s.section - 1] is section}
        assert definitions == {'_' + name for _, name, _ in NATIVE_SCREEN_TABLE_DEFINITIONS}, \
            'Screen-table definition inventory changed'
        for address, name, size in NATIVE_SCREEN_TABLE_DEFINITIONS:
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.value == address - first, 'Screen-table allocation offset changed: ' + name
            # reccmp includes the result table's following four-byte alignment gap in its symbol extent.
            symbol_extent = size + 4 if name == 'g_aRaceResults' else size
            assert matches[address].recomp_addr == address and matches[address].any_size(ImageId.RECOMP) == symbol_extent, \
                'Screen-table address or field width changed: ' + name
        expected_sites = {site + reference.base - first for site in reference.fixups()
                          if first <= site + reference.base < end}
        relocations = section.relocations()
        assert len(relocations) == 90 and all(kind == 6 for _, _, kind in relocations), \
            'Screen-table callback/descriptor relocation inventory changed'
        assert {at + k for at, _, _ in relocations for k in range(4)} == expected_sites, \
            'Screen-table callback/descriptor relocation sites changed'
        expected = comparison.orig_bin.read(first, end - first)
        assert comparison.recomp_bin.read(first, end - first) == expected, 'Complete screen-table image differs from retail'
        assert all(a == b for at, (a, b) in enumerate(zip(section.raw, expected)) if at not in expected_sites), \
            'Screen-table initializers changed outside relocated pointers'
        literals = [s for s in obj.sections if s.name == '.data' and s.flags & 0x1000]
        assert {s.raw for s in literals[:2]} == {b'ego %d/%d\n\0', b'level %d bike %d\n\0'}, \
            'MENU character-selection literal inventory changed'
        assert all(s.flags & 0x00f00000 == 0x00300000 for s in literals), 'MENU literal alignment changed'
        assert comparison.recomp_bin.read(0x0046b024, 32) == comparison.orig_bin.read(0x0046b024, 32), \
            'MENU character-selection literal image changed'
        print('PASS: 49 native MENUSCREENS definitions, ten native-order bodies, one 8404-byte allocation and all 90 callback/descriptor relocations.')

        obj = Obj(DECOMP / 'build' / 'MENUSCREENS.obj')
        functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                          if s.storage == EXTERNAL and s.section > 0 and s.type == 32)
        expected = (('@SwitchScreen@4', 1539), ('@BikeTypeToLocaleId@4', 164), ('@ArrangeDialogControls@12', 300),
                    ('_ResetDialogFocus', 204), ('@PaintDialogWindow@4', 167), ('_RashInfoWndProc@16', 110),
                    ('_MainDialogProc@16', 2600), ('@HandleDialogCommand@4', 26), ('@SetControlFont@4', 20),
                    ('_IsRaceActive', 20), ('_KeyboardHookProc@12', 62), ('_RashRootWndProc@16', 3537),
                    ('_HandleMusicChangeMessage@12', 186), ('@ShowSplashScreen@4', 160), ('@CloseSplashScreen@4', 79),
                    ('_AnimateSplashScreen', 268), ('@DrawSplashText@16', 415))
        assert functions[-len(expected):] == expected, \
            'MENUSCREENS screen-flow and dialog-procedure inventory or native extents changed'

        first, end = NATIVE_MUSIC_RANGE
        assert matches[first].recomp_addr == first and matches[first].any_size(ImageId.RECOMP) == MUSIC_CURVE_SIZE, \
            'Native music curve moved or changed extent'
        flag = first + MUSIC_CURVE_SIZE
        assert matches[flag].recomp_addr == flag and matches[flag].any_size(ImageId.RECOMP) == 4, \
            'Music mixer flag moved or widened'
        assert matches[flag + 4].recomp_addr == flag + 4, 'Music flags after the mixer flag moved from retail'
        assert comparison.orig_bin.read(first, end - first) == comparison.recomp_bin.read(first, end - first), \
            'Native music data differs from retail'
        for operand in MUSIC_CURVE_LOADS:
            expected = struct.pack('<I', MUSIC_CURVE_BASE)
            assert comparison.orig_bin.read(operand, 4) == expected, 'Retail music curve load differs at 0x%08x' % operand
            assert comparison.recomp_bin.read(operand, 4) == expected, 'Native music curve load differs at 0x%08x' % operand
        preceding = MUSIC_CURVE_BASE - 128 * 4
        assert preceding == first - 4 and not comparison._db.intersects(ImageId.RECOMP, preceding), \
            'A data symbol covers the dword that volume 100 reads before the music curve'
        below = comparison._db.get(ImageId.RECOMP, preceding, exact=False)
        assert below.name == 'g_szRelockKeySequence' and below.recomp_addr + below.any_size(ImageId.RECOMP) == preceding, \
            'CHEATS no longer ends at the dword before the music curve'
        assert comparison.orig_bin.read(preceding, 4) == comparison.recomp_bin.read(preceding, 4) == bytes(4), \
            'The dword before the music curve is not zero'
        obj = Obj(DECOMP / 'build/MUSICTHREAD.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_alMusicVolumeCurve')
        section = obj.sections[symbol.section - 1]
        assert section.name == '.data' and symbol.value == 0 and (section.flags >> 20) & 0xf == 4, \
            'MUSICTHREAD no longer starts its eight-byte-aligned block with the curve'

        obj = Obj(DECOMP / 'build/RACERS.obj')
        allocations = [(index, section) for index, section in enumerate(obj.sections, 1)
                       if section.name == '.data' and section.size and not section.flags & 0x1000]
        assert len(allocations) == 1, 'Racer initialization needs one complete ordinary allocation'
        index, section = allocations[0]
        assert section.size == 0x7e4 and section.flags & 0x00f00000 == 0x00400000, \
            'Racer initialization allocation size/alignment changed'
        definitions = {s.name for s in obj.symbols if s.section == index and s.storage == EXTERNAL}
        expected_names = {name for _, name in NATIVE_RACER_TEMPLATES}
        expected_names.update(name for _, _, name, _, _ in NATIVE_RACE_SETUP_DEFINITIONS)
        expected_names.update(('g_pBikePool', 'g_pRiderPool', 'g_abRiderStatsTable', 'DAT_00464078'))
        assert definitions == {'_' + name for name in expected_names}, 'Complete racer data inventory changed'
        assert len(section.relocations()) == 21 and all(kind == 6 for _, _, kind in section.relocations()), \
            'Racer template/grid relocations changed'
        for address, name, size in ((0x00463ad0, 'g_pBikePool', 4), (0x00463ad4, 'g_pRiderPool', 4),
                                    (0x00463c78, 'g_abRiderStatsTable', 0x400), (0x00464078, 'DAT_00464078', 16)):
            assert matches[address].recomp_addr == address and matches[address].any_size(ImageId.RECOMP) == size, \
                'Racer initialization address/PDB width changed: ' + name
        for index, (address, name) in enumerate(NATIVE_RACER_TEMPLATES):
            actual = matches[address].recomp_addr
            assert abs(actual - address) <= 16, 'Native racer template moved away from retail: ' + name
            expected = bytearray(comparison.orig_bin.read(address, 0x68))
            for offset in (0x0c, 0x10, 0x14, 0x18, 0x58):
                target = struct.unpack_from('<I', expected, offset)[0]
                assert target in matches, 'Unbound template callback at 0x%08x' % target
                struct.pack_into('<I', expected, offset, matches[target].recomp_addr)
            assert comparison.recomp_bin.read(actual, 0x68) == expected, 'Native template bytes or callback targets differ: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing native template definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and section.size == 0x7e4 and symbol.value == 8 + index * 0x68, \
                'Native template allocation differs: ' + name

        address = 0x00463c78
        actual = matches[address].recomp_addr
        assert abs(actual - address) <= 16, 'Native rider stats moved away from the racer templates'
        assert comparison.recomp_bin.read(actual, 0x400) == comparison.orig_bin.read(address, 0x400), \
            'Native rider-stat image differs from retail'
        obj = Obj(DECOMP / 'build/RACERS.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_abRiderStatsTable')
        assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing native rider-stat definition'
        section = obj.sections[symbol.section - 1]
        assert section.name == '.data' and section.size == 0x7e4 and symbol.value == 0x1a8, 'Native rider-stat allocation differs'

        first, end = NATIVE_RACE_SETUP_RANGE
        for address, owner, name, offset, size in NATIVE_RACE_SETUP_DEFINITIONS:
            assert address in matches and matches[address].recomp_addr == address, 'Non-native race data: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Race data type extent differs: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing native race-data definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset, 'Native race-data offset differs: ' + name
            expected_size = 0x7e4
            assert section.size == expected_size, 'Native race-data allocation differs: ' + name
        assert comparison.orig_bin.read(first, end - first) == comparison.recomp_bin.read(first, end - first), \
            'Native race setup block differs from retail'

        obj = Obj(DECOMP / 'build/RACERS.obj')
        for address, payload, name in NATIVE_ASSET_LITERALS:
            assert address in matches and matches[address].recomp_addr == address, 'Non-native path literal: ' + name
            assert matches[address].entity_type == EntityType.STRING, 'Path literal is not pooled: ' + name
            assert comparison.recomp_bin.read(address, len(payload)) == payload, 'Path literal bytes differ: ' + name
            symbol = next(s for s in obj.symbols if s.name == name)
            section = obj.sections[symbol.section - 1]
            assert symbol.value == 0 and section.raw == payload, 'Path literal allocation differs: ' + name
            assert section.name == '.data' and section.flags & 0x1000, 'Path literal is not a native data COMDAT: ' + name
            assert section.flags & 0x00f00000 == 0x00300000, 'Path literal is not four-byte aligned: ' + name
        for operand, target in NATIVE_ASSET_LITERAL_REFS:
            expected = struct.pack('<I', target)
            assert comparison.orig_bin.read(operand, 4) == expected, 'Retail path reference differs at 0x%08x' % operand
            assert comparison.recomp_bin.read(operand, 4) == expected, 'Native path reference differs at 0x%08x' % operand

        obj = Obj(DECOMP / 'build/ASSETPATH.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_szAssetPathFormat')
        section = obj.sections[symbol.section - 1]
        assert symbol.storage == EXTERNAL and symbol.value == 0, 'Asset format definition moved'
        assert section.name == '.data' and section.size == 7 and not section.flags & 0x1000, \
            'Asset format must remain a named seven-byte ordinary allocation'
        assert section.raw == comparison.orig_bin.read(0x0046e144, 7) == b'%s%s%s\0', 'Asset format image changed'
        assert matches[0x0046e144].recomp_addr == 0x0046e144, 'Asset format address changed'
        assert matches[0x0046e144].any_size(ImageId.RECOMP) == 7, 'Asset format PDB extent changed'

        first, end = NATIVE_AI_RANGE
        for address, owner, name, offset, size in NATIVE_AI_DEFINITIONS:
            assert address in matches and matches[address].recomp_addr == address, 'Non-native AI data: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'AI data type extent differs: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing native AI-data definition: ' + name
            section = obj.sections[symbol.section - 1]
            expected_size = {'RIVALAI': 0x74, 'ROADSIDESPRITE': 0x3c}.get(owner, size)
            assert section.name == '.data' and section.size == expected_size and symbol.value == offset, \
                'Native AI-data allocation differs: ' + name
        assert comparison.orig_bin.read(first, end - first) == comparison.recomp_bin.read(first, end - first), \
            'Native AI/nitro data block differs from retail'
        for operand, target in NATIVE_AI_REFS:
            expected = struct.pack('<I', target)
            assert comparison.orig_bin.read(operand, 4) == expected, 'Retail AI reference differs at 0x%08x' % operand
            assert comparison.recomp_bin.read(operand, 4) == expected, 'Native AI reference differs at 0x%08x' % operand

        for owner, definitions, allocation in (('ROADSIDESPRITE', NATIVE_TUNNEL_ARCH_DEFINITIONS, 0x3c),
                                               ('HUDDRAW', NATIVE_POLYGON_DEFINITIONS, 0x2c)):
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            for address, name, offset, size in definitions:
                assert address in matches and matches[address].recomp_addr == address, 'Non-native data: ' + name
                assert matches[address].any_size(ImageId.RECOMP) == size, 'Data type extent differs: ' + name
                symbol = next(s for s in obj.symbols if s.name == '_' + name)
                assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing native definition: ' + name
                section = obj.sections[symbol.section - 1]
                assert section.name == '.data' and section.size == allocation and symbol.value == offset, \
                    'Native allocation differs: ' + name
                assert section.flags & 0x00f00000 == 0x00400000, 'Block lost native eight-byte alignment: ' + name
                assert section.raw[offset:offset + size] == comparison.orig_bin.read(address, size), \
                    'Native initializer differs: ' + name
        obj = Obj(DECOMP / 'build/HUDDRAW.obj')
        literals = [section.raw for section in obj.sections
                    if section.name == '.data' and section.flags & 0x1000 and section.flags & 0x00f00000 == 0x00300000]
        assert literals[-len(NATIVE_POLYGON_LITERALS):] == [comparison.orig_bin.read(address, 9) for address in NATIVE_POLYGON_LITERALS], \
            'Next-corner literals are not four-byte aligned COMDATs in retail order'
        for address in NATIVE_POLYGON_LITERALS:
            assert matches[address].recomp_addr == address, 'Non-native next-corner literal at 0x%08x' % address
        for operand, target in NATIVE_TUNNEL_ARCH_REFS + NATIVE_POLYGON_REFS:
            expected = struct.pack('<I', target)
            assert comparison.orig_bin.read(operand, 4) == expected, 'Retail data operand differs at 0x%08x' % operand
            assert comparison.recomp_bin.read(operand, 4) == expected, 'Native data operand differs at 0x%08x' % operand

        address = 0x00465980
        actual = matches[address].recomp_addr
        assert actual in (address, address + 8), 'Racer dispatch table moved away from retail'
        assert matches[address].any_size(ImageId.RECOMP) == 0x28, 'Racer dispatch table extent differs'
        assert comparison.orig_bin.read(address, 0x28) == comparison.recomp_bin.read(actual, 0x28), \
            'Racer dispatch callbacks differ from retail'
        obj = Obj(DECOMP / 'build/BIKEMOVE.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_apRacerStateHandlers')
        section = obj.sections[symbol.section - 1]
        assert symbol.storage == EXTERNAL and symbol.value == 5808 and section.name == '.data' and section.size == 5852, \
            'Racer dispatch storage no longer ends BIKEMOVE.obj data ahead of the rival-speed table'

        obj = Obj(DECOMP / 'build/RACERS.obj')
        for name, offset in (('_g_pBikePool', 0), ('_g_pRiderPool', 4)):
            symbol = next(s for s in obj.symbols if s.name == name)
            section = obj.sections[symbol.section - 1]
            assert symbol.value == offset and section.name == '.data' and section.raw[0:8] == bytes(8), \
                'Native racer pool allocation differs: ' + name
        obj = Obj(DECOMP / 'build/RACERSBSS.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_pBikeSpecArchive')
        assert symbol.section > 0 and obj.sections[symbol.section - 1].name == '.bss', \
            'Bike-spec archive pointer is not native .bss'

        pairs = (
            (0x00463ad0, 0x00463ad4),
            (0x00463ad4, 0x00463ad8),
            (0x00463ad8, 0x00463b40),
            (0x00463b40, 0x00463ba8),
            (0x00463ba8, 0x00463c10),
            (0x00463c10, 0x00463c78),
            (0x00462098, 0x004620d8),
            (0x00465a48, 0x00465a78),
            (0x004c3e10, 0x004c3e88),
            (0x004c3e90, 0x004c4060),
            (0x00496c18, 0x00496c1c),
            (0x00496c1c, 0x00496c20),
            (0x004c5ea0, 0x004c5ed0),
            (0x004c7f70, 0x004c7ff0),
            (0x00497300, 0x00497408),
            (0x00497830, 0x00497838),
            (0x00497838, 0x00497840),
            (0x00497840, 0x00497860),
            (0x0049e820, 0x0049ea20),
            (0x0049ea20, 0x0049ee30),
            (0x004c10d0, 0x004c1160),
            (0x00469018, 0x004690f8),
            (0x004690f8, 0x00469130),
            (0x00469130, 0x00469168),
            (0x00469168, 0x004691a0),
            (0x0046a680, 0x0046a6e0),
            (0x0046a6e0, 0x0046ab40),
            (0x0046ab40, 0x0046ab44),
            (0x0046ab44, 0x0046ab48),
            (0x0046ab48, 0x0046afc0),
            (0x00496a18, 0x00496c18),
            (0x004b7f30, 0x004b8030),
            (0x004b8030, 0x004b8430),
            (0x004c4e20, 0x004c4e30),
            (0x00496020, 0x00496028),
            (0x004977d0, 0x004977d8),
            (0x004977d8, 0x004977f8),
            (0x0049bd00, 0x0049bd20),
            (0x004c5ed0, 0x004c5ed4),
            (0x00499d30, 0x00499d70),
            (0x0047ea88, 0x00481bbc),
            (0x00481bbc, 0x00481bc0),
            (0x00481bc0, 0x00481bc8),
            (0x00482358, 0x00482758),
            (0x004753f0, 0x004753f4),
        )
        for first, second in pairs:
            assert first in matches and second in matches, 'Unbound data boundary at 0x%08x' % second
            actual = matches[second].recomp_addr - matches[first].recomp_addr
            assert actual == second - first, 'Data spacing at 0x%08x: 0x%x' % (first, actual)

        uncovered_before = ((0x004b7f30, 2), (0x004b8490, 2), (0x00496028, 4), (0x004977d8, 4),
                            (0x00482358, 4), (0x00481bc8, 4))
        for address, size in uncovered_before:
            recomp = matches[address].recomp_addr
            for back in range(1, size + 1):
                assert not comparison._db.intersects(ImageId.ORIG, address - back), 'Covered gap at 0x%08x' % (address - back)
                assert not comparison._db.intersects(ImageId.RECOMP, recomp - back), 'Covered gap before 0x%08x' % address

        endpoint_sizes = ((0x00463c78, 0x400),
                          (0x00465a48, 0x30), (0x00465a78, 4),
                          (0x004c3e10, 0x78), (0x004c3e88, 8),
                          (0x00498118, 0xc90), (0x0049d440, 0xa30),
                          (0x0049e820, 0x200), (0x0049ea20, 0x410),
                          (0x0049ee30, 0x410), (0x004b8490, 0x400),
                          (0x0047ea88, 0x3134), (0x00481bbc, 4),
                          (0x00481bc0, 4), (0x00481bc8, 0x240))
        endpoint_sizes = dict(endpoint_sizes)
        endpoint_sizes.update((address, 0x68) for address, _ in NATIVE_RACER_TEMPLATES)
        # RACECOLL.H declares the partial collision body as a full 0x1c0-byte
        # Entity, so its PDB size overstates the 0x1a8-byte allocation. Check that
        # physical extent in its defining COFF section below instead.
        endpoint_sizes.update((address, size) for address, _, _, size, _ in NATIVE_ZERO_DEFINITIONS
                              if address != 0x004c3e90)
        for address, size in endpoint_sizes.items():
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Object size at 0x%08x' % address

        zeroed_regions = (
            (0x00496a18, 0x270), (0x004c5ea0, 0x38), (0x004c7f70, 0x81),
            (0x00497300, 0x2ec), (0x00497830, 0x50),
            (0x0049e820, 0xa20), (0x004c10d0, 0x114), (0x004c3e90, 0x2e5),
            (0x004c3e10, 0x80), (0x004b7f30, 0x552), (0x004b8490, 0x400),
            (0x004c4e20, 0x190), (0x00496020, 0x70), (0x004977d0, 0x2c), (0x0049bd00, 0x24),
            (0x00499d30, 0x48), (0x0047ea88, 0x3380), (0x00482358, 0x404),
        )
        for address, size in zeroed_regions:
            assert comparison.orig_bin.read(address, size) == bytes(size)
            assert comparison.recomp_bin.read(matches[address].recomp_addr, size) == bytes(size)

        for _, owner, name, size, storage in NATIVE_ZERO_DEFINITIONS:
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL, 'Non-public storage definition: ' + name
            if storage == 'common':
                assert symbol.section == 0 and symbol.value == size, 'Not an uninitialized common: ' + name
            else:
                assert symbol.section > 0, 'Missing native .bss definition: ' + name
                section = obj.sections[symbol.section - 1]
                assert section.name == '.bss' and (section.flags & 0xc0) == 0x80 and not section.raw, \
                    'Native .bss contains initializer payload: ' + name
                end = min([s.value for s in obj.symbols if s.storage == EXTERNAL and
                           s.section == symbol.section and s.value > symbol.value] + [section.size])
                # The next item may start at the next eight-byte boundary.
                padding = end - symbol.value - size
                assert padding == 0 or (0 < padding < 8 and end % 8 == 0), 'Native .bss allocation size: ' + name

        native_zero_regions = tuple((address, size) for address, _, _, size, _ in NATIVE_ZERO_DEFINITIONS)
        images = (('retail', Image(retail)), ('recompiled', Image(DECOMP / 'build/debug/ROADRASH.EXE')))
        for address, owner, name, size in NATIVE_READONLY_DEFINITIONS:
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.section > 0, 'Missing read-only definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.rdata' and not (section.flags & 0x80000000), 'Writable COFF constant: ' + name
            expected = comparison.orig_bin.read(address, size)
            assert section.raw[symbol.value:symbol.value + size] == expected, 'Read-only COFF value: ' + name
            assert comparison.recomp_bin.read(matches[address].recomp_addr, size) == expected, 'Read-only image value: ' + name
            for label, image in images:
                actual = address if label == 'retail' else matches[address].recomp_addr
                assert image.section_at(actual - image.base).name == '.rdata', '%s has a writable locale constant: %s' % (label, name)
        assert images[1][1].sections['.data'].rawsize == images[0][1].sections['.data'].rawsize, \
            'Normal file-backed .data no longer has retail size'
        for label, image in images:
            for address, size in native_zero_regions:
                actual = address if label == 'retail' else matches[address].recomp_addr
                rva = actual - image.base
                section = image.section_at(rva)
                # Native zero storage may share the final 0x200-byte file-alignment
                # sector. The COFF checks above prove it has no initializer payload.
                # Small first .bss globals can fit wholly inside that padding.
                padding = 0x1ff if label == 'recompiled' else 0
                assert rva + padding >= section.rva + section.rawsize, '%s has initializer storage at 0x%08x' % (label, address)
                assert rva + size <= section.rva + section.vsize, '%s storage exceeds its section at 0x%08x' % (label, address)

        initialized_regions = ((0x00462098, 0x80), (0x00465a48, 0x34), (0x0046a680, 0x94d),
                               (0x00476d10, 0xdd8))
        for address, size in initialized_regions:
            expected = comparison.orig_bin.read(address, size)
            actual = comparison.recomp_bin.read(matches[address].recomp_addr, size)
            assert actual == expected, 'Initialized data at 0x%08x' % address

        # The complete records absorb the former scalar/triple entries. Guard
        # every field and callback, including the two formerly native scalars
        # that are now interior fields rather than separate reccmp entries.
        obj = Obj(DECOMP / 'build/BIKEMOVE.obj')
        for address, name, offset, height in (
                (0x004643e0, 'g_BikeCollisionShape', 272, 0x2300),
                (0x004643f8, 'g_ThrownBikeCollisionShape', 296, 0x800)):
            entry = matches[address]
            assert entry.recomp_addr == address and entry.any_size(ImageId.RECOMP) == 24, \
                'Bike collision record base or extent changed: ' + name
            expected = struct.pack('<6I', 0x1e00, 0x40, height, 0xc0, 0x100, 0x004049c0)
            for image in (comparison.orig_bin, comparison.recomp_bin):
                assert image.read(address, 24) == expected, 'Bike collision record image: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            section = obj.sections[symbol.section - 1]
            assert symbol.value == offset and section.name == '.data' and section.size == 5852, \
                'Bike collision record allocation: ' + name
            assert section.flags & 0x00f00000 == 0x00400000, 'Bike record lost eight-byte alignment'
            assert (offset + 20, '@HandleBikeCollisionResponse@4', 6) in [
                (at, obj.by_index[index].name, kind) for at, index, kind in section.relocations()], \
                'Bike collision callback lost its DIR32 relocation'
        for instruction, operand, address in (
                (0x00404525, 2, 0x004643e0), (0x00404531, 2, 0x004643e4), (0x0040453f, 1, 0x004643e8),
                (0x0040466a, 2, 0x004643e0), (0x00404678, 2, 0x004643e4), (0x00404684, 1, 0x004643e8),
                (0x00404048, 2, 0x004643f8), (0x00404054, 2, 0x004643fc), (0x00404060, 1, 0x00464400),
                (0x004043a7, 2, 0x004643f8), (0x004043b3, 2, 0x004643fc), (0x004043bf, 1, 0x00464400)):
            for image in (comparison.orig_bin, comparison.recomp_bin):
                assert image.read(instruction + operand, 4) == struct.pack('<I', address), \
                    'Bike half-extent reader changed at 0x%08x' % instruction

        for address, expected in ((0x00467ea0, b'000000000000\0'), (0x00467eb0, b'00000000\0')):
            assert comparison.orig_bin.read(address, len(expected)) == expected
            assert matches[address].recomp_addr == address, 'IPX seed literal is not native'
            assert comparison.recomp_bin.read(address, len(expected)) == expected

        # The reciprocal operand is table - 4: zero-width rows skip the lookup,
        # and widths >= 640 use IDIV. The image contains 640 reciprocals from 1/1
        # through 1/640, naturally eight-aligned after the network seed's NUL.
        reciprocal = matches[0x00467ec0]
        assert reciprocal.recomp_addr == 0x00467ec0 and reciprocal.any_size(ImageId.RECOMP) == 640 * 4, \
            'Reciprocal table base or extent changed'
        obj = Obj(DECOMP / 'build/TEXVIEW.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_anReciprocalTable')
        section = obj.sections[symbol.section - 1]
        assert symbol.value == 0 and section.name == '.data' and section.size == 640 * 4, \
            'Reciprocal table is not its own complete data allocation'
        assert section.flags & 0x00f00000 == 0x00400000, 'Reciprocal table lost native eight-byte alignment'
        for image in (comparison.orig_bin, comparison.recomp_bin):
            assert image.read(0x00467eb8, 8) == bytes(8), 'IPX seed terminator/alignment changed'

        # The serial constructor clamps its format to 1 or 2, then addresses
        # two pointers through the encoded base four bytes before them. The
        # following eight zero bytes are an explicit unknown layout range,
        # not additional format entries or a recovered null terminator.
        obj = Obj(DECOMP / 'build/SERIAL.obj')
        initialized = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000]
        assert len(initialized) == 1 and initialized[0].size == 0x2d8, 'Serial initialized allocation changed'
        functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                          if s.storage == EXTERNAL and s.section > 0 and s.type == 32)
        assert functions == (('??0SerialPort@@QAE@FJFKK@Z', 729), ('??0SerialPort@@QAE@PAXKK@Z', 552),
                             ('@DestroySerialPort@4', 66)), 'Serial lifetime function order or extents changed'
        io = Obj(DECOMP / 'build/SERIALIO.obj')
        functions = tuple((s.name, io.sections[s.section - 1].size) for s in io.symbols
                          if s.storage == EXTERNAL and s.section > 0 and s.type == 32)
        assert functions == (('?GetSerialErrorText@SerialPort@@QAEXF@Z', 78),
                             ('?GetCommErrorText@SerialPort@@QAEXF@Z', 88),
                             ('?WriteSerialData@SerialPort@@QAEFPBXF@Z', 99), ('@ProcessSerialBuffer@4', 145),
                             ('@StartSerialRead@4', 138), ('@CheckSerialData@4', 132),
                             ('?ReadSerialBuffer@SerialPort@@QAEHPAXH@Z', 122), ('@AppendChecksum@8', 21),
                             ('@ComputeChecksum@8', 64), ('@VerifyChecksum@8', 28)), \
            'Serial I/O function order or extents changed'
        assert not any(s.size for s in io.sections if s.name == '.data' and not s.flags & 0x1000), \
            'Serial initialized data moved into the I/O unit'
        literals = [s for s in obj.sections if s.name == '.data' and s.flags & 0x1000]
        io_literals = [s for s in io.sections if s.name == '.data' and s.flags & 0x1000]
        assert len(literals) == 27 and len(io_literals) == 1 and io_literals[0].raw == b'Unknown error number.\0', \
            'Serial lifetime/I/O literal ownership changed'
        literals += io_literals
        assert len(literals) == 28 and sum(s.size for s in literals) == 1631, 'Serial literal inventory changed'
        assert all(s.flags & 0x00f00000 == 0x00300000 for s in literals), 'Serial literal alignment changed'
        assert not any(s.size for owner in (obj, io) for s in owner.sections if s.name == '.bss'), \
            'Replacement serial BSS storage introduced'
        read = next(s for s in io.symbols if s.name == '?ReadSerialBuffer@SerialPort@@QAEHPAXH@Z')
        code = io.sections[read.section - 1].raw
        assert code[0x15:0x19] == bytes.fromhex('3b f0 7e 09') and code[0x20:0x24] == bytes.fromhex('3b f0 7c 02'), \
            'ReadSerialBuffer comparison operands or branch directions changed'
        for address, symbol_name, size in (
                (0x0046d638, '?g_apszSerialDataFormats@@3PAPBDA', 8),
                (0x0046d640, '?DAT_0046d640@@3PAEA', 8),
                (0x0046d648, '_g_awCrc16Table', 512)):
            assert address in matches, 'Missing serial data at 0x%08x' % address
            entry = matches[address]
            assert entry.recomp_addr == address and entry.any_size(ImageId.RECOMP) == size, \
                'Serial data base or extent changed: ' + symbol_name
            symbol = next((s for s in obj.symbols if s.name == symbol_name), None)
            assert symbol is not None, 'Serial object is missing ' + symbol_name
            section = obj.sections[symbol.section - 1]
            assert symbol.storage == EXTERNAL and section.name == '.data' and section.size == 0x2d8, \
                'Serial data owner/allocation changed: ' + symbol_name
            assert symbol.value == address - 0x0046d570, 'Serial data offset changed: ' + symbol_name
        assert section.raw[0xd0:0xd8] == bytes(8), 'Serial layout placeholder is not eight zero bytes'
        assert {at for at, _, kind in section.relocations() if kind == 6 and at >= 0xc8} == {0xc8, 0xcc}, \
            'Serial format pointers lost relocations or gained another entry'

        for image in (comparison.orig_bin, comparison.recomp_bin):
            assert image.read(0x0046d634, 12) == struct.pack('<3I', 0x0046cf3c, 0x0046cf34, 0x0046cf2c), \
                'Last comm-error pointer or serial format pointers changed'
            assert image.read(0x0046d640, 8) == bytes(8), 'Serial zero-layout range differs'
            assert image.read(0x0043324a, 7) == bytes.fromhex('8b0c8534d64600'), \
                'Serial format load no longer uses the original indexed displacement'
        assert comparison.orig_bin.read(0x004330a0, 729) == comparison.recomp_bin.read(0x004330a0, 729), \
            'Direct serial constructor is not byte-identical to retail'
        assert comparison.orig_bin.read(0x0046d570, 0x2d8) == comparison.recomp_bin.read(0x0046d570, 0x2d8), \
            'Serial error/format/CRC block is not byte-identical to retail'
        for image in (reference, rebuilt):
            fixups = image.fixups()
            assert not any(0x0046d640 <= image.base + site < 0x0046d648 for site in fixups), \
                'Serial zero-layout range contains a relocation'
            assert not any(0x0046d640 <= struct.unpack_from('<I', image.data, image.offset(site))[0] < 0x0046d648
                           for site in sorted(fixups)[::4]), 'A relocation points into the serial zero-layout range'
        assert {site for site in reference.fixups() if 0x6d570 <= site < 0x6d848} == \
               {site for site in rebuilt.fixups() if 0x6d570 <= site < 0x6d848}, \
            'Serial block relocation sites differ from retail'
        print('PASS: two native serial format pointers, a separate eight-byte unknown zero range, '
              'the CRC boundary and all 729 constructor bytes.', flush=True)

        first, last, count = NATIVE_BSS_RANGE
        entries = [entry for address, entry in matches.items() if first <= address < last and
                   entry.entity_type in (EntityType.DATA, EntityType.STRING, EntityType.WIDECHAR)]
        assert len(entries) == count, 'First uninitialized block holds %d entries' % len(entries)
        for entry in entries:
            assert entry.recomp_addr == entry.orig_addr, \
                'First-block global moved from 0x%08x to 0x%08x' % (entry.orig_addr, entry.recomp_addr)
        from reccmp.cvdump.runner import Cvdump
        rebuilt = Image(DECOMP / 'build/debug/ROADRASH.EXE')
        rvas = [s.rva for s in rebuilt.sections.values()]
        typed_dump = Cvdump(str(DECOMP / 'build/debug/ROADRASH.pdb')).publics().globals().types().run()
        publics = {s.name: rebuilt.base + rvas[s.section - 1] + s.offset
                   for s in typed_dump.publics if 0 < s.section <= len(rvas)}
        targets = set()
        for site in sorted(rebuilt.fixups())[::4]:
            targets.add(struct.unpack_from('<I', rebuilt.data, rebuilt.offset(site))[0])
        for stem, name, address, size in BSS_PLACEHOLDERS:
            assert (DECOMP / 'src/bss' / (stem + '.CPP')).exists(), 'Missing placeholder unit: ' + stem
            assert publics.get('_' + name) == address, 'Placeholder moved: ' + name
            assert not any(address <= target < address + size for target in targets), 'Placeholder is referenced: ' + name
        obj = Obj(DECOMP / 'build/CHARPICKBSS.obj')
        symbols = {s.name: s for s in obj.symbols if s.storage == EXTERNAL and (s.section > 0 or s.value)}
        assert set(symbols) == {'_g_abUnused497058', '_g_dwPendingNextScreen'}, 'Pending-screen BSS inventory changed'
        typed_globals = {s.name: s for s in typed_dump.globals}
        for name, address, offset in (('g_abUnused497058', 0x00497058, 0),
                                      ('g_dwPendingNextScreen', 0x0049705c, 4)):
            symbol = symbols['_' + name]
            assert symbol.section > 0 and symbol.value == offset, 'Pending-screen BSS offset changed: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.bss' and section.size == 8 and not section.raw and \
                section.flags & 0x00f00000 == 0x00300000, 'Pending-screen BSS allocation/alignment changed'
            record = typed_globals[name]
            assert publics.get('_' + name) == address and \
                rebuilt.base + rvas[record.section - 1] + record.offset == address and \
                typed_dump.types.get(record.type).size == 4, 'Pending-screen PDB address/width changed: ' + name
        assert all(not s.size for s in obj.sections if not s.name.startswith(('.bss', '.debug', '.drectve'))), \
            'Pending-screen BSS holder emitted code or initialized storage'
        address, size, owner = ERROR_NAME_BUFFER
        dump = Cvdump(str(DECOMP / 'build/debug/ROADRASH.pdb')).section_contributions().modules().run()
        owners = {m.id: m.obj for m in dump.modules}
        slots = [(owners.get(c.module, ''), c.size) for c in dump.sizerefs
                 if 0 < c.section <= len(rvas) and rebuilt.base + rvas[c.section - 1] + c.offset == address]
        assert len(slots) == 1 and slots[0][1] == size and slots[0][0].replace('/', '\\').split('\\')[-1] == owner, \
            'Error-name buffer is not %s at 0x%08x: %r' % (owner, address, slots)
        assert not any(address <= target < address + size for target in targets), 'Error-name buffer is referenced'

        first, last, count = NATIVE_COMMON_RANGE
        entries = [entry for address, entry in matches.items() if first <= address < last and
                   entry.entity_type in (EntityType.DATA, EntityType.STRING, EntityType.WIDECHAR)]
        assert len(entries) == count, 'Second uninitialized block holds %d entries' % len(entries)
        for entry in entries:
            assert entry.recomp_addr == entry.orig_addr, \
                'Second-block global moved from 0x%08x to 0x%08x' % (entry.orig_addr, entry.recomp_addr)
        makefile = (DECOMP / 'Makefile').read_text()
        for stem, name, address, size in COMMON_PLACEHOLDERS:
            assert (DECOMP / 'src/common' / (stem + '.C')).exists(), 'Missing placeholder unit: ' + stem
            assert '-INCLUDE:_' + name in makefile, 'Placeholder not kept: ' + name
            assert publics.get('_' + name) == address, 'Placeholder moved: ' + name
            assert not any(address <= target < address + size for target in targets), 'Placeholder is referenced: ' + name

        typed_globals = {s.name: s for s in typed_dump.globals}
        for owner, definitions in NATIVE_JOINED_COMMON_DEFINITIONS:
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            assert all(not s.size for s in obj.sections if not s.name.startswith(('.debug', '.drectve'))), \
                'Joined common holder emitted code or replacement storage: ' + owner
            symbols = {s.name: s for s in obj.symbols if s.storage == EXTERNAL and (s.section > 0 or s.value)}
            assert set(symbols) == {'_' + n for n, _, _ in definitions}, 'Audio storage inventory changed: ' + owner
            for name, address, size in definitions:
                symbol = symbols['_' + name]
                assert symbol.section == 0 and symbol.value == size, 'Audio common width/storage changed: ' + name
                assert publics.get('_' + name) == address, 'Audio common address changed: ' + name
                record = typed_globals[name]
                assert rebuilt.base + rvas[record.section - 1] + record.offset == address and \
                    typed_dump.types.get(record.type).size == size, 'Audio PDB address/width changed: ' + name
                section = rebuilt.sections['.data']
                assert rebuilt.base + section.rva + section.rawsize <= address and \
                    address + size <= rebuilt.base + section.rva + section.vsize, 'Audio storage became file-backed: ' + name
        print('PASS: %d joined common holders, %d native definitions, alignment gaps and PDB widths.' %
              (len(NATIVE_JOINED_COMMON_DEFINITIONS), sum(len(definitions) for _, definitions in NATIVE_JOINED_COMMON_DEFINITIONS)))

        placed = check_native_placements(matches)
        check_recovered_placement_controls(matches)

        for first, end in NATIVE_PLACED_IMAGES + NATIVE_LATE_IMAGES + NATIVE_MENU_IMAGES + NATIVE_SCALAR_IMAGES + NATIVE_SOUND_ANIMATION_IMAGES + NATIVE_INPUT_IMAGES + NATIVE_TAPI_IMAGES + (NATIVE_VIDEO_STATE_IMAGE, NATIVE_CAR_ART_IMAGE, NATIVE_MIDI_IMAGE):
            assert comparison.orig_bin.read(first, end - first) == comparison.recomp_bin.read(first, end - first), \
                'Native initialized-data image differs at 0x%08x..0x%08x' % (first, end)
        print('PASS: %d byte-identical placed-data images (%d bytes).' % (
            len(NATIVE_PLACED_IMAGES), sum(end - first for first, end in NATIVE_PLACED_IMAGES)), flush=True)

        obj = Obj(DECOMP / 'build/GAMEFREE.obj')
        first, end = NATIVE_VIDEO_STATE_IMAGE
        blocks = [section for section in obj.sections if section.name == '.data' and section.size
                  and not section.flags & 0x1000]
        assert len(blocks) == 1, 'Application state needs one ordinary allocation'
        native_section = blocks[0]
        assert native_section.size == end - first + 2, 'Native settings/surface allocation or dot word changed'
        assert native_section.flags & 0x00f00000 == 0x00400000, 'Application-state alignment changed'
        assert not native_section.relocations(), 'Application-state initializers gained relocations'
        assert native_section.raw == comparison.orig_bin.read(first, native_section.size), \
            'Application-state initializers or alignment gaps changed'
        assert not any(s.size for s in obj.sections if s.name in ('.bss', '.rdata')), \
            'Replacement storage in application-state data'
        assert sum(1 for s in obj.sections if s.flags & 0x20 and s.size) == 20, \
            'Application-state owner holds code beyond its teardown, entry and display-setup functions'
        for address, name, size in NATIVE_SETTINGS_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native settings field: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Settings field width changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing settings definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == address - first, 'Settings owner/offset changed: ' + name
            assert section.raw[symbol.value:symbol.value + size] == comparison.orig_bin.read(address, size), \
                'Settings initializer changed: ' + name

        obj = Obj(DECOMP / 'build/CARANIM.obj')
        blocks = [section for section in obj.sections if section.name == '.data' and section.size
                  and not section.flags & 0x1000]
        assert len(blocks) == 1 and blocks[0].size == NATIVE_CAR_ART_ALLOCATION, \
            'Traffic archive/count/art needs one complete ordinary allocation'
        native_section = blocks[0]
        assert native_section.flags & 0x00f00000 == 0x00400000, 'Traffic-art alignment changed'
        assert not any(s.size for s in obj.sections if s.name in ('.bss', '.rdata')), \
            'Replacement storage in traffic-art owner'
        assert native_section.raw[:0x18] == comparison.orig_bin.read(NATIVE_CAR_ART_IMAGE[0], 0x18), \
            'Traffic archive/count/unknown image or alignment gaps changed'
        assert {s.name for s in obj.symbols if s.storage == EXTERNAL and s.section > 0
                and obj.sections[s.section - 1] is native_section} == \
            {'_' + name for _, name, _, _ in NATIVE_CAR_ART_DEFINITIONS}, 'Traffic-art storage inventory changed'
        for address, name, offset, size in NATIVE_CAR_ART_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native car-art field: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Car-art field width changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing car-art definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section is native_section and symbol.value == offset, \
                'Car-art owner/allocation changed: ' + name
        for address, payload, name in NATIVE_CAR_LITERALS:
            assert matches[address].entity_type == EntityType.STRING, 'Car path is not pooled: ' + name
            assert matches[address].recomp_addr == address, 'Non-native car path: ' + name
            symbol = next(s for s in obj.symbols if s.name == name)
            section = obj.sections[symbol.section - 1]
            assert symbol.value == 0 and section.raw == payload, 'Car literal allocation changed: ' + name
            assert section.name == '.data' and section.flags & 0x1000, 'Car literal is not a data COMDAT: ' + name
            assert section.flags & 0x00f00000 == 0x00300000, 'Car literal is not four-byte aligned: ' + name
        for operand, target in NATIVE_CAR_LITERAL_REFS:
            expected = struct.pack('<I', target)
            assert comparison.orig_bin.read(operand, 4) == expected, 'Retail car-path reference differs'
            assert comparison.recomp_bin.read(operand, 4) == expected, 'Native car-path reference differs'
        assert comparison.recomp_bin.read(0x00448570, 3) == bytes.fromhex('668b0d'), 'Dot-path read is not a WORD load'
        assert comparison.recomp_bin.read(0x00448573, 4) == struct.pack('<I', matches[0x004754d0].recomp_addr), \
            'Dot-path read no longer reaches the preserved WORD'
        obj = Obj(DECOMP / 'build/ERRORMSG.obj')
        assert not any(section.size for section in obj.sections if section.name == '.data'), \
            'Replacement storage in ERRORMSG'

        for address, owner, name, offset, size, allocation in INPUT_DATA_DEFINITIONS:
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            actual = matches[address].recomp_addr
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Input data extent changed: ' + name
            expected = comparison.orig_bin.read(address, size)
            assert comparison.recomp_bin.read(actual, size) == expected, 'Input data image changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing input definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset and section.size == allocation, \
                'Input data owner/allocation changed: ' + name
            if address == 0x00465ae0:
                expected_relocs = [(row * 0x38 + 0x2c, 6,
                                   '@BeginControlRebind@4' if row < 9 else '@ApplyControlDefaults@4')
                                  for row in range(11)]
                assert [(at, kind, obj.by_index[target].name) for at, target, kind in section.relocations()] == \
                    expected_relocs, 'Input-control callback relocations changed'
            else:
                assert section.raw[offset:offset + size] == expected, 'Input initializer changed: ' + name
        # Native DWORD count, full binding destination and byte-indexed joystick
        # state. Keep instruction widths as well as the new physical addresses.
        for site, prefix, target, suffix in (
            (0x0042388c, b'\x8b\x15', 0x00465fb0, b''),
            (0x0040fe17, b'\xbf', 0x00465fb8, b''),
            (0x0041f431, b'\x8a\x82', 0x00465fe0, b''),
            (0x0041f45c, b'\xc6\x86', 0x00465fe0, b'\0'),
        ):
            expected = prefix + struct.pack('<I', target) + suffix
            assert comparison.orig_bin.read(site, len(expected)) == comparison.recomp_bin.read(site, len(expected)) == expected, \
                'Input count, binding or joystick operand changed'

        address, owner, name, width = RACE_SELECTION
        assert matches[address].recomp_addr == address, 'Race selection moved: ' + name
        assert matches[address].any_size(ImageId.RECOMP) == width, 'Race selection is not two bytes: ' + name
        assert address + 1 not in matches, 'The course index has its own entry beside the race selection'
        assert comparison.orig_bin.read(address, width) == comparison.recomp_bin.read(address, width) == bytes(width), \
            'Race selection initializer changed'
        obj = Obj(DECOMP / 'build' / (owner + '.obj'))
        symbol = next(s for s in obj.symbols if s.name == '_' + name)
        assert symbol.storage == EXTERNAL and obj.sections[symbol.section - 1].name == '.data', 'Missing ' + name
        for path in (DECOMP / 'build').glob('*.obj'):
            for s in Obj(path).symbols:
                assert not (s.name in ('_g_bSelectedRacerIndex', '_g_bCurrentCourseIndex') and s.section > 0), \
                    'Separate scalar storage for the race selection in ' + path.name
        for address, owner, name, offset, width, allocation in NATIVE_TAPI_DEFINITIONS + TAPI_TEXT_DEFINITIONS:
            actual = matches[address].recomp_addr
            if (address, owner, name, offset, width, allocation) in NATIVE_TAPI_DEFINITIONS:
                assert actual == address, 'Non-native TAPI field: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == width, 'TAPI field width changed: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            section = obj.sections[symbol.section - 1]
            assert symbol.storage == EXTERNAL and section.name == '.data' and symbol.value == offset and section.size == allocation, \
                'TAPI owner/allocation changed: ' + name
            expected = bytearray(comparison.orig_bin.read(address, width))
            if address == 0x00467308:
                for index in range(5):
                    field = index * 16 + 8
                    target = struct.unpack_from('<I', expected, field)[0]
                    assert target in matches, 'Unbound dial-token string'
                    struct.pack_into('<I', expected, field, matches[target].recomp_addr)
                assert [at for at, _, kind in section.relocations() if offset <= at < offset + width and kind == 6] == \
                    [offset + index * 16 + 8 for index in range(5)], 'Dial-token pointer relocations changed'
            else:
                assert section.raw[offset:offset + width] == expected, 'TAPI initializer changed: ' + name
            assert comparison.recomp_bin.read(actual, width) == expected, 'TAPI image or pointer target changed: ' + name
        obj = Obj(DECOMP / 'build/TAPISESSION.obj')
        for index, name in enumerate(('g_szPhoneAddress', 'g_szDisplayableNumber', 'g_szDialableNumber')):
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and section.size == 0xf4d and symbol.value == 0x38 + index * 1024, \
                'Consecutive telephony-buffer allocation changed: ' + name
            entry = matches[0x00466700 + index * 1024]
            assert entry.any_size(ImageId.RECOMP) == 1024, 'Telephony-buffer width changed: ' + name
            assert comparison.recomp_bin.read(entry.recomp_addr, 1024) == bytes(1024), \
                'Telephony-buffer initial contents changed: ' + name
        obj = Obj(DECOMP / 'build/MENUSCREENS.obj')
        scroll = next(s for s in obj.symbols if s.name == '_g_nSplashScrollStep')
        section = obj.sections[scroll.section - 1]
        assert section.name == '.data' and section.size == 0x20d4 and scroll.value == 0, 'Scroll-step allocation changed'
        assert matches[0x00468f50].any_size(ImageId.RECOMP) == 4 and section.raw[0:4] == struct.pack('<I', 1), \
            'Scroll-step width or initializer changed'
        assert comparison.recomp_bin.read(matches[0x00468f50].recomp_addr, 4) == comparison.orig_bin.read(0x00468f50, 4), \
            'Linked scroll-step value changed'
        lengths = next(s for s in obj.symbols if s.name == '_g_adwTrackLengths')
        section = obj.sections[lengths.section - 1]
        assert section.name == '.data' and section.size == 0x20d4 and lengths.value == 8, 'Track-length allocation changed'
        assert section.raw[8:0x6c] == comparison.orig_bin.read(0x00468f58, 100), 'Track-length initializer changed'
        assert section.raw[0x6c:0x70] == bytes(4), 'Track-length alignment before menu prices changed'

        obj = Obj(DECOMP / 'build/TAPISESSION.obj')
        assert [s.size for s in obj.sections if s.name == '.data' and s.size > 2 and not s.flags & 0x1000] == [0xf4d], \
            'Replacement storage in TAPISESSION'

        obj = Obj(DECOMP / 'build/INPUT.obj')
        initialized = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000]
        assert len(initialized) == 1 and initialized[0].size == 0xb92, \
            'Consolidated input initialized allocation changed'
        assert comparison.recomp_bin.read(0x0040fc0a, 6) == bytes.fromhex('8a038a0e3ac8'), \
            'ClearControlBinding byte-load order regressed'

        obj = Obj(DECOMP / 'build/MIDIMUSIC.obj')
        for address, name, offset, size in NATIVE_MIDI_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native MIDI field: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'MIDI field width changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing MIDI definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset and section.size == 0x50, \
                'MIDI owner/allocation changed: ' + name
            relocations = section.relocations()
            if size == 4:
                assert section.raw[offset:offset + size] == bytes(size), 'MIDI state is not initially zero'
            else:
                assert [at for at, _, kind in relocations if offset <= at < offset + size and kind == 6] == \
                    list(range(offset, offset + size, 4)), 'MIDI table lost a pointer relocation: ' + name
        assert comparison.recomp_bin.read(0x0046d94c, 4) == struct.pack('<I', 0x0046d8d8), \
            'Clown sound-bank slot must still point at Grunge5'

        obj = Obj(DECOMP / 'build/RACESOUND.obj')
        initialized = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000]
        assert len(initialized) == 1 and initialized[0].size == 0x34, 'Race-audio initialized allocation changed'
        assert initialized[0].raw == comparison.orig_bin.read(0x0046d978, 0x34), \
            'Complete race-audio state image changed'
        assert not initialized[0].relocations(), 'Race-audio state gained a relocation'
        functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                          if s.storage == EXTERNAL and s.section > 0 and s.type == 32)
        assert functions == (('_ServiceRaceAudio', 53), ('@UpdateEngineRpm@4', 188),
                             ('_UpdatePlayerAudioEvents', 328), ('@LogSkidEvent@4', 99),
                             ('_ProcessAudioStreams', 146), ('@ApplyEngineAudio@4', 206),
                             ('@CalculateRacerAudio@4', 398), ('@GetMeanBranchGap@4', 133),
                             ('@RouteAudioStream@8', 92), ('@ControlEngineStream@8', 84),
                             ('@ControlCarEngineStream@8', 79), ('@FindClosestAudioRacer@8', 262),
                             ('_ProcessAudioEvents', 1608), ('@CalculateAudioProperties@20', 359),
                             ('@ProcessRiderSlideLoop@4', 303), ('@ProcessCopSiren@4', 587),
                             ('@PlayOffRoadSkidSound@4', 110), ('_InitializeRaceAudio', 192),
                             ('_LoadAudioSamples', 905), ('@ShutdownAudioOutput@4', 112),
                             ('_PauseAudioStreams', 64), ('_ResumeAudioStreams', 63),
                             ('_CalculateAudioVolumes', 1281), ('_DequeueAudioEvent', 64),
                             ('@QueueAudioEvent@12', 178)), 'Race-audio function order or extents changed'
        literals = [s for s in obj.sections if s.name == '.data' and s.flags & 0x1000]
        assert len(literals) == 71 and sum(s.size for s in literals) == 616, 'Race-audio literal inventory changed'
        assert all(s.flags & 0x00f00000 == 0x00300000 for s in literals), 'Race-audio literal alignment changed'
        for address, name, size in NATIVE_SOUND_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native sound field: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Sound field width changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing sound definition: ' + name
            section = obj.sections[symbol.section - 1]
            offset = address - 0x0046d978
            assert section.name == '.data' and symbol.value == offset and section.size == 0x34, \
                'Sound owner/allocation changed: ' + name
            assert section.raw[offset:offset + size] == comparison.orig_bin.read(address, size), \
                'Sound initializer changed: ' + name

        for address, owner, name, offset, size, allocation in NATIVE_SCHEDULER_DEFINITIONS + RACE_DISPLACED_DEFINITIONS:
            actual = matches[address].recomp_addr
            if (address, owner, name, offset, size, allocation) in NATIVE_SCHEDULER_DEFINITIONS:
                assert actual == address, 'Non-native scheduler field: ' + name
            # A -Zd owner writes no typed record: reccmp pairs the global from its annotation, with its 4-byte slot.
            width = size if matches[address].get('data_type') else (size + 3) & ~3
            assert matches[address].any_size(ImageId.RECOMP) == width, 'Race data width changed: ' + name
            expected = comparison.orig_bin.read(address, size)
            assert comparison.recomp_bin.read(actual, size) == expected, 'Race data image changed: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing race data definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset and section.size == allocation, \
                'Race data owner/allocation changed: ' + name
            assert section.raw[offset:offset + size] == expected, 'Race data initializer changed: ' + name

        obj = Obj(DECOMP / 'build/RACERVIS.obj')
        entries = [entry for address, entry in matches.items() if 0x004746b8 <= address < 0x00474d88
                   and entry.entity_type == EntityType.DATA]
        assert len(entries) == 54, 'Incomplete rider animation data image'
        for entry in entries:
            assert entry.recomp_addr == entry.orig_addr, 'Non-native rider animation data: ' + entry.name
            symbol = next(s for s in obj.symbols if s.name == entry.get('symbol'))
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing animation definition: ' + entry.name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == entry.orig_addr - 0x004746b8 and section.size == 0x6d0, \
                'Animation owner/allocation changed: ' + entry.name
        for address, size in ((0x004746b8, 4), (0x00474bd8, 52 * 4), (0x00474ca8, 52 * 4), (0x00474d78, 4 * 4)):
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Animation selector/sequence extent changed'
        obj = Obj(DECOMP / 'build/OBJSCHED.obj')
        data = [section for section in obj.sections if section.name == '.data' and section.size]
        assert len(data) == 1 and data[0].size == 32 and not data[0].relocations(), \
            'Scheduler must retain only its native 32-byte initialized block'
        assert data[0].raw == comparison.orig_bin.read(0x0046dcc0, 32), 'Scheduler initialized image changed'

        assert comparison.orig_bin.read(0x0046a660, 28) == comparison.recomp_bin.read(0x0046a660, 28), \
            'Native screen/text-parameter image changed'
        obj = Obj(DECOMP / 'build/MENUSCREENS.obj')
        screen = next(s for s in obj.symbols if s.name == '_g_dwCurrentScreen')
        params = next(s for s in obj.symbols if s.name == '_g_DialogTextParams')
        section = obj.sections[screen.section - 1]
        assert screen.storage == params.storage == EXTERNAL and screen.section == params.section and \
            screen.value == 0x1710 and params.value == 0x1718 and section.name == '.data' and section.size == 0x20d4, \
            'Screen/text-parameter owner or allocation changed'
        assert matches[0x0046a660].any_size(ImageId.RECOMP) == 4 and matches[0x0046a668].any_size(ImageId.RECOMP) == 20, \
            'Screen word or DRAWTEXTPARAMS width changed'
        obj = Obj(DECOMP / 'build/MENUSCREENS.obj')
        functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                          if s.storage == EXTERNAL and s.section > 0 and s.type == 32)
        names = [name for name, size in functions]
        start = names.index('_RefreshDialogMessage')
        assert functions[start:start + 13] == (('_RefreshDialogMessage', 17), ('@DrawDialogMessage@8', 1009),
                             ('@SetScreenDirty@4', 23), ('@InvalidateWindowArea@12', 122),
                             ('@RenderDialogAreas@8', 113), ('@RenderDialogItem@8', 624),
                             ('@TranslateControlId@4', 120), ('@DrawTextWithEffects@16', 765),
                             ('@DrawHotkeyText@16', 492), ('@DrawDialogText@16', 926),
                             ('@DrawControlHelpText@4', 185), ('@BuildStatusLineText@4', 452),
                             ('@BikeTypeToModelNameId@4', 164)), \
            'The dialog-drawing code must retain all thirteen native-order bodies and extents'
        start = names.index('_OnKlubSchmooze')
        # The result code that followed in CHARMENU.C comes after these four.
        assert functions[start:start + 4] == (('_OnKlubSchmooze', 59), ('_OnChatLeave', 21),
                                              ('@GetRacerResponse@4', 634), ('@AddRaceResult@24', 450)), \
            'Schmooze/result bodies changed'
        literals = [s for s in obj.sections if s.name == '.data' and s.flags & 0x1000]
        pooled = {s.raw for s in literals}
        for raw in (b'\xe8\0', b'\x01\x02\x03\x04\0', b'%d%c%d\0', b'  %s     %s%s%s%s $%u   %s%s %s  \0',
                    b'     %s              %s      \0', b'     %s     %s     %s%s  $%u     \0', b'FNH\0', b'%d:%s\0',
                    b'%02d%c%d\0'):
            assert raw in pooled, 'Pooled dialog or Schmooze/result literal missing: %r' % raw
        assert all(s.flags & 0x00f00000 == 0x00300000 for s in literals), 'MENUSCREENS literal alignment changed'
        assert comparison.recomp_bin.read(0x0046b044, 0x94) == comparison.orig_bin.read(0x0046b044, 0x94), \
            'Complete dialog glyph/format/Schmooze literal image differs from retail'
        # The five strings ruling 1 lets stand as literals at their readers, each read where retail reads it.
        for function, base, offset, address, value in (
            ('@DrawTextWithEffects@16', 0x0041ff80, 0x187, 0x0046b048, b'\x01\x02\x03\x04\0'),
            ('@DrawTextWithEffects@16', 0x0041ff80, 0x221, 0x0046b044, b'\xe8\0'),
            ('@DrawTextWithEffects@16', 0x0041ff80, 0x24f, 0x0046b044, b'\xe8\0'),
            ('@DrawHotkeyText@16', 0x00420280, 0x16, 0x0046b048, b'\x01\x02\x03\x04\0'),
            ('@GetRacerResponse@4', 0x00420bb0, 0x271, 0x0046b0c0, b'FNH\0'),
            ('@AddRaceResult@24', 0x00420e30, 0xdc, 0x0046b0c4, b'%d:%s\0'),
        ):
            symbol = next(s for s in obj.symbols if s.name == function and s.section > 0)
            code = obj.sections[symbol.section - 1]
            literal_targets = [obj.by_index[index] for at, index, kind in code.relocations() if at == offset and kind == 6]
            assert len(literal_targets) == 1 and literal_targets[0].section > 0 and obj.sections[literal_targets[0].section - 1].raw == value, \
                'Literal reference changed in ' + function
            assert matches[base].recomp_addr == base and \
                struct.unpack('<I', comparison.recomp_bin.read(base + offset, 4))[0] == address and \
                comparison.recomp_bin.read(address, len(value)) == value, 'Literal address or contents changed in ' + function
        for address, value in ((0x0046b044, b'\xe8\0'), (0x0046b048, b'\x01\x02\x03\x04\0'), (0x0046b0c0, b'FNH\0'),
                               (0x0046b0c4, b'%d:%s\0'), (0x00467764, b'Redial\0')):
            assert address in matches and matches[address].recomp_addr == address and \
                matches[address].entity_type == EntityType.STRING and comparison.recomp_bin.read(address, len(value)) == value, \
                'reccmp no longer pairs the literal at 0x%08x' % address
        print('PASS: 13 drawing and four Schmooze/result bodies, five annotated literals at their retail readers and addresses, '
              'and five pooled formats.')

        obj = Obj(DECOMP / 'build/TRAFFICLIGHT.obj')
        blocks = [s for s in obj.sections if s.name == '.data' and s.size]
        assert len(blocks) == 1 and blocks[0].size == 0x6c and not blocks[0].flags & 0x1000, \
            'Traffic-light resources and templates must share one ordinary 108-byte allocation'
        block = blocks[0]
        assert block.flags & 0x00f00000 == 0x00400000, 'Traffic-light resource alignment changed'
        assert not any(s.size for s in obj.sections if s.name in ('.bss', '.rdata')), \
            'Replacement storage in traffic-light resources'
        definitions = {s.name for s in obj.symbols if s.storage == EXTERNAL and s.section > 0
                       and obj.sections[s.section - 1] is block}
        assert definitions == {'_' + name for name, _, _ in NATIVE_LIGHT_RESOURCE_DEFINITIONS}, \
            'Traffic-light resource inventory changed'
        expected = bytearray(comparison.orig_bin.read(0x00468ee0, 0x6c))
        callbacks = ((0x40, '@UpdateTrafficLightPhase@4', 0x0041f040),
                     (0x48, '@RetireTrafficLightSet@4', 0x0041f1f0),
                     (0x5c, '@DrawTrafficLight@8', 0x0041f220),
                     (0x68, '_HandleTrafficLightDespawnNull', 0x0041f1e0))
        assert [(at, obj.by_index[index].name, kind) for at, index, kind in block.relocations()] == \
            [(at, name, 6) for at, name, _ in callbacks], 'Traffic-light callback relocations changed'
        for offset, name, address in callbacks:
            assert struct.unpack_from('<I', expected, offset)[0] == address, 'Retail light callback changed: ' + name
            expected[offset:offset + 4] = bytes(4)
        assert block.raw == expected, 'Traffic-light resource initializers or internal gaps changed'
        assert comparison.recomp_bin.read(0x00468ee0, 0x70) == comparison.orig_bin.read(0x00468ee0, 0x70), \
            'Linked light-resource/template image changed'
        for name, offset, width in NATIVE_LIGHT_RESOURCE_DEFINITIONS:
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert obj.sections[symbol.section - 1] is block and symbol.value == offset, \
                'Traffic-light resource owner/offset changed: ' + name
            entry = matches[0x00468ee0 + offset]
            assert entry.recomp_addr == 0x00468ee0 + offset and entry.any_size(ImageId.RECOMP) == width, \
                'Traffic-light resource address or PDB width changed: ' + name
        print('PASS: seven light-resource definitions, native 108-byte allocation, four callbacks and PDB widths.')

        for owner, base, size, definitions in NATIVE_OWNER_ALLOCATIONS:
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            blocks = [s for s in obj.sections if s.name == '.data' and not s.flags & 0x1000 and s.size]
            first = next(s for s in obj.symbols if s.name == '_' + definitions[0][0])
            start = first.value - definitions[0][1]
            assert len(blocks) == 1 and 0 <= start and start + size <= blocks[0].size and \
                not [r for r in blocks[0].relocations() if start <= r[0] < start + size], \
                'Native owner allocation changed: ' + owner
            block = blocks[0]
            assert block.raw[start:start + size] == comparison.orig_bin.read(base, size) == \
                comparison.recomp_bin.read(base, size), 'Native owner image differs: ' + owner
            for name, offset, width in definitions:
                symbol = next(s for s in obj.symbols if s.name == '_' + name)
                assert symbol.storage == EXTERNAL and symbol.section > 0 and obj.sections[symbol.section - 1] is block and \
                    symbol.value == start + offset, 'Native owner/offset differs: ' + name
                entry = matches[base + offset]
                assert entry.recomp_addr == base + offset and entry.any_size(ImageId.RECOMP) == width, \
                    'Native owner address or PDB width differs: ' + name
        print('PASS: seven real-owner allocations, unchanged images, symbol offsets and PDB widths.')

        for owner, base, size, alignment, definitions in NATIVE_JOINED_ALLOCATIONS:
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            blocks = [s for s in obj.sections if s.name in ('.data', '.rdata', '.bss') and s.size]
            assert len(blocks) == 1, 'Joined owner has replacement storage or literals: ' + owner
            block = blocks[0]
            assert block.name == '.data' and not block.flags & 0x1000 and block.size == size and not block.relocs, \
                'Joined ordinary allocation changed: ' + owner
            assert 1 << (((block.flags >> 20) & 15) - 1) == alignment, 'Joined alignment changed: ' + owner
            assert block.raw == comparison.orig_bin.read(base, size) == comparison.recomp_bin.read(base, size), \
                'Joined allocation image or internal gaps differ: ' + owner
            symbols = {s.name: s for s in obj.symbols if s.storage == EXTERNAL and s.section > 0
                       and obj.sections[s.section - 1] is block}
            assert set(symbols) == {'_' + name for name, _, _ in definitions}, 'Joined storage inventory changed: ' + owner
            for name, offset, width in definitions:
                assert symbols['_' + name].value == offset, 'Joined definition moved: ' + name
                entry = matches[base + offset]
                assert entry.recomp_addr == base + offset and entry.any_size(ImageId.RECOMP) == width, \
                    'Joined address or PDB width differs: ' + name
        print('PASS: %d joined allocations, %d definitions, native alignment/gaps, initializers and PDB widths.' %
              (len(NATIVE_JOINED_ALLOCATIONS), sum(len(definitions) for _, _, _, _, definitions in NATIVE_JOINED_ALLOCATIONS)))

        obj = Obj(DECOMP / 'build/MAF.obj')
        functions = {s.name: obj.sections[s.section - 1] for s in obj.symbols
                     if s.storage == EXTERNAL and s.section > 0 and s.type == 32}
        for name, address, size in (('@TryAcquireMafLock@8', 0x0044a1a0, 0x11), ('@ReleaseMafLock@4', 0x0044a1c0, 9)):
            assert functions[name].size == size and not functions[name].relocs and \
                functions[name].raw == comparison.orig_bin.read(address, size), 'MAF lock body differs: ' + name

        obj = Obj(DECOMP / 'build/COURSETREE.obj')
        for address, name, offset, value in NATIVE_COURSE_CACHE_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native course/cache word: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == 4, 'Course/cache width changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            section = obj.sections[symbol.section - 1]
            assert symbol.storage == EXTERNAL and section.name == '.data' and symbol.value == offset and section.size == 0x40, \
                'Course/cache owner or allocation changed: ' + name
            expected = struct.pack('<I', value)
            assert section.raw[offset:offset + 4] == comparison.orig_bin.read(address, 4) == \
                comparison.recomp_bin.read(address, 4) == expected, 'Course/cache initializer changed: ' + name
        assert not any(s.name.startswith('_DAT_0047536') for s in obj.symbols), 'A retired terminator-node placeholder is back'
        blocks = [s for s in obj.sections if s.name == '.data']
        assert len(blocks) == 1 and blocks[0].size == 0x40, 'COURSETREE course/cache and terminator allocation changed'
        assert blocks[0].raw[0x10:0x30] == bytes(32), 'Unknown course/cache image gap changed'
        gap = next(s for s in obj.symbols if s.name == '_DAT_00475340')
        assert gap.storage == EXTERNAL and gap.value == 0x10 and matches[0x00475340].any_size(ImageId.RECOMP) == 32, \
            'Unknown course/cache gap owner or width changed'
        retail_targets = set()
        for site in sorted(reference.fixups())[::4]:
            retail_targets.add(struct.unpack_from('<I', reference.data, reference.offset(site))[0])
        for address, name, offset, value in COURSE_TERMINATOR_NODES:
            assert matches[address].recomp_addr == address, 'Non-native terminator node: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == 8, 'Terminator node width changed: ' + name
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            section = obj.sections[symbol.section - 1]
            assert symbol.storage == EXTERNAL and section is blocks[0] and symbol.value == offset, \
                'Terminator node owner or offset changed: ' + name
            expected = struct.pack('<II', *value)
            assert section.raw[offset:offset + 8] == comparison.orig_bin.read(address, 8) == \
                comparison.recomp_bin.read(address, 8) == expected, 'Terminator node initializer changed: ' + name
            assert not any(address <= target < address + 8 for target in retail_targets | targets), \
                'Terminator node is referenced: ' + name

        first, end = NATIVE_MAF_STATE_IMAGE
        assert comparison.orig_bin.read(first, end - first) == comparison.recomp_bin.read(first, end - first), \
            'Native drive-root/MAF state image changed'
        for address, owner, name, offset, size, allocation in NATIVE_MAF_STATE_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native drive-root/MAF state: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Drive-root/MAF width changed: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing drive-root/MAF definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset and section.size == allocation, \
                'Drive-root/MAF owner or allocation changed: ' + name
            assert section.raw[offset:offset + size] == comparison.orig_bin.read(address, size), \
                'Drive-root/MAF initializer changed: ' + name

        for site, opcode, target in ((0x004497c6, b'\xa1', 0x004755e8), (0x0044a579, b'\x68', 0x004755ec)):
            expected = opcode + struct.pack('<I', target)
            assert comparison.orig_bin.read(site, 5) == comparison.recomp_bin.read(site, 5) == expected, \
                'Drive-root DWORD load or loader-thread output pointer changed'

        for address, owner, name, offset, size, allocation in PROCESS_DISPLACED_DEFINITIONS:
            actual = matches[address].recomp_addr
            assert matches[address].any_size(ImageId.RECOMP) == size, 'Displaced process-data width changed: ' + name
            expected = comparison.orig_bin.read(address, size)
            assert comparison.recomp_bin.read(actual, size) == expected, 'Displaced process-data image changed: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing process-data definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset and section.size == allocation, \
                'Displaced process-data owner/allocation changed: ' + name
            assert section.raw[offset:offset + size] == expected, 'Displaced process-data initializer changed: ' + name

        obj = Obj(DECOMP / 'build/SCENEPROJ.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_nAutoScaleSpriteWidth')
        section = obj.sections[symbol.section - 1]
        assert section.name == '.data' and symbol.value == 0 and section.size == 4, \
            'Moving the corner table introduced replacement storage in SCENEPROJ'

        for address, owner, name, offset, allocation in NATIVE_SCALAR_DEFINITIONS:
            assert matches[address].recomp_addr == address, 'Non-native scalar: ' + name
            assert matches[address].any_size(ImageId.RECOMP) == 4, 'Scalar width changed: ' + name
            obj = Obj(DECOMP / 'build' / (owner + '.obj'))
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0, 'Missing scalar definition: ' + name
            section = obj.sections[symbol.section - 1]
            assert section.name == '.data' and symbol.value == offset and section.size == allocation, \
                'Scalar owner/allocation changed: ' + name
            assert section.raw[offset:offset + 4] == comparison.orig_bin.read(address, 4), 'Scalar initializer changed: ' + name

        obj = Obj(DECOMP / 'build/RACERS.obj')
        symbol = next(s for s in obj.symbols if s.name == '_DAT_00464078')
        assert symbol.storage == EXTERNAL and symbol.section > 0 and symbol.value == 0x5a8, 'Missing intact racer identity map'
        section = obj.sections[symbol.section - 1]
        assert section.name == '.data' and section.size == 0x7e4 and matches[0x00464078].any_size(ImageId.RECOMP) == 16, 'Racer identity extent changed'
        assert section.raw[0x5a8:0x5b8] == comparison.orig_bin.read(0x00464078, 16) == bytes(range(16)), 'Racer identity values changed'
        assert comparison.recomp_bin.read(matches[0x00464078].recomp_addr, 16) == bytes(range(16)), 'Linked racer identity values changed'
        obj = Obj(DECOMP / 'build/RENDERLIST.obj')
        sentinel = next(s for s in obj.symbols if s.name == '_g_dwBikerSheetSentinel')
        pointer = next(s for s in obj.symbols if s.name == '_g_pBikerSheetSentinel')
        assert sentinel.section == pointer.section and sentinel.value == 4 and pointer.value == 8, \
            'Sentinel pair no longer follows the race-loop DWORD'
        section = obj.sections[sentinel.section - 1]
        assert section.name == '.data' and section.size == 12, 'Race-loop/biker-sheet allocation changed'
        assert section.raw[4:8] == comparison.orig_bin.read(0x00466684, 4), 'Sentinel value changed'
        assert any(offset == 8 and obj.by_index[target].name == '_g_dwBikerSheetSentinel'
                   for offset, target, kind in section.relocations()), 'Sentinel pointer relocation changed'
        assert comparison.recomp_bin.read(matches[0x00466688].recomp_addr, 4) == struct.pack('<I', matches[0x00466684].recomp_addr), \
            'Linked sentinel pointer changed'
        obj = Obj(DECOMP / 'build/RACEOWNERS.obj')
        cop_sections = [s for s in obj.sections if s.name == '.data' and s.size]
        assert len(cop_sections) == 1 and cop_sections[0].size == 5 and cop_sections[0].raw == bytes(5), \
            'Cop pending flags no longer occupy their one native five-byte allocation'
        assert not list(cop_sections[0].relocations()), 'Cop flags gained data relocations'
        for address, name, offset in ((0x0046cf20, 'g_bCopReleasePending', 0),
                                      (0x0046cf24, 'g_bCopAnnouncementPending', 4)):
            symbol = next(s for s in obj.symbols if s.name == '_' + name)
            assert symbol.storage == EXTERNAL and symbol.section > 0 and symbol.value == offset, \
                'Cop flag owner or offset changed: ' + name
            assert obj.sections[symbol.section - 1] is cop_sections[0], 'Cop flag allocation changed: ' + name
            assert matches[address].recomp_addr == address and matches[address].any_size(ImageId.RECOMP) == 1, \
                'Cop flag address or width changed: ' + name
            assert comparison.orig_bin.read(address, 1) == comparison.recomp_bin.read(address, 1) == b'\0', \
                'Cop flag initial value changed: ' + name
        # The fork reset joined CAMSCROLL, whose only storage is its four-byte fork command index.
        reset = Obj(DECOMP / 'build/CAMSCROLL.obj')
        owned = [s.name for s in reset.symbols if s.storage == EXTERNAL and s.section > 0
                 and reset.sections[s.section - 1].name in ('.data', '.rdata', '.bss')]
        assert owned == ['_g_nForkCommandIndex'] and \
            sum(s.size for s in reset.sections if s.name in ('.data', '.rdata', '.bss')) == 4, \
            'Fork reset acquired replacement data storage'
        assert not any(s.storage == EXTERNAL and s.section == 0 and s.value for s in reset.symbols), \
            'Fork reset acquired common storage'

        # The result-control table retains all 16 records and callbacks within MENU's full allocation.
        address = 0x0046a010
        assert comparison.orig_bin.read(address, 0x380) == comparison.recomp_bin.read(matches[address].recomp_addr, 0x380), \
            'Results control records or callback targets changed'
        obj = Obj(DECOMP / 'build/MENUSCREENS.obj')
        symbol = next(s for s in obj.symbols if s.name == '_g_resultsControls')
        assert symbol.storage == EXTERNAL and symbol.section > 0 and symbol.value == 0x10c0, 'Missing results-control definition'
        section = obj.sections[symbol.section - 1]
        assert section.name == '.data' and section.size == 0x20d4, 'Results-control allocation changed'
        relocations = [(offset - symbol.value, target, kind) for offset, target, kind in section.relocations()
                       if symbol.value <= offset < symbol.value + 0x380]
        assert len(relocations) == 16 and all(offset == index * 0x38 + 0x2c and kind == 6 and
               obj.by_index[target].name == matches[0x0041f6d0].get('symbol')
               for index, (offset, target, kind) in enumerate(relocations)), 'Results-control callback relocations changed'

        print('PASS: %d native data addresses, %d native code addresses and a %d-byte initialized-data prefix at retail offsets.' %
              (len(NATIVE_DATA_ADDRESSES), len(native_code_addresses), NATIVE_DATA_PREFIX[1] - NATIVE_DATA_PREFIX[0]), flush=True)
        print('PASS: %d complete native code intervals and %d code adjacencies.' %
              (len(NATIVE_CODE_RANGES), len(NATIVE_CODE_ADJACENCIES)), flush=True)
        print('PASS: 48 native import thunks, an unchanged DCL archive member and identical text outside relocation fields.', flush=True)
        print('PASS: all 267 native import slots and the complete retail import-section image.', flush=True)
        print('PASS: %d-byte native music block at retail, its three loads based at 0x004638ec with uncovered zero fill '
              'before the curve, and %d native read-only constants.' %
              (NATIVE_MUSIC_RANGE[1] - NATIVE_MUSIC_RANGE[0], len(NATIVE_READONLY_DEFINITIONS)), flush=True)
        print('PASS: %d native racer templates within 16 bytes of retail, including all callback targets and allocation sizes.' %
              len(NATIVE_RACER_TEMPLATES), flush=True)
        print('PASS: 16 native rider-stat records following the final racer template, with all 1024 image bytes preserved.', flush=True)
        print('PASS: %d native race-data definitions and a byte-identical %d-byte setup block, including the grid pointer and alignment gap.' %
              (len(NATIVE_RACE_SETUP_DEFINITIONS), NATIVE_RACE_SETUP_RANGE[1] - NATIVE_RACE_SETUP_RANGE[0]), flush=True)
        print('PASS: %d native AI/nitro definitions, a byte-identical %d-byte data block and three indexed operands.' %
              (len(NATIVE_AI_DEFINITIONS), NATIVE_AI_RANGE[1] - NATIVE_AI_RANGE[0]), flush=True)
        print('PASS: native tunnel arch, portal segment, polygon block and %d next-corner literals, with %d data operands.' %
              (len(NATIVE_POLYGON_LITERALS), len(NATIVE_TUNNEL_ARCH_REFS) + len(NATIVE_POLYGON_REFS)), flush=True)
        print('PASS: ten unchanged dispatch callbacks within eight bytes of retail, with native COFF storage.', flush=True)
        print('PASS: %d data-adjacency constraints, %d uncovered gaps, %d endpoint object sizes, %d zeroed regions, %d initialized regions, %d uninitialized-storage regions and two shared IPX strings.' %
              (len(pairs), len(uncovered_before), len(endpoint_sizes), len(zeroed_regions), len(initialized_regions), len(native_zero_regions)), flush=True)
        print('PASS: %d native placements in %d retail-adjacency intervals.' % (placed, len(NATIVE_PLACEMENT_RANGES)), flush=True)
        print('PASS: %d byte-identical late-data images (%d bytes), including the version literal and pointer.' %
              (len(NATIVE_LATE_IMAGES), sum(end - first for first, end in NATIVE_LATE_IMAGES)), flush=True)
        print('PASS: %d byte-identical menu/font images (%d bytes) and all 16 unchanged result-control records/callbacks.' %
              (len(NATIVE_MENU_IMAGES), sum(end - first for first, end in NATIVE_MENU_IMAGES)), flush=True)
        print('PASS: native settings/process/surface/session globals and dial-up records (%d bytes).' %
              (NATIVE_VIDEO_STATE_IMAGE[1] - NATIVE_VIDEO_STATE_IMAGE[0]), flush=True)
        print('PASS: native audio/animation images (%d bytes), %d sound fields and %d scheduler fields.' %
              (sum(end - first for first, end in NATIVE_SOUND_ANIMATION_IMAGES),
               len(NATIVE_SOUND_DEFINITIONS), len(NATIVE_SCHEDULER_DEFINITIONS)), flush=True)
        print('PASS: native car-art tables and three pooled path literals (%d bytes), four path operands and the preserved dot WORD.' %
              (NATIVE_CAR_ART_IMAGE[1] - NATIVE_CAR_ART_IMAGE[0]), flush=True)
        print('PASS: native input controls/all six keymaps (%d bytes), six independent state words, unchanged presets/buffers and binding instructions.' %
              sum(end - first for first, end in NATIVE_INPUT_IMAGES), flush=True)
        print('PASS: native TAPI state/buffers/layouts, preserved diagnostics, five dial-token pointers and unchanged scroll/track data.', flush=True)
        print('PASS: native MIDI image (%d bytes), two state words, three six-pointer tables and the original clown bank.' %
              (NATIVE_MIDI_IMAGE[1] - NATIVE_MIDI_IMAGE[0]), flush=True)
        print('PASS: 54 native rider-animation definitions, unchanged sequence extents and %d intact displaced objects.' %
              len(RACE_DISPLACED_DEFINITIONS), flush=True)
        print('PASS: native current-screen word and 28-byte text-parameter image, with preserved hotkey WORD and loader-id DWORD.', flush=True)
        print('PASS: three native course/cache words and COURSETREE\'s %d unreferenced terminator nodes, with unchanged pointer, '
              'configuration, intro, loader-id and corner-map storage.' % len(COURSE_TERMINATOR_NODES), flush=True)
        print('PASS: twelve native drive-root/MAF definitions (%d bytes), original DWORD operands and preserved viewport/race-loop storage.' %
              (NATIVE_MAF_STATE_IMAGE[1] - NATIVE_MAF_STATE_IMAGE[0]), flush=True)
        print('PASS: %d unchanged displaced process-data objects.' %
              len(PROCESS_DISPLACED_DEFINITIONS), flush=True)
        print('PASS: %d first-block globals at retail addresses, %d unreferenced placeholders and the unreferenced '
              '%d-byte error-name buffer.' % (NATIVE_BSS_RANGE[2], len(BSS_PLACEHOLDERS), ERROR_NAME_BUFFER[1]), flush=True)
        print('PASS: %d second-block globals at retail addresses and %d unreferenced placeholders.' %
              (NATIVE_COMMON_RANGE[2], len(COMMON_PLACEHOLDERS)), flush=True)
    finally:
        os.chdir(previous)


if __name__ == '__main__':
    main()
