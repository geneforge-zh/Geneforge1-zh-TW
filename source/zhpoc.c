// Geneforge 1 - Mutagen: Chinese text rendering proof of concept
// Built as an SDL2.dll proxy (all exports forwarded to SDL2_real.dll).
// 1. Glyph index table is replaced so bytes 0x80-0xFF map to the space glyph (engine measures/wraps them).
// 2. ">0x7F -> space" sanitizer is disabled.
// 3. Per-glyph draw routine is hooked: original draws ASCII, then CJK glyphs (UTF-8) are drawn
//    over the blank span with GDI-rasterized textures.
#include "fwd_all.h"
#include <windows.h>
#include <stdint.h>
#include <stdio.h>

// Per-version addresses. GOG 1.0.2 and Steam 1.0.4 share the same code (text-in-rect / draw-chars
// are byte-identical apart from data displacements); only RVAs differ. The version is picked at
// load time by checking the draw-chars prologue at each table's address.
typedef struct {
    const char* name;
    uint32_t drawchars, sprite, glyphtab, fontptr, penx, peny, renderer, col_r, col_g, col_b, coldiv, coladd;
    uint32_t abs_sites[9], lea_sites[3], sanit_sites[2];
    uint32_t wrap_at, wrap_back, wrap_done, lineacc;
} Ver;
static const Ver vers[] = {
    {"1.0.2 (GOG)", 0x96710, 0xb6f0, 0xc7a60, 0x19c3e8, 0x1a06c8, 0x1a0fc0, 0x1a2298, 0xdea3c, 0xdea34, 0xdea38, 0xd0958, 0xd0908,
     {0x93986,0x9399d,0x939c9,0x93d24,0x93d3b,0x93d6c,0x93e98,0x93eaf,0x93ee1}, {0x96828,0x96936,0x96a3c}, {0x936f9,0x93cb6},
     0x93f36, 0x93f3b, 0x93e0a, 0x1a05f0},
    {"1.0.4 (Steam)", 0x96640, 0xb6f0, 0xcab90, 0x1a3a68, 0x1a7db8, 0x1a86f0, 0x1a99c8, 0xe2a3c, 0xe2a34, 0xe2a38, 0xd3d98, 0xd3d48,
     {0x938b6,0x938cd,0x938f9,0x93c54,0x93c6b,0x93c9c,0x93dc8,0x93ddf,0x93e11}, {0x96758,0x96866,0x9696c}, {0x93629,0x93be6},
     0x93e66, 0x93e6b, 0x93d3a, 0x1a3ad4},
};
static const Ver* V;
#define RVA_DRAWCHARS   (V->drawchars)
#define RVA_SPRITE      (V->sprite)
#define RVA_GLYPHTAB    (V->glyphtab)
#define RVA_FONTPTR     (V->fontptr)
#define RVA_PENX        (V->penx)
#define RVA_PENY        (V->peny)
#define RVA_RENDERER    (V->renderer)
#define RVA_COL_R       (V->col_r)
#define RVA_COL_G       (V->col_g)
#define RVA_COL_B       (V->col_b)
#define RVA_COLDIV      (V->coldiv)
#define RVA_COLADD      (V->coladd)
#define abs_sites       (V->abs_sites)
#define lea_sites       (V->lea_sites)
#define sanit_sites     (V->sanit_sites)
static const uint8_t prologue[17] = {0x66,0x44,0x89,0x4c,0x24,0x20,0x66,0x44,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10};

static uint8_t* B; static FILE* g_log;
typedef void (*drawchars_t)(void*, const uint8_t*, uint64_t, uint64_t, uint64_t);
typedef void (*sprite_t)(void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static drawchars_t orig_drawchars; static sprite_t sprite;

// SDL (resolved lazily from SDL2_real.dll)
typedef void* (*CreateRGBSurfaceWithFormat_t)(uint32_t, int, int, int, uint32_t);
typedef void* (*CreateTextureFromSurface_t)(void*, void*);
typedef void (*FreeSurface_t)(void*);
typedef int (*SetTextureBlendMode_t)(void*, int);
static CreateRGBSurfaceWithFormat_t pCreateSurf; static CreateTextureFromSurface_t pCreateTex;
static FreeSurface_t pFreeSurf; static SetTextureBlendMode_t pSetBlend;
#define SDL_PIXELFORMAT_ARGB8888 0x16362004u
typedef struct { int flags; void* format; int w, h, pitch; void* pixels; } SDL_SurfaceHead;

static void logf_(const char* fmt, ...) {
    if (!g_log) return; va_list a; va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a); fflush(g_log);
}

// ---------- glyph cache ----------
typedef struct { uint32_t cp; int h, w; void* tex; } Glyph;
#define NG 4096
static Glyph cache[NG]; static int ncache;
static HDC memdc; static HFONT fonts[64];

static void* get_glyph(uint32_t cp, int h, int w) {
    for (int i = 0; i < ncache; i++) if (cache[i].cp == cp && cache[i].h == h && cache[i].w == w) return cache[i].tex;
    if (!pCreateSurf) {
        HMODULE s = GetModuleHandleA("SDL2_real.dll");
        pCreateSurf = (CreateRGBSurfaceWithFormat_t)GetProcAddress(s, "SDL_CreateRGBSurfaceWithFormat");
        pCreateTex = (CreateTextureFromSurface_t)GetProcAddress(s, "SDL_CreateTextureFromSurface");
        pFreeSurf = (FreeSurface_t)GetProcAddress(s, "SDL_FreeSurface");
        pSetBlend = (SetTextureBlendMode_t)GetProcAddress(s, "SDL_SetTextureBlendMode");
        memdc = CreateCompatibleDC(NULL);
    }
    if (h <= 0 || h >= 64 || w <= 0 || w > 128) return NULL;
    if (!fonts[h]) {
        int px = h; if (px < 12) px = 12;
        fonts[h] = CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei");
    }
    BITMAPINFO bi = {0}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    uint32_t* bits; HBITMAP bmp = CreateDIBSection(memdc, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HGDIOBJ ob = SelectObject(memdc, bmp); HGDIOBJ of = SelectObject(memdc, fonts[h]);
    memset(bits, 0, (size_t)w * h * 4);
    SetBkMode(memdc, TRANSPARENT); SetTextColor(memdc, RGB(255, 255, 255));
    wchar_t wc[2]; int n = 1;
    if (cp >= 0x10000) { cp -= 0x10000; wc[0] = (wchar_t)(0xD800 + (cp >> 10)); wc[1] = (wchar_t)(0xDC00 + (cp & 0x3FF)); n = 2; cp += 0x10000; }
    else wc[0] = (wchar_t)cp;
    SIZE sz; GetTextExtentPoint32W(memdc, wc, n, &sz);
    TextOutW(memdc, (w - sz.cx) / 2, (h - sz.cy) / 2, wc, n);
    GdiFlush();
    void* tex = NULL;
    SDL_SurfaceHead* surf = (SDL_SurfaceHead*)pCreateSurf(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surf) {
        for (int y = 0; y < h; y++) {
            uint32_t* row = (uint32_t*)((uint8_t*)surf->pixels + (size_t)y * surf->pitch);
            for (int x = 0; x < w; x++) {
                uint32_t p = bits[y * w + x]; uint32_t a = ((p >> 16 & 255) + (p >> 8 & 255) + (p & 255)) / 3;
                row[x] = (a << 24) | 0x00FFFFFF;
            }
        }
        tex = pCreateTex(*(void**)(B + RVA_RENDERER), surf);
        if (tex) pSetBlend(tex, 1 /*SDL_BLENDMODE_BLEND*/);
        pFreeSurf(surf);
    }
    SelectObject(memdc, of); SelectObject(memdc, ob); DeleteObject(bmp);
    if (ncache < NG) { cache[ncache].cp = cp; cache[ncache].h = h; cache[ncache].w = w; cache[ncache].tex = tex; ncache++; }
    return tex;
}

static uint64_t pack(int16_t top, int16_t left, int16_t bottom, int16_t right) {
    return (uint64_t)(uint16_t)top | ((uint64_t)(uint16_t)left << 16) | ((uint64_t)(uint16_t)bottom << 32) | ((uint64_t)(uint16_t)right << 48);
}

static int16_t* gtab; // new glyph index table (indexable by signed char)

static void hook_drawchars(void* rcx, const uint8_t* s, uint64_t r, uint64_t g, uint64_t b) {
    int has = 0; for (const uint8_t* p = s; *p; p++) if (*p >= 0x80) { has = 1; break; }
    if (!has) { orig_drawchars(rcx, s, r, g, b); return; }
    uint8_t* font = *(uint8_t**)(B + RVA_FONTPTR);
    int16_t ftop = *(int16_t*)(font + 8), fbot = *(int16_t*)(font + 0xc), fsp = *(int16_t*)(font + 0xe);
    int16_t pen = *(int16_t*)(B + RVA_PENX), y = *(int16_t*)(B + RVA_PENY);
    int H = fbot - ftop;
    // colors exactly like the engine
    double div = *(double*)(B + RVA_COLDIV), add = *(double*)(B + RVA_COLADD);
    float cr = (float)((int16_t)((int16_t)r - 0x1f) / div + add), cg = (float)((int16_t)((int16_t)g - 0x1f) / div + add),
          cb = (float)((int16_t)((int16_t)b - 0x1f) / div + add);
    int n = (int)strlen((const char*)s);
    int16_t* L = (int16_t*)_alloca(n * 2 * sizeof(int16_t)); int16_t* R = L + n;
    int16_t prevkern = 0;
    for (int i = 0; i < n; i++) {
        int16_t idx = gtab[(int8_t)s[i]]; int16_t* e = (int16_t*)(font + 0x10 + idx * 8);
        if (i > 0) { if (e[3] > 0 && prevkern > 0) pen -= prevkern; else pen += fsp; }
        L[i] = pen; R[i] = pen + (e[1] - e[0]); pen = R[i]; prevkern = e[2];
    }
    // ASCII runs drawn by the engine, each started at its precomputed pen position
    int16_t savedx = *(int16_t*)(B + RVA_PENX);
    char* run = (char*)_alloca(n + 1);
    for (int i = 0; i < n;) {
        if (s[i] >= 0x80) { i++; continue; }
        int j = i; while (j < n && s[j] < 0x80) j++;
        memcpy(run, s + i, j - i); run[j - i] = 0;
        *(int16_t*)(B + RVA_PENX) = L[i];
        orig_drawchars(rcx, (const uint8_t*)run, r, g, b);
        i = j;
    }
    *(int16_t*)(B + RVA_PENX) = savedx;
    for (int i = 0; i < n;) {
        uint8_t c = s[i]; uint32_t cp; int k;
        if (c < 0x80) { i++; continue; }
        if ((c & 0xE0) == 0xC0) { k = 2; cp = c & 0x1F; } else if ((c & 0xF0) == 0xE0) { k = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { k = 4; cp = c & 0x07; } else { i++; continue; }
        if (i + k > n) break;
        for (int j = 1; j < k; j++) cp = (cp << 6) | (s[i + j] & 0x3F);
        int16_t left = L[i], right = R[i + k - 1]; int w = right - left;
        void* tex = get_glyph(cp, H, w);
        if (tex) {
            *(float*)(B + RVA_COL_R) = cr; *(float*)(B + RVA_COL_G) = cg; *(float*)(B + RVA_COL_B) = cb;
            sprite(tex, pack(0, 0, (int16_t)H, (int16_t)w), 0, pack(y, left, (int16_t)(y + H), right), 1, 0, 0);
            *(float*)(B + RVA_COL_R) = 1.0f; *(float*)(B + RVA_COL_G) = 1.0f; *(float*)(B + RVA_COL_B) = 1.0f;
        }
        i += k;
    }
}

// ---------- word wrap (multi-line left-aligned branch of text-in-rect 0x93b20) ----------
// The engine only breaks at spaces. We take over its loop at 0x93f36 (same semantics for spaces and '|'),
// adding break points between CJK chars and at CJK/Latin boundaries, with simple kinsoku.
#define RVA_WRAP_AT     (V->wrap_at)
#define RVA_WRAP_BACK   (V->wrap_back)
#define RVA_WRAP_DONE   (V->wrap_done)
#define RVA_LINEACC     (V->lineacc)
static const uint8_t wrap_orig[11] = {0x66,0x3b,0x74,0x24,0x40,0x0f,0x8d,0x62,0x01,0x00,0x00};
static const uint8_t wrap_done_orig[8] = {0x4c,0x8b,0xac,0x24,0xc0,0x08,0x00,0x00};

static uint32_t cp_at(const uint8_t* s, int i, int n) {
    uint8_t c = s[i]; int k; uint32_t cp;
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0) { k = 2; cp = c & 0x1F; } else if ((c & 0xF0) == 0xE0) { k = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { k = 4; cp = c & 0x07; } else return 0xFFFD;
    if (i + k > n) return 0xFFFD;
    for (int j = 1; j < k; j++) cp = (cp << 6) | (s[i + j] & 0x3F);
    return cp;
}
static int in_set(uint32_t cp, const char* ascii, const uint32_t* set) {
    if (cp < 0x80) return cp && strchr(ascii, (int)cp) != NULL;
    for (; *set; set++) if (*set == cp) return 1;
    return 0;
}
// must not start a line: closing brackets/quotes, punctuation, ellipsis, dash
static const uint32_t no_start[] = {0xFF0C,0x3002,0x3001,0xFF01,0xFF1F,0xFF1B,0xFF1A,0xFF0E,0x300D,0x300F,0xFF09,0x3011,
    0x300B,0x3009,0xFF3D,0xFF5D,0x2026,0x2014,0x2015,0xFF5E,0x2019,0x201D,0x00B7,0x30FB,0xFF05,0};
// must not end a line: opening brackets/quotes
static const uint32_t no_end[] = {0x300C,0x300E,0xFF08,0x3010,0x300A,0x3008,0xFF3B,0xFF5B,0x2018,0x201C,0};

// may the line break right before byte k? (only used next to non-ASCII text)
static int cjk_break_before(const uint8_t* s, int k, int n) {
    if (k <= 0 || k >= n || n - k <= 2) return 0;          // engine drops a final remainder of <= 2 bytes
    uint8_t c = s[k], p = s[k - 1];
    if (c == ' ' || c == '|' || p == ' ' || p == '|') return 0;
    if (c >= 0x80 && c < 0xC0) return 0;                    // middle of a UTF-8 char
    if (c < 0x80 && p < 0x80) return 0;                     // ASCII-ASCII: spaces only, as before
    int ps = k - 1; while (ps > 0 && (s[ps] & 0xC0) == 0x80) ps--;
    if (in_set(cp_at(s, k, n), ",.!?;:)]}%'\"", no_start)) return 0;
    if (in_set(cp_at(s, ps, n), "([{", no_end)) return 0;
    return 1;
}

// rsp/rbp are the frame of 0x93b20 at 0x93f36. Returns 0 to let the original loop run (no non-ASCII text).
static int __cdecl wrap_loop(uint8_t* rsp, uint8_t* rbp) {
    uint8_t* buf = rsp + 0x50; int16_t* pos = (int16_t*)(rbp + 0x370); char* tmp = (char*)(rbp + 0x160);
    int len = *(int16_t*)(rsp + 0x40);
    int has = 0; for (int i = 0; i < len; i++) if (buf[i] >= 0x80) { has = 1; break; }
    if (!has) return 0;
    int16_t top = *(int16_t*)(rsp + 0x38), left = *(int16_t*)(rsp + 0x3a), right = *(int16_t*)(rsp + 0x3e);
    int16_t lh = (int16_t)*(int32_t*)(rsp + 0x34);
    uint64_t cr = *(uint16_t*)(rbp + 0x7e8), cg = *(uint16_t*)(rbp + 0x7f0), cb = *(uint16_t*)(rbp + 0x7f8);
    drawchars_t draw = (drawchars_t)(B + RVA_DRAWCHARS);
    int16_t* penx = (int16_t*)(B + RVA_PENX); int16_t* peny = (int16_t*)(B + RVA_PENY);
    int16_t* lineacc = (int16_t*)(B + RVA_LINEACC);
    int maxw = right - left - 6; int16_t y = top + 2, x0 = left + 2;
    int si = 0, i = 0, cend = 0, cnext = 0, flag = 0;
    while (i < len) {
        int brk = 0, bar = 0;
        if (pos[i] - pos[si] > maxw && cnext > si) { if (buf[i] == '|') bar = 1; else brk = 1; }
        else if (buf[i] == '|') bar = 1;
        if (bar) { buf[i] = ' '; cend = i; cnext = i + 1; flag = 1; brk = 1; }
        if (brk) {
            if (cnext == cend + 1) {                       // space/bar break: engine's end-of-text clamp
                int L = (int)strlen((char*)buf);
                if (cnext >= L - 2) { cnext = L - 3; cend = cnext - 1; }
            }
            int n = cend - si; if (n < 0) n = 0; if (n > 0x200) n = 0x200;
            memcpy(tmp, buf + si, n); tmp[n] = 0;
            draw(NULL, (const uint8_t*)tmp, cr, cg, cb);
            *lineacc += lh; y += lh; *penx = x0; *peny = y;
            si = cnext;
            if (flag) { flag = 0; i++; }
        }
        if (i < len && cjk_break_before(buf, i, len)) { cend = cnext = i; }
        uint8_t c = buf[i]; i++;
        if (c == ' ') { cend = i - 1; cnext = i; }
    }
    int n = i - si;
    if (n > 1) {
        if (n > 0x200) n = 0x200;
        memcpy(tmp, buf + si, n); tmp[n] = 0;
        if (strlen(tmp) > 2) draw(NULL, (const uint8_t*)tmp, cr, cg, cb);
    }
    return 1;
}

static int patch(void* at, const void* bytes, size_t n) {
    DWORD old; if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(at, bytes, n); VirtualProtect(at, n, old, &old); FlushInstructionCache(GetCurrentProcess(), at, n); return 1;
}

static void* alloc_near(uint8_t* base, size_t size) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    for (uintptr_t a = ((uintptr_t)base + 0x2000000) & ~(uintptr_t)0xFFFF; a < (uintptr_t)base + 0x70000000; a += 0x10000) {
        void* p = VirtualAlloc((void*)a, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        if (p) return p;
    }
    return NULL;
}

// ---------- exe string replacement (zh_exe_text.txt next to the exe, generated by tools/exe_text.py) ----------
// R <rva> <site>:r|b,... <en> <zh> : retarget disp32 at each site to the new string (r = rip-relative, b = image-base-relative)
// S <rva> <cap> <en> <zh>          : overwrite a fixed-size .data slot in place
// Original text and every site's current value are verified first; mismatches are skipped and logged.
static void load_exe_text(void) {
    wchar_t path[MAX_PATH]; DWORD pn = GetModuleFileNameW(NULL, path, MAX_PATH);
    while (pn > 0 && path[pn - 1] != L'\\') pn--;
    wcscpy_s(path + pn, MAX_PATH - pn, L"zh_exe_text.txt");
    FILE* f = _wfopen(path, L"rb"); if (!f) { logf_("exe_text: no file\n"); return; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char* buf = (char*)malloc(sz + 1); fread(buf, 1, sz, f); buf[sz] = 0; fclose(f);
    uint8_t* pool = (uint8_t*)alloc_near(B, ((size_t)sz + 0xFFFF) & ~(size_t)0xFFFF);
    if (!pool) { logf_("exe_text: alloc failed\n"); free(buf); return; }
    size_t used = 0; int ok = 0, bad = 0;
    for (char* line = buf; line && *line;) {
        char* nl = strchr(line, '\n'); if (nl) *nl = 0;
        size_t ll = strlen(line); if (ll && line[ll - 1] == '\r') line[ll - 1] = 0;
        char* fld[5] = {0}; int nf = 0; char* p = line;
        if (*line != '#') while (nf < 5) { fld[nf++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
        if (nf == 5) {
            uint32_t rva = (uint32_t)strtoul(fld[1], NULL, 16); const char* en = fld[3]; const char* zh = fld[4];
            if (rva >= 0x200000 || strcmp((const char*)B + rva, en) != 0) { logf_("exe_text: text mismatch %s\n", en); bad++; }
            else if (fld[0][0] == 'S') {
                size_t cap = strtoul(fld[2], NULL, 10), zl = strlen(zh);
                if (zl >= cap) { logf_("exe_text: slot too small %s\n", en); bad++; }
                else { char tmp[256] = {0}; memcpy(tmp, zh, zl); patch(B + rva, tmp, cap < sizeof tmp ? cap : sizeof tmp); ok++; }
            } else if (fld[0][0] == 'R') {
                uint8_t* s = pool + used; size_t zl = strlen(zh); memcpy(s, zh, zl + 1); used += (zl + 16) & ~(size_t)15;
                uint32_t nrva = (uint32_t)(s - B); int good = 1;
                // pass 0 verifies all sites, pass 1 patches
                for (int pass = 0; pass < 2 && good; pass++) {
                    for (char* q = fld[2]; *q;) {
                        uint32_t site = (uint32_t)strtoul(q, &q, 16); char k = 0;
                        if (*q == ':') { q++; k = *q ? *q++ : 0; } if (*q == ',') q++;
                        int32_t d = *(int32_t*)(B + site);
                        if (k == 'r') {
                            if (pass == 0) { if ((uint32_t)(site + 4 + d) != rva) good = 0; }
                            else { int32_t nd = (int32_t)(nrva - (site + 4)); patch(B + site, &nd, 4); }
                        } else if (k == 'b') {
                            if (pass == 0) { if ((uint32_t)d != rva) good = 0; }
                            else patch(B + site, &nrva, 4);
                        } else good = 0;
                    }
                }
                if (good) ok++; else { logf_("exe_text: site mismatch %s\n", en); bad++; }
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    free(buf);
    logf_("exe_text: %d patched, %d skipped\n", ok, bad);
}

static void install(void) {
    B = (uint8_t*)GetModuleHandleA(NULL);
    g_log = fopen("zh_poc_log.txt", "w");
    for (size_t i = 0; i < sizeof vers / sizeof vers[0] && !V; i++)
        if (memcmp(B + vers[i].drawchars, prologue, sizeof prologue) == 0) V = &vers[i];
    if (!V) { logf_("version mismatch: prologue\n"); return; }
    logf_("exe version %s\n", V->name);
    for (int i = 0; i < 2; i++) if (memcmp(B + sanit_sites[i], "\x3c\x7f\x76\x03\xc6\x01\x20", 7)) { logf_("mismatch sanit\n"); return; }
    for (int i = 0; i < 9; i++) if (*(uint32_t*)(B + abs_sites[i]) != RVA_GLYPHTAB) { logf_("mismatch abs %d\n", i); return; }
    uint8_t* mem = (uint8_t*)alloc_near(B, 0x1000);
    if (!mem) { logf_("alloc_near failed\n"); return; }
    // new glyph table: mem+256 is index 0, mem+0..255 holds indices -128..-1
    gtab = (int16_t*)(mem + 256);
    memcpy(gtab, B + RVA_GLYPHTAB, 256);
    // UTF-8 lead bytes (0xC0-0xFF) -> 'G', continuation bytes (0x80-0xBF) -> '|':
    // a 3-byte CJK char then measures ~= the font's cell height in every font
    for (int i = -128; i < -64; i++) gtab[i] = 83;
    for (int i = -64; i < 0; i++) gtab[i] = 6;
    uint32_t newrva = (uint32_t)((uint8_t*)gtab - B);
    for (int i = 0; i < 9; i++) patch(B + abs_sites[i], &newrva, 4);
    for (int i = 0; i < 3; i++) {
        uint8_t* ins = B + lea_sites[i]; int32_t d = (int32_t)((uint8_t*)gtab - (ins + 7)); patch(ins + 3, &d, 4);
    }
    uint8_t jmp8 = 0xEB; // jbe -> jmp : keep bytes >= 0x80
    for (int i = 0; i < 2; i++) patch(B + sanit_sites[i] + 2, &jmp8, 1);
    // trampoline for draw-chars
    uint8_t* tr = mem + 0x400;
    memcpy(tr, prologue, sizeof prologue);
    uint8_t jabs[14] = {0xFF, 0x25, 0, 0, 0, 0}; uint64_t back = (uint64_t)(B + RVA_DRAWCHARS + sizeof prologue);
    memcpy(jabs + 6, &back, 8); memcpy(tr + sizeof prologue, jabs, 14);
    orig_drawchars = (drawchars_t)tr; sprite = (sprite_t)(B + RVA_SPRITE);
    uint64_t hk = (uint64_t)hook_drawchars; uint8_t j2[17]; memcpy(j2, jabs, 6); memcpy(j2 + 6, &hk, 8);
    j2[14] = j2[15] = j2[16] = 0x90;
    patch(B + RVA_DRAWCHARS, j2, sizeof j2);
    logf_("installed: table at %p (rva %x)\n", gtab, newrva);
    load_exe_text();
    // word wrap: jmp at 0x93f36 -> stub: call wrap_loop(rsp, rbp); handled ? goto 0x93e0a : redo cmp, goto 0x93f3b
    if (memcmp(B + RVA_WRAP_AT, wrap_orig, sizeof wrap_orig) || memcmp(B + RVA_WRAP_DONE, wrap_done_orig, sizeof wrap_done_orig)) {
        logf_("mismatch wrap site: wrap patch skipped\n"); return;
    }
    uint8_t* st = mem + 0x500; uint8_t* q = st; uint64_t v;
    *q++ = 0x48; *q++ = 0x89; *q++ = 0xE1;                         // mov rcx, rsp
    *q++ = 0x48; *q++ = 0x89; *q++ = 0xEA;                         // mov rdx, rbp
    *q++ = 0x48; *q++ = 0xB8; v = (uint64_t)wrap_loop; memcpy(q, &v, 8); q += 8;   // mov rax, wrap_loop
    *q++ = 0xFF; *q++ = 0xD0;                                      // call rax
    *q++ = 0x85; *q++ = 0xC0;                                      // test eax, eax
    *q++ = 0x75; *q++ = 0x0F;                                      // jnz done
    // edx (= rect.left, loaded at 0x93f13) is used at 0x93f47; the call clobbered it
    *q++ = 0x0F; *q++ = 0xBF; *q++ = 0x54; *q++ = 0x24; *q++ = 0x3A; // movsx edx, word ptr [rsp+0x3a]
    memcpy(q, wrap_orig, 5); q += 5;                               // cmp si, word ptr [rsp+0x40]
    *q = 0xE9; { int32_t d = (int32_t)((B + RVA_WRAP_BACK) - (q + 5)); memcpy(q + 1, &d, 4); } q += 5;  // jmp 0x93f3b
    *q++ = 0x48; *q++ = 0xB8; v = (uint64_t)(B + RVA_WRAP_DONE); memcpy(q, &v, 8); q += 8;  // done: mov rax, 0x93e0a
    *q++ = 0xFF; *q++ = 0xE0;                                      // jmp rax
    uint8_t j5[5] = {0xE9}; { int32_t d = (int32_t)(st - (B + RVA_WRAP_AT + 5)); memcpy(j5 + 1, &d, 4); }
    patch(B + RVA_WRAP_AT, j5, 5);
    logf_("wrap patch installed at %p\n", st);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p) {
    if (r == DLL_PROCESS_ATTACH) install();
    return TRUE;
}
