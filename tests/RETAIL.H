#ifndef RETAIL_TEST_H
#define RETAIL_TEST_H

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void Fail(const char *pszMessage)
{
    fprintf(stderr, "%s\n", pszMessage);
    exit(2);
}

static BYTE *LoadFile(const char *pszPath, DWORD *pnSize)
{
    FILE *pFile = fopen(pszPath, "rb");
    long nSize;
    BYTE *pData;
    if (!pFile) Fail("Cannot open fixture or retail executable");
    if (fseek(pFile, 0, SEEK_END)) Fail("Cannot size input");
    nSize = ftell(pFile);
    if (nSize < 0 || nSize > 0x1000000) Fail("Unexpected input size");
    rewind(pFile);
    pData = (BYTE *)malloc(nSize ? nSize : 1);
    if (!pData || fread(pData, 1, nSize, pFile) != (size_t)nSize) Fail("Cannot read input");
    fclose(pFile);
    *pnSize = (DWORD)nSize;
    return pData;
}

static BYTE *MapTestImage(const char *pszPath, int bRetail)
{
    DWORD nSize;
    BYTE *pFile = LoadFile(pszPath, &nSize);
    IMAGE_DOS_HEADER *pDos = (IMAGE_DOS_HEADER *)pFile;
    IMAGE_NT_HEADERS *pNt;
    IMAGE_SECTION_HEADER *pSection;
    BYTE *pImage;
    DWORD dwDelta;
    DWORD nRelocPos;
    DWORD nRelocEnd;
    IMAGE_BASE_RELOCATION *pBlock;
    WORD *pEntries;
    DWORD nEntry;
    unsigned int i;
    if (nSize < sizeof(*pDos) || pDos->e_magic != IMAGE_DOS_SIGNATURE ||
        pDos->e_lfanew < 0 || (DWORD)pDos->e_lfanew > nSize - sizeof(IMAGE_NT_HEADERS)) {
        Fail("Invalid retail PE header");
    }
    pNt = (IMAGE_NT_HEADERS *)(pFile + pDos->e_lfanew);
    if (pNt->Signature != IMAGE_NT_SIGNATURE || pNt->OptionalHeader.ImageBase != 0x400000 ||
        !pNt->FileHeader.NumberOfSections || pNt->FileHeader.NumberOfSections > 16 ||
        pNt->OptionalHeader.SizeOfImage < 0x1000 || pNt->OptionalHeader.SizeOfImage > 0x1000000 ||
        pNt->OptionalHeader.SizeOfHeaders > nSize ||
        (bRetail && (pNt->FileHeader.NumberOfSections != 6 || pNt->OptionalHeader.SizeOfImage < 0xd0000 ||
                     pNt->OptionalHeader.SizeOfImage > 0x200000))) {
        Fail("Unexpected retail PE layout");
    }
    pSection = IMAGE_FIRST_SECTION(pNt);
    if ((BYTE *)(pSection + pNt->FileHeader.NumberOfSections) > pFile + nSize) {
        Fail("Invalid retail section table");
    }
    pImage = (BYTE *)VirtualAlloc(0, pNt->OptionalHeader.SizeOfImage,
                                 MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!pImage) Fail("Cannot allocate the retail image");
    memcpy(pImage, pFile, pNt->OptionalHeader.SizeOfHeaders);
    for (i = 0; i < pNt->FileHeader.NumberOfSections; ++i) {
        if (pSection[i].PointerToRawData > nSize ||
            pSection[i].SizeOfRawData > nSize - pSection[i].PointerToRawData ||
            pSection[i].VirtualAddress > pNt->OptionalHeader.SizeOfImage ||
            pSection[i].SizeOfRawData > pNt->OptionalHeader.SizeOfImage - pSection[i].VirtualAddress) {
            Fail("Invalid retail section bounds");
        }
        memcpy(pImage + pSection[i].VirtualAddress, pFile + pSection[i].PointerToRawData,
               pSection[i].SizeOfRawData);
    }
    dwDelta = (DWORD)pImage - pNt->OptionalHeader.ImageBase;
    nRelocPos = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress;
    nRelocEnd = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].Size;
    if (!nRelocPos || nRelocPos > pNt->OptionalHeader.SizeOfImage ||
        nRelocEnd > pNt->OptionalHeader.SizeOfImage - nRelocPos) Fail("Invalid retail relocations");
    nRelocEnd += nRelocPos;
    while (nRelocPos < nRelocEnd) {
        if (nRelocEnd - nRelocPos < sizeof(*pBlock)) Fail("Truncated relocation block");
        pBlock = (IMAGE_BASE_RELOCATION *)(pImage + nRelocPos);
        if (pBlock->SizeOfBlock < sizeof(*pBlock) || pBlock->SizeOfBlock > nRelocEnd - nRelocPos) {
            Fail("Invalid relocation block size");
        }
        pEntries = (WORD *)(pBlock + 1);
        for (i = 0; i < (pBlock->SizeOfBlock - sizeof(*pBlock)) / sizeof(WORD); ++i) {
            if (!(pEntries[i] >> 12)) continue;
            if ((pEntries[i] >> 12) != IMAGE_REL_BASED_HIGHLOW) Fail("Unsupported relocation type");
            nEntry = pBlock->VirtualAddress + (pEntries[i] & 0xfff);
            if (nEntry < pBlock->VirtualAddress || nEntry > pNt->OptionalHeader.SizeOfImage - 4) {
                Fail("Invalid relocation offset");
            }
            *(DWORD *)(pImage + nEntry) += dwDelta;
        }
        nRelocPos += pBlock->SizeOfBlock;
    }
    FlushInstructionCache(GetCurrentProcess(), pImage, pNt->OptionalHeader.SizeOfImage);
    free(pFile);
    return pImage;
}

static BYTE *MapRetail(const char *pszPath)
{
    return MapTestImage(pszPath, 1);
}

static void HookImport(const char *pszName, void *pFunction)
{
    BYTE *pImage = (BYTE *)GetModuleHandle(0);
    IMAGE_DOS_HEADER *pDos = (IMAGE_DOS_HEADER *)pImage;
    IMAGE_NT_HEADERS *pNt = (IMAGE_NT_HEADERS *)(pImage + pDos->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *pDll;
    DWORD *pNames, *pSlots, dwProtection;
    pDll = (IMAGE_IMPORT_DESCRIPTOR *)(pImage + pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; pDll->Name; ++pDll) {
        pNames = (DWORD *)(pImage + (DWORD)pDll->OriginalFirstThunk);
        pSlots = (DWORD *)(pImage + (DWORD)pDll->FirstThunk);
        for (; *pNames; ++pNames, ++pSlots) {
            if (*pNames & IMAGE_ORDINAL_FLAG) continue;
            if (strcmp((char *)(pImage + *pNames + 2), pszName)) continue;
            if (!VirtualProtect(pSlots, sizeof(*pSlots), PAGE_READWRITE, &dwProtection)) Fail("Cannot hook test import");
            *pSlots = (DWORD)pFunction;
            VirtualProtect(pSlots, sizeof(*pSlots), dwProtection, &dwProtection);
            return;
        }
    }
    Fail("Test import not found");
}

#endif
