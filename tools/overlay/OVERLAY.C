// Build-only source overlay. This is new build infrastructure, not code from ROADRASH.EXE.
//
// overlay.exe [-n | -k N | -x N] src\UNIT.C
//
// Reads src\UNIT.C and its intervention record interventions\UNIT.json, and writes
// build\overlay\src\UNIT.C: the unit with each record's declarations inserted before its
// anchor line. #line directives keep every original line's number and the original file
// name, so the object's line records and the PDB name src\UNIT.C exactly as a direct compile
// does. -n writes the same file with no insertions, the optional non-matching mode; -k N applies
// only the first N records, which is how tools measure the count each record supplies; -x N applies
// every record but the Nth, which is how the tests prove each record is needed on its own.
// A record's cost is the number of declarations it inserts; a record whose cost says otherwise
// stops the build. The format and the costs are described in docs/INTERVENTIONS.md.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RECORDS 256
#define MAX_LINES 4096

enum { J_NULL, J_BOOL, J_NUMBER, J_STRING, J_ARRAY, J_OBJECT };

typedef struct Json {
    int nType;
    long nNumber;
    char *pszText;
    char *pszKey;
    struct Json *pChild;
    struct Json *pNext;
} Json;

typedef struct Record {
    const char *pszId;
    const char *pszKind;
    const char *pszBefore;
    Json *pText;
    long nPrototypes;
    long nCount;
    int nLine;
} Record;

static const char *g_pszRecordPath;
static const char *g_pszCursor;
static const char *g_pszStart;

static void Fail(const char *pszWhat, const char *pszDetail)
{
    fprintf(stderr, "overlay: %s: %s%s%s\n", g_pszRecordPath ? g_pszRecordPath : "", pszWhat,
            pszDetail ? " " : "", pszDetail ? pszDetail : "");
    exit(1);
}

static void *Allocate(size_t nSize)
{
    void *p = calloc(1, nSize);
    if (!p) Fail("out of memory", NULL);
    return p;
}

static char *ReadFileText(const char *pszPath, long *pnSize)
{
    FILE *f = fopen(pszPath, "rb");
    long nSize;
    char *pData;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    nSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    pData = (char *)Allocate(nSize + 1);
    if (fread(pData, 1, nSize, f) != (size_t)nSize) Fail("cannot read", pszPath);
    fclose(f);
    *pnSize = nSize;
    return pData;
}

static void SkipSpace(void)
{
    while (*g_pszCursor == ' ' || *g_pszCursor == '\t' || *g_pszCursor == '\r' || *g_pszCursor == '\n')
        ++g_pszCursor;
}

static void Syntax(const char *pszWhat)
{
    char szAt[32];
    sprintf(szAt, "at byte %ld", (long)(g_pszCursor - g_pszStart));
    Fail(pszWhat, szAt);
}

static char *ParseString(void)
{
    char *pOut, *p;
    const char *q;
    if (*g_pszCursor != '"') Syntax("expected a string");
    for (q = g_pszCursor + 1; *q && *q != '"'; ++q)
        if (*q == '\\' && q[1]) ++q;
    if (!*q) Syntax("unterminated string");
    pOut = p = (char *)Allocate(q - g_pszCursor);
    for (++g_pszCursor; *g_pszCursor != '"'; ++g_pszCursor) {
        if (*g_pszCursor == '\\') {
            ++g_pszCursor;
            switch (*g_pszCursor) {
            case '"': *p++ = '"'; break;
            case '\\': *p++ = '\\'; break;
            case '/': *p++ = '/'; break;
            case 't': *p++ = '\t'; break;
            case 'n': *p++ = '\n'; break;
            default: Syntax("unsupported escape (records hold ASCII only)");
            }
        } else if ((unsigned char)*g_pszCursor < 0x20 || (unsigned char)*g_pszCursor > 0x7e) {
            Syntax("records hold printable ASCII only");
        } else {
            *p++ = *g_pszCursor;
        }
    }
    ++g_pszCursor;
    return pOut;
}

static Json *ParseValue(void)
{
    Json *pValue = (Json *)Allocate(sizeof(Json));
    Json **ppTail;
    SkipSpace();
    if (*g_pszCursor == '{' || *g_pszCursor == '[') {
        char cClose = *g_pszCursor == '{' ? '}' : ']';
        pValue->nType = cClose == '}' ? J_OBJECT : J_ARRAY;
        ppTail = &pValue->pChild;
        ++g_pszCursor;
        SkipSpace();
        if (*g_pszCursor == cClose) { ++g_pszCursor; return pValue; }
        for (;;) {
            char *pszKey = NULL;
            Json *pItem;
            SkipSpace();
            if (pValue->nType == J_OBJECT) {
                pszKey = ParseString();
                SkipSpace();
                if (*g_pszCursor++ != ':') Syntax("expected ':'");
            }
            pItem = ParseValue();
            pItem->pszKey = pszKey;
            *ppTail = pItem;
            ppTail = &pItem->pNext;
            SkipSpace();
            if (*g_pszCursor == ',') { ++g_pszCursor; continue; }
            if (*g_pszCursor++ != cClose) Syntax("expected ',' or a closing bracket");
            return pValue;
        }
    }
    if (*g_pszCursor == '"') {
        pValue->nType = J_STRING;
        pValue->pszText = ParseString();
        return pValue;
    }
    if (*g_pszCursor == '-' || (*g_pszCursor >= '0' && *g_pszCursor <= '9')) {
        char *pEnd;
        pValue->nType = J_NUMBER;
        pValue->nNumber = strtol(g_pszCursor, &pEnd, 10);
        if (*pEnd == '.' || *pEnd == 'e' || *pEnd == 'E') Syntax("only whole numbers are allowed");
        g_pszCursor = pEnd;
        return pValue;
    }
    if (!strncmp(g_pszCursor, "true", 4)) { pValue->nType = J_BOOL; pValue->nNumber = 1; g_pszCursor += 4; return pValue; }
    if (!strncmp(g_pszCursor, "false", 5)) { pValue->nType = J_BOOL; g_pszCursor += 5; return pValue; }
    if (!strncmp(g_pszCursor, "null", 4)) { pValue->nType = J_NULL; g_pszCursor += 4; return pValue; }
    Syntax("unexpected character");
    return NULL;
}

static Json *Member(Json *pObject, const char *pszKey, int nType, int bRequired)
{
    Json *p;
    for (p = pObject->pChild; p; p = p->pNext) {
        if (!strcmp(p->pszKey, pszKey)) {
            if (p->nType != nType) Fail("wrong type for field", pszKey);
            return p;
        }
    }
    if (bRequired) Fail("missing field", pszKey);
    return NULL;
}

static void CheckKeys(Json *pObject, const char *const *ppszAllowed)
{
    Json *p;
    const char *const *pp;
    for (p = pObject->pChild; p; p = p->pNext) {
        for (pp = ppszAllowed; *pp && strcmp(*pp, p->pszKey); ++pp) {
        }
        if (!*pp) Fail("unknown field", p->pszKey);
    }
}

static const char *BaseName(const char *pszPath)
{
    const char *p, *pBase = pszPath;
    for (p = pszPath; *p; ++p)
        if (*p == '\\' || *p == '/') pBase = p + 1;
    return pBase;
}

static void MakeParents(const char *pszPath)
{
    char szDir[MAX_PATH];
    char *p;
    if (strlen(pszPath) >= sizeof(szDir)) Fail("path too long", pszPath);
    strcpy(szDir, pszPath);
    for (p = szDir; *p; ++p) {
        if (*p == '\\') {
            *p = 0;
            CreateDirectoryA(szDir, NULL);
            *p = '\\';
        }
    }
}

static void WriteLineDirective(FILE *f, int nLine, const char *pszSource, const char *pszEol)
{
    const char *p;
    fprintf(f, "#line %d \"", nLine);
    for (p = pszSource; *p; ++p) {
        if (*p == '\\') fputc('\\', f);
        fputc(*p, f);
    }
    fprintf(f, "\"%s", pszEol);
}

int main(int argc, char **argv)
{
    static const char *const s_apszTop[] = { "format", "unit", "interventions", NULL };
    static const char *const s_apszRecord[] = { "id", "kind", "before", "text", "prototypes", "count", "cost",
                                                "functions", "reason", "scope_line", "scope_diagnostic", "measure_function", NULL };
    static char *s_apLines[MAX_LINES];
    static int s_anLength[MAX_LINES];
    static Record s_aRecords[MAX_RECORDS];
    int nApply = MAX_RECORDS, nSkip = 0, nArg = 1, nLines = 0, nRecords = 0, i, j;
    const char *pszSource, *pszEol = "\r\n";
    char szRecord[MAX_PATH], szOut[MAX_PATH], szStem[64], *pDot, *pText, *p;
    long nSize;
    Json *pRoot, *pList, *pItem;
    FILE *f;

    if (argc > 1 && !strcmp(argv[1], "-n")) { nApply = 0; nArg = 2; }
    else if (argc > 2 && !strcmp(argv[1], "-k")) { nApply = atoi(argv[2]); nArg = 3; }
    else if (argc > 2 && !strcmp(argv[1], "-x")) { nSkip = atoi(argv[2]); nArg = 3; if (nSkip < 1) nApply = -1; }
    if (argc != nArg + 1 || nApply < 0) {
        fprintf(stderr, "usage: overlay [-n | -k N | -x N] src\\UNIT.C\n");
        return 2;
    }
    pszSource = argv[nArg];
    if (strlen(pszSource) + 32 >= MAX_PATH || strlen(BaseName(pszSource)) >= sizeof(szStem)) Fail("path too long", pszSource);
    strcpy(szStem, BaseName(pszSource));
    pDot = strrchr(szStem, '.');
    if (pDot) *pDot = 0;
    sprintf(szRecord, "interventions\\%s.json", szStem);
    sprintf(szOut, "build\\overlay\\%s", pszSource);
    g_pszRecordPath = szRecord;

    pText = ReadFileText(pszSource, &nSize);
    if (!pText) Fail("cannot open the unit", pszSource);
    for (p = pText; p < pText + nSize;) {
        char *pEnd = (char *)memchr(p, '\n', pText + nSize - p);
        if (nLines == MAX_LINES) Fail("unit has too many lines", pszSource);
        s_apLines[nLines] = p;
        s_anLength[nLines] = pEnd ? (int)(pEnd - p + 1) : (int)(pText + nSize - p);
        if (nLines == 0 && (!pEnd || pEnd == p || pEnd[-1] != '\r')) pszEol = "\n";
        ++nLines;
        p += s_anLength[nLines - 1];
    }

    {
        char *pJson = ReadFileText(szRecord, &nSize);
        if (!pJson) Fail("cannot open the record", NULL);
        g_pszStart = g_pszCursor = pJson;
        pRoot = ParseValue();
        SkipSpace();
        if (*g_pszCursor) Syntax("trailing text after the record");
    }
    if (pRoot->nType != J_OBJECT) Fail("the record must be an object", NULL);
    CheckKeys(pRoot, s_apszTop);
    if (Member(pRoot, "format", J_NUMBER, 1)->nNumber != 1) Fail("unsupported format", NULL);
    if (_stricmp(Member(pRoot, "unit", J_STRING, 1)->pszText, BaseName(pszSource))) Fail("unit does not name", pszSource);
    pList = Member(pRoot, "interventions", J_ARRAY, 1);
    if (!pList->pChild) Fail("no interventions", NULL);

    for (pItem = pList->pChild; pItem; pItem = pItem->pNext) {
        Record *r;
        Json *pFunctions, *pLine, *pScope;
        long nCost;
        if (nRecords == MAX_RECORDS) Fail("too many interventions", NULL);
        if (pItem->nType != J_OBJECT) Fail("each intervention must be an object", NULL);
        CheckKeys(pItem, s_apszRecord);
        r = &s_aRecords[nRecords++];
        r->pszId = Member(pItem, "id", J_STRING, 1)->pszText;
        r->pszKind = Member(pItem, "kind", J_STRING, 1)->pszText;
        r->pszBefore = Member(pItem, "before", J_STRING, 1)->pszText;
        r->nCount = Member(pItem, "count", J_NUMBER, 1)->nNumber;
        nCost = Member(pItem, "cost", J_NUMBER, 1)->nNumber;
        if (!*Member(pItem, "reason", J_STRING, 1)->pszText) Fail("empty reason in", r->pszId);
        pFunctions = Member(pItem, "functions", J_ARRAY, 1);
        pScope = Member(pItem, "scope_line", J_STRING, 0);
        if (!pFunctions->pChild && !pScope) Fail("no functions named in", r->pszId);
        if (pScope) {
            if (strcmp(r->pszKind, "declarations") || nCost != 1 || pFunctions->pChild)
                Fail("file scope requires one declaration and no function names, in", r->pszId);
            if (!*pScope->pszText || !*Member(pItem, "scope_diagnostic", J_STRING, 1)->pszText ||
                !*Member(pItem, "measure_function", J_STRING, 1)->pszText)
                Fail("empty file-scope proof in", r->pszId);
        } else if (Member(pItem, "scope_diagnostic", J_STRING, 0) || Member(pItem, "measure_function", J_STRING, 0)) {
            Fail("file-scope fields require scope_line, in", r->pszId);
        }
        for (pLine = pFunctions->pChild; pLine; pLine = pLine->pNext)
            if (pLine->nType != J_STRING) Fail("functions must be names in", r->pszId);
        if (!strcmp(r->pszKind, "symbol-order")) {
            if (r->nCount != 0 || nCost != 1) Fail("symbol-order requires count zero and one declaration, in", r->pszId);
        } else if (r->nCount <= 0 && strcmp(r->pszKind, "preprocessor")) {
            Fail("count must be positive in", r->pszId);
        }
        for (i = 0; i < nRecords - 1; ++i)
            if (!strcmp(s_aRecords[i].pszId, r->pszId)) Fail("duplicate id", r->pszId);

        if (!strcmp(r->pszKind, "declarations") || !strcmp(r->pszKind, "symbol-order")) {
            long nStatements = 0;
            const char *pszLast = NULL;
            if (Member(pItem, "prototypes", J_NUMBER, 0)) Fail("declarations take text, not prototypes, in", r->pszId);
            r->pText = Member(pItem, "text", J_ARRAY, 1);
            if (!r->pText->pChild) Fail("empty text in", r->pszId);
            for (pLine = r->pText->pChild; pLine; pLine = pLine->pNext) {
                const char *q;
                if (pLine->nType != J_STRING) Fail("text lines must be strings in", r->pszId);
                // Declarations only: no bodies, no initializers, no directive that could move the
                // #line bookkeeping, and no comment, so each ';' ends one declaration.
                if (strpbrk(pLine->pszText, "{}=#\n") || strstr(pLine->pszText, "//") || strstr(pLine->pszText, "/*"))
                    Fail("text may hold declarations only, in", r->pszId);
                if (strstr(pLine->pszText, "RrStandIn_")) Fail("RrStandIn_ names are generated, not written, in", r->pszId);
                for (q = pLine->pszText; *q; ++q) {
                    if (*q == ';') ++nStatements;
                    if (*q != ' ' && *q != '\t') pszLast = q;
                }
            }
            if (!pszLast || *pszLast != ';') Fail("text must end with a complete declaration, in", r->pszId);
            if (nCost != nStatements) Fail("cost must be the number of declarations the text inserts, in", r->pszId);
        } else if (!strcmp(r->pszKind, "preprocessor")) {
            long nDirectives = 0;
            if (Member(pItem, "prototypes", J_NUMBER, 0)) Fail("preprocessor takes text, not prototypes, in", r->pszId);
            r->pText = Member(pItem, "text", J_ARRAY, 1);
            if (!r->pText->pChild) Fail("empty text in", r->pszId);
            for (pLine = r->pText->pChild; pLine; pLine = pLine->pNext) {
                const char *q;
                if (pLine->nType != J_STRING) Fail("text lines must be strings in", r->pszId);
                q = pLine->pszText;
                // No conditionals or #line, nor a continued line that could swallow our bookkeeping.
                if ((strncmp(q, "#include ", 9) && strncmp(q, "#define ", 8) && strncmp(q, "#undef ", 7)) ||
                    strpbrk(q, "\n\r") || !*q || q[strlen(q) - 1] == '\\' ||
                    strstr(q, "//") || strstr(q, "/*"))
                    Fail("preprocessor text takes include, define or undef lines only, in", r->pszId);
                ++nDirectives;
            }
            if (nCost != nDirectives) Fail("cost must be the number of preprocessor lines, in", r->pszId);
        } else if (!strcmp(r->pszKind, "filler")) {
            if (Member(pItem, "text", J_ARRAY, 0)) Fail("filler takes prototypes, not text, in", r->pszId);
            r->nPrototypes = Member(pItem, "prototypes", J_NUMBER, 1)->nNumber;
            if (r->nPrototypes <= 0 || r->nPrototypes > 999) Fail("prototypes out of range in", r->pszId);
            // Each generated `void RrStandIn_U_R_N(void);` is one counted declaration.
            if (r->nCount != r->nPrototypes) Fail("a filler's count is its prototype count, in", r->pszId);
            if (nCost != r->nPrototypes) Fail("cost must be the number of prototypes the filler inserts, in", r->pszId);
        } else {
            Fail("unknown kind in", r->pszId);
        }

        r->nLine = -1;
        for (i = 0; i < nLines; ++i) {
            int n = s_anLength[i];
            while (n && (s_apLines[i][n - 1] == '\n' || s_apLines[i][n - 1] == '\r')) --n;
            if ((int)strlen(r->pszBefore) == n && !memcmp(s_apLines[i], r->pszBefore, n)) {
                if (r->nLine >= 0) Fail("anchor matches more than one line, in", r->pszId);
                r->nLine = i;
            }
        }
        if (r->nLine < 0) Fail("anchor line not found in the unit, for", r->pszId);
    }
    if (nSkip > nRecords) Fail("-x names no record", NULL);

    MakeParents(szOut);
    f = fopen(szOut, "wb");
    if (!f) Fail("cannot write", szOut);
    WriteLineDirective(f, 1, pszSource, pszEol);
    for (i = 0; i < nLines; ++i) {
        int bInserted = 0;
        for (j = 0; j < nRecords && j < nApply; ++j) {
            Record *r = &s_aRecords[j];
            Json *pLine;
            long n;
            if (r->nLine != i || j + 1 == nSkip) continue;
            bInserted = 1;
            if (r->pText) {
                for (pLine = r->pText->pChild; pLine; pLine = pLine->pNext)
                    fprintf(f, "%s%s", pLine->pszText, pszEol);
            } else {
                for (n = 1; n <= r->nPrototypes; ++n)
                    fprintf(f, "void RrStandIn_%s_%d_%ld(void);%s", szStem, j + 1, n, pszEol);
            }
        }
        if (bInserted) WriteLineDirective(f, i + 1, pszSource, pszEol);
        fwrite(s_apLines[i], 1, s_anLength[i], f);
    }
    if (fclose(f)) Fail("cannot write", szOut);
    return 0;
}
