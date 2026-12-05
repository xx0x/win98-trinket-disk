/*
 * D3W98SE - Windows 98 SE patch for Doom 3 / Doom 3: Resurrection of Evil
 *
 * Doom 3 1.2 and later import KERNEL32!GlobalMemoryStatusEx, which Windows 98
 * doesn't have, so the loader refuses to start the game. This tool patches the
 * game executables in place (with .bak backups):
 *
 *   - the import is renamed to GlobalMemoryStatus (present on Windows 95+),
 *   - a new section ".w98p" gets a small stub GlobalMemoryStatusEx that calls
 *     GlobalMemoryStatus and converts MEMORYSTATUS -> MEMORYSTATUSEX,
 *   - the entry point first moves the real GlobalMemoryStatus address from the
 *     import slot into the section and puts the stub address into the slot,
 *     then jumps to the original entry point.
 *
 * The code added to the game is position independent, so it also works in
 * DLLs that get relocated. Files are recognised by their import table, not by
 * a fixed list of versions. SafeDisc-wrapped executables (the 1.0/1.1 CD
 * originals) are refused: their real import table is resolved by SafeDisc.
 *
 * Freestanding Win32 console program (no C runtime), build with build.sh.
 */
#include <windows.h>
#include <stdarg.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

void *memset(void *d, int c, unsigned int n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, unsigned int n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }

#define VERSION "1.0"

static int memcmp_(const void *a, const void *b, u32 n) {
    const u8 *x = a, *y = b;
    while (n--) if (*x++ != *y++) return 1;
    return 0;
}

/* ------------------------------------------------------------------ output */
static HANDLE g_out, g_in;

static void raw(const char *s, int n) {
    DWORD w;
    if (n < 0) n = lstrlenA(s);
    WriteFile(g_out, s, n, &w, NULL);
}
static void out(const char *fmt, ...) {
    char b[1100]; va_list a; int n;
    va_start(a, fmt); n = wvsprintfA(b, fmt, a); va_end(a);
    raw(b, n);
}
static int up(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }
static int s_ieq(const char *a, const char *b) {
    while (*a && up(*a) == up(*b)) a++, b++;
    return up(*a) == up(*b);
}
static int s_iend(const char *s, const char *e) {
    int a = lstrlenA(s), b = lstrlenA(e);
    return a >= b && s_ieq(s + a - b, e);
}

/* ------------------------------------------------------------------ crc32 */
static u32 g_crct[256];
static u32 crc32(const u8 *p, u32 n) {
    u32 c = 0xFFFFFFFF;
    if (!g_crct[1]) {
        u32 i, k, v;
        for (i = 0; i < 256; i++) { for (v = i, k = 0; k < 8; k++) v = (v >> 1) ^ (0xEDB88320 & -(v & 1)); g_crct[i] = v; }
    }
    while (n--) c = g_crct[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return ~c;
}

/* ------------------------------------------------------------------ files */
#define EXTRA 0x30000   /* room for the new section */

static u8 *read_file(const char *path, u32 *size) {
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD n, r;
    u8 *b;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    n = GetFileSize(h, NULL);
    if (n == 0xFFFFFFFF || n > 64 * 1024 * 1024 ||
        !(b = VirtualAlloc(NULL, n + EXTRA, MEM_COMMIT, PAGE_READWRITE))) { CloseHandle(h); return NULL; }
    if (!ReadFile(h, b, n, &r, NULL) || r != n) { CloseHandle(h); VirtualFree(b, 0, MEM_RELEASE); return NULL; }
    CloseHandle(h);
    *size = n;
    return b;
}
static void free_file(u8 *b) { if (b) VirtualFree(b, 0, MEM_RELEASE); }

/* writes the file and reads it back; returns 0 or a Windows error code */
static DWORD write_file(const char *path, const u8 *b, u32 n) {
    HANDLE h;
    DWORD w, e;
    u8 *chk;
    u32 cn;
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);   /* CD installs can leave files read-only */
    h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() ? GetLastError() : 1;
    if (!WriteFile(h, b, n, &w, NULL) || w != n) { e = GetLastError(); CloseHandle(h); return e ? e : 1; }
    CloseHandle(h);
    if (!(chk = read_file(path, &cn))) return 2;
    e = (cn != n || crc32(chk, cn) != crc32(b, n)) ? 23 : 0;   /* ERROR_CRC */
    free_file(chk);
    return e;
}

/* ------------------------------------------------------------------ PE */
typedef struct {
    u8 *d; u32 size;
    IMAGE_NT_HEADERS32 *nt;
    IMAGE_SECTION_HEADER *sec;
    int nsec;
} PEF;

static int pe_open(PEF *p, u8 *d, u32 size) {
    u32 o;
    p->d = d; p->size = size;
    if (size < 0x40 || d[0] != 'M' || d[1] != 'Z') return 0;
    o = *(u32 *)(d + 0x3C);
    if (o > size - sizeof(IMAGE_NT_HEADERS32) || *(u32 *)(d + o) != IMAGE_NT_SIGNATURE) return 0;
    p->nt = (IMAGE_NT_HEADERS32 *)(d + o);
    if (p->nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        p->nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return 0;
    p->sec = (IMAGE_SECTION_HEADER *)((u8 *)&p->nt->OptionalHeader + p->nt->FileHeader.SizeOfOptionalHeader);
    p->nsec = p->nt->FileHeader.NumberOfSections;
    if ((u8 *)(p->sec + p->nsec) > d + size) return 0;
    return 1;
}

#define BAD 0xFFFFFFFF
static u32 rva2off(PEF *p, u32 rva, u32 len) {
    int i;
    for (i = 0; i < p->nsec; i++) {
        IMAGE_SECTION_HEADER *s = &p->sec[i];
        if (rva >= s->VirtualAddress && rva - s->VirtualAddress + len <= s->SizeOfRawData) {
            u32 o = s->PointerToRawData + rva - s->VirtualAddress;
            return (o + len <= p->size) ? o : BAD;
        }
    }
    if (rva + len <= p->nt->OptionalHeader.SizeOfHeaders && rva + len <= p->size) return rva;
    return BAD;
}
static const char *pe_str(PEF *p, u32 rva) {
    u32 o = rva2off(p, rva, 1), i;
    if (o == BAD) return NULL;
    for (i = o; i < p->size && i < o + 256; i++) if (!p->d[i]) return (const char *)p->d + o;
    return NULL;
}

/* calls cb for every import; returns 0 if the table is malformed */
typedef void (*IMPCB)(void *ctx, const char *dll, const char *name, u32 ord, u32 slot_rva, u32 hn_rva);
static int pe_imports(PEF *p, IMPCB cb, void *ctx) {
    u32 rva = p->nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return 1;
    for (;; rva += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
        u32 o = rva2off(p, rva, sizeof(IMAGE_IMPORT_DESCRIPTOR)), t, i;
        IMAGE_IMPORT_DESCRIPTOR *id;
        const char *dll;
        if (o == BAD) return 0;
        id = (IMAGE_IMPORT_DESCRIPTOR *)(p->d + o);
        if (!id->Name && !id->FirstThunk) return 1;
        if (!(dll = pe_str(p, id->Name))) return 0;
        t = id->OriginalFirstThunk ? id->OriginalFirstThunk : id->FirstThunk;
        for (i = 0; i < 65536; i++) {
            u32 to = rva2off(p, t + 4 * i, 4), v;
            if (to == BAD) return 0;
            v = *(u32 *)(p->d + to);
            if (!v) break;
            if (v & 0x80000000) cb(ctx, dll, NULL, v & 0xFFFF, id->FirstThunk + 4 * i, 0);
            else {
                const char *n = pe_str(p, v + 2);
                if (!n) return 0;
                cb(ctx, dll, n, 0, id->FirstThunk + 4 * i, v);
            }
        }
    }
}

/* ------------------------------------------------------------------ fixes */
/* imports missing on Windows 98 SE that we can supply */
#define STUB_GMSEX 0
static const struct { const char *dll, *name, *repl; int stub; } g_fix[] = {
    { "KERNEL32.DLL", "GlobalMemoryStatusEx", "GlobalMemoryStatus", STUB_GMSEX },
};
#define NFIX (sizeof(g_fix) / sizeof(g_fix[0]))
#define MAXHIT 4

typedef struct { int fix; u32 slot_rva, hn_rva; } HIT;
typedef struct { HIT h[MAXHIT]; int n; } HITS;

static int dll_eq(const char *a, const char *b) {   /* "kernel32" == "KERNEL32.DLL" */
    char x[64];
    if (s_ieq(a, b)) return 1;
    if (lstrlenA(a) > 50) return 0;
    lstrcpyA(x, a); lstrcatA(x, ".DLL");
    return s_ieq(x, b);
}
static void hit_cb(void *ctx, const char *dll, const char *name, u32 ord, u32 slot, u32 hn) {
    HITS *hs = ctx;
    unsigned i;
    if (!name) return;
    for (i = 0; i < NFIX; i++)
        if (dll_eq(dll, g_fix[i].dll) && !lstrcmpA(name, g_fix[i].name) && hs->n < MAXHIT) {
            hs->h[hs->n].fix = i; hs->h[hs->n].slot_rva = slot; hs->h[hs->n].hn_rva = hn; hs->n++;
        }
}

/* the added section */
#define SECNAME ".w98p"
#define MAGIC   "W98SEPAT"
typedef struct {
    char magic[8];
    u32 version;
    u32 orig_entry;     /* RVA */
    u32 orig_crc, orig_size;
    u32 nfix, reserved;
    struct { u32 slot_rva, saved; char name[24]; } fix[MAXHIT];
} SECHDR;               /* 32 + 4*32 = 160 bytes, code follows */
#define SECSIZE 0x200

static SECHDR *find_patch(PEF *p) {
    int i;
    for (i = 0; i < p->nsec; i++)
        if (!lstrcmpA((char *)p->sec[i].Name, SECNAME) && p->sec[i].SizeOfRawData >= sizeof(SECHDR) &&
            p->sec[i].PointerToRawData + sizeof(SECHDR) <= p->size) {
            SECHDR *h = (SECHDR *)(p->d + p->sec[i].PointerToRawData);
            if (!memcmp_(h->magic, MAGIC, 8)) return h;
        }
    return NULL;
}

/* ---- tiny x86 emitter */
static u8 *g_e;
static void e1(u32 b) { *g_e++ = (u8)b; }
static void e4(u32 v) { e1(v); e1(v >> 8); e1(v >> 16); e1(v >> 24); }
/* call $+5 ; pop ecx ; sub ecx, rva_of_pop  ->  ecx = image base */
static void e_base(u32 code_rva, u8 *code) {
    u32 pop_rva;
    e1(0xE8); e4(0);
    pop_rva = code_rva + (u32)(g_e - code);
    e1(0x59);
    e1(0x81); e1(0xE9); e4(pop_rva);
}

/* GlobalMemoryStatusEx(LPMEMORYSTATUSEX p) on top of GlobalMemoryStatus */
static void e_stub_gmsex(u32 code_rva, u8 *code, u32 saved_rva) {
    int i;
    u8 *jz;
    e1(0x56);                                   /* push esi */
    e1(0x57);                                   /* push edi */
    e1(0x83); e1(0xEC); e1(0x20);               /* sub esp,32   (MEMORYSTATUS ms) */
    e_base(code_rva, code);                     /* ecx = image base */
    e1(0x54);                                   /* push esp */
    e1(0xFF); e1(0x91); e4(saved_rva);          /* call [ecx+saved] = GlobalMemoryStatus(&ms) */
    e1(0x8B); e1(0x7C); e1(0x24); e1(0x2C);     /* mov edi,[esp+44]  (p) */
    e1(0x31); e1(0xC0);                         /* xor eax,eax */
    e1(0x85); e1(0xFF);                         /* test edi,edi */
    e1(0x74); jz = g_e; e1(0);                  /* jz done (eax = FALSE) */
    e1(0x31); e1(0xF6);                         /* xor esi,esi */
    e1(0xC7); e1(0x07); e4(64);                 /* p->dwLength = 64 */
    e1(0x8B); e1(0x44); e1(0x24); e1(0x04);     /* mov eax,[esp+4]  ms.dwMemoryLoad */
    e1(0x89); e1(0x47); e1(0x04);               /* mov [edi+4],eax */
    for (i = 0; i < 6; i++) {                   /* six DWORD sizes -> ULONGLONG */
        e1(0x8B); e1(0x44); e1(0x24); e1(8 + 4 * i);   /* mov eax,[esp+8+4i] */
        e1(0x89); e1(0x47); e1(8 + 8 * i);              /* mov [edi+8+8i],eax */
        e1(0x89); e1(0x77); e1(12 + 8 * i);             /* mov [edi+12+8i],esi */
    }
    e1(0x89); e1(0x77); e1(56);                 /* ullAvailExtendedVirtual = 0 */
    e1(0x89); e1(0x77); e1(60);
    e1(0xB8); e4(1);                            /* mov eax,TRUE */
    *jz = (u8)(g_e - jz - 1);
    e1(0x83); e1(0xC4); e1(0x20);               /* add esp,32 */
    e1(0x5F);                                   /* pop edi */
    e1(0x5E);                                   /* pop esi */
    e1(0xC2); e1(0x04); e1(0x00);               /* ret 4 */
}

static u32 align(u32 v, u32 a) { return (v + a - 1) & ~(a - 1); }

/* builds the patched image in p->d (which has EXTRA bytes of room).
   returns NULL or an error text */
static const char *patch_image(PEF *p, HITS *hs, u32 *newsize) {
    IMAGE_OPTIONAL_HEADER32 *oh = &p->nt->OptionalHeader;
    IMAGE_SECTION_HEADER *ns, *last = NULL;
    u32 fa = oh->FileAlignment, sa = oh->SectionAlignment, firstraw = 0xFFFFFFFF, secva, secraw, o;
    u32 code_rva, init_rva, stub_rva[MAXHIT], orig_crc = crc32(p->d, p->size);
    u32 bound = oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT].VirtualAddress;
    u8 *sec, *code;
    SECHDR *h;
    int i;

    if (!oh->AddressOfEntryPoint) return "no entry point";
    if (fa < 0x200 || fa > 0x10000 || (fa & (fa - 1)) || sa < fa || (sa & (sa - 1))) return "unusual alignment";
    for (i = 0; i < p->nsec; i++) {
        IMAGE_SECTION_HEADER *s = &p->sec[i];
        if (s->SizeOfRawData && s->PointerToRawData < firstraw) firstraw = s->PointerToRawData;
        if (!last || s->VirtualAddress > last->VirtualAddress) last = s;
    }
    if (!last) return "no sections";
    o = (u32)((u8 *)(p->sec + p->nsec + 1) - p->d);       /* end of the grown section table */
    if (o > oh->SizeOfHeaders || o > firstraw) return "no room for a new section header";
    if (bound && bound < o) {                              /* bound imports live right after the table */
        u32 r = oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT].VirtualAddress = 0;
        oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT].Size = 0;
        for (;; r += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {    /* unbind: the loader resolves everything by name */
            u32 io = rva2off(p, r, sizeof(IMAGE_IMPORT_DESCRIPTOR));
            IMAGE_IMPORT_DESCRIPTOR *id;
            if (io == BAD) return "bad import table";
            id = (IMAGE_IMPORT_DESCRIPTOR *)(p->d + io);
            if (!id->Name && !id->FirstThunk) break;
            if (id->TimeDateStamp && !id->OriginalFirstThunk) return "bound imports without a name table";
            id->TimeDateStamp = 0; id->ForwarderChain = 0;
        }
    }

    secva = align(last->VirtualAddress + (last->Misc.VirtualSize ? last->Misc.VirtualSize : last->SizeOfRawData), sa);
    secraw = align(p->size, fa);
    if (secraw + align(SECSIZE, fa) > p->size + EXTRA) return "out of memory";

    /* rename the imports and make the sections holding their slots writable */
    for (i = 0; i < hs->n; i++) {
        const char *from = g_fix[hs->h[i].fix].name, *to = g_fix[hs->h[i].fix].repl;
        u32 ho = rva2off(p, hs->h[i].hn_rva, 2 + lstrlenA(from) + 1), k;
        int s;
        if (ho == BAD || lstrlenA(to) > lstrlenA(from)) return "bad import name";
        *(u16 *)(p->d + ho) = 0;                            /* hint */
        for (k = 0; k <= (u32)lstrlenA(from); k++) p->d[ho + 2 + k] = (k < (u32)lstrlenA(to)) ? to[k] : 0;
        for (s = 0; s < p->nsec; s++) {
            IMAGE_SECTION_HEADER *sh = &p->sec[s];
            if (hs->h[i].slot_rva >= sh->VirtualAddress &&
                hs->h[i].slot_rva < sh->VirtualAddress + align(sh->Misc.VirtualSize ? sh->Misc.VirtualSize : sh->SizeOfRawData, sa))
                sh->Characteristics |= IMAGE_SCN_MEM_WRITE;
        }
    }

    /* the new section */
    memset(p->d + p->size, 0, secraw + align(SECSIZE, fa) - p->size);
    sec = p->d + secraw;
    h = (SECHDR *)sec;
    memcpy(h->magic, MAGIC, 8);
    h->version = 1;
    h->orig_entry = oh->AddressOfEntryPoint;
    h->orig_crc = orig_crc;
    h->orig_size = p->size;
    h->nfix = hs->n;
    code = sec + sizeof(SECHDR);
    code_rva = secva + sizeof(SECHDR);
    g_e = code;
    for (i = 0; i < hs->n; i++) {
        h->fix[i].slot_rva = hs->h[i].slot_rva;
        lstrcpynA(h->fix[i].name, g_fix[hs->h[i].fix].name, 24);
        stub_rva[i] = code_rva + (u32)(g_e - code);
        e_stub_gmsex(code_rva, code, secva + (u32)((u8 *)&h->fix[i].saved - sec));
        while ((g_e - code) & 15) e1(0xCC);
    }
    /* entry: move the resolved function into fix[i].saved, put the stub into the slot (once) */
    init_rva = code_rva + (u32)(g_e - code);
    e_base(code_rva, code);
    for (i = 0; i < hs->n; i++) {
        u32 saved = secva + (u32)((u8 *)&h->fix[i].saved - sec);
        e1(0x8D); e1(0x91); e4(stub_rva[i]);              /* lea edx,[ecx+stub] */
        e1(0x8B); e1(0x81); e4(hs->h[i].slot_rva);        /* mov eax,[ecx+slot] */
        e1(0x39); e1(0xD0);                                /* cmp eax,edx */
        e1(0x74); e1(12);                                  /* je +12 */
        e1(0x89); e1(0x81); e4(saved);                     /* mov [ecx+saved],eax */
        e1(0x89); e1(0x91); e4(hs->h[i].slot_rva);        /* mov [ecx+slot],edx */
    }
    e1(0xE9); e4(oh->AddressOfEntryPoint - (code_rva + (u32)(g_e - code) + 4));   /* jmp original entry */
    if (g_e - sec > SECSIZE) return "internal: section too small";

    ns = p->sec + p->nsec;
    memset(ns, 0, sizeof(*ns));
    memcpy(ns->Name, SECNAME, sizeof(SECNAME) - 1);
    ns->Misc.VirtualSize = SECSIZE;
    ns->VirtualAddress = secva;
    ns->SizeOfRawData = align(SECSIZE, fa);
    ns->PointerToRawData = secraw;
    ns->Characteristics = IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE;
    p->nt->FileHeader.NumberOfSections++;
    p->nsec++;
    oh->SizeOfImage = align(secva + SECSIZE, sa);
    oh->AddressOfEntryPoint = init_rva;
    *newsize = secraw + ns->SizeOfRawData;
    p->size = *newsize;

    if (oh->CheckSum) {                                    /* keep a valid checksum if there was one */
        u32 sum = 0, k, co = (u32)((u8 *)&oh->CheckSum - p->d);
        oh->CheckSum = 0;
        for (k = 0; k + 1 < *newsize; k += 2) {
            if (k == co || k == co + 2) continue;
            sum += *(u16 *)(p->d + k);
            sum = (sum & 0xFFFF) + (sum >> 16);
        }
        if (*newsize & 1) { sum += p->d[*newsize - 1]; sum = (sum & 0xFFFF) + (sum >> 16); }
        oh->CheckSum = ((sum & 0xFFFF) + (sum >> 16)) + *newsize;
    }
    return NULL;
}

/* ------------------------------------------------------------------ system check */
/* imports of a file that this Windows doesn't have (informational). The DLLs'
   export tables are read from disk, so no foreign code is loaded or run. */
static char g_dir[MAX_PATH], g_self[MAX_PATH];

typedef struct { char dll[64], fdir[MAX_PATH]; u8 *buf; PEF pe; int have; int skipfix; char list[300]; int n; } RCTX;

static int rt_load(RCTX *r, const char *dll) {
    char path[MAX_PATH * 2], sys[MAX_PATH];
    const char *dirs[4];
    u32 size;
    int i;
    if (r->buf) { free_file(r->buf); r->buf = NULL; }
    dirs[0] = r->fdir; dirs[1] = g_dir;
    sys[0] = 0; GetSystemDirectoryA(sys, MAX_PATH); dirs[2] = sys;
    dirs[3] = NULL;
    for (i = 0; i < 3; i++) {
        if (!dirs[i][0]) continue;
        wsprintfA(path, "%s\\%s", dirs[i], dll);
        if ((r->buf = read_file(path, &size))) {
            if (pe_open(&r->pe, r->buf, size)) return 1;
            free_file(r->buf); r->buf = NULL;
        }
    }
    return 0;
}
/* 1 = exported, 0 = not, -1 = unreadable export table */
static int rt_has(PEF *p, const char *name, u32 ord) {
    u32 rva = p->nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress, o, i;
    IMAGE_EXPORT_DIRECTORY *ed;
    if (!rva || (o = rva2off(p, rva, sizeof(*ed))) == BAD) return 0;
    ed = (IMAGE_EXPORT_DIRECTORY *)(p->d + o);
    if (!name) {
        u32 fo, idx = ord - ed->Base;
        if (ord < ed->Base || idx >= ed->NumberOfFunctions) return 0;
        if ((fo = rva2off(p, ed->AddressOfFunctions + 4 * idx, 4)) == BAD) return -1;
        return *(u32 *)(p->d + fo) != 0;
    }
    for (i = 0; i < ed->NumberOfNames; i++) {
        u32 no = rva2off(p, ed->AddressOfNames + 4 * i, 4);
        const char *n;
        if (no == BAD || !(n = pe_str(p, *(u32 *)(p->d + no)))) return -1;
        if (!lstrcmpA(n, name)) return 1;
    }
    return 0;
}
static void rt_cb(void *ctx, const char *dll, const char *name, u32 ord, u32 slot, u32 hn) {
    RCTX *r = ctx;
    unsigned i;
    char item[80];
    if (lstrcmpiA(r->dll, dll)) {
        lstrcpynA(r->dll, dll, 64);
        r->have = rt_load(r, dll);
        if (!r->have) { wsprintfA(item, "%s (DLL)", dll); goto add; }
    }
    if (!r->have) return;
    if (r->skipfix && name)
        for (i = 0; i < NFIX; i++) if (dll_eq(dll, g_fix[i].dll) && !lstrcmpA(name, g_fix[i].name)) return;
    if (rt_has(&r->pe, name, ord)) return;
    if (name) lstrcpynA(item, name, 64);
    else wsprintfA(item, "%s #%u", dll, ord);
add:
    if (r->n++ < 4) { if (r->list[0]) lstrcatA(r->list, ", "); lstrcatA(r->list, item); }
    else if (r->n == 5) lstrcatA(r->list, ", ...");
}

/* ------------------------------------------------------------------ the game folder */

static const struct { u32 size, crc; const char *label; } g_known[] = {
    { 5804032, 0x6B5D0E56, "Doom 3 1.2" },
    { 3907584, 0x11691900, "Doom 3 1.2 dedicated server" },
    { 5836800, 0x8A912E71, "Doom 3 1.3.1" },
    { 3932160, 0x7C6A0169, "Doom 3 1.3.1 dedicated server" },
    { 6659308, 0xF42A54E3, "Doom 3 1.0/1.1 CD (SafeDisc)" },
};
static const char *known(u32 size, u32 crc) {
    unsigned i;
    for (i = 0; i < sizeof(g_known) / sizeof(g_known[0]); i++)
        if (g_known[i].size == size && g_known[i].crc == crc) return g_known[i].label;
    return NULL;
}
static int is_safedisc(PEF *p) {
    int i;
    for (i = 0; i < p->nsec; i++)
        if (!memcmp_(p->sec[i].Name, "stxt", 4)) return 1;
    return 0;
}

#define MAXF 64
static char g_files[MAXF][MAX_PATH];     /* relative to g_dir */
static int g_nfiles;

static void scan_dir(const char *rel, int depth) {
    char pat[MAX_PATH], full[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    wsprintfA(pat, "%s\\%s*", g_dir, rel);
    if ((h = FindFirstFileA(pat, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        char r[MAX_PATH];
        if (fd.cFileName[0] == '.') continue;
        if (lstrlenA(rel) + lstrlenA(fd.cFileName) + 2 >= MAX_PATH - 8) continue;
        wsprintfA(r, "%s%s", rel, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth == 0 && g_nfiles < MAXF) { lstrcatA(r, "\\"); scan_dir(r, 1); }
            continue;
        }
        if (!s_iend(r, ".EXE") && !s_iend(r, ".DLL")) continue;
        wsprintfA(full, "%s\\%s", g_dir, r);
        if (s_ieq(full, g_self)) continue;
        if (g_nfiles < MAXF) lstrcpyA(g_files[g_nfiles++], r);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static int is_game_name(const char *rel) {
    return s_iend(rel, "DOOM3.EXE") || s_iend(rel, "DOOM3DED.EXE") || s_iend(rel, "GAMEX86.DLL");
}

enum { ST_SKIP, ST_OK, ST_NEED, ST_PATCHED, ST_SAFEDISC, ST_BAD };
static int g_cnt[6];

static void row(const char *rel, const char *what) {
    char b[40];
    int n = lstrlenA(rel);
    if (n > 22) { out("  %s\r\n", rel); n = 0; }
    else out("  %s", rel);
    lstrcpyA(b, "                        ");
    b[24 - n] = 0;
    out("%s%s\r\n", b, what);
}

/* mode 0 status, 1 patch, 2 revert */
static void do_file(const char *rel, int mode) {
    char path[MAX_PATH], bak[MAX_PATH], msg[600], lab[64];
    u32 size, bsize, newsize, crc;
    u8 *d, *bd;
    PEF p;
    HITS hs;
    SECHDR *ph;
    const char *k, *err;
    DWORD e;
    int i, st;

    wsprintfA(path, "%s\\%s", g_dir, rel);
    wsprintfA(bak, "%s.bak", path);
    if (!(d = read_file(path, &size))) {
        if (is_game_name(rel)) { row(rel, "can't read the file"); g_cnt[ST_BAD]++; }
        return;
    }
    if (!pe_open(&p, d, size)) { free_file(d); return; }
    crc = crc32(d, size);
    k = known(size, crc);
    lab[0] = 0;
    if (k) wsprintfA(lab, "[%s] ", k);
    hs.n = 0;
    ph = find_patch(&p);
    if (ph) {
        const char *ok = known(ph->orig_size, ph->orig_crc);
        if (ok) wsprintfA(lab, "[%s] ", ok);
        st = ST_PATCHED;
    } else if (is_safedisc(&p)) st = ST_SAFEDISC;
    else if (!pe_imports(&p, hit_cb, &hs)) st = ST_BAD;
    else st = hs.n ? ST_NEED : ST_OK;

    if (mode == 0) {
        RCTX r;
        memset(&r, 0, sizeof(r));
        r.skipfix = (st == ST_NEED);
        lstrcpyA(r.fdir, path);
        for (i = lstrlenA(r.fdir); i > 0 && r.fdir[i - 1] != '\\'; i--) ;
        r.fdir[i ? i - 1 : 0] = 0;
        if (st != ST_SAFEDISC && st != ST_BAD) pe_imports(&p, rt_cb, &r);
        if (r.buf) free_file(r.buf);
        if (st == ST_OK && !r.n && !is_game_name(rel)) { free_file(d); return; }
        switch (st) {
        case ST_OK: wsprintfA(msg, "%sOK, nothing to patch", lab); break;
        case ST_NEED:
            wsprintfA(msg, "%sneeds patch: ", lab);
            for (i = 0; i < hs.n; i++) { if (i) lstrcatA(msg, ", "); lstrcatA(msg, g_fix[hs.h[i].fix].name); }
            break;
        case ST_PATCHED:
            wsprintfA(msg, "%spatched%s", lab, GetFileAttributesA(bak) == 0xFFFFFFFF ? " (no .bak found!)" : "");
            break;
        case ST_SAFEDISC: wsprintfA(msg, "%snot supported, update the game to 1.2 or later", lab); break;
        default: wsprintfA(msg, "%sunreadable import table", lab);
        }
        row(rel, msg);
        if (r.n) { wsprintfA(msg, "    missing on this Windows: %s", r.list); row("", msg); }
        g_cnt[st]++;
    } else if (mode == 1) {
        if (st == ST_NEED) {
            u8 *orig = VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE);
            if (!orig) { row(rel, "out of memory"); g_cnt[ST_BAD]++; free_file(d); return; }
            memcpy(orig, d, size);
            if ((err = patch_image(&p, &hs, &newsize))) {
                wsprintfA(msg, "NOT patched: %s", err); row(rel, msg); g_cnt[ST_BAD]++;
            } else if ((e = write_file(bak, orig, size))) {
                wsprintfA(msg, "NOT patched: can't write %s.bak (error %lu)", rel, e); row(rel, msg); g_cnt[ST_BAD]++;
            } else if ((e = write_file(path, d, newsize))) {
                DWORD e2 = write_file(path, orig, size);
                wsprintfA(msg, "NOT patched: write error %lu%s", e, e2 ? " - restore it from the .bak file!" : ", original kept");
                row(rel, msg); g_cnt[ST_BAD]++;
            } else {
                wsprintfA(msg, "%spatched, backup %s.bak", lab, rel); row(rel, msg); g_cnt[ST_PATCHED]++;
            }
            VirtualFree(orig, 0, MEM_RELEASE);
        } else if (st == ST_PATCHED) { row(rel, "already patched"); g_cnt[ST_PATCHED]++; }
        else if (st == ST_SAFEDISC) { row(rel, "SafeDisc original - not supported, update the game to 1.2 or later"); g_cnt[ST_SAFEDISC]++; }
        else if (st == ST_BAD) { row(rel, "unreadable import table, skipped"); g_cnt[ST_BAD]++; }
        else if (is_game_name(rel)) row(rel, "nothing to patch");
    } else {
        if (st != ST_PATCHED) {
            if (is_game_name(rel)) row(rel, GetFileAttributesA(bak) != 0xFFFFFFFF ? "not patched, .bak left alone" : "not patched");
        } else if (!(bd = read_file(bak, &bsize))) {
            row(rel, "patched, but no .bak file - can't revert"); g_cnt[ST_BAD]++;
        } else {
            if (bsize != ph->orig_size || crc32(bd, bsize) != ph->orig_crc) {
                row(rel, ".bak doesn't match the original, left alone"); g_cnt[ST_BAD]++;
            } else if ((e = write_file(path, bd, bsize))) {
                wsprintfA(msg, "can't restore (error %lu)", e); row(rel, msg); g_cnt[ST_BAD]++;
            } else {
                DeleteFileA(bak);
                row(rel, "restored from .bak"); g_cnt[ST_OK]++;
            }
            free_file(bd);
        }
    }
    free_file(d);
}

static void run(int mode) {
    int i;
    memset(g_cnt, 0, sizeof(g_cnt));
    for (i = 0; i < g_nfiles; i++) do_file(g_files[i], mode);
}

/* ------------------------------------------------------------------ main */
static char *next_arg(char *p, char *arg) {
    int q = 0, n = 0;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && (q || (*p != ' ' && *p != '\t'))) {
        if (*p == '"') q = !q;
        else if (n < MAX_PATH - 1) arg[n++] = *p;
        p++;
    }
    arg[n] = 0;
    return p;
}

static int ask(void) {
    char b[64];
    DWORD n = 0, i;
    if (!ReadFile(g_in, b, sizeof(b), &n, NULL) || !n) return 'Q';
    for (i = 0; i < n; i++) if (b[i] != ' ' && b[i] != '\t') return up(b[i]);
    return 'Q';
}

void __cdecl start(void) {
    char *cl, a[MAX_PATH];
    int mode = -1, inter, c, n;

    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    g_in = GetStdHandle(STD_INPUT_HANDLE);
    GetModuleFileNameA(NULL, g_self, MAX_PATH);
    lstrcpyA(g_dir, g_self);
    for (n = lstrlenA(g_dir); n > 0 && g_dir[n - 1] != '\\'; n--) ;
    g_dir[n ? n - 1 : 0] = 0;

    cl = next_arg(GetCommandLineA(), a);                  /* program name */
    for (;;) {
        cl = next_arg(cl, a);
        if (!a[0]) break;
        if (s_ieq(a, "/PATCH") || s_ieq(a, "-PATCH")) mode = 1;
        else if (s_ieq(a, "/REVERT") || s_ieq(a, "-REVERT")) mode = 2;
        else if (s_ieq(a, "/STATUS") || s_ieq(a, "-STATUS")) mode = 0;
        else if (a[0] == '/' || a[0] == '-') {
            out("D3W98SE " VERSION " - Windows 98 SE patch for Doom 3 / Resurrection of Evil\r\n\r\n"
                "usage: D3W98SE [/status | /patch | /revert] [game folder]\r\n"
                "Without options it shows the state and asks. The default folder is the one\r\n"
                "D3W98SE.EXE is in.\r\n");
            ExitProcess(0);
        } else {
            lstrcpyA(g_dir, a);
            n = lstrlenA(g_dir);
            if (n > 3 && g_dir[n - 1] == '\\') g_dir[n - 1] = 0;
        }
    }
    inter = (mode < 0);

    out("D3W98SE " VERSION " - Windows 98 SE patch for Doom 3 / Resurrection of Evil\r\n");
    out("Game folder: %s\r\n\r\n", g_dir);
    scan_dir("", 0);
    run(0);
    if (!g_cnt[ST_OK] && !g_cnt[ST_NEED] && !g_cnt[ST_PATCHED] && !g_cnt[ST_SAFEDISC] && !g_cnt[ST_BAD]) {
        out("No Doom 3 files found. Copy D3W98SE.EXE into the Doom 3 folder\r\n"
            "(next to Doom3.exe) or give the folder on the command line.\r\n");
        if (inter) { out("\r\nPress Enter to close."); ask(); }
        ExitProcess(1);
    }
    if (inter) {
        out("\r\n");
        if (g_cnt[ST_NEED] && g_cnt[ST_PATCHED]) out("P = patch the rest, R = revert all, Q = quit: ");
        else if (g_cnt[ST_NEED]) out("P = patch, Q = quit: ");
        else if (g_cnt[ST_PATCHED]) out("Everything is patched. R = revert to the originals, Q = quit: ");
        else { out("Nothing to do.\r\n\r\nPress Enter to close."); ask(); ExitProcess(0); }
        c = ask();
        mode = (c == 'P' && g_cnt[ST_NEED]) ? 1 : (c == 'R' && g_cnt[ST_PATCHED]) ? 2 : -1;
        if (mode < 0) ExitProcess(0);
    }
    if (mode == 0) ExitProcess(g_cnt[ST_BAD] ? 1 : 0);
    out("\r\n%s:\r\n", mode == 1 ? "Patching" : "Reverting");
    run(mode);
    out("\r\n%s\r\n", g_cnt[ST_BAD] ? "Finished with errors, see above." : "Done.");
    if (inter) { out("\r\nPress Enter to close."); ask(); }
    ExitProcess(g_cnt[ST_BAD] ? 1 : 0);
}
