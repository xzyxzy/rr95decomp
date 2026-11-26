// The complete render-list object accompanies the geometry helper. None of its
// list or sprite-loading callees may be reached by the paired arithmetic cases.
#include "../../../tests/RETAIL.H"
#include "../../../src/TEXTURE.H"
#include "../../../src/RENDERREC.H"
#include "../../../src/DYNFRAME.H"
#include "../../../src/POOLEDALLOC.H"

struct QuadQueueNode *g_pSceneRenderListHead;
struct QuadQueueNode *g_pQuadQueueNextNode;
DWORD g_dwRenderNodeCoordShift;
DWORD g_dwRenderNodeCoordSnapMask;
int g_nMaxRacerCount;
BYTE g_abFlatColorTextureChunk[48];
struct DynamicFrame *g_pBikerSpriteFrameSheet;
BYTE g_bHiRes, g_bPreferVxdAllocation;
struct PooledAlloc g_aBikerSheetAlloc;

DWORD RasterizeQuadQueue(void)
{
    Fail("Unexpected rasterizer call in the intercept probe");
    return 0;
}

struct DynamicFrame *__fastcall LoadSpriteSheetMip(const char *pszPath, BYTE bPreferVxd,
                                                  struct PooledAlloc *pRecord)
{
    Fail("Unexpected sprite load in the intercept probe");
    return 0;
}

int LoadBikerFrameTables(void)
{
    Fail("Unexpected frame-table load in the intercept probe");
    return 0;
}

char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension)
{
    Fail("Unexpected path construction in the intercept probe");
    return 0;
}

void ReleaseBikerFrameTables(void)
{
    Fail("Unexpected frame-table release in the intercept probe");
}

void __fastcall FreeBikerSheetBuffer(struct PooledAlloc *pRecord)
{
    Fail("Unexpected sprite release in the intercept probe");
}
