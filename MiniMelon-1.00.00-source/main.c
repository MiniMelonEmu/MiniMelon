/* Mini Melon 1.00.00: a controller-friendly front end for the mGBA and melonDS cores. GPL-3.0.
 * See README.txt, "For developers", for how this file is laid out. */
#include <mgba/core/core.h>
#include <mgba/core/config.h>
#include <mgba/core/serialize.h>
#include <mgba/core/log.h>
#include <mgba/core/blip_buf.h>
#include <mgba-util/vfs.h>
#include <SDL.h>
#include <SDL_ttf.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_GIF
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#include "stb_image.h"
#include <stdio.h>
#include <time.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

enum { LIB, PLAY, PAUSE, SETTINGS, CONTROLS, EDIT, SEARCH, PERSONAL };
#define P 1200
#define MAXE 512
static const char* BTN[10] = {"A","B","Select","Start","Right","Left","Up","Down","R","L"};
static struct {
	int magic, full, scale, aspect, smooth, scan, vol, fps, ff, slot;
	int key[10], pad[10];
	char dir[P];
	int art; char bg[260]; int layout, swap, sens, list, rect[8]; int ver, theme, mode, mvol, sfx, clock, dsi; char track[260]; int blocks, shape, fade;
} cfg = { 0x504D4731, 1, 4, 0, 0, 0, 8, 0, 4, 0,
	{SDL_SCANCODE_X,SDL_SCANCODE_Z,SDL_SCANCODE_BACKSPACE,SDL_SCANCODE_RETURN,SDL_SCANCODE_RIGHT,SDL_SCANCODE_LEFT,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_S,SDL_SCANCODE_A},
	{SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, "" };

static struct Entry { char name[260]; int dir; SDL_Texture* icon; int art; const char* type; int rank; char path[P + 300]; } ents[MAXE];
static int nents, sel, screen = LIB, back = LIB, rebinding = -1, running = 1;
static SDL_Window* win; static SDL_Renderer* ren; static SDL_Texture* video;
static SDL_GameController* pad; static SDL_AudioDeviceID audio;
static TTF_Font *font, *big;
static struct mCore* core;
static color_t pixels[256 * 256];
static unsigned vw = 240, vh = 160;
static char base[P], rom[260], msg[128];
static Uint32 msgUntil;
static Uint32 held = ~0u; static int ffOn, lidShut, drag = -1;
static int vis[MAXE], nvis; static char query[32];
static SDL_Texture* gameBg;
static int hideDrop; static Uint32 mouseAt; static int hexMode; static Uint32 sessionStart; static TTF_Font* tiny;
static const int THEMES[16] = {0x3A4256, 0x1E6FD9, 0x3BA7D8, 0x107C10, 0xC4202B, 0xD9640C, 0xB58900, 0x7B3FA8, 0xC2247A, 0x00868F, 0x23284A, 0x15151A, 0x0E8F5B, 0xB8485F, 0x3F3D9E, 0x6B4A32};
static const char* THEMENAMES[16] = {"Gray", "Blue", "Light blue", "Forest green", "Red", "Orange", "Gold", "Purple", "Pink", "Teal", "Navy", "Black", "Emerald", "Rose", "Indigo", "Coffee"};
static SDL_AudioDeviceID musicDev; 
static const char* KEYS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static SDL_Rect hit[MAXE + 5]; static int nhit, lastSel;
static SDL_Texture* thumbs[5];
static char bgs[64][260]; static int nbgs;
static struct { stbi__context s; stbi__gif g; Uint8* data; int len; Uint8* prev[2]; int frames; Uint32 next; SDL_Texture* tex; } gif;

static void toast(const char* s) { snprintf(msg, sizeof(msg), "%s", s); msgUntil = SDL_GetTicks() + 2000; }
static void savePath(char* out, const char* name, const char* ext) { snprintf(out, P + 300, "%ssaves/%s%s", base, name, ext); }

static void text(TTF_Font* f, const char* s, int x, int y, int maxw, Uint8 a) {
	if (!*s) return;
	SDL_Color c = {255, 255, 255, a};
	SDL_Surface* sf = TTF_RenderUTF8_Blended(f, s, c);
	if (!sf) return;
	SDL_Texture* t = SDL_CreateTextureFromSurface(ren, sf);
	SDL_Rect src = {0, 0, sf->w < maxw ? sf->w : maxw, sf->h}, dst = {x, y, src.w, src.h};
	SDL_RenderCopy(ren, t, &src, &dst);
	SDL_DestroyTexture(t); SDL_FreeSurface(sf);
}
static void box(SDL_Rect r, int red, int g, int b, int a) { SDL_SetRenderDrawColor(ren, red, g, b, a); SDL_RenderFillRect(ren, &r); }
static void col(SDL_Rect r, int add, int a) {
	int c = cfg.theme;
	box(r, SDL_min(255, (c >> 16 & 255) + add), SDL_min(255, (c >> 8 & 255) + add), SDL_min(255, (c & 255) + add), a);
}
static void button(const char* s, const char* val, int x, int y, int w, int i) {
	SDL_Rect r = {x, y, w, 40};
	if (i == sel) col(r, 70, 240); else box(r, 0, 0, 0, 120);
	text(font, s, x + 14, y + 6, w - 28, 255);
	text(font, val, x + w - 190, y + 6, 180, 220);
	hit[i] = r;
}

/* ---------- pictures ---------- */
static SDL_Texture* picture(const char* path) {
	size_t len; void* d = SDL_LoadFile(path, &len);
	if (!d) return NULL;
	int w, h, c; SDL_Texture* t = NULL;
	if (stbi_info_from_memory(d, len, &w, &h, &c) && w <= 8192 && h <= 8192) {
		Uint8* px = stbi_load_from_memory(d, len, &w, &h, &c, 4);
		if (px) {
			t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
			if (t) { SDL_UpdateTexture(t, NULL, px, w * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); }
			stbi_image_free(px);
		}
	}
	SDL_free(d); return t;
}
static void cover(SDL_Texture*, int, int);
static void freeThumbs(void) { for (int i = 0; i < 5; ++i) { if (thumbs[i]) SDL_DestroyTexture(thumbs[i]); thumbs[i] = NULL; } }
static void loadThumbs(void) {
	freeThumbs();
	for (int i = 0; i < 5; ++i) {
		char p[P + 300], ext[24]; snprintf(ext, sizeof(ext), ".ss%d.bmp", i + 1);
		snprintf(p, sizeof(p), "%ssaves/%s%s", base, rom, ext); thumbs[i] = picture(p);
	}
}
/* GIFs are decoded one frame at a time, so long ones don't fill up memory */
static void gifRewind(void) {
	STBI_FREE(gif.g.out);
	memset(&gif.g, 0, sizeof(gif.g)); gif.frames = 0;
	if (gif.data) stbi__start_mem(&gif.s, gif.data, gif.len);
}
static void gifClose(void) {
	SDL_free(gif.data); gif.data = NULL; gifRewind();
	free(gif.prev[0]); free(gif.prev[1]); gif.prev[0] = gif.prev[1] = NULL;
	if (gif.tex) SDL_DestroyTexture(gif.tex);
	gif.tex = NULL;
}
static void gifOpen(void) {
	gifClose();
	if (cfg.mode != 6 || !*cfg.bg) return;
	char p[P + 300]; snprintf(p, sizeof(p), "%sbackgrounds/%s", base, cfg.bg);
	size_t len; Uint8* d = SDL_LoadFile(p, &len);
	if (!d) return;
	int w = len > 10 ? d[6] | d[7] << 8 : 0, h = len > 10 ? d[8] | d[9] << 8 : 0;
	if (len <= 10 || memcmp(d, "GIF8", 4) || !w || !h || w > 8192 || h > 8192) { toast("GIF could not be used"); SDL_free(d); return; }
	gif.data = d; gif.len = len; gif.next = 0;
	gif.prev[0] = malloc(w * h * 4); gif.prev[1] = malloc(w * h * 4);
	gif.tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
	if (!gif.prev[0] || !gif.prev[1] || !gif.tex) gifClose(); else gifRewind();
}
static void gifStep(void) {
	if (!gif.data || SDL_GetTicks() < gif.next) return;
	int c; Uint8* two = gif.frames >= 2 ? gif.prev[gif.frames & 1] : NULL;
	Uint8* px = stbi__gif_load_next(&gif.s, &gif.g, &c, 4, two);
	if (!px || px == (Uint8*) &gif.s) { if (gif.frames) gifRewind(); else gifClose(); return; }
	memcpy(gif.prev[gif.frames & 1], px, gif.g.w * gif.g.h * 4); ++gif.frames;
	SDL_UpdateTexture(gif.tex, NULL, px, gif.g.w * 4);
	gif.next = SDL_GetTicks() + (gif.g.delay > 10 ? gif.g.delay : 100);
}

/* ---------- DS / DSi (melonDS bridge in nds.cpp) ---------- */
void nds_close(void); void nds_lid(int); int nds_load(const char*, const char*, const char*, const char*);
int nds_frame(Uint32, int, int, int, Uint32*, Sint16*, int); int nds_state(const char*, int);
static int ds; static Uint32 dsPix[256 * 384]; static SDL_Texture* dsTex;
static float cx = 128, cy = 96; static SDL_Rect touchR; static int ox;
#define LIVE (core || ds)
static void cover(SDL_Texture* tex, int W, int H) {
	if (!tex) return;
	int w, h; SDL_QueryTexture(tex, NULL, NULL, &w, &h);
	SDL_Rect src = {0, 0, w, h};
	if (w * H > h * W) { src.w = h * W / H; src.x = (w - src.w) / 2; } else { src.h = w * H / W; src.y = (h - src.h) / 2; }
	SDL_RenderCopy(ren, tex, &src, NULL);
}
static SDL_Rect fit(SDL_Rect a, int w, int h) {
	int nw = a.w, nh = a.w * h / w;
	if (nh > a.h) { nh = a.h; nw = a.h * w / h; }
	return (SDL_Rect) {a.x + (a.w - nw) / 2, a.y + (a.h - nh) / 2, nw, nh};
}
static void drawDS(void) {
	int W, H; SDL_GetRendererOutputSize(ren, &W, &H);
	SDL_RenderSetLogicalSize(ren, 0, 0); SDL_RenderSetViewport(ren, NULL); SDL_RenderSetScale(ren, 1, 1);
	int big = W * 7 / 10, sw = W - big, sh = sw * 3 / 4;
	SDL_Rect area[7][2] = {{{0, 0, W, H / 2}, {0, H / 2, W, H / 2}}, {{0, 0, W / 2, H}, {W / 2, 0, W / 2, H}},
		{{0, 0, big, H}, {big, 0, sw, H}}, {{sw, 0, big, H}, {0, 0, sw, H}},
		{{0, 0, big, H}, {big, H - sh, sw, sh}}, {{sw, 0, big, H}, {0, H - sh, sw, sh}}};
	for (int i = 0; i < 2; ++i) { int* r = cfg.rect + i * 4; area[6][i] = (SDL_Rect) {r[0] * W / 1000, r[1] * H / 1000, r[2] * W / 1000, r[3] * H / 1000}; }
	cover(gameBg, W, H);
	SDL_UpdateTexture(dsTex, NULL, dsPix, 256 * 4);
	for (int i = 0; i < 2; ++i) {
		int which = i ^ cfg.swap;
		SDL_Rect src = {0, which * 192, 256, 192}, dst = fit(area[cfg.layout % 7][i], 256, 192);
		SDL_RenderCopy(ren, dsTex, &src, &dst);
		if (which) touchR = dst;
		if (screen == EDIT) {
			SDL_SetRenderDrawColor(ren, 80, 220, 255, 255); SDL_RenderDrawRect(ren, &area[6][i]);
			box((SDL_Rect) {area[6][i].x + area[6][i].w - 20, area[6][i].y + area[6][i].h - 20, 20, 20}, 80, 220, 255, 255);
		}
	}
	if (screen == PLAY && !hideDrop) { /* water-drop cursor */
		int r = touchR.h / 45 + 3, x = touchR.x + cx * touchR.w / 256, y = touchR.y + cy * touchR.h / 192;
		for (int dy = -r; dy <= r; ++dy) {
			int dx = SDL_sqrtf(r * r - dy * dy);
			box((SDL_Rect) {x - dx, y + dy, dx * 2, 1}, 150, 210, 255, 80);
			box((SDL_Rect) {x - dx, y + dy, 2, 1}, 230, 245, 255, 190);
			box((SDL_Rect) {x + dx - 2, y + dy, 2, 1}, 230, 245, 255, 190);
		}
		box((SDL_Rect) {x - r / 2, y - r / 2, r / 3 + 1, r / 3 + 1}, 255, 255, 255, 220);
	}
}
static void emulateDS(int fast) {
	static Sint16 a[4096];
	for (int n = 0; n < (fast ? cfg.ff : 3); ++n) {
		if (!fast && audio && SDL_GetQueuedAudioSize(audio) > 48000 / 15 * 4) break;
		Uint32 k = 0; const Uint8* kb = SDL_GetKeyboardState(NULL); int touch = 0;
		for (int i = 0; i < 10; ++i) if (kb[cfg.key[i]] || (pad && SDL_GameControllerGetButton(pad, cfg.pad[i]))) k |= 1u << i;
		if (kb[SDL_SCANCODE_C] || (pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X))) k |= 1 << 10;
		if (kb[SDL_SCANCODE_V] || (pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_Y))) k |= 1 << 11;
		if (pad) {
			int v[6]; for (int i = 0; i < 6; ++i) v[i] = SDL_GameControllerGetAxis(pad, i);
			if (v[0] > 16000) k |= 1 << 4; if (v[0] < -16000) k |= 1 << 5;
			if (v[1] < -16000) k |= 1 << 6; if (v[1] > 16000) k |= 1 << 7;
			if (SDL_abs(v[2]) > 6000) cx += v[2] / 32768.f * cfg.sens * .8f;
			if (SDL_abs(v[3]) > 6000) cy += v[3] / 32768.f * cfg.sens * .8f;
			touch = v[5] > 12000;
		}
		int mx, my;
		if (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK) {
			int ww, wh, W, H; SDL_GetWindowSize(win, &ww, &wh); SDL_GetRendererOutputSize(ren, &W, &H);
			SDL_Point p = {mx * W / ww, my * H / wh};
			if (SDL_PointInRect(&p, &touchR)) { cx = (p.x - touchR.x) * 256.f / touchR.w; cy = (p.y - touchR.y) * 192.f / touchR.h; touch = 1; }
		}
		cx = SDL_clamp(cx, 0, 255); cy = SDL_clamp(cy, 0, 191);
		Uint32 all = k | (Uint32) touch << 12; held &= all; k &= ~held; if (held & 4096) touch = 0;
		int got = nds_frame(k, touch, cx, cy, dsPix, a, 2048);
		for (int i = 0; i < got * 2; ++i) a[i] = a[i] * cfg.vol / 10;
		if (audio && !fast) SDL_QueueAudio(audio, a, got * 4);
	}
}
static SDL_Surface* shotSurface(void) {
	return ds ? SDL_CreateRGBSurfaceWithFormatFrom(dsPix, 256, 384, 32, 1024, SDL_PIXELFORMAT_RGB888)
		: SDL_CreateRGBSurfaceWithFormatFrom(pixels, vw, vh, 32, 1024, SDL_PIXELFORMAT_BGR888);
}

/* ---------- recently played and favorites: one path per line ---------- */
struct PathList { const char* file; int n; char item[200][P + 300]; };
static struct PathList recent = {"recent.txt"}, favs = {"favorites.txt"};
static int favView; static char curPath[P + 300];
static void cleanPath(char* out, const char* in) {
	snprintf(out, P + 300, "%s", in);
	for (; *out; ++out) if (*out == '\\') *out = '/';
}
static int findPath(struct PathList* l, const char* path) {
	char c[P + 300]; cleanPath(c, path);
	for (int i = 0; i < l->n; ++i) if (!SDL_strcasecmp(l->item[i], c)) return i;
	return -1;
}
static void saveList(struct PathList* l) {
	char p[P + 300]; snprintf(p, sizeof(p), "%s%s", base, l->file);
	SDL_RWops* f = SDL_RWFromFile(p, "wb");
	if (!f) return;
	for (int i = 0; i < l->n; ++i) { SDL_RWwrite(f, l->item[i], 1, strlen(l->item[i])); SDL_RWwrite(f, "\n", 1, 1); }
	SDL_RWclose(f);
}
static void loadList(struct PathList* l) {
	char p[P + 300]; snprintf(p, sizeof(p), "%s%s", base, l->file);
	char* d = SDL_LoadFile(p, NULL);
	if (!d) return;
	for (char* t = strtok(d, "\r\n"); t && l->n < 200; t = strtok(NULL, "\r\n")) cleanPath(l->item[l->n++], t);
	SDL_free(d);
}
static void removePath(struct PathList* l, int i) { memmove(l->item[i], l->item[i + 1], (l->n - i - 1) * sizeof(l->item[0])); --l->n; }
static void addFront(struct PathList* l, const char* path) {
	char c[P + 300]; cleanPath(c, path);
	int i = findPath(l, c);
	if (i >= 0) removePath(l, i); else if (l->n == 200) --l->n;
	memmove(l->item[1], l->item[0], l->n * sizeof(l->item[0]));
	strcpy(l->item[0], c); ++l->n; saveList(l);
}

/* ---------- library ---------- */
static void refilter(void) {
	nvis = 0; size_t q = strlen(query);
	for (int i = 0; i < nents; ++i) for (const char* c = ents[i].name; *c; ++c)
		if (!SDL_strncasecmp(c, query, q)) { vis[nvis++] = i; break; }
	sel = nvis > 1 && vis[0] == 0 ? 1 : 0;
}
static void freeEntries(void) { for (int i = 0; i < nents; ++i) if (ents[i].icon) SDL_DestroyTexture(ents[i].icon); nents = 0; }
static int isRom(const char* n) { const char* e = strrchr(n, '.'); return e && (!SDL_strcasecmp(e, ".gba") || !SDL_strcasecmp(e, ".gb") || !SDL_strcasecmp(e, ".gbc") || !SDL_strcasecmp(e, ".sgb") || !SDL_strcasecmp(e, ".nds") || !SDL_strcasecmp(e, ".dsi")); }
static void addEntry(const char* n, int dir) {
	if (nents >= MAXE || !strcmp(n, ".") || !strcmp(n, "..") || (!dir && !isRom(n))) return;
	struct Entry* e = &ents[nents++];
	snprintf(e->name, sizeof(e->name), "%s", n); e->dir = dir; e->icon = NULL;
	snprintf(e->path, sizeof(e->path), "%s/%s", cfg.dir, n);
	int r = dir ? -1 : findPath(&recent, e->path);
	e->rank = r < 0 ? 1000 : r;
}
/* console type from the extension, refined by the cartridge header */
static const char* systemName(const char* name, const char* path, int isDir) {
	if (isDir) return "Folder";
	const char* e = strrchr(name, '.'); if (!e) return "";
	if (!SDL_strcasecmp(e, ".gba")) return "Game Boy Advance";
	if (!SDL_strcasecmp(e, ".dsi")) return "DSi";
	Uint8 h[0x150] = {0};
	SDL_RWops* f = SDL_RWFromFile(path, "rb");
	if (f) { SDL_RWread(f, h, 1, sizeof(h)); SDL_RWclose(f); }
	if (!SDL_strcasecmp(e, ".nds")) return h[0x12] == 3 ? "DSi" : h[0x12] == 2 ? "DS (DSi enhanced)" : "DS";
	return (h[0x143] & 0x80) || !SDL_strcasecmp(e, ".gbc") ? "Game Boy Color" : "Game Boy";
}
static void loadIcons(void) {
	for (int i = 0; i < nents; ++i) {
		struct Entry* e = &ents[i];
		if (e->icon) SDL_DestroyTexture(e->icon);
		e->icon = NULL; e->art = 0;
		e->type = i ? systemName(e->name, e->path, e->dir) : "Parent folder";
		if (e->dir) continue;
		char p[P + 600], stem[260]; snprintf(stem, sizeof(stem), "%s", e->name);
		char* dot = strrchr(stem, '.'); if (dot) *dot = 0;
		const char* ext[] = {"png", "jpg", "jpeg", "bmp"};
		for (int k = 0; cfg.art && k < 4 && !e->icon; ++k) { snprintf(p, sizeof(p), "%sart/%s.%s", base, stem, ext[k]); e->icon = picture(p); }
		e->art = e->icon != NULL;
		if (!e->icon) { savePath(p, e->name, ".bmp"); e->icon = picture(p); }
	}
}
static int cmpEntry(const void* a, const void* b) { const struct Entry *x = a, *y = b; return x->rank != y->rank ? x->rank - y->rank : x->dir != y->dir ? y->dir - x->dir : SDL_strcasecmp(x->name, y->name); }
static void loadIcons(void);
static void refilter(void);
static void scan(void) {
	freeEntries(); sel = 0;
	addEntry("[ Up one folder ]", 1);
	if (favView) {
		for (int i = 0; i < favs.n; ++i) {
			const char* path = favs.item[i]; const char* n = strrchr(path, '/'); n = n ? n + 1 : path;
			SDL_RWops* f = SDL_RWFromFile(path, "rb");
			if (!f) continue; /* moved or deleted */
			SDL_RWclose(f);
			int before = nents; addEntry(n, 0);
			if (nents > before) { snprintf(ents[before].path, sizeof(ents[before].path), "%s", path); int r = findPath(&recent, path); ents[before].rank = r < 0 ? 1000 : r; }
		}
		qsort(ents + 1, nents - 1, sizeof(*ents), cmpEntry);
		loadIcons(); query[0] = 0; refilter(); return;
	}
#ifdef _WIN32
	char pat[P + 4]; WCHAR w[P]; WIN32_FIND_DATAW fd;
	snprintf(pat, sizeof(pat), "%s/*", cfg.dir);
	MultiByteToWideChar(CP_UTF8, 0, pat, -1, w, P);
	HANDLE h = FindFirstFileW(w, &fd);
	if (h != INVALID_HANDLE_VALUE) {
		do {
			char n[260] = "";
			WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, n, sizeof(n), 0, 0);
			addEntry(n, !!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY));
		} while (FindNextFileW(h, &fd));
		FindClose(h);
	}
#else
	DIR* d = opendir(cfg.dir); struct dirent* de;
	while (d && (de = readdir(d))) {
		char p[P + 300]; struct stat st; snprintf(p, sizeof(p), "%s/%s", cfg.dir, de->d_name);
		if (!stat(p, &st)) addEntry(de->d_name, S_ISDIR(st.st_mode));
	}
	if (d) closedir(d);
#endif
	qsort(ents + 1, nents - 1, sizeof(*ents), cmpEntry);
	loadIcons();
	query[0] = 0; refilter();
}
static const char* want = ".gif";
static void addBg(const char* n) {
	const char* e = strrchr(n, '.');
	if (e && !SDL_strcasecmp(e, want) && nbgs < 64) snprintf(bgs[nbgs++], 260, "%s", n);
}
static void findFiles(const char* folder, const char* ext) {
	want = ext;
	nbgs = 0;
	char dir[P + 20]; snprintf(dir, sizeof(dir), "%s%s", base, folder);
#ifdef _WIN32
	char pat[P + 30]; WCHAR w[P]; WIN32_FIND_DATAW fd;
	snprintf(pat, sizeof(pat), "%s/*", dir);
	MultiByteToWideChar(CP_UTF8, 0, pat, -1, w, P);
	HANDLE h = FindFirstFileW(w, &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do { char n[260] = ""; WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, n, sizeof(n), 0, 0); addBg(n); } while (FindNextFileW(h, &fd));
	FindClose(h);
#else
	DIR* d = opendir(dir); struct dirent* de;
	while (d && (de = readdir(d))) addBg(de->d_name);
	if (d) closedir(d);
#endif
}
static void upDir(void) {
	char* a = strrchr(cfg.dir, '/'); char* b = strrchr(cfg.dir, '\\');
	if (b > a) a = b;
	if (a && a > cfg.dir) { if (a[-1] == ':') a[1] = 0; else *a = 0; scan(); }
}

/* ---------- emulation ---------- */
static void quitGame(void) {
	if (!LIVE) return;
	if (gameBg) SDL_DestroyTexture(gameBg);
	gameBg = NULL; lidShut = 0; ffOn = 0;
	freeThumbs();
	char p[P + 300]; savePath(p, rom, ".bmp");
	SDL_Surface* s = shotSurface();
	if (s) { SDL_SaveBMP(s, p); SDL_FreeSurface(s); }
	if (ds) { nds_close(); ds = 0; } else {
	mCoreConfigDeinit(&core->config);
	core->deinit(core); /* also closes the ROM and battery save */
	core = NULL; }
	if (audio) SDL_ClearQueuedAudio(audio);
}
static void loadGameBg(const char* path) {
	const char* b = path; for (const char* q = path; *q; ++q) if (*q == '/' || *q == '\\') b = q + 1;
	char stem[260], p[P + 600]; snprintf(stem, sizeof(stem), "%s", b);
	char* dot = strrchr(stem, '.'); if (dot) *dot = 0;
	const char* ext[] = {"png", "jpg", "jpeg", "bmp"};
	for (int k = 0; k < 4 && !gameBg; ++k) { snprintf(p, sizeof(p), "%sgamebg/%s.%s", base, stem, ext[k]); gameBg = picture(p); }
}
static void startGame(const char* from) {
	char path[P + 300]; snprintf(path, sizeof(path), "%s", from); /* "from" may be curPath */
	quitGame();
	const char* dot0 = strrchr(path, '.');
	if (dot0 && (!SDL_strcasecmp(dot0, ".nds") || !SDL_strcasecmp(dot0, ".dsi"))) {
		const char* b = path; for (const char* q = path; *q; ++q) if (*q == '/' || *q == '\\') b = q + 1;
		char sp[P + 300]; snprintf(rom, sizeof(rom), "%s", b); savePath(sp, rom, ".sav");
		memset(dsPix, 0, sizeof(dsPix));
		char dir[P + 300], nand[P + 300]; snprintf(dir, sizeof(dir), "%sdsi/", base); snprintf(nand, sizeof(nand), "%ssaves/dsi_nand_copy.bin", base);
		int isDsi = cfg.dsi || !SDL_strcasecmp(dot0, ".dsi");
		int r = nds_load(path, sp, isDsi ? dir : NULL, nand);
		if (r > 0) { snprintf(curPath, sizeof(curPath), "%s", path); addFront(&recent, path); ds = 1; screen = PLAY; sessionStart = SDL_GetTicks(); loadGameBg(path); }
		else toast(r < 0 ? "DSi files missing or wrong: see README" : "Could not load DS game");
		return;
	}
	struct mCore* c = mCoreFind(path);
	if (!c) { toast("Not a supported ROM"); return; }
	if (!c->init(c)) { toast("Core failed to start"); return; }
	mCoreInitConfig(c, NULL);
	mCoreConfigSetDefaultIntValue(&c->config, "volume", 0x100);
	mCoreLoadConfig(c);
	c->setVideoBuffer(c, pixels, 256);
	c->setAudioBufferSize(c, 2048);
	if (!mCoreLoadFile(c, path)) { mCoreConfigDeinit(&c->config); c->deinit(c); toast("Could not load ROM"); return; }
	const char* n = path; for (const char* q = path; *q; ++q) if (*q == '/' || *q == '\\') n = q + 1;
	snprintf(rom, sizeof(rom), "%s", n);
	char p[P + 300]; savePath(p, rom, ".sav");
	SDL_RWops* have = SDL_RWFromFile(p, "rb");
	if (have) SDL_RWclose(have);
	else { /* import a .sav sitting next to the ROM */
		char old[P + 300]; snprintf(old, sizeof(old), "%s", path);
		char* dot = strrchr(old, '.'); if (dot) strcpy(dot, ".sav");
		size_t len; void* data = SDL_LoadFile(old, &len);
		if (data) { SDL_RWops* o = SDL_RWFromFile(p, "wb"); if (o) { SDL_RWwrite(o, data, 1, len); SDL_RWclose(o); } SDL_free(data); }
	}
	struct VFile* vf = VFileOpen(p, O_RDWR | O_CREAT);
	if (vf && !c->loadSave(c, vf)) vf->close(vf);
	blip_set_rates(c->getAudioChannel(c, 0), c->frequency(c), 48000);
	blip_set_rates(c->getAudioChannel(c, 1), c->frequency(c), 48000);
	c->reset(c);
	memset(pixels, 0, sizeof(pixels));
	core = c; screen = PLAY; snprintf(curPath, sizeof(curPath), "%s", path); addFront(&recent, path); sessionStart = SDL_GetTicks(); loadGameBg(path);
}
static void state(int save) {
	char p[P + 300], ext[16]; snprintf(ext, sizeof(ext), ".ss%d", cfg.slot + 1); savePath(p, rom, ext);
	struct VFile* vf = ds ? NULL : VFileOpen(p, save ? O_CREAT | O_TRUNC | O_RDWR : O_RDONLY);
	int ok = ds ? nds_state(p, save) : 0;
	if (vf) {
		ok = save ? mCoreSaveStateNamed(core, vf, SAVESTATE_SAVEDATA | SAVESTATE_RTC) : mCoreLoadStateNamed(core, vf, SAVESTATE_RTC);
		vf->close(vf);
	}
	if (ok && save) {
		char t[P + 310]; snprintf(t, sizeof(t), "%s.bmp", p);
		SDL_Surface* sf = shotSurface();
		if (sf) { SDL_SaveBMP(sf, t); SDL_FreeSurface(sf); }
		loadThumbs();
	}
	toast(ok ? (save ? "State saved" : "State loaded") : "No state / failed");
	if (ok && !save) screen = PLAY;
}
static void emulate(int fast) {
	static Sint16 buf[4096];
	static double due; static Uint64 last;
	Uint64 now = SDL_GetPerformanceCounter();
	due += (double) (now - last) / SDL_GetPerformanceFrequency() * core->frequency(core) / core->frameCycles(core);
	last = now; if (due > 4) due = 1;
	for (int n = 0; n < (fast ? cfg.ff : 4); ++n) {
		if (!fast) { if (audio ? SDL_GetQueuedAudioSize(audio) > 48000 / 15 * 4 : due < 1) break; }
		due -= 1;
		Uint32 keys = 0; const Uint8* kb = SDL_GetKeyboardState(NULL);
		for (int i = 0; i < 10; ++i) if (kb[cfg.key[i]] || (pad && SDL_GameControllerGetButton(pad, cfg.pad[i]))) keys |= 1u << i;
		if (pad) {
			int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
			if (x > 16000) keys |= 1 << 4; if (x < -16000) keys |= 1 << 5;
			if (y < -16000) keys |= 1 << 6; if (y > 16000) keys |= 1 << 7;
		}
		held &= keys; keys &= ~held;
		core->setKeys(core, keys);
		core->runFrame(core);
		struct blip_t *l = core->getAudioChannel(core, 0), *r = core->getAudioChannel(core, 1);
		int got = blip_samples_avail(l); if (got > 2048) got = 2048;
		blip_read_samples(l, buf, got, 1); blip_read_samples(r, buf + 1, got, 1);
		for (int i = 0; i < got * 2; ++i) buf[i] = buf[i] * cfg.vol / 10;
		if (audio && !fast) SDL_QueueAudio(audio, buf, got * 4);
	}
	core->desiredVideoDimensions(core, &vw, &vh);
}

/* ---------- menus ---------- */
static void musicStart(void) {
	if (musicDev) SDL_CloseAudioDevice(musicDev);
	musicDev = 0;
	findFiles("music", ".wav");
	if (!nbgs) return;
	const char* name = *cfg.track ? cfg.track : bgs[SDL_GetPerformanceCounter() % nbgs];
	char m[P + 300]; snprintf(m, sizeof(m), "%smusic/%s", base, name);
	SDL_AudioSpec spec; Uint8* song; Uint32 len;
	if (!SDL_LoadWAV(m, &spec, &song, &len)) return;
	Uint8* out = SDL_calloc(1, len);
	if (out) {
		if (spec.format == AUDIO_U8) memset(out, 128, len);
		SDL_MixAudioFormat(out, song, spec.format, len, cfg.mvol * 128 / 10);
		musicDev = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
		if (musicDev) SDL_QueueAudio(musicDev, out, len);
		SDL_free(out);
	}
	SDL_FreeWAV(song);
}
static void tick(void) {
	static Sint16 b[1200 * 2];
	if (screen == PLAY || !cfg.sfx || !audio) return;
	for (int i = 0; i < 1200; ++i) b[i * 2] = b[i * 2 + 1] = SDL_sinf(i * .2f) * 3500 * cfg.vol / 10 * (1 - i / 1200.f) * (1 - i / 1200.f);
	SDL_ClearQueuedAudio(audio); SDL_QueueAudio(audio, b, sizeof(b));
}
static void personalize(int i, int d) {
	if (i == 0) { int k = 0; for (int j = 0; j < 16; ++j) if (THEMES[j] == cfg.theme) k = j; cfg.theme = THEMES[(k + d + 16) % 16]; }
	else if (i == 2) { cfg.mode = (cfg.mode + d + 8) % 8; gifOpen(); }
	else if (i == 3 || i == 4) {
		char* v = i == 3 ? cfg.bg : cfg.track;
		findFiles(i == 3 ? "backgrounds" : "music", i == 3 ? ".gif" : ".wav");
		if (!nbgs) { toast(i == 3 ? "Put .gif files in backgrounds" : "Put .wav files in music"); return; }
		int k = 0; for (int j = 0; j < nbgs; ++j) if (!strcmp(bgs[j], v)) k = j + 1;
		k = (k + d + nbgs + 1) % (nbgs + 1);
		snprintf(v, 260, "%s", k ? bgs[k - 1] : "");
		if (i == 3) { cfg.mode = 6; gifOpen(); } else musicStart();
	}
	else if (i == 5) { cfg.mvol = SDL_clamp(cfg.mvol + d, 0, 10); musicStart(); }
	else if (i == 6) cfg.sfx ^= 1;
	else if (i == 7) cfg.clock ^= 1;
	else if (i == 8) cfg.dsi ^= 1;
	else if (i == 9) cfg.blocks = (cfg.blocks + d + 5) % 5;
	else if (i == 10) cfg.shape = (cfg.shape + d + 5) % 5;
	else if (i == 11) cfg.fade = 10 - ((9 - cfg.fade + d + 10) % 10 + 1);
}
static void endSearch(void) {
	SDL_StopTextInput();
	if (hexMode) {
		char* end; long v = strtol(query, &end, 16);
		if (strlen(query) == 6 && !*end) cfg.theme = v; else if (*query) toast("Hex code needs 6 characters, like 1E90FF");
		hexMode = 0; query[0] = 0; refilter(); screen = PERSONAL; sel = 1;
	} else { screen = LIB; refilter(); }
}
static void applyVideo(void) {
	SDL_SetWindowFullscreen(win, cfg.full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
	if (!cfg.full) SDL_SetWindowSize(win, 240 * cfg.scale, 160 * cfg.scale);
	SDL_SetTextureScaleMode(video, cfg.smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
}
static int count(void) { return screen == LIB ? nvis + 5 : screen == SEARCH ? 39 : screen == CONTROLS ? 12 : screen == PERSONAL ? 13 : screen == PAUSE ? (ds ? 10 : 7) : 13; }
static void change(int i, int d) {
	int* v[] = {&cfg.full, &cfg.scale, &cfg.aspect, &cfg.smooth, &cfg.scan, &cfg.vol, &cfg.ff, &cfg.fps};
	const int lo[] = {0, 2, 0, 0, 0, 0, 2, 0}, hi[] = {1, 8, 2, 1, 1, 10, 8, 1};
	if (i == 8) { cfg.art = !cfg.art; loadIcons(); }
	if (i > 7) return;
	*v[i] += d; if (*v[i] > hi[i]) *v[i] = lo[i]; if (*v[i] < lo[i]) *v[i] = hi[i];
	if (i < 4) applyVideo();
}
static void activate(void) {
	tick();
	if (screen == SETTINGS && sel == 9) { screen = PERSONAL; sel = 0; return; }
	if (screen == PERSONAL) {
		if (sel == 1) { hexMode = 1; query[0] = 0; screen = SEARCH; sel = 0; SDL_StartTextInput(); }
		else if (sel == 12) { screen = SETTINGS; sel = 9; }
		else personalize(sel, 1);
		return;
	}
	if (screen == LIB) {
		if (sel == nvis) { cfg.list ^= 1; }
		else if (sel == nvis + 1) { favView = 1; scan(); }
		else if (sel == nvis + 2) { screen = SEARCH; sel = 0; SDL_StartTextInput(); }
		else if (sel == nvis + 3) { back = LIB; screen = SETTINGS; sel = 0; }
		else if (sel == nvis + 4) running = 0;
		else if (vis[sel] == 0) { if (favView) { favView = 0; scan(); } else upDir(); }
		else {
			struct Entry* en = &ents[vis[sel]];
			if (!en->dir) startGame(en->path);
			else if (strlen(en->path) < P) { strcpy(cfg.dir, en->path); scan(); }
		}
	} else if (screen == SEARCH) {
		size_t n = strlen(query);
		if (sel < 37 && n < sizeof(query) - 1) { query[n] = sel < 36 ? KEYS[sel] : ' '; query[n + 1] = 0; }
		else if (sel == 37 && n) query[n - 1] = 0;
		else if (sel == 38) endSearch();
	} else if (screen == PAUSE) {
		if (sel == 0) screen = PLAY;
		else if (sel == 1) cfg.slot = (cfg.slot + 1) % 5;
		else if (sel < 4) state(sel == 2);
		else if (sel == 4) { back = PAUSE; screen = SETTINGS; sel = 0; }
		else if (sel == 5) {
			if (ds) startGame(curPath);
			else { core->reset(core); screen = PLAY; }
		}
		else if (sel == 7) cfg.layout = (cfg.layout + 1) % 7;
		else if (sel == 8) cfg.swap ^= 1;
		else if (sel == 9) { cfg.layout = 6; screen = EDIT; }
		else if (sel == 6) { quitGame(); screen = LIB; scan(); }
	} else if (screen == SETTINGS) {
		if (sel < 10) change(sel, 1);
		else if (sel == 10) { screen = CONTROLS; sel = 0; }
		else if (sel == 11) { snprintf(cfg.dir, P, "%sgames", base); toast("Games folder reset"); if (!LIVE) scan(), screen = SETTINGS; }
		else { screen = back; sel = 0; }
	} else if (screen == CONTROLS) {
		if (sel < 10) rebinding = sel; else if (sel == 11) { screen = SETTINGS; sel = 10; }
	}
}
static void toggleFavorite(void) {
	if (sel >= nvis || vis[sel] == 0 || ents[vis[sel]].dir) return;
	const char* path = ents[vis[sel]].path;
	int i = findPath(&favs, path), at = sel;
	tick();
	if (i < 0) { addFront(&favs, path); toast("Added to favorites"); }
	else {
		removePath(&favs, i); saveList(&favs); toast("Removed from favorites");
		if (favView) { scan(); sel = SDL_min(at, nvis - 1); }
	}
}
static void toTop(void) {
	if (sel < nvis) { lastSel = sel; sel = nvis + 3; }
	else sel = lastSel < nvis ? lastSel : 0;
}
static void goBack(void) {
	if (screen == LIB) { if (sel >= nvis) toTop(); else if (*query) { query[0] = 0; refilter(); } else if (favView) { favView = 0; scan(); } else upDir(); }
	else if (screen == SEARCH) { size_t n = strlen(query); if (n) query[n - 1] = 0; else endSearch(); }
	else if (screen == PERSONAL) { screen = SETTINGS; sel = 9; }
	else if (screen == EDIT) { screen = PAUSE; drag = -1; }
	else if (screen == PLAY) { screen = PAUSE; sel = 0; if (audio) SDL_ClearQueuedAudio(audio); loadThumbs();
		if (ds) { static Uint32 tmp[256 * 384]; static Sint16 a[4096]; nds_lid(1); lidShut = 1; for (int i = 0; i < 10; ++i) nds_frame(0, 0, 0, 0, tmp, a, 2048); } }
	else if (screen == PAUSE) screen = PLAY;
	else if (screen == CONTROLS) { screen = SETTINGS; sel = 10; }
	else { screen = back; sel = 0; }
}
static void move(int dx, int dy) {
	tick();
	if (screen == PERSONAL && dx) { personalize(sel, dx); return; }
	if (screen == SETTINGS && dx) { change(sel, dx); return; }
	if (screen == PAUSE && sel == 1 && dx) { cfg.slot = (cfg.slot + dx + 5) % 5; return; }
	if (screen == CONTROLS && sel == 10 && dx) { cfg.sens = SDL_clamp(cfg.sens + dx, 1, 10); return; }
	if (screen == EDIT) return;
	if (screen == SEARCH) { sel = (sel + dx + dy * 10 + 39) % 39; return; }
	if (screen == LIB) {
		if (sel >= nvis) { if (dy) toTop(); else sel = nvis + (sel - nvis + dx + 5) % 5; }
		else if (cfg.list) sel = SDL_clamp(sel + dy + dx * 8, 0, nvis - 1);
		else if (dy > 0 || !nvis) toTop();
		else sel = (sel + dx + nvis) % nvis;
		return;
	}
	int n = count();
	sel = (sel + dy + dx + n) % n;
}

static void drawGame(void) {
	int W, H; SDL_GetRendererOutputSize(ren, &W, &H);
	SDL_RenderSetLogicalSize(ren, 0, 0);
	SDL_Rect src = {0, 0, vw, vh};
	float sx = (float) W / vw, sy = (float) H / vh, s = sx < sy ? sx : sy;
	if (cfg.aspect == 2 && s >= 1) s = (int) s;
	SDL_Rect dst = {(W - vw * s) / 2, (H - vh * s) / 2, vw * s, vh * s};
	if (cfg.aspect == 1) dst = (SDL_Rect) {0, 0, W, H};
	cover(gameBg, W, H);
	SDL_UpdateTexture(video, NULL, pixels, 256 * 4);
	SDL_RenderCopy(ren, video, &src, &dst);
	if (cfg.scan && dst.h >= (int) vh * 2) for (unsigned y = 1; y <= vh; ++y) {
		int h = dst.h / vh / 3 + 1;
		box((SDL_Rect) {dst.x, dst.y + y * dst.h / vh - h, dst.w, h}, 0, 0, 0, 90);
	}
	SDL_RenderSetLogicalSize(ren, 960 + 2 * ox, 640);
}
/* ---------- watermelon background: pure vector shapes, sharp at any size ---------- */
static float mx0, my0; /* centre */
static SDL_Vertex vtx(float r, float a, Uint32 c, int alpha) {
	SDL_Vertex v = {{mx0 + SDL_cosf(a) * r, my0 + SDL_sinf(a) * r}, {c >> 16, c >> 8, c, alpha}, {0, 0}};
	return v;
}
static void band(float r0, float r1, float a0, float a1, Uint32 in, int ia, Uint32 out, int oa) {
	int n = 2 + (a1 - a0) * 40;
	for (int i = 0; i < n; ++i) {
		float a = a0 + (a1 - a0) * i / n, b = a0 + (a1 - a0) * (i + 1) / n;
		SDL_Vertex q[6] = {vtx(r0, a, in, ia), vtx(r1, a, out, oa), vtx(r1, b, out, oa), vtx(r0, a, in, ia), vtx(r1, b, out, oa), vtx(r0, b, in, ia)};
		SDL_RenderGeometry(ren, NULL, q, 6, NULL, 0);
	}
}
static void disc(float r, Uint32 in, Uint32 out) { /* the extra thin band smooths the edge */
	band(0, r, 0, 6.2832f, in, 255, out, 255); band(r, r + 1.5f, 0, 6.2832f, out, 255, out, 0);
}
/* teardrop (stretch 1) or oval, centred at x,y and pointing along "dir" */
static void blob(float x, float y, float len, float wid, float dir, int drop, Uint32 c, int alpha) {
	SDL_Vertex v[3]; float cs = SDL_cosf(dir), sn = SDL_sinf(dir);
	for (int k = 0; k < 3; ++k) v[k] = (SDL_Vertex) {{x, y}, {c >> 16, c >> 8, c, alpha}, {0, 0}};
	for (int i = 0; i <= 24; ++i) {
		float t = i * 6.2832f / 24, px = SDL_cosf(t) * len, py = SDL_sinf(t) * wid * (drop ? SDL_sinf(t / 2) : 1);
		v[1] = v[2]; v[2].position.x = x + px * cs - py * sn; v[2].position.y = y + px * sn + py * cs;
		if (i) SDL_RenderGeometry(ren, NULL, v, 3, NULL, 0);
	}
}
static void melon(int w, int h) {
	float spin = SDL_GetTicks() / 9000.f, R = SDL_sqrtf((float) w * w + h * h) * .41f;
	mx0 = w / 2.f; my0 = h / 2.f;
	box((SDL_Rect) {0, 0, w, h}, 24, 122, 52, 255);
	for (int i = 0; i < 16; ++i) { /* wavy-looking rind stripes in the corners */
		float a = spin + i * 6.2832f / 16;
		band(R, R * 2, a, a + .17f, 0x3FA845, 255, 0x78CF4E, 255);
		band(R, R * 2, a + .22f, a + .25f, 0x0F6B35, 255, 0x0F6B35, 255);
	}
	disc(R * 1.035f, 0x0B5A2C, 0x0B5A2C);
	disc(R, 0x5CC247, 0x2E9B41);
	disc(R * .925f, 0xF7F6B0, 0xDDF08A);
	disc(R * .855f, 0xFF7A85, 0xEA2448);
	for (int i = 0; i < 12; ++i) { /* juicy sunburst */
		float a = spin + i * 6.2832f / 12;
		band(0, R * .845f, a, a + .24f, 0xFFB0B4, 70, 0xFF6A78, 35);
	}
	for (int ring = 0; ring < 2; ++ring) for (int i = 0, n = ring ? 8 : 14; i < n; ++i) {
		float a = spin + i * 6.2832f / n + ring * .3f, r = R * (ring ? .38f : .66f), s = R * (ring ? .034f : .045f);
		float x = mx0 + SDL_cosf(a) * r, y = my0 + SDL_sinf(a) * r;
		blob(x + s * .25f, y + s * .35f, s * 1.1f, s * .85f, a + 3.1416f, 1, 0x8E0F2C, 110);
		blob(x, y, s, s * .75f, a + 3.1416f, 1, 0x2A0E14, 255);
		blob(x - s * .1f, y - s * .25f, s * .25f, s * .14f, a + 3.1416f, 0, 0xFFFFFF, 190);
	}
	/* fixed glossy highlights give it the shine of a toy ball */
	band(R * .9f, R * .975f, 3.55f, 4.45f, 0xFFFFFF, 90, 0xFFFFFF, 90);
	blob(mx0 - R * .38f, my0 - R * .45f, R * .22f, R * .09f, -.7f, 0, 0xFFFFFF, 60);
	box((SDL_Rect) {0, 0, w, h}, 20, 0, 15, 55); /* keeps menu text readable */
}
/* ---------- shapes for tiles and buttons ---------- */
/* outline of a hexagon, or of a rectangle with corners of radius "rad" (a circle when rad is half the size) */
static int outline(SDL_FPoint* p, float x, float y, float w, float h, float rad, int hex) {
	if (hex) {
		const float u[6] = {.5f, 1, 1, .5f, 0, 0}, v[6] = {0, .25f, .75f, 1, .75f, .25f};
		for (int i = 0; i < 6; ++i) p[i] = (SDL_FPoint) {x + u[i] * w, y + v[i] * h};
		return 6;
	}
	const float cx[4] = {x + w - rad, x + rad, x + rad, x + w - rad}, cy[4] = {y + h - rad, y + h - rad, y + rad, y + rad};
	for (int i = 0; i < 68; ++i) {
		float a = (i / 17) * 1.5708f + (i % 17) * 1.5708f / 16;
		p[i] = (SDL_FPoint) {cx[i / 17] + SDL_cosf(a) * rad, cy[i / 17] + SDL_sinf(a) * rad};
	}
	return 68;
}
/* filled shape; a texture is cropped to cover it */
static void poly(float x, float y, float w, float h, float rad, int hex, SDL_Texture* tex, Uint32 c, int a) {
	SDL_FPoint p[68]; int n = outline(p, x, y, w, h, rad, hex), tw = 1, th = 1;
	if (tex) SDL_QueryTexture(tex, NULL, NULL, &tw, &th);
	float scale = SDL_max(w / tw, h / th);
	for (int i = 0; i < n; ++i) {
		SDL_FPoint q[3] = {{x + w / 2, y + h / 2}, p[i], p[(i + 1) % n]};
		SDL_Vertex v[3];
		for (int k = 0; k < 3; ++k) v[k] = (SDL_Vertex) {q[k], {c >> 16, c >> 8, c, a}, {.5f + (q[k].x - x - w / 2) / (scale * tw), .5f + (q[k].y - y - h / 2) / (scale * th)}};
		SDL_RenderGeometry(ren, tex, v, 3, NULL, 0);
	}
}
/* white selection border that leaves the inside clear */
static void border(float x, float y, float w, float h, float rad, int hex, float t) {
	SDL_FPoint in[68], out[68];
	int n = outline(in, x, y, w, h, rad, hex);
	outline(out, x - t, y - t, w + 2 * t, h + 2 * t, rad + t, hex);
	for (int i = 0; i < n; ++i) {
		int j = (i + 1) % n;
		SDL_FPoint q[6] = {in[i], out[i], out[j], in[i], out[j], in[j]};
		SDL_Vertex v[6];
		for (int k = 0; k < 6; ++k) v[k] = (SDL_Vertex) {q[k], {255, 255, 255, 255}, {0, 0}};
		SDL_RenderGeometry(ren, NULL, v, 6, NULL, 0);
	}
}
static void frame(SDL_Rect r, int t) { border(r.x, r.y, r.w, r.h, 0, 0, t); }
/* tile styles 1 to 4: Bubbles, Rounded, Hexagons, Posters */
static void shaped(struct Entry* en, SDL_Rect r, int on, int op) {
	int hex = cfg.shape == 3;
	float rad = cfg.shape == 1 ? r.w / 2.f : cfg.shape == 2 ? 44 : 14, in = en->art ? 0 : 7;
	if (!en->art) poly(r.x, r.y, r.w, r.h, rad, hex, NULL, cfg.theme, 245 * op / 10); /* only the block fades */
	if (en->icon) poly(r.x + in, r.y + in, r.w - 2 * in, r.h - 2 * in, SDL_max(rad - in, 0), hex, en->icon, 0xFFFFFF, 255);
	else {
		text(big, en->dir ? "Folder" : "Game", r.x + r.w / 2 - 45, r.y + 125, 150, 255);
		text(font, en->name, r.x + 45, r.y + 215, r.w - 90, 255);
	}
	if (on) border(r.x, r.y, r.w, r.h, rad, hex, 7);
}
/* menu symbols: 0 list, 1 star, 2 search, 3 gear, 4 power, 5 tiles */
static void symbol(int icon, float x, float y) {
	mx0 = x; my0 = y;
	if (icon == 0) for (int k = -1; k <= 1; ++k) box((SDL_Rect) {x - 14, y + k * 9 - 2, 28, 4}, 255, 255, 255, 255);
	if (icon == 5) for (int k = 0; k < 4; ++k) box((SDL_Rect) {x - 13 + k % 2 * 15, y - 13 + k / 2 * 15, 11, 11}, 255, 255, 255, 255);
	if (icon == 1) for (int k = 0; k < 10; ++k) {
		float a = -1.5708f + k * .6283f;
		SDL_Vertex v[3] = {vtx(0, 0, 0xFFFFFF, 255), vtx(k & 1 ? 8 : 18, a, 0xFFFFFF, 255), vtx(k & 1 ? 18 : 8, a + .6283f, 0xFFFFFF, 255)};
		SDL_RenderGeometry(ren, NULL, v, 3, NULL, 0);
	}
	if (icon == 2) { mx0 = x - 4; my0 = y - 4; band(8, 12, 0, 6.2832f, 0xFFFFFF, 255, 0xFFFFFF, 255); blob(x + 10, y + 10, 9, 2.8f, .7854f, 0, 0xFFFFFF, 255); }
	if (icon == 3) { band(6, 13, 0, 6.2832f, 0xFFFFFF, 255, 0xFFFFFF, 255); for (int k = 0; k < 8; ++k) band(12, 18, k * .7854f - .2f, k * .7854f + .2f, 0xFFFFFF, 255, 0xFFFFFF, 255); }
	if (icon == 4) { band(11, 15, -.9f, 4.04f, 0xFFFFFF, 255, 0xFFFFFF, 255); box((SDL_Rect) {x - 2, y - 17, 4, 17}, 255, 255, 255, 255); }
}
/* button styles: 0 circles, 2 capsules, 3 soft squares, 4 dock (1, plain blocks, is drawn in draw()) */
static SDL_Rect menuButton(int icon, const char* label, int i, int on) {
	int c = cfg.theme, add = on ? 70 : 0, style = cfg.blocks;
	Uint32 fill = SDL_min(255, (c >> 16 & 255) + add) << 16 | SDL_min(255, (c >> 8 & 255) + add) << 8 | SDL_min(255, (c & 255) + add);
	int x = 480 + (i - 2) * (style == 2 ? 182 : 105), y = 554;
	SDL_Rect r = {x - 36, y - 36, 72, 72};
	if (style == 0) { float s = on ? 39 : 32; if (on) poly(x - s, y - s, 2 * s, 2 * s, s, 0, NULL, 0xFFFFFF, 255); s = on ? 35 : 32; poly(x - s, y - s, 2 * s, 2 * s, s, 0, NULL, fill, 255); }
	if (style == 2) {
		r = (SDL_Rect) {x - 85, y - 30, 170, 60};
		poly(r.x, r.y, r.w, r.h, 30, 0, NULL, fill, 240);
		if (on) border(r.x, r.y, r.w, r.h, 30, 0, 4);
		symbol(icon, r.x + 30, y); text(font, label, r.x + 56, y - 13, 108, 255);
		return r;
	}
	if (style == 3) {
		int s = on ? 40 : 34; y = 548; r = (SDL_Rect) {x - s, y - s, 2 * s, 2 * s};
		poly(r.x, r.y, r.w, r.h, 18, 0, NULL, fill, 240);
		if (on) border(r.x, r.y, r.w, r.h, 18, 0, 4);
	}
	if (style == 4) {
		if (i == 0) poly(200, 516, 560, 78, 39, 0, NULL, 0x10121C, 190);
		if (on) poly(x - 33, y - 33, 66, 66, 33, 0, NULL, fill, 255);
	}
	symbol(icon, x, y);
	if (on) { int w = 0; TTF_SizeUTF8(tiny, label, &w, NULL); text(tiny, label, x - w / 2, style == 4 ? 496 : y + 45, 200, 255); }
	return r;
}
static void draw(void) {
	SDL_RenderSetViewport(ren, NULL);
	int W, H; SDL_GetRendererOutputSize(ren, &W, &H);
	int lw = SDL_max(960, 640 * W / SDL_max(H, 1)); ox = (lw - 960) / 2;
	SDL_RenderSetLogicalSize(ren, lw, 640);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
	if (ds) drawDS();
	else if (core) drawGame();
	else if (gif.tex) {
		gifStep();
		cover(gif.tex, lw, 640);
		box((SDL_Rect) {0, 0, lw, 640}, 0, 0, 0, 80);
	} else {
		for (int y = 0; y < 640; y += 4) {
			static const Uint8 G[5][3] = {{12, 40, 90}, {6, 55, 28}, {42, 14, 78}, {82, 12, 24}, {88, 56, 4}};
			const Uint8* g = G[cfg.mode < 5 ? cfg.mode : 0];
			box((SDL_Rect) {0, y, lw, 5}, g[0] + y / 20, g[1] + y / 10, g[2] + y / 8, 255);
		};
		if (cfg.mode == 5) {
			box((SDL_Rect) {0, 0, lw, 640}, 5, 8, 18, 255);
			int off = SDL_GetTicks() / 40 % 120;
			for (int y = 0; y < 640; y += 4) for (int x = off - 120 - y % 120; x < lw; x += 120) box((SDL_Rect) {x, y, 40, 4}, 20, 55, 140, 120);
		}
		float t = SDL_GetTicks() / 1400.f;
		for (int x = 0; x < lw && cfg.mode != 5 && cfg.mode != 7; x += 6) for (int k = 0; k < 3; ++k)
			box((SDL_Rect) {x, 430 + k * 45 + (int) (SDL_sinf(x / 160.f + t + k) * 40), 6, 90}, 255, 255, 255, 12);
	}
	if (!LIVE && cfg.mode == 7) melon(lw, 640);
	if (ds) { SDL_RenderSetLogicalSize(ren, lw, 640); }
	if (screen != PLAY && screen != EDIT && LIVE) box((SDL_Rect) {0, 0, lw, 640}, 0, 15, 40, 190);
	SDL_Rect vp = {ox, 0, 960, 640}; SDL_RenderSetViewport(ren, &vp);
	nhit = count();
	memset(hit, 0, sizeof(hit));
	if (screen == LIB) {
		text(font, "Mini Melon  1.00.00", 30, 14, 400, 200);
		{ char clk[64]; time_t now = time(NULL); strftime(clk, sizeof(clk), "%H:%M   %a %d %b", localtime(&now));
		  text(font, clk, 750, 14, 200, 220); }
		if (*query) text(tiny, query, 30, 112, 500, 180);
		int at = sel < nvis ? sel : lastSel < nvis ? lastSel : 0, x = 30;
		int first = SDL_max(0, at - (cfg.list ? 6 : 1));
		for (int i = first; i < nvis && (cfg.list ? i < first + 8 : x < 960); ++i) {
			struct Entry* en = &ents[vis[i]]; int up = vis[i] == 0;
			SDL_Rect r = cfg.list ? (SDL_Rect) {30, 135 + (i - first) * 44, 900, 40} : (SDL_Rect) {x, 150, up ? 64 : cfg.shape == 4 ? 220 : 310, 310};
			x += r.w + 22; hit[i] = r;
			int op = 10 - SDL_clamp(cfg.fade, 0, 9);
						if (cfg.shape && !cfg.list && !up) { shaped(en, r, i == sel, op); continue; }
			if (!cfg.list && en->icon && en->art) { /* own picture: no box behind it */
				int w, h; SDL_QueryTexture(en->icon, NULL, NULL, &w, &h);
				SDL_Rect d = fit(r, w, h); SDL_RenderCopy(ren, en->icon, NULL, &d);
				if (i == sel) { SDL_SetRenderDrawColor(ren, 255, 255, 255, 255); for (int k = 1; k <= 4; ++k) { SDL_Rect o = {d.x - k, d.y - k, d.w + 2 * k, d.h + 2 * k}; SDL_RenderDrawRect(ren, &o); } }
				continue;
			}
			if (i == sel) frame(r, 5);
			col(r, 0, 245 * op / 10);
			if (!en->dir && findPath(&favs, en->path) >= 0) text(font, "\xe2\x98\x85", r.x + r.w - 30, r.y + 7, 30, 255);
			if (cfg.list) text(font, en->name, r.x + 14, r.y + 7, 830, 255);
			else if (up) text(big, "<", r.x + 22, r.y + 130, 40, 255);
			else {
				if (en->icon) {
					int w, h; SDL_QueryTexture(en->icon, NULL, NULL, &w, &h);
					SDL_Rect d = fit((SDL_Rect) {r.x + 6, r.y + 6, 298, 298}, w, h); SDL_RenderCopy(ren, en->icon, NULL, &d);
				} else { text(big, en->dir ? "Folder" : "Game", r.x + 100, r.y + 125, 200, 170); text(font, en->name, r.x + 8, r.y + 276, 294, 255); }
			}
		}
		if (sel < nvis && nvis) { /* name and console of the highlighted entry */
			struct Entry* cur = &ents[vis[sel]];
			text(big, vis[sel] ? cur->name : favView ? "Back" : "Up one folder", 30, 46, 900, 255);
			char info[96]; snprintf(info, sizeof(info), "%s%s%s", favView ? "Favorites  |  " : "", cur->type, !cur->dir && findPath(&favs, cur->path) >= 0 ? "  \xe2\x98\x85 Favorite" : "");
			text(font, vis[sel] ? info : favView ? "Favorites  |  Back to all games" : cur->type, 30, 92, 700, 230);
		}
		const char* icons[] = {cfg.list ? "Tiles" : "All list", "Favorites", "Search", "Settings", "Exit"};
		if (favView && nents < 2) text(font, "No favorites yet: highlight a game and press Y.", 120, 300, 800, 255);
		for (int i = 0; i < 5; ++i) {
			if (cfg.blocks != 1) {
				hit[nvis + i] = menuButton(i == 0 && cfg.list ? 5 : i, icons[i], i, sel == nvis + i);
				continue;
			}
			SDL_Rect r = {30 + i * 182, 520, 172, 82};
			if (sel == nvis + i) { box((SDL_Rect) {r.x - 4, r.y - 4, r.w + 8, r.h + 8}, 255, 255, 255, 255); col(r, 60, 255); }
			else col(r, 0, 235);
			text(big, icons[i], r.x + 14, r.y + 20, 160, 255);
			hit[nvis + i] = r;
		}
		text(tiny, "A: Select   B: Back   Y: Favorite   Start / Guide: Menu", 30, 615, 900, 180);
	} else if (screen == PERSONAL) {
		const char* names[] = {"Tile and icon color", "Custom hex color...", "Background", "Custom background", "Menu music", "Music volume", "Menu sounds", "Clock and battery", "DS games run as", "Menu buttons", "Tile shape", "Tile opacity", "Back"};
		const char* modes[] = {"Blue", "Green", "Purple", "Crimson", "Gold", "Dark lines", "Custom", "Watermelon"};
		text(big, "Personalize", 40, 20, 400, 255);
		for (int i = 0; i < 13; ++i) {
			char v[40] = "";
			if (i == 10) { const char* t[] = {"Squares", "Bubbles", "Rounded", "Hexagons", "Posters"}; strcpy(v, t[cfg.shape % 5]); }
			if (i == 11) snprintf(v, sizeof(v), "< %d >", 10 - cfg.fade);
			if (i == 9) { const char* b[] = {"Modern sleek", "Block simple", "Capsules", "Soft squares", "Dock"}; strcpy(v, b[cfg.blocks % 5]); }
			if (i == 0) { strcpy(v, "Custom"); for (int j = 0; j < 16; ++j) if (THEMES[j] == cfg.theme) strcpy(v, THEMENAMES[j]); }
			if (i == 1) snprintf(v, sizeof(v), "#%06X", cfg.theme);
			if (i == 2) strcpy(v, modes[cfg.mode % 8]);
			if (i == 3) snprintf(v, sizeof(v), "%.16s", *cfg.bg ? cfg.bg : "None");
			if (i == 4) snprintf(v, sizeof(v), "%.16s", *cfg.track ? cfg.track : "Random");
			if (i == 5) snprintf(v, sizeof(v), "%d%%", cfg.mvol * 10);
			if (i == 6 || i == 7) strcpy(v, (i == 6 ? cfg.sfx : cfg.clock) ? "On" : "Off");
			if (i == 8) strcpy(v, cfg.dsi ? "DSi" : "DS");
			button(names[i], v, 180, 70 + i * 43, 600, i);
		}
	} else if (screen == SEARCH) {
		text(big, hexMode ? "Type a 6-character hex color" : "Search this folder", 40, 40, 800, 255);
		text(big, query, 40, 110, 880, 255);
		for (int i = 0; i < 39; ++i) {
			char c[8] = ""; if (i < 36) c[0] = KEYS[i]; else strcpy(c, i == 36 ? "Space" : i == 37 ? "Del" : "OK");
			button(c, "", 40 + i % 10 * 89, 200 + i / 10 * 60, 80, i);
		}
	} else if (screen == PAUSE) {
		char slot[24];
		snprintf(slot, sizeof(slot), "< Slot %d >", cfg.slot + 1);
		text(big, rom, 40, 30, 880, 255);
		const char* items[] = {"Continue", "Save slot", "Save state", "Load state", "Game settings", "Reset game", "Exit to menu", "Screen layout", "Swap screens", "Edit layout (mouse)"};
		const char* lay[] = {"Stacked", "Side by side", "Big left", "Big right", "Left + low", "Right + low", "Custom"};
		for (int i = 0; i < count(); ++i) button(items[i], i == 1 ? slot : i == 7 ? lay[cfg.layout % 7] : i == 8 ? (cfg.swap ? "On" : "Off") : "", 560, ds ? 80 + i * 52 : 110 + i * 56, 360, i);
		SDL_Rect r = {50, 110, 450, 300}; box(r, 0, 0, 0, 160);
		if (thumbs[cfg.slot]) { SDL_Rect d = ds ? fit(r, 256, 384) : r; SDL_RenderCopy(ren, thumbs[cfg.slot], NULL, &d); }
		else text(font, "No picture", 220, 245, 200, 200);
		for (int i = 0; i < 5; ++i) {
			SDL_Rect q = {50 + i * 92, 425, 82, 55};
			if (i == cfg.slot) box((SDL_Rect) {q.x - 4, q.y - 4, q.w + 8, q.h + 8}, 70, 180, 255, 255);
			box(q, 0, 0, 0, 200);
			if (thumbs[i]) { SDL_Rect d = ds ? fit(q, 256, 384) : q; SDL_RenderCopy(ren, thumbs[i], NULL, &d); }
			char num[4]; snprintf(num, sizeof(num), "%d", i + 1); text(font, num, q.x + 35, q.y + 62, 30, 255);
		}
	} else if (screen == SETTINGS) {
		const char* names[] = {"Full screen", "Window size", "Screen scaling", "Smooth filter", "Scanlines", "Volume", "Fast-forward speed", "Show FPS", "Game pictures", "Personalize...", "Controls...", "Reset games folder", "Back"};
		const char* asp[] = {"Keep aspect", "Stretch", "Integer"};
		text(big, "Settings", 40, 20, 400, 255);
		for (int i = 0; i < 13; ++i) {
			int n[] = {cfg.full, cfg.scale, 0, cfg.smooth, cfg.scan, cfg.vol, cfg.ff, cfg.fps};
			char v[32] = "";
			if (i == 0 || i == 3 || i == 4 || i == 7) strcpy(v, n[i] ? "On" : "Off");
			else if (i == 2) strcpy(v, asp[cfg.aspect]);
			else if (i < 8) snprintf(v, sizeof(v), i == 5 ? "%d / 10" : "%dx", n[i]);
			if (i == 8) strcpy(v, cfg.art ? "Game art" : "Last screen");
			if (i == 9) v[0] = 0;
			button(names[i], v, 180, 70 + i * 42, 600, i);
		}
	} else if (screen == CONTROLS) {
		text(big, rebinding < 0 ? "Controls" : "Press a key or button (Esc cancels)", 40, 20, 880, 255);
		for (int i = 0; i < 12; ++i) {
			char v[64] = "";
			if (i == 10) snprintf(v, sizeof(v), "< %d >", cfg.sens);
			if (i < 10) { const char* b = SDL_GameControllerGetStringForButton(cfg.pad[i]); snprintf(v, sizeof(v), "%s / %s", SDL_GetScancodeName(cfg.key[i]), b ? b : "?"); }
			button(i < 10 ? BTN[i] : i == 10 ? "DS cursor speed" : "Back", v, 180, 70 + i * 46, 600, i);
		}
	}
	if (screen == PAUSE && cfg.clock) {
		char t[64], v[96]; time_t now = time(NULL); int pct = -1; SDL_GetPowerInfo(NULL, &pct);
		strftime(t, sizeof(t), "%H:%M  %d %b %Y", localtime(&now));
		if (pct >= 0) snprintf(v, sizeof(v), "Battery %d%%   %s", pct, t); else snprintf(v, sizeof(v), "%s", t);
		text(tiny, v, 12, 618, 400, 220);
		Uint32 sec = (SDL_GetTicks() - sessionStart) / 1000;
		snprintf(v, sizeof(v), "This session %u:%02u:%02u", sec / 3600, sec / 60 % 60, sec % 60);
		text(tiny, v, 780, 618, 180, 220);
	}
	if (screen == PLAY && ffOn) text(font, "Fast forward", 820, 6, 140, 255);
	if (screen == EDIT) text(font, "Drag a screen to move it, its blue corner to resize. B / Esc / right-click: done", 40, 6, 900, 255);
	if (screen == PLAY && cfg.fps) {
		static Uint32 t0; static int frames, shown; char v[32];
		++frames; if (SDL_GetTicks() - t0 >= 1000) { shown = frames; frames = 0; t0 = SDL_GetTicks(); }
		snprintf(v, sizeof(v), "%d FPS", shown); text(font, v, 10, 6, 200, 255);
	}
	if (SDL_GetTicks() < msgUntil) text(font, msg, 30, 478, 900, 255);
	SDL_RenderPresent(ren);
}

static void event(SDL_Event* e) {
	int btn = e->type == SDL_CONTROLLERBUTTONDOWN ? e->cbutton.button : -1;
	int key = e->type == SDL_KEYDOWN && !e->key.repeat ? e->key.keysym.scancode : -1;
	if (e->type == SDL_QUIT) running = 0;
	else if (e->type == SDL_JOYDEVICEADDED && !SDL_IsGameController(e->jdevice.which)) {
		/* unknown pad: give it a common generic layout; gamecontrollerdb.txt overrides this */
		char id[40], map[512]; SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(e->jdevice.which), id, sizeof(id));
		snprintf(map, sizeof(map), "%s,Generic gamepad,a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,leftstick:b10,rightstick:b11,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,leftx:a0,lefty:a1,rightx:a2,righty:a3,", id);
		SDL_GameControllerAddMapping(map);
	}
	else if (e->type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e->cdevice.which);
	else if (e->type == SDL_CONTROLLERDEVICEREMOVED && pad && !SDL_GameControllerGetAttached(pad)) { SDL_GameControllerClose(pad); pad = NULL; }
	else if (e->type == SDL_DROPFILE) { startGame(e->drop.file); SDL_free(e->drop.file); }
	else if (e->type == SDL_CONTROLLERAXISMOTION && e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
		static int down; int d = e->caxis.value > 16000;
		if (d && !down && screen == PLAY) ffOn ^= 1;
		if (d || e->caxis.value < 8000) down = d;
	} else if (screen == SEARCH && e->type == SDL_TEXTINPUT) {
		if (strlen(query) + strlen(e->text.text) < sizeof(query)) strcat(query, e->text.text);
	} else if (screen == EDIT && (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEMOTION)) {
		if (e->type == SDL_MOUSEBUTTONUP) drag = -1;
		else if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_RIGHT) goBack();
		else {
			int ww, wh; SDL_GetWindowSize(win, &ww, &wh);
			/* events are in logical units, so read the real pointer */
			int mx, my; SDL_GetMouseState(&mx, &my);
			int x = mx * 1000 / ww, y = my * 1000 / wh;
			static int gx, gy, sizing;
			if (e->type == SDL_MOUSEBUTTONDOWN) for (int i = 0; i < 2; ++i) {
				int* r = cfg.rect + i * 4;
				if (x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3]) { drag = i; gx = x - r[0]; gy = y - r[1]; sizing = gx > r[2] - 50 && gy > r[3] - 80; }
			}
			else if (drag >= 0) {
				int* r = cfg.rect + drag * 4;
				if (sizing) { r[2] = SDL_clamp(x - r[0], 100, 1000 - r[0]); r[3] = SDL_clamp(y - r[1], 100, 1000 - r[1]); }
				else { r[0] = SDL_clamp(x - gx, 0, 1000 - r[2]); r[1] = SDL_clamp(y - gy, 0, 1000 - r[3]); }
			}
		}
	} else if (rebinding >= 0) {
		if (btn == SDL_CONTROLLER_BUTTON_GUIDE || key == SDL_SCANCODE_ESCAPE) rebinding = -1;
		else if (btn >= 0) { cfg.pad[rebinding] = btn; rebinding = -1; }
		else if (key >= 0) { cfg.key[rebinding] = key; rebinding = -1; }
	} else if (key == SDL_SCANCODE_F11) change(0, 1);
	else if (screen == LIB && (btn == SDL_CONTROLLER_BUTTON_Y || key == SDL_SCANCODE_Y)) toggleFavorite();
	else if (screen == LIB && (btn == SDL_CONTROLLER_BUTTON_GUIDE || btn == SDL_CONTROLLER_BUTTON_START || key == SDL_SCANCODE_ESCAPE)) toTop();
	else if (btn == SDL_CONTROLLER_BUTTON_GUIDE || key == SDL_SCANCODE_ESCAPE) goBack();
	else if (screen == PLAY) {
		if (e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEBUTTONDOWN) mouseAt = SDL_GetTicks() | 1;
		if (ds && btn == SDL_CONTROLLER_BUTTON_RIGHTSTICK) { hideDrop ^= 1; toast(hideDrop ? "Cursor hidden" : "Cursor shown"); }
		/* View + Menu together also pauses, in case the system takes over the Guide button */
		if (pad && (btn == SDL_CONTROLLER_BUTTON_START || btn == SDL_CONTROLLER_BUTTON_BACK) &&
			SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START) && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK)) goBack();
	} else if (btn == SDL_CONTROLLER_BUTTON_A || key == SDL_SCANCODE_RETURN) activate();
	else if (btn == SDL_CONTROLLER_BUTTON_B || key == SDL_SCANCODE_BACKSPACE || (screen == EDIT && btn == SDL_CONTROLLER_BUTTON_START)) goBack();
	else if (btn == SDL_CONTROLLER_BUTTON_DPAD_UP || key == SDL_SCANCODE_UP) move(0, -1);
	else if (btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN || key == SDL_SCANCODE_DOWN) move(0, 1);
	else if (btn == SDL_CONTROLLER_BUTTON_DPAD_LEFT || key == SDL_SCANCODE_LEFT) move(-1, 0);
	else if (btn == SDL_CONTROLLER_BUTTON_DPAD_RIGHT || key == SDL_SCANCODE_RIGHT) move(1, 0);
	else if (e->type == SDL_MOUSEBUTTONDOWN) {
		SDL_Point pt = {e->button.x - ox, e->button.y};
		for (int i = 0; i < nhit; ++i) if (SDL_PointInRect(&pt, &hit[i])) { sel = i; activate(); break; }
	}
}

static void quietLog(struct mLogger* l, int cat, enum mLogLevel lv, const char* f, va_list a) { (void) l; (void) cat; (void) lv; (void) f; (void) a; }
static struct mLogger logger = { .log = quietLog };

#ifdef SELFTEST
static void shot(const char* n) {
	int W, H; SDL_GetRendererOutputSize(ren, &W, &H); SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
	SDL_RenderReadPixels(ren, NULL, s->format->format, s->pixels, s->pitch); SDL_SaveBMP(s, n); SDL_FreeSurface(s);
}
#endif
int main(int argc, char** argv) {
	mLogSetDefaultLogger(&logger);
	SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "system");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) || TTF_Init()) return 1;
	char* bp = SDL_GetBasePath(); snprintf(base, sizeof(base), "%s", bp ? bp : "./"); SDL_free(bp);
	char p[P + 300];
	snprintf(cfg.dir, P, "%sgames", base);
#ifdef _WIN32
	const char* subs[] = {"games", "saves", "art", "backgrounds", "gamebg", "music", "dsi"};
	for (int i = 0; i < 7; ++i) { WCHAR w[P]; snprintf(p, sizeof(p), "%s%s", base, subs[i]); MultiByteToWideChar(CP_UTF8, 0, p, -1, w, P); CreateDirectoryW(w, NULL); }
	char face[P + 16]; snprintf(face, sizeof(face), "%sfont.ttf", base);
#else
	snprintf(p, sizeof(p), "%sgames", base); mkdir(p, 0755);
	snprintf(p, sizeof(p), "%ssaves", base); mkdir(p, 0755);
	snprintf(p, sizeof(p), "%sart", base); mkdir(p, 0755);
	snprintf(p, sizeof(p), "%sbackgrounds", base); mkdir(p, 0755);
	const char* face = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
	snprintf(p, sizeof(p), "%sgamecontrollerdb.txt", base);
	SDL_GameControllerAddMappingsFromFile(p); /* optional */
	snprintf(p, sizeof(p), "%ssettings.bin", base);
	SDL_RWops* f = SDL_RWFromFile(p, "rb");
	if (f) { __typeof__(cfg) t = cfg; if (SDL_RWread(f, &t, 1, sizeof(t)) >= sizeof(int) && t.magic == cfg.magic) cfg = t; SDL_RWclose(f); }
	cfg.dir[P - 1] = 0; cfg.bg[259] = 0;
	win = SDL_CreateWindow("Mini Melon", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 640, SDL_WINDOW_RESIZABLE);
	ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
	if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
	font = TTF_OpenFont(face, 20); big = TTF_OpenFont(face, 34); tiny = TTF_OpenFont(face, 14);
	if (!ren || !font || !big || !tiny) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mini Melon", "Could not start video or load font.ttf.", win); return 1; }
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
	SDL_RenderSetLogicalSize(ren, 960, 640);
	dsTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, 256, 384);
	video = SDL_CreateTexture(ren, SDL_PIXELFORMAT_BGR888, SDL_TEXTUREACCESS_STREAMING, 256, 256);
	SDL_AudioSpec want = { .freq = 48000, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024 };
	audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
	if (audio) SDL_PauseAudioDevice(audio, 0);
	if (cfg.sens < 1) cfg.sens = 5;
	if (cfg.ver < 102) {
		cfg.ver = 102; cfg.theme = THEMES[0]; cfg.mvol = 4; cfg.sfx = cfg.clock = cfg.art = 1;
		cfg.mode = !strcmp(cfg.bg, "*") ? 5 : *cfg.bg ? 6 : 0; if (cfg.mode != 6) cfg.bg[0] = 0;
	}
	if (!cfg.rect[2]) memcpy(cfg.rect, (int[8]) {0, 0, 650, 1000, 660, 500, 340, 500}, sizeof(cfg.rect));
	if (cfg.ver < 103) { cfg.ver = 103; cfg.mode = 7; }
	loadList(&recent); loadList(&favs);
	applyVideo(); scan(); gifOpen(); SDL_StopTextInput();
	musicStart();
	if (argc > 1) startGame(argv[1]);
#ifdef SELFTEST
	for (int i = 0; i < 60 && LIVE; ++i) { if (ds) emulateDS(0); else emulate(0); draw(); }
	if (LIVE) { goBack(); state(1); draw(); state(0); if (ds) { screen = PAUSE; sel = 9; activate(); draw(); } screen = CONTROLS; draw(); screen = SEARCH; draw(); screen = PERSONAL; for (int i = 0; i < 9; ++i) if (i != 1) personalize(i, 1); draw(); cfg.mode = 7; cfg.dsi = 0; quitGame(); screen = LIB; scan(); draw(); toggleFavorite(); sel = nvis + 1; activate(); cfg.shape = 3; cfg.fade = 5; cfg.blocks = 2; draw(); shot("home.bmp"); cfg.shape = 2; cfg.blocks = 4; sel = nvis + 1; draw(); shot("two.bmp"); cfg.shape = 4; cfg.blocks = 3; draw(); sel = 1; activate(); draw(); goBack(); screen = PAUSE; sel = 5; activate(); quitGame(); screen = LIB; scan(); toggleFavorite(); toggleFavorite(); puts("selftest ran"); }
	running = 0;
#endif
	while (running) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) event(&e);
		if (screen != PLAY) held = ~0u;
		else if (lidShut) { nds_lid(0); lidShut = 0; }
		if (musicDev) {
			SDL_PauseAudioDevice(musicDev, !!LIVE);
			if (!LIVE && !SDL_GetQueuedAudioSize(musicDev)) musicStart();
		}
		if (screen == PLAY && ds) emulateDS(ffOn || SDL_GetKeyboardState(NULL)[SDL_SCANCODE_TAB]);
		else if (screen == PLAY && core) emulate(ffOn || SDL_GetKeyboardState(NULL)[SDL_SCANCODE_TAB]);
		SDL_ShowCursor(screen != PLAY || (ds && mouseAt && SDL_GetTicks() - mouseAt < 2000));
		Uint32 t = SDL_GetTicks();
		draw();
		if (SDL_GetTicks() - t < 4) SDL_Delay(4);
	}
	quitGame(); freeEntries(); gifClose();
	if (musicDev) SDL_CloseAudioDevice(musicDev);
	f = SDL_RWFromFile(p, "wb"); /* p still holds the settings path */
	if (f) { SDL_RWwrite(f, &cfg, sizeof(cfg), 1); SDL_RWclose(f); }
	if (pad) SDL_GameControllerClose(pad);
	if (audio) SDL_CloseAudioDevice(audio);
	TTF_CloseFont(font); TTF_CloseFont(big); TTF_CloseFont(tiny);
	SDL_DestroyTexture(video); SDL_DestroyTexture(dsTex); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win);
	TTF_Quit(); SDL_Quit();
	return 0;
}
