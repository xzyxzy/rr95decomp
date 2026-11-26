#!/usr/bin/env python3
"""Rank src files by the patterns source review keeps finding. See README.md."""
import argparse
import ast
import collections
import json
import os
import re
import sys

KINDS = ("raw_offset", "fake_array", "wrong_cast", "decl_in_c", "magic_size", "untyped_angle")

WEIGHTS = {
    "raw_offset/deref": 3, "raw_offset/index_cast": 3, "raw_offset/vtable": 0, "raw_offset/interior": 2,
    "raw_offset/stride_index": 3, "raw_offset/stride_walk": 2, "raw_offset/reinterpret": 1,
    "raw_offset/array_interior": 1,
    "fake_array/high": 4, "fake_array/low": 1,
    "wrong_cast/int_to_ptr": 3, "wrong_cast/ptr_to_int": 2, "wrong_cast/erase": 2,
    "wrong_cast/retype_param": 2, "wrong_cast/opaque_to_record": 1,
    "wrong_cast/record_to_record": 2, "wrong_cast/upcast": 0, "wrong_cast/fn_ptr": 2, "wrong_cast/fn_table": 2,
    "wrong_cast/absolute": 1,
    "decl_in_c/struct": 3, "decl_in_c/struct_repeated": 5, "decl_in_c/enum": 1,
    "decl_in_c/proto": 0, "decl_in_c/proto_shared": 1, "decl_in_c/proto_conflict": 5,
    "decl_in_c/extern": 1,
    "magic_size/equals_size": 3, "magic_size/loop_bound": 2, "magic_size/end_pointer": 2,
    "magic_size/mem_size": 1,
    "untyped_angle/decl": 1, "untyped_angle/shift": 2, "untyped_angle/literal": 2,
}

STORAGE = {"static", "extern", "register", "auto", "typedef", "const", "volatile", "__inline", "inline"}
BUILTIN = {"int", "char", "short", "long", "unsigned", "signed", "float", "double", "void", "__int64"}
CALLCONV = {"__cdecl", "__fastcall", "__stdcall", "WINAPI", "CALLBACK", "APIENTRY", "PASCAL", "FAR", "NEAR",
            "far", "near", "_cdecl", "cdecl", "__pascal"}
SCALARS = {
    "int", "char", "short", "long", "unsigned", "signed", "float", "double", "__int64",
    "BYTE", "WORD", "DWORD", "UINT", "ULONG", "LONG", "SHORT", "USHORT", "BOOL", "INT", "CHAR", "UCHAR",
    "TCHAR", "size_t", "time_t", "FOURCC", "WPARAM", "LPARAM", "LRESULT", "MMRESULT", "HRESULT", "COLORREF",
    "ATOM", "SOCKET", "u_long", "u_short", "u_int", "u_char", "LONGLONG", "DWORDLONG", "FLOAT",
}
INTEGERS = SCALARS - {"float", "double", "FLOAT"}
SEEDED_POINTERS = {
    "LPVOID": "void", "PVOID": "void", "LPCVOID": "void", "LPBYTE": "BYTE", "PBYTE": "BYTE", "LPDWORD": "DWORD",
    "PDWORD": "DWORD", "LPSTR": "char", "LPCSTR": "char", "PSTR": "char", "PCSTR": "char", "LPWORD": "WORD",
    "LPLONG": "LONG", "PLONG": "LONG", "LPINT": "int",
}
OPAQUE_PREFIX = re.compile(r"^(H[A-Z]+|LP[A-Z0-9_]+|P[A-Z]+[A-Z0-9_]*|[A-Z0-9_]*HANDLE)$")
ANGLE_NAME = re.compile(r"(Angle|Heading|Yaw|Pitch)(\d*|Step|Delta|Rate)?$")
BASE_RECORDS = {"struct Entity"}
ANGLE_FUNCS = {"GetSineForAngle", "GetCosineForAngle", "GetSinCosForAngle", "CalculateTrackPitch"}
MEM_FUNCS = {"memset": 2, "memcpy": 2, "memcmp": 2, "memmove": 2}
JUSTIFIED = re.compile(r"on purpose|must stay|keeps? |balance|repeated|moves |shifts ", re.I)
TOKEN = re.compile(r"""
    (?P<id>[A-Za-z_]\w*)
  | (?P<num>0[xX][0-9a-fA-F]+[uUlL]*|\d+\.\d*(?:[eE][-+]?\d+)?[fFlL]?|\.\d+[fFlL]?|\d+[uUlLfF]*)
  | (?P<punct>->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||\+=|-=|\*=|/=|%=|&=|\|=|\^=|\.\.\.|[{}()\[\];,.?:~!%^&*+\-/<>=|])
""", re.X)


class Tok:
    __slots__ = ("kind", "text", "line")

    def __init__(self, kind, text, line):
        self.kind, self.text, self.line = kind, text, line

    def __repr__(self):
        return self.text


class Ty:
    __slots__ = ("base", "ptr", "dims", "fn")

    def __init__(self, base="int", ptr=0, dims=(), fn=False):
        self.base, self.ptr, self.dims, self.fn = base, ptr, tuple(dims), fn

    def elem(self):
        if self.dims:
            return Ty(self.base, self.ptr, self.dims[1:], self.fn)
        if self.ptr:
            return Ty(self.base, self.ptr - 1, (), self.fn)
        return None

    @property
    def pointerish(self):
        return bool(self.ptr or self.dims or self.fn)

    def __str__(self):
        return self.base + "*" * self.ptr + "".join("[%s]" % d for d in self.dims)


class Lexed:
    def __init__(self):
        self.toks = []
        self.comments = {}
        self.macros = {}


def lex(text):
    out = Lexed()
    i, n, line = 0, len(text), 1
    conds = []
    bol = True
    active = lambda: all(c[0] for c in conds)
    while i < n:
        c = text[i]
        if c == "\n":
            line += 1
            i += 1
            bol = True
        elif c in " \t\r\f\v":
            i += 1
        elif c == "\\" and text[i + 1:i + 3] in ("\n", "\r\n"):
            i += 1
        elif text.startswith("//", i):
            e = text.find("\n", i)
            e = n if e < 0 else e
            out.comments[line] = out.comments.get(line, "") + text[i:e]
            i = e
        elif text.startswith("/*", i):
            e = text.find("*/", i + 2)
            e = n if e < 0 else e + 2
            out.comments[line] = out.comments.get(line, "") + text[i:e]
            line += text.count("\n", i, e)
            i = e
        elif c == "#" and bol:
            e = i
            while e < n and text[e] != "\n":
                if text[e] == "\\" and text[e + 1:e + 3] in ("\n", "\r\n"):
                    e = text.find("\n", e) + 1
                    continue
                if text.startswith("//", e):
                    e2 = text.find("\n", e)
                    d_end = n if e2 < 0 else e2
                    break
                e += 1
            else:
                d_end = e
            if e < n and text[e] == "\n":
                d_end = e
            directive = text[i:d_end]
            _directive(directive, conds, out, active)
            line += text.count("\n", i, d_end)
            i = d_end
        elif c in "\"'":
            e = i + 1
            while e < n and text[e] != c and text[e] != "\n":
                e += 2 if text[e] == "\\" else 1
            if active():
                out.toks.append(Tok("str" if c == '"' else "chr", text[i:e + 1], line))
            i = e + 1
            bol = False
        else:
            m = TOKEN.match(text, i)
            if not m:
                i += 1
                continue
            if active():
                out.toks.append(Tok(m.lastgroup, m.group(), line))
            i = m.end()
            bol = False
            if m.group() in ("__asm", "_asm", "asm"):
                i, line = _skip_asm(text, i, line, out, active)
    return out


def _skip_asm(text, i, line, out, active):
    n = len(text)
    j = i
    while j < n and text[j] in " \t\r\n":
        j += 1
    if j < n and text[j] == "{":
        e = text.find("}", j)
        e = n if e < 0 else e
        line += text.count("\n", i, e + 1)
        if active():
            out.toks.append(Tok("punct", ";", line))
        return e + 1, line
    e = text.find("\n", i)
    e = n if e < 0 else e
    if active():
        out.toks.append(Tok("punct", ";", line))
    return e, line


def _directive(d, conds, out, active):
    body = d[1:].strip().replace("\\\r\n", " ").replace("\\\n", " ")
    m = re.match(r"(\w+)\s*(.*)", body, re.S)
    if not m:
        return
    word, rest = m.group(1), m.group(2)
    if word in ("if", "ifdef", "ifndef"):
        conds.append([not (word == "if" and rest.strip() == "0"), word == "if" and rest.strip() == "0"])
    elif word in ("else", "elif") and conds:
        c = conds[-1]
        c[0] = c[1]
        c[1] = False
    elif word == "endif" and conds:
        conds.pop()
    elif word == "define" and active():
        dm = re.match(r"(\w+)(\()?\s*(.*)", rest, re.S)
        if dm and not dm.group(2):
            out.macros.setdefault(dm.group(1), re.sub(r"/\*.*?\*/|//.*", "", dm.group(3)).strip())


def parse_int(text):
    m = re.fullmatch(r"(0[xX][0-9a-fA-F]+|\d+)[uUlL]*", text)
    return int(m.group(1), 0) if m else None


class Tree:
    def __init__(self):
        self.files = {}
        self.typedefs = {}
        self.records = {}
        self.record_sites = collections.defaultdict(list)
        self.globals = {}
        self.functions = {}
        self.file_globals = collections.defaultdict(dict)
        self.protos = collections.defaultdict(list)
        self.defs = collections.defaultdict(list)
        self.macros = {}
        self.findings = []
        self.global_uses = collections.defaultdict(lambda: Uses())
        self.angle_fields = []

    def const_value(self, text, depth=0):
        v = parse_int(text)
        if v is not None:
            return v
        if depth > 6:
            return None
        expr = self.macros.get(text)
        return self.eval_expr(expr, depth + 1) if expr else None

    def eval_expr(self, expr, depth=0):
        try:
            expanded = re.sub(r"[A-Za-z_]\w*", lambda m: str(self._need(m.group(), depth)), re.sub(r"(?<=[0-9a-fA-F])[uUlL]+\b", "", expr))
            node = ast.parse(expanded, mode="eval")
            return _ev(node.body)
        except (ValueError, SyntaxError, ZeroDivisionError, TypeError):
            return None

    def _need(self, name, depth):
        if name.lower().startswith("x") or name.isdigit():
            return name
        v = self.const_value(name, depth)
        if v is None:
            raise ValueError(name)
        return v

    def resolve(self, ty, depth=0):
        if ty is None:
            return None
        base, ptr, dims, fn = ty.base, ty.ptr, ty.dims, ty.fn
        for _ in range(12):
            if base in SEEDED_POINTERS:
                base, ptr = SEEDED_POINTERS[base], ptr + 1
                continue
            td = self.typedefs.get(base)
            if td is None or td.base == base:
                break
            base, ptr, dims, fn = td.base, ptr + td.ptr, dims + td.dims, fn or td.fn
        return Ty(base, ptr, dims, fn)

    def is_record(self, base):
        return base.startswith(("struct ", "union ")) or "struct " + base in self.records or base in ("POINT", "RECT")

    def is_scalar(self, base):
        return base in SCALARS

    def is_opaque(self, base):
        return base not in self.typedefs and base not in SCALARS and base != "void" and not self.is_record(base) \
            and OPAQUE_PREFIX.match(base) is not None

    def field_type(self, base, name):
        rec = self.records.get(base) or self.records.get("struct " + base) or self.records.get("union " + base)
        if rec is None:
            return None
        if name in rec:
            return rec[name]
        for k, v in rec.items():
            if k.startswith("<anon"):
                t = self.field_type(v, name)
                if t:
                    return t
        return None


def _ev(n):
    if isinstance(n, ast.Constant) and isinstance(n.value, int):
        return n.value
    if isinstance(n, ast.BinOp):
        a, b = _ev(n.left), _ev(n.right)
        ops = {ast.Add: a + b, ast.Sub: a - b, ast.Mult: a * b}
        if type(n.op) in ops:
            return ops[type(n.op)]
        if isinstance(n.op, ast.Div):
            return a // b
        if isinstance(n.op, ast.LShift):
            return a << b
        if isinstance(n.op, ast.RShift):
            return a >> b
    if isinstance(n, ast.UnaryOp) and isinstance(n.op, ast.USub):
        return -_ev(n.operand)
    raise ValueError


class Uses:
    __slots__ = ("literals", "varindex", "walk1", "stride", "casts", "ptrcasts", "line", "path", "sites", "where")

    def __init__(self):
        self.literals = set()
        self.varindex = False
        self.walk1 = False
        self.stride = 0
        self.casts = set()
        self.ptrcasts = 0
        self.line = 0
        self.path = None
        self.sites = 0
        self.where = {}


def match_close(toks, i):
    op = toks[i].text
    cl = {"(": ")", "[": "]", "{": "}"}[op]
    d = 0
    for j in range(i, len(toks)):
        t = toks[j]
        if t.kind == "punct":
            if t.text == op:
                d += 1
            elif t.text == cl:
                d -= 1
                if d == 0:
                    return j
    return len(toks) - 1


def match_open(toks, i):
    op = {")": "(", "]": "[", "}": "{"}[toks[i].text]
    cl = toks[i].text
    d = 0
    for j in range(i, -1, -1):
        t = toks[j]
        if t.kind == "punct":
            if t.text == cl:
                d += 1
            elif t.text == op:
                d -= 1
                if d == 0:
                    return j
    return 0


class Declarator:
    __slots__ = ("name", "ty", "params", "tok", "end", "is_func", "is_fnptr", "line", "dim_toks")


def parse_specs(toks, i, tree, loose=False):
    n = len(toks)
    words = []
    flags = set()
    base = None
    record_body = None
    while i < n:
        t = toks[i]
        if t.kind != "id":
            break
        w = t.text
        if w in STORAGE:
            flags.add(w)
            i += 1
        elif w in ("__declspec", "_declspec") and i + 1 < n and toks[i + 1].text == "(":
            i = match_close(toks, i + 1) + 1
        elif w in CALLCONV and words:
            break
        elif w in BUILTIN:
            words.append(w)
            i += 1
        elif w in ("struct", "union", "enum"):
            if base or words:
                return None
            tag = None
            i += 1
            if i < n and toks[i].kind == "id" and toks[i].text not in CALLCONV:
                tag = toks[i].text
                i += 1
            if i < n and toks[i].text == "{":
                e = match_close(toks, i)
                record_body = (w, tag, i, e)
                i = e + 1
            base = "%s %s" % (w, tag) if tag else "%s <anon%d>" % (w, toks[i - 1].line)
        elif base is None and not words:
            nxt = toks[i + 1].text if i + 1 < n else ""
            nk = toks[i + 1].kind if i + 1 < n else ""
            if w in tree.typedefs or w in SEEDED_POINTERS or w in SCALARS or (loose and (nk == "id" or nxt == "*")):
                base = w
                i += 1
            else:
                return None
        else:
            break
    if base is None and not words:
        return None
    if base is None:
        words2 = [x for x in words if x not in ("signed",)]
        base = "int" if words2 and all(x in ("unsigned", "int", "long", "short") for x in words2) and "short" not in words2 else (words2[-1] if words2 else "int")
        if "char" in words:
            base = "char"
        elif "short" in words:
            base = "short"
    return base, i, flags, record_body


def parse_declarator(toks, i, tree, base):
    n = len(toks)
    d = Declarator()
    d.name, d.tok, d.params, d.is_func, d.is_fnptr = None, None, None, False, False
    d.line = toks[i].line if i < n else 0
    d.dim_toks = []
    ptr = 0
    dims = []
    while i < n and (toks[i].text == "*" or toks[i].text in CALLCONV or toks[i].text in ("const", "volatile")):
        if toks[i].text == "*":
            ptr += 1
        i += 1
    if i < n and toks[i].text == "(":
        close = match_close(toks, i)
        j = i + 1
        stars = 0
        while j < close and (toks[j].text == "*" or toks[j].text in CALLCONV or toks[j].text in ("const", "volatile")):
            stars += toks[j].text == "*"
            j += 1
        if not stars and not (j < close and toks[j].kind == "id"):
            return None
        if j < close and toks[j].kind == "id":
            d.name, d.tok = toks[j].text, j
            j += 1
            while j < close and toks[j].text == "[":
                e = match_close(toks, j)
                dims.append(_dim(toks, j + 1, e, tree))
                j = e + 1
        i = close + 1
        if i < n and toks[i].text == "(":
            d.is_fnptr = stars > 0
            d.params = parse_params(toks, i, tree)
            i = match_close(toks, i) + 1
        d.ty = Ty(base, ptr + stars, dims, True) if d.is_fnptr else Ty(base, ptr + stars, dims)
        d.end = i
        return d
    if i < n and toks[i].kind == "id" and toks[i].text not in BUILTIN:
        d.name, d.tok = toks[i].text, i
        i += 1
    if i < n and toks[i].text == "(" and d.name:
        d.is_func = True
        d.params = parse_params(toks, i, tree)
        i = match_close(toks, i) + 1
    while i < n and toks[i].text == "[":
        e = match_close(toks, i)
        dims.append(_dim(toks, i + 1, e, tree))
        i = e + 1
    d.ty = Ty(base, ptr, dims)
    d.end = i
    return d


def _dim(toks, a, b, tree):
    if a >= b:
        return "?"
    v = tree.eval_expr(" ".join(t.text for t in toks[a:b])) if all(t.kind in ("num", "id", "punct") for t in toks[a:b]) else None
    return v if v is not None else "?"


def parse_params(toks, i, tree):
    close = match_close(toks, i)
    out = []
    j = i + 1
    while j < close:
        e = j
        depth = 0
        while e < close:
            t = toks[e].text
            if t in "([":
                depth += 1
            elif t in ")]":
                depth -= 1
            elif t == "," and depth == 0:
                break
            e += 1
        part = toks[j:e]
        j = e + 1
        if not part or part[0].text in ("void", "...") and len(part) == 1:
            continue
        s = parse_specs(part, 0, tree, loose=True)
        if not s:
            lone_type = len(part) == 1 and part[0].kind == "id"
            out.append((None, Ty(part[0].text if lone_type else "int"), part))
            continue
        base, k, _, _ = s
        d = parse_declarator(part, k, tree, base)
        if d is None:
            out.append((None, Ty(base), part))
        else:
            ty = d.ty
            if ty.dims:
                ty = Ty(ty.base, ty.ptr + 1, ty.dims[1:], ty.fn)
            out.append((d.name, ty, part))
    return out


def signature(params, tree):
    parts = []
    for _, ty, _ in params or []:
        r = tree.resolve(ty)
        parts.append("%s%s" % (r.base.replace("struct ", ""), "*" * r.ptr))
    return ",".join(parts)


class FileUnit:
    def __init__(self, path, is_c, lexed):
        self.path, self.is_c, self.lexed = path, is_c, lexed
        self.funcs = []


def parse_top(tree, unit):
    toks = unit.lexed.toks
    i, n = 0, len(toks)
    path = unit.path
    while i < n:
        t = toks[i]
        if t.text == ";" or t.text == "}":
            i += 1
            continue
        s = parse_specs(toks, i, tree, loose=True)
        if not s:
            if t.kind == "id" and i + 1 < n and toks[i + 1].text == "(":
                e = match_close(toks, i + 1)
                if e + 1 < n and toks[e + 1].text == "{":
                    unit.funcs.append((t.text, [], e + 1, match_close(toks, e + 1), Ty("int")))
                    i = match_close(toks, e + 1) + 1
                else:
                    i = e + 1
            else:
                i += 1
            continue
        base, k, flags, record = s
        if record:
            _record(tree, unit, record, base)
        if k < n and toks[k].text == ";":
            i = k + 1
            continue
        while k < n:
            d = parse_declarator(toks, k, tree, base)
            if d is None or d.name is None:
                k = _to_semi(toks, k)
                break
            k = d.end
            if "typedef" in flags:
                tree.typedefs[d.name] = d.ty
                if unit.is_c and record is None and base.startswith(("struct ", "union ")) and tree.records.get(base) is None:
                    pass
            elif d.is_func:
                if k < n and toks[k].text == "{":
                    e = match_close(toks, k)
                    unit.funcs.append((d.name, d.params, k, e, d.ty))
                    tree.functions.setdefault(d.name, d.ty)
                    tree.defs[d.name].append((path, toks[d.tok].line, signature(d.params, tree)))
                    k = e + 1
                    break
                tree.functions.setdefault(d.name, d.ty)
                tree.protos[d.name].append((path, toks[d.tok].line, signature(d.params, tree), unit.is_c))
            else:
                glob = tree.file_globals[path]
                glob[d.name] = d.ty
                tree.globals.setdefault(d.name, d.ty)
                if "extern" in flags and unit.is_c:
                    _emit(tree, unit, "decl_in_c/extern", toks[d.tok].line, "extern " + d.name)
                if k < n and toks[k].text == "=":
                    e = _initializer_end(toks, k)
                    if any(toks[x].text == "(" and _fn_cast_end(toks, x, tree) for x in range(k, e)):
                        _emit(tree, unit, "wrong_cast/fn_table", toks[d.tok].line, "function pointer table %s initialized through casts" % d.name)
                    unit.funcs.append((None, [], k, e, None))
                    k = e
            if not unit.is_c and not d.is_func and ANGLE_NAME.search(d.name or "") and "typedef" not in flags and False:
                pass
            if k < n and toks[k].text == ",":
                k += 1
                continue
            if k < n and toks[k].text == ";":
                k += 1
            elif k < n and toks[k].text == "{":
                k = match_close(toks, k) + 1
            break
        i = max(k, i + 1)


def _to_semi(toks, k):
    d = 0
    n = len(toks)
    while k < n:
        t = toks[k].text
        if t in "({[":
            d += 1
        elif t in ")}]":
            d -= 1
        elif t == ";" and d <= 0:
            return k + 1
        k += 1
    return k


def _initializer_end(toks, k):
    d = 0
    n = len(toks)
    while k < n:
        t = toks[k].text
        if toks[k].kind == "punct":
            if t in "({[":
                d += 1
            elif t in ")}]":
                d -= 1
            elif t in ",;" and d == 0:
                return k
        k += 1
    return k


def _record(tree, unit, record, base):
    word, tag, a, b = record
    toks = unit.lexed.toks
    fields = {}
    if word != "enum":
        i = a + 1
        while i < b:
            s = parse_specs(toks[:b], i, tree, loose=True)
            if not s:
                i = _to_semi(toks[:b], i)
                continue
            fb, k, _, sub = s
            if sub:
                _record(tree, unit, sub, fb)
            if k < b and toks[k].text == ";":
                fields["<anon%d" % k] = fb
                i = k + 1
                continue
            while k < b:
                d = parse_declarator(toks[:b], k, tree, fb)
                if d is None or d.name is None:
                    k = _to_semi(toks[:b], k)
                    break
                fields[d.name] = d.ty
                r = tree.resolve(d.ty)
                if ANGLE_NAME.search(d.name) and r.base in INTEGERS and not r.ptr and d.ty.base not in ("Angle", "LONG") and not r.dims:
                    _emit(tree, unit, "untyped_angle/decl", toks[d.tok].line, "field %s.%s is %s" % (base, d.name, d.ty))
                k = d.end
                while k < b and toks[k].text == ":":
                    k += 2
                if k < b and toks[k].text == ",":
                    k += 1
                    continue
                k += 1
                break
            i = max(k, i + 1)
        tree.records.setdefault(base, fields)
    tree.record_sites[base].append((unit.path, toks[a].line, word))
    if unit.is_c:
        unit_key = "decl_in_c/enum" if word == "enum" else "decl_in_c/struct"
        _emit(tree, unit, unit_key, toks[a].line, "%s defined in a source file" % base)


def _emit(tree, unit, key, line, text):
    just = False
    for l in range(max(1, line - 3), line + 1):
        c = unit.lexed.comments.get(l)
        if c and JUSTIFIED.search(c):
            just = True
    tree.findings.append({"file": unit.path, "line": line, "kind": key, "text": text, "justified": just})


def _cast_at(toks, i, tree):
    """Returns (Ty, index after ')') when the '(' at i opens a plain cast."""
    close = match_close(toks, i)
    if close - i < 2 or close - i > 8:
        return None
    inner = toks[i + 1:close]
    j = 0
    words = []
    while j < len(inner) and inner[j].text in ("const", "volatile", "unsigned", "signed", "struct", "union", "enum", "int", "long", "short", "char"):
        words.append(inner[j].text)
        j += 1
    base = None
    if words and words[-1] in ("struct", "union", "enum"):
        if j >= len(inner) or inner[j].kind != "id":
            return None
        base = words[-1] + " " + inner[j].text
        j += 1
    elif any(w in ("unsigned", "signed", "int", "long", "short", "char") for w in words):
        base = "char" if "char" in words else "short" if "short" in words else "int"
    elif j < len(inner) and inner[j].kind == "id" and inner[j].text not in CALLCONV:
        w = inner[j].text
        stars_follow = j + 1 < len(inner) and inner[j + 1].text == "*"
        if w in BUILTIN or w in tree.typedefs or w in SCALARS or w in SEEDED_POINTERS or stars_follow:
            base = w
            j += 1
        else:
            return None
    if base is None:
        return None
    ptr = 0
    while j < len(inner) and inner[j].text in ("*", "const", "volatile"):
        ptr += inner[j].text == "*"
        j += 1
    if j != len(inner):
        return None
    nxt = toks[close + 1] if close + 1 < len(toks) else None
    if nxt is None or not (nxt.kind in ("id", "num", "chr", "str") or nxt.text in ("(", "*", "&", "-", "~", "!", "++", "--", "+")):
        return None
    if nxt.kind == "id" and nxt.text == "sizeof":
        return None
    return Ty(base, ptr), close + 1


def _fn_cast_end(toks, i, tree):
    close = match_close(toks, i)
    inner = toks[i + 1:close]
    if len(inner) < 5:
        return None
    txt = [t.text for t in inner]
    for j in range(len(txt) - 2):
        if txt[j] == "(" and (txt[j + 1] == "*" or (txt[j + 1] in CALLCONV and txt[j + 2] == "*")):
            k = j + 1
            while txt[k] != "*":
                k += 1
            if txt[k + 1] == ")" and k + 2 < len(txt) and txt[k + 2] == "(":
                nxt = toks[close + 1] if close + 1 < len(toks) else None
                if nxt is not None and (nxt.kind == "id" or nxt.text in ("(", "*", "&")):
                    return close + 1
    return None


class FunctionScan:
    def __init__(self, tree, unit, name, params, start, end):
        self.tree, self.unit, self.name = tree, unit, name
        self.toks = unit.lexed.toks
        self.start, self.end = start, end
        self.env = {}
        self.params = set()
        self.decl_toks = set()
        self.uses = collections.defaultdict(Uses)
        self.param_casts = collections.defaultdict(lambda: [0, None, 0])
        self.global_touch = set()
        for pname, ty, part in params or []:
            if pname:
                self.env[pname] = ty
                self.params.add(pname)
                r = tree.resolve(ty)
                if ANGLE_NAME.search(pname) and r.base in INTEGERS and not r.ptr and ty.base != "Angle":
                    _emit(tree, unit, "untyped_angle/decl", part[-1].line, "parameter %s of %s is %s" % (pname, name, ty))

    def lookup(self, name):
        if name in self.env:
            return self.env[name]
        t = self.tree.file_globals[self.unit.path].get(name)
        if t is not None:
            return t
        return self.tree.globals.get(name)

    def collect_decls(self):
        toks = self.toks
        i = self.start + 1
        at_stmt = True
        while i < self.end:
            t = toks[i]
            if at_stmt and t.kind == "id":
                d_end = self._try_decl(i)
                if d_end:
                    i = d_end
                    at_stmt = True
                    continue
            at_stmt = t.text in ("{", "}", ";")
            i += 1

    def _try_decl(self, i):
        toks = self.toks
        t = toks[i]
        if t.text in ("return", "if", "else", "while", "for", "do", "switch", "case", "default", "break", "continue", "goto", "sizeof"):
            return None
        nx = toks[i + 1] if i + 1 < self.end else None
        if nx is None:
            return None
        ok = t.text in STORAGE or t.text in BUILTIN or t.text in ("struct", "union", "enum") or \
            t.text in self.tree.typedefs or t.text in SCALARS or t.text in SEEDED_POINTERS
        if not ok:
            j = i + 1
            while j < self.end and toks[j].text == "*":
                j += 1
            ok = j < self.end and toks[j].kind == "id" and toks[j + 1].text in (";", ",", "=", "[") and t.text not in self.env
        if not ok:
            return None
        s = parse_specs(toks, i, self.tree, loose=True)
        if not s:
            return None
        base, k, flags, rec = s
        if rec:
            _record(self.tree, self.unit, rec, base)
        if toks[k].text == ";":
            return k + 1
        while k < self.end:
            d = parse_declarator(toks, k, self.tree, base)
            if d is None or d.name is None:
                return None
            if "typedef" not in flags:
                self.env[d.name] = d.ty
                r = self.tree.resolve(d.ty)
                if ANGLE_NAME.search(d.name) and r.base in INTEGERS and not r.ptr and d.ty.base != "Angle" and not r.dims:
                    _emit(self.tree, self.unit, "untyped_angle/decl", toks[d.tok].line, "local %s in %s is %s" % (d.name, self.name, d.ty))
            else:
                self.tree.typedefs[d.name] = d.ty
            for x in range(k, d.end):
                self.decl_toks.add(x)
            k = d.end
            if toks[k].text == "=":
                k = _initializer_end(toks, k)
            if toks[k].text == ",":
                k += 1
                continue
            if toks[k].text == ";":
                return k + 1
            return None
        return None

    def expr_type(self, i):
        """Type of the unary expression starting at i, and the index after it."""
        toks = self.toks
        if i >= self.end + 1:
            return None, i
        t = toks[i]
        if t.text == "*":
            ty, j = self.expr_type(i + 1)
            return (self.tree.resolve(ty).elem() if ty else None), j
        if t.text == "&":
            ty, j = self.expr_type(i + 1)
            if ty is None:
                return None, j
            r = self.tree.resolve(ty)
            return Ty(r.base, r.ptr + 1, r.dims[1:] if r.dims else ()), j
        if t.text in ("-", "~", "!", "+", "++", "--"):
            return self.expr_type(i + 1)
        if t.text == "(":
            c = _cast_at(toks, i, self.tree)
            if c:
                _, j = self.expr_type(c[1])
                return c[0], j
            close = match_close(toks, i)
            inner, j = self.expr_type(i + 1)
            if j != close:
                inner = self._binary_type(i + 1, close, inner)
            return self._postfix(inner, close + 1)
        if t.kind == "num":
            return Ty("<literal>"), i + 1
        if t.kind == "str":
            return Ty("char", 1), i + 1
        if t.kind == "chr":
            return Ty("<literal>"), i + 1
        if t.kind == "id":
            if t.text == "sizeof":
                j = i + 1
                if toks[j].text == "(":
                    return Ty("<literal>"), match_close(toks, j) + 1
                _, j = self.expr_type(j)
                return Ty("<literal>"), j
            nxt = toks[i + 1].text if i + 1 < len(toks) else ""
            if nxt == "(":
                ret = self.tree.functions.get(t.text)
                j = match_close(toks, i + 1) + 1
                return self._postfix(ret, j)
            ty = self.lookup(t.text)
            if ty is None and t.text in self.tree.macros and self.tree.const_value(t.text) is not None:
                return Ty("<literal>"), i + 1
            return self._postfix(ty, i + 1)
        return None, i + 1

    def _binary_type(self, a, b, first):
        if first is None:
            return None
        r = self.tree.resolve(first)
        if r.pointerish:
            return first
        d = 0
        for x in range(a, b):
            tx = self.toks[x].text
            if tx in "([":
                d += 1
            elif tx in ")]":
                d -= 1
            elif d == 0 and tx in ("+", "-"):
                ty, _ = self.expr_type(x + 1)
                if ty and self.tree.resolve(ty).pointerish:
                    return ty
        return first

    def _postfix(self, ty, j):
        toks = self.toks
        while j < len(toks):
            t = toks[j].text
            if t == "[":
                ty = self.tree.resolve(ty).elem() if ty else None
                j = match_close(toks, j) + 1
            elif t in (".", "->"):
                name = toks[j + 1].text
                if ty:
                    r = self.tree.resolve(ty)
                    ty = self.tree.field_type(r.base, name)
                j += 2
            elif t == "(":
                j = match_close(toks, j) + 1
                ty = Ty(ty.base, ty.ptr - 1) if ty and ty.fn and ty.ptr else None
            elif t in ("++", "--"):
                j += 1
            else:
                break
        return ty, j

    def _is_const(self, tok):
        if tok.kind == "num" or tok.kind == "chr":
            return True
        return tok.kind == "id" and tok.text.upper() == tok.text and len(tok.text) > 1 and tok.text not in self.env

    def scan(self):
        toks = self.toks
        i = self.start
        while i <= self.end:
            if i in self.decl_toks:
                i += 1
                continue
            t = toks[i]
            if t.text == "(":
                self._on_paren(i)
            elif t.kind == "id":
                self._on_ident(i)
            elif t.text == "*" and toks[i + 1].text == "(":
                self._on_deref_paren(i)
            i += 1
        self._finish_vars()

    @staticmethod
    def _is_value_end(tok):
        if tok.kind == "id":
            return tok.text not in ("return", "case", "sizeof", "else")
        return tok.kind == "num" or tok.text in (")", "]")

    def _on_deref_paren(self, i):
        toks = self.toks
        prev = toks[i - 1]
        if self._is_value_end(prev):
            return
        close = match_close(toks, i + 1)
        if _cast_at(toks, i + 1, self.tree):
            return
        if toks[i + 2].kind == "id" and toks[i + 3].text in ("+", "-") and close == i + 5 and self._is_const(toks[i + 4]):
            ty = self.lookup(toks[i + 2].text)
            r = self.tree.resolve(ty) if ty else None
            if r and r.pointerish and self.tree.is_scalar(r.base):
                _emit(self.tree, self.unit, "raw_offset/deref", t_line(toks, i), "*(%s + %s)" % (toks[i + 2].text, toks[i + 4].text))

    def _on_paren(self, i):
        toks = self.toks
        tree = self.tree
        fnend = _fn_cast_end(toks, i, tree)
        if fnend:
            _emit(tree, self.unit, "wrong_cast/fn_ptr", toks[i].line, "function pointer cast: " + _snip(toks, i, fnend + 1))
            return
        c = _cast_at(toks, i, tree)
        if not c:
            return
        cast_ty, after = c
        cr = tree.resolve(cast_ty)
        line = toks[i].line
        prev = toks[i - 1]
        deref = prev.text == "*" and not self._is_value_end(toks[i - 2])
        operand, op_end = self.expr_type(after)
        snippet = _snip(toks, i, min(op_end, i + 18))
        next_tok = toks[op_end] if op_end < len(toks) else None
        wrapped_index = prev.text == "(" and toks[op_end].text == ")" and toks[op_end + 1].text == "[" if op_end + 1 < len(toks) else False
        offset_expr = self._paren_offset(after)
        if cr.ptr:
            if offset_expr is not None and (deref or True):
                kind = "raw_offset/deref" if deref else "raw_offset/interior"
                _emit(tree, self.unit, kind, line, snippet)
                return
            if wrapped_index:
                idx_close = match_close(toks, op_end + 1)
                kind = "raw_offset/vtable" if any(x.text == "lpVtbl" for x in toks[after:op_end]) else "raw_offset/index_cast"
                _emit(tree, self.unit, kind, line, _snip(toks, i - 1, idx_close + 1))
                return
            if next_tok is not None and next_tok.text in ("+", "-") and toks[op_end + 1].kind != "punct" and self._is_const(toks[op_end + 1]) and tree.is_scalar(cr.base):
                _emit(tree, self.unit, "raw_offset/interior", line, _snip(toks, i, op_end + 2))
                return
            if deref and operand is not None:
                r = tree.resolve(operand)
                if r.pointerish and r.base != cr.base:
                    _emit(tree, self.unit, "raw_offset/reinterpret", line, snippet)
                    return
        if operand is None:
            return
        o = tree.resolve(operand)
        if o.base == "<literal>":
            first = toks[after]
            if cr.ptr and first.kind == "num" and parse_int(first.text) not in (0, None):
                _emit(tree, self.unit, "wrong_cast/absolute", line, snippet)
            return
        if cr.ptr:
            if not o.pointerish and o.base in INTEGERS:
                _emit(tree, self.unit, "wrong_cast/int_to_ptr", line, snippet)
                self._note_elem_cast(after, cr, True)
                return
            self._note_elem_cast(after, cr, False)
            if not o.pointerish:
                return
            src_rec = tree.is_record(o.base)
            dst_rec = tree.is_record(cr.base)
            same = o.base == cr.base and o.ptr + len(o.dims) == cr.ptr
            if same:
                return
            if self._external_arg(i):
                return
            if src_rec and not dst_rec and cr.base != "void" and not tree.is_opaque(cr.base) or (src_rec and cr.base == "void" and self._cast_is_stored(i)):
                _emit(tree, self.unit, "wrong_cast/erase", line, snippet)
            elif src_rec and dst_rec:
                kind = "wrong_cast/upcast" if cr.base in BASE_RECORDS else "wrong_cast/record_to_record"
                _emit(tree, self.unit, kind, line, snippet)
            elif dst_rec and (tree.is_scalar(o.base) or o.base == "void"):
                root = toks[after].text if toks[after].kind == "id" else None
                if root in self.params and op_end == after + 1:
                    pc = self.param_casts[root]
                    pc[0] += 1
                    pc[1] = pc[1] or line
                    pc[2] = cr.base
                elif o.base != "void" and not re.search(r"Alloc", toks[after].text):
                    _emit(tree, self.unit, "wrong_cast/opaque_to_record", line, snippet)
        elif cr.base in INTEGERS and o.pointerish and not o.fn and not self._external_arg(i):
            _emit(tree, self.unit, "wrong_cast/ptr_to_int", line, snippet)

    def _external_arg(self, i):
        toks = self.toks
        d = 0
        for j in range(i - 1, self.start, -1):
            t = toks[j].text
            if t in (")", "]"):
                d += 1
            elif t in ("(", "["):
                if d == 0:
                    if t == "(" and toks[j - 1].kind == "id":
                        return toks[j - 1].text not in self.tree.defs and toks[j - 1].text not in ("if", "while", "for", "switch", "return")
                    return False
                d -= 1
            elif t in (";", "{", "}") and d == 0:
                return False
        return False

    def _cast_is_stored(self, i):
        return self.toks[i - 1].text == "="

    def _note_elem_cast(self, after, cast_ty, to_ptr):
        toks = self.toks
        if toks[after].kind == "id" and toks[after + 1].text == "[":
            close = match_close(toks, after + 1)
            if close == after + 3 and self._is_const(toks[after + 2]):
                key = self._use_key(toks[after].text)
                u = key[0]
                u.casts.add(str(cast_ty))
                if to_ptr:
                    u.ptrcasts += 1

    def _paren_offset(self, after):
        toks = self.toks
        if toks[after].text != "(":
            return None
        close = match_close(toks, after)
        d = 0
        for x in range(after + 1, close):
            t = toks[x]
            if t.text in ("(", "["):
                d += 1
            elif t.text in (")", "]"):
                d -= 1
            elif d == 0 and t.text in ("+", "-") and x > after + 1:
                nxt = toks[x + 1]
                if self._is_const(nxt) and (x + 2 >= close or toks[x + 2].text in ("+", "-", "*", ")")):
                    if toks[after + 1].text == "(" and _cast_at(toks, after + 1, self.tree):
                        return nxt.text
                    first_ty, _ = self.expr_type(after + 1)
                    if first_ty is None or self.tree.resolve(first_ty).pointerish:
                        return nxt.text
        return None

    def _use_key(self, name):
        if name in self.env:
            return self.uses[name], False
        return self.tree.global_uses[name], True

    def _on_ident(self, i):
        toks = self.toks
        tree = self.tree
        t = toks[i]
        name = t.text
        nxt = toks[i + 1]
        if toks[i - 1].text in (".", "->"):
            if nxt.text == "[":
                self._index_field(i)
            return
        if name in ANGLE_FUNCS and nxt.text == "(":
            self._angle_call(i)
        if ANGLE_NAME.search(name):
            self._angle_literal(i)
        ty = self.lookup(name)
        if ty is None:
            return
        r = tree.resolve(ty)
        if not r.pointerish:
            return
        elem = r.elem()
        scalar_elem = elem is not None and (tree.is_scalar(elem.base) or elem.base == "void") and not elem.dims
        if not scalar_elem:
            return
        u, is_global = self._use_key(name)
        if toks[i - 1].text == "*" and not self._is_value_end(toks[i - 2]):
            return
        if nxt.text == "[":
            close = match_close(toks, i + 1)
            inner = toks[i + 2:close]
            u.sites += 1
            if not u.line:
                u.line, u.path = t.line, self.unit.path
            u.where.setdefault(self.unit.path, t.line)
            if len(inner) == 1 and self._is_const(inner[0]):
                v = tree.const_value(inner[0].text)
                u.literals.add(v if v is not None else inner[0].text)
            else:
                u.varindex = True
                if self._stride_expr(inner) and not r.dims:
                    _emit(tree, self.unit, "raw_offset/stride_index", t.line, _snip(toks, i, close + 1))
        elif nxt.text in ("++", "--") or toks[i - 1].text in ("++", "--"):
            u.walk1 = True
        elif nxt.text in ("+=", "-=") and toks[i + 3].text == ";" and self._is_const(toks[i + 2]) and not r.dims:
            v = tree.const_value(toks[i + 2].text)
            if v == 1 or v is None and False:
                u.walk1 = True
            else:
                u.stride = max(u.stride, v or 2)
                if (v or 2) >= 3:
                    _emit(tree, self.unit, "raw_offset/stride_walk", t.line, _snip(toks, i, i + 3))
        elif nxt.text in ("+", "-") and r.dims and self._is_const(toks[i + 2]) and toks[i + 3].text in (";", ",", ")"):
            v = tree.const_value(toks[i + 2].text)
            if elem.base in ("BYTE", "char") and v and v >= 2 and toks[i - 1].text in ("=",):
                _emit(tree, self.unit, "raw_offset/array_interior", t.line, _snip(toks, i, i + 3))

    def _stride_expr(self, inner):
        txt = [t.text for t in inner]
        if "*" in txt or "<<" in txt:
            for x, tt in enumerate(txt):
                if tt in ("*", "<<") and x and x + 1 < len(txt):
                    a, b = inner[x - 1], inner[x + 1]
                    v = self.tree.const_value(b.text) if self._is_const(b) else (self.tree.const_value(a.text) if self._is_const(a) else None)
                    if v and (v >= 2 if tt == "<<" else v >= 3):
                        return True
        return False

    def _index_field(self, i):
        toks = self.toks
        tree = self.tree
        close = match_close(toks, i + 1)
        inner = toks[i + 2:close]
        name = toks[i].text
        owner = self._field_owner(i)
        if not owner:
            return
        fty = tree.field_type(owner, name)
        if fty is None:
            return
        r = tree.resolve(fty)
        elem = r.elem()
        if elem is None or elem.dims or not (tree.is_scalar(elem.base) or elem.base == "void"):
            return
        u = tree.global_uses["%s.%s" % (owner, name)]
        u.sites += 1
        if not u.line:
            u.line, u.path = toks[i].line, self.unit.path
        u.where.setdefault(self.unit.path, toks[i].line)
        if len(inner) == 1 and self._is_const(inner[0]):
            v = tree.const_value(inner[0].text)
            u.literals.add(v if v is not None else inner[0].text)
        else:
            u.varindex = True

    def _field_owner(self, i):
        toks = self.toks
        j = i - 2
        if j < self.start or toks[j].kind != "id":
            return None
        if toks[j - 1].text in (".", "->"):
            own = self._field_owner(j)
            if not own:
                return None
            ty = self.tree.field_type(own, toks[j].text)
        else:
            ty = self.lookup(toks[j].text)
        return self.tree.resolve(ty).base if ty else None

    def _angle_call(self, i):
        toks = self.toks
        close = match_close(toks, i + 1)
        txt = [t.text for t in toks[i + 2:close]]
        if ">>" in txt and "16" in txt and "ANGLE_TO_SINE_INDEX" not in txt:
            _emit(self.tree, self.unit, "untyped_angle/shift", toks[i].line, _snip(toks, i, close + 1))

    def _angle_literal(self, i):
        toks = self.toks
        for j in (i + 2, i + 3):
            if toks[i + 1].text in (">", "<", ">=", "<=", "==", "=", "+=", "-=", "!=") and j < self.end and toks[j].kind == "num":
                if j == i + 3 and toks[i + 2].text != "-":
                    continue
                v = parse_int(toks[j].text)
                if v and v >= 0x10000:
                    _emit(self.tree, self.unit, "untyped_angle/literal", toks[i].line, _snip(toks, i, j + 1))
                break

    def _finish_vars(self):
        for name, u in self.uses.items():
            ty = self.lookup(name)
            flag_fake(self.tree, self.unit, "%s in %s" % (name, self.name), u)
        for name, (count, line, base) in self.param_casts.items():
            _emit(self.tree, self.unit, "wrong_cast/retype_param", line,
                  "parameter %s of %s is cast to %s %d time(s)" % (name, self.name, base, count))
        self._scan_loops()

    def _scan_loops(self):
        toks = self.toks
        tree = self.tree
        i = self.start
        while i < self.end:
            t = toks[i]
            if t.text == "for" and toks[i + 1].text == "(":
                self._for_loop(i)
            elif t.text == "while" and toks[i - 1].text == "}" and toks[i + 1].text == "(":
                self._do_while(i)
            elif t.text in MEM_FUNCS and toks[i + 1].text == "(":
                self._mem_call(i)
            i += 1

    def _for_loop(self, i):
        toks = self.toks
        close = match_close(toks, i + 1)
        semis = [x for x in range(i + 2, close) if toks[x].text == ";"]
        if len(semis) != 2:
            return
        cond = toks[semis[0] + 1:semis[1]]
        body_start = close + 1
        if toks[body_start].text == "{":
            body_end = match_close(toks, body_start)
        else:
            body_end = body_start
            d = 0
            while body_end < self.end:
                tt = toks[body_end].text
                if tt in "({[":
                    d += 1
                elif tt in ")}]":
                    d -= 1
                elif tt == ";" and d == 0:
                    break
                body_end += 1
        self._bound(cond, body_start, body_end, toks[semis[0]].line)

    def _do_while(self, i):
        toks = self.toks
        close = match_close(toks, i + 1)
        cond = toks[i + 2:close]
        body_start = match_open(toks, i - 1)
        if toks[body_start - 1].text != "do":
            return
        self._bound(cond, body_start, i - 1, toks[i].line)
        if len(cond) >= 5 and cond[1].text in ("<", "<=", "!=") and cond[3].text == "+" and cond[4].kind == "num":
            ty = self.lookup(cond[2].text)
            r = self.tree.resolve(ty) if ty else None
            if r and r.dims:
                _emit(self.tree, self.unit, "magic_size/end_pointer", toks[i].line, " ".join(t.text for t in cond))

    def _bound(self, cond, a, b, line):
        toks = self.toks
        if len(cond) != 3 or cond[0].kind != "id" or cond[1].text not in ("<", "<=", "!=") or cond[2].kind != "num":
            return
        v = parse_int(cond[2].text)
        if v is None or v < 2:
            return
        var = cond[0].text
        arrays = []
        for x in range(a, b):
            if toks[x].kind == "id" and toks[x + 1].text == "[":
                close = match_close(toks, x + 1)
                if any(tt.text == var for tt in toks[x + 2:close]):
                    arrays.append(x)
        if not arrays:
            return
        size = v + (cond[1].text == "<=")
        best = "magic_size/loop_bound"
        names = set()
        for x in arrays:
            names.add(toks[x].text)
            ty = self.lookup(toks[x].text)
            if toks[x - 1].text in (".", "->"):
                own = self._field_owner(x)
                ty = self.tree.field_type(own, toks[x].text) if own else None
            r = self.tree.resolve(ty) if ty else None
            if r and r.dims and r.dims[0] in (size, size + 1):
                best = "magic_size/equals_size"
        _emit(self.tree, self.unit, best, line, "%s %s %s over %s" % (var, cond[1].text, cond[2].text, ",".join(sorted(names))))

    def _mem_call(self, i):
        toks = self.toks
        close = match_close(toks, i + 1)
        last = toks[close - 1]
        if last.kind != "num" or toks[close - 2].text != ",":
            return
        v = parse_int(last.text)
        if not v or v < 4:
            return
        first = toks[i + 2]
        if first.text == "&":
            first = toks[i + 3]
        ty = self.lookup(first.text) if first.kind == "id" else None
        if ty is None:
            return
        r = self.tree.resolve(ty)
        if r.dims or self.tree.is_record(r.base):
            _emit(self.tree, self.unit, "magic_size/mem_size", toks[i].line, _snip(toks, i, close + 1))


def t_line(toks, i):
    return toks[i].line


def _snip(toks, a, b):
    s = " ".join(t.text for t in toks[a:b])
    s = re.sub(r"\s*([()\[\],;])\s*", r"\1", s).replace(",", ", ")
    return s[:110]


def flag_fake(tree, unit, label, u):
    if u.varindex or not u.literals:
        return
    nums = sorted(x for x in u.literals if isinstance(x, int))
    named = [x for x in u.literals if not isinstance(x, int)]
    if not nums and len(named) < 2:
        return
    mx = nums[-1] if nums else 0
    dense = len(nums) == mx + 1
    if u.walk1 and not u.casts:
        return
    high = False
    if u.stride:
        high = True
    elif len(u.casts) >= 2 or u.ptrcasts:
        high = True
    elif nums and not dense and mx >= 2:
        high = True
    low = nums and mx >= 2
    if len(u.casts) == 1 and not u.ptrcasts and mx <= 1:
        low = True
    if not high and not low:
        return
    shown = ",".join(str(x) for x in nums + named)
    extra = ""
    if u.stride:
        extra += " walked by %d" % u.stride
    if u.casts:
        extra += " cast to " + "/".join(sorted(u.casts))
    for path, line in u.where.items():
        tree.findings.append({"file": path, "line": line, "kind": "fake_array/high" if high else "fake_array/low",
                              "text": "%s[%s]%s" % (label, shown, extra), "justified": False})


def load(src, include_jpeg=False):
    tree = Tree()
    units = []
    names = sorted(os.listdir(src))
    lexed = {}
    for name in names:
        low = name.lower()
        p = os.path.join(src, name)
        if not os.path.isfile(p) or not low.endswith((".c", ".cpp", ".h")):
            continue
        with open(p, "r", encoding="latin-1", newline="") as f:
            text = f.read()
        lx = lex(text)
        lexed[name] = lx
        for k, v in lx.macros.items():
            tree.macros.setdefault(k, v)
    headers = [n for n in lexed if n.lower().endswith(".h")]
    sources = [n for n in lexed if not n.lower().endswith(".h")]
    for n in headers + sources:
        toks = lexed[n].toks
        for i, t in enumerate(toks):
            if t.text == "typedef":
                s = parse_specs(toks, i, tree, loose=True)
                if not s:
                    continue
                k = s[1]
                while k < len(toks):
                    decl = parse_declarator(toks, k, tree, s[0])
                    if decl is None or decl.name is None:
                        break
                    tree.typedefs.setdefault(decl.name, Ty(decl.name))
                    k = decl.end
                    if toks[k].text != ",":
                        break
                    k += 1
    for _ in range(2):
        tree.findings = []
        tree.record_sites.clear()
        tree.protos.clear()
        tree.defs.clear()
        units = []
        for n in headers + sources:
            u = FileUnit(n, not n.lower().endswith(".h"), lexed[n])
            parse_top(tree, u)
            units.append(u)
    tree.units = units
    return tree


def analyze(tree):
    for unit in tree.units:
        for name, params, start, end, _ in unit.funcs:
            scan = FunctionScan(tree, unit, name or "<initializer>", params, start, end)
            if name:
                scan.collect_decls()
            scan.scan()
    for key, u in tree.global_uses.items():
        unit = next(x for x in tree.units if x.path == u.path) if u.path else tree.units[0]
        flag_fake(tree, unit, key, u)
    _cross_file(tree)
    seen = set()
    out = []
    for f in tree.findings:
        k = (f["file"], f["line"], f["kind"], f["text"])
        if k not in seen:
            seen.add(k)
            f["weight"] = WEIGHTS[f["kind"]]
            out.append(f)
    tree.findings = out
    return tree


def _cross_file(tree):
    for name, sites in tree.protos.items():
        in_c = [s for s in sites if s[3]]
        if not in_c:
            continue
        defs = tree.defs.get(name, [])
        allsigs = {s[2] for s in sites} | {d[2] for d in defs}
        conflict = len({x for x in allsigs if x}) > 1
        files = {s[0] for s in sites} | {d[0] for d in defs}
        for path, line, sig, _ in in_c:
            kind = "decl_in_c/proto_conflict" if conflict else "decl_in_c/proto_shared" if len(files) > 1 else "decl_in_c/proto"
            unit = next(u for u in tree.units if u.path == path)
            text = "%s(%s)" % (name, sig)
            if conflict:
                text += " disagrees: " + " | ".join(sorted(allsigs))[:80]
            elif len(files) > 1:
                text += " also in %d other file(s)" % (len(files) - 1)
            _emit(tree, unit, kind, line, text)
    for base, sites in tree.record_sites.items():
        if base.startswith("enum") or "<anon" in base:
            continue
        files = {s[0] for s in sites}
        if len(files) > 1:
            for path, line, _ in sites:
                if path.lower().endswith((".c", ".cpp")):
                    unit = next(u for u in tree.units if u.path == path)
                    _emit(tree, unit, "decl_in_c/struct_repeated", line, "%s also defined in %s" % (base, ", ".join(sorted(files - {path}))[:60]))


def summarize(findings):
    per = {}
    for f in findings:
        d = per.setdefault(f["file"], {"file": f["file"], "score": 0, **{k: 0 for k in KINDS}})
        d["score"] += f["weight"]
        d[f["kind"].split("/")[0]] += 1
    return sorted(per.values(), key=lambda d: (-d["score"], d["file"]))


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--src", default=os.path.join(here, "..", "..", "src"), help="source folder, default src")
    ap.add_argument("--top", type=int, default=25, help="files in the table, 0 for all")
    ap.add_argument("--file", help="print every finding in this file")
    ap.add_argument("--kind", help="only this kind or kind/subkind")
    ap.add_argument("--json", help="write every finding to this file")
    ap.add_argument("--totals", action="store_true", help="print counts per subkind")
    a = ap.parse_args(argv)
    tree = analyze(load(a.src))
    fs = tree.findings
    if a.kind:
        fs = [f for f in fs if f["kind"] == a.kind or f["kind"].split("/")[0] == a.kind]
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(fs, f, indent=1)
    if a.file:
        for f in sorted((x for x in fs if x["file"].lower() == a.file.lower()), key=lambda x: x["line"]):
            print("%s:%d: %s: %s%s" % (f["file"], f["line"], f["kind"], f["text"], "  [commented]" if f["justified"] else ""))
        return 0
    rows = summarize(fs)
    print("%-22s %6s %6s %6s %6s %6s %6s %6s" % ("file", "score", "offset", "array", "cast", "decl", "size", "angle"))
    for d in rows[: a.top or None]:
        print("%-22s %6d %6d %6d %6d %6d %6d %6d" % (d["file"], d["score"], d["raw_offset"], d["fake_array"], d["wrong_cast"], d["decl_in_c"], d["magic_size"], d["untyped_angle"]))
    print("%d findings in %d of %d files, score %d" % (len(fs), len(rows), len(tree.units), sum(d["score"] for d in rows)))
    if a.totals:
        c = collections.Counter(f["kind"] for f in fs)
        for k in sorted(c):
            print("%-30s %d" % (k, c[k]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
