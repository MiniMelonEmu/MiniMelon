// Mini Melon: bridge to the melonDS core (GPL-3.0)
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include <SDL.h>
#include "NDS.h"
#include "DSi.h"
#include "DSi_NAND.h"
#include "Args.h"
#include "Platform.h"
#include "NDSCart.h"
#include "GPU.h"
#include "SPU.h"
#include "Savestate.h"
using namespace melonDS;
static NDS* ds; static char sav[2048]; static int dirty;
#include "stubs.inc"
namespace melonDS::Platform {
struct FileHandle { SDL_RWops* rw; };
FileHandle* OpenFile(const std::string& p, FileMode m) {
    bool w = m & FileMode::Write, keep = m & FileMode::Preserve;
    SDL_RWops* r = SDL_RWFromFile(p.c_str(), !w ? "rb" : keep ? "r+b" : "w+b");
    if (!r && w && keep && !(m & FileMode::NoCreate)) r = SDL_RWFromFile(p.c_str(), "w+b");
    return r ? new FileHandle{r} : nullptr;
}
FileHandle* OpenLocalFile(const std::string& p, FileMode m) { return OpenFile(p, m); }
bool FileExists(const std::string& p) { SDL_RWops* r = SDL_RWFromFile(p.c_str(), "rb"); if (r) SDL_RWclose(r); return r != nullptr; }
bool CloseFile(FileHandle* f) { bool ok = SDL_RWclose(f->rw) == 0; delete f; return ok; }
bool FileSeek(FileHandle* f, s64 o, FileSeekOrigin from) { return SDL_RWseek(f->rw, o, from == FileSeekOrigin::Start ? RW_SEEK_SET : from == FileSeekOrigin::Current ? RW_SEEK_CUR : RW_SEEK_END) >= 0; }
void FileRewind(FileHandle* f) { SDL_RWseek(f->rw, 0, RW_SEEK_SET); }
u64 FilePosition(FileHandle* f) { return SDL_RWtell(f->rw); }
u64 FileLength(FileHandle* f) { return SDL_RWsize(f->rw); }
bool IsEndOfFile(FileHandle* f) { return SDL_RWtell(f->rw) >= SDL_RWsize(f->rw); }
u64 FileRead(void* d, u64 size, u64 n, FileHandle* f) { return SDL_RWread(f->rw, d, size, n); }
u64 FileWrite(const void* d, u64 size, u64 n, FileHandle* f) { return SDL_RWwrite(f->rw, d, size, n); }
bool FileFlush(FileHandle*) { return true; }
}
// reads a system file of exactly the expected size
template <class T> static bool loadExact(const std::string& p, T& out) {
    size_t n; void* d = SDL_LoadFile(p.c_str(), &n);
    bool ok = d && n == out.size();
    if (ok) memcpy(out.data(), d, n);
    SDL_free(d); return ok;
}
static NDS* makeDSi(const std::string& dir, const std::string& nandCopy) {
    DSiArgs a;
    if (!loadExact(dir + "bios9.bin", *a.ARM9BIOS) || !loadExact(dir + "bios7.bin", *a.ARM7BIOS) ||
        !loadExact(dir + "dsi_bios9.bin", *a.ARM9iBIOS) || !loadExact(dir + "dsi_bios7.bin", *a.ARM7iBIOS)) return nullptr;
    size_t n; u8* fw = (u8*) SDL_LoadFile((dir + "dsi_firmware.bin").c_str(), &n);
    if (!fw) return nullptr;
    a.Firmware = Firmware(fw, (u32) n); SDL_free(fw);
    // work on a copy so the user's NAND dump is never changed
    if (!Platform::FileExists(nandCopy)) {
        void* d = SDL_LoadFile((dir + "dsi_nand.bin").c_str(), &n);
        SDL_RWops* o = d ? SDL_RWFromFile(nandCopy.c_str(), "wb") : nullptr;
        if (o) { SDL_RWwrite(o, d, 1, n); SDL_RWclose(o); }
        SDL_free(d);
    }
    auto* h = Platform::OpenFile(nandCopy, Platform::FileMode::ReadWriteExisting);
    if (!h) return nullptr;
    DSi_NAND::NANDImage nand(h, &(*a.ARM7iBIOS)[0x8308]);
    if (!nand) return nullptr;
    a.NANDImage = std::move(nand);
    return new DSi(std::move(a), nullptr);
}
static void flushSave() {
    SDL_RWops* f = ds && dirty && ds->GetNDSSave() ? SDL_RWFromFile(sav, "wb") : nullptr;
    if (f) { SDL_RWwrite(f, ds->GetNDSSave(), 1, ds->GetNDSSaveLength()); SDL_RWclose(f); }
    dirty = 0;
}
extern "C" void nds_lid(int c) { if (ds) ds->SetLidClosed(c != 0); }
extern "C" void nds_close() { flushSave(); delete ds; ds = nullptr; }
extern "C" int nds_load(const char* path, const char* savepath, const char* dsiDir, const char* nandCopy) {
    nds_close();
    size_t len; u8* data = (u8*) SDL_LoadFile(path, &len);
    if (!data) return 0;
    auto cart = NDSCart::ParseROM(data, (u32) len);
    SDL_free(data);
    if (!cart) return 0;
    ds = dsiDir ? makeDSi(dsiDir, nandCopy) : new NDS();
    if (!ds) return -1;
    ds->Reset();
    ds->SetNDSCart(std::move(cart));
    snprintf(sav, sizeof(sav), "%s", savepath);
    size_t n; u8* s = (u8*) SDL_LoadFile(sav, &n);
    if (s) { ds->SetNDSSave(s, (u32) n); SDL_free(s); }
    if (ds->NeedsDirectBoot()) ds->SetupDirectBoot("game.nds");
    ds->SPU.SetOutputSampleRate(48000);
    ds->Start();
    dirty = 0;
    return 1;
}
extern "C" int nds_frame(u32 keys, int touch, int x, int y, u32* pix, s16* audio, int max) {
    static int tick;
    ds->SetKeyMask(~keys & 0xFFF);
    if (touch) ds->TouchScreen(x, y); else ds->ReleaseScreen();
    ds->RunFrame();
    void *top = nullptr, *bot = nullptr;
    if (ds->GPU.GetFramebuffers(&top, &bot) && top && bot) {
        memcpy(pix, top, 256 * 192 * 4);
        memcpy(pix + 256 * 192, bot, 256 * 192 * 4);
    }
    if (++tick % 120 == 0) flushSave();
    return ds->SPU.ReadOutput(audio, max);
}
extern "C" int nds_state(const char* path, int save) {
    if (save) {
        Savestate s;
        if (!ds->DoSavestate(&s) || s.Error) return 0;
        s.Finish();
        SDL_RWops* f = SDL_RWFromFile(path, "wb");
        if (!f) return 0;
        int ok = SDL_RWwrite(f, s.Buffer(), 1, s.Length()) == s.Length();
        return SDL_RWclose(f) == 0 && ok;
    }
    size_t n; void* d = SDL_LoadFile(path, &n);
    if (!d) return 0;
    Savestate s(d, (u32) n, false);
    int ok = !s.Error && ds->DoSavestate(&s) && !s.Error;
    SDL_free(d);
    return ok;
}
