// Files, settings, and all slow work: parsing avatars, decoding and baking textures.
#include "app.h"
#include "nlohmann/json.hpp"
#include <cstdarg>
#include <thread>
#include <windows.h>
App app;
std::wstring wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
std::string utf8(const std::wstring& w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }
void logf(const char* fmt, ...) {
    static std::mutex m; std::lock_guard l(m); static bool first = true; static int lines = 0; if (lines++ > 4000) return;
    char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    FILE* f = _wfopen((app.dir + L"\\VRoidAvatar.log").c_str(), first ? L"w" : L"a"); first = false; if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t); fprintf(f, "%02d:%02d:%02d  %s\n", t.wHour, t.wMinute, t.wSecond, b); fclose(f);
}
std::vector<uint8_t> readFile(const std::wstring& p) { std::vector<uint8_t> r; FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return r; _fseeki64(f, 0, SEEK_END); long long n = _ftelli64(f); _fseeki64(f, 0, SEEK_SET); if (n > 0 && n < 1ll << 30) { r.resize((size_t)n); if (fread(r.data(), 1, r.size(), f) != r.size()) r.clear(); } fclose(f); return r; }
bool writeFile(const std::wstring& p, const std::string& s) {  // write then swap, so a crash cannot leave half a file
    std::wstring t = p + L".tmp"; FILE* f = _wfopen(t.c_str(), L"wb"); if (!f) return false; bool ok = fwrite(s.data(), 1, s.size(), f) == s.size(); ok = fclose(f) == 0 && ok;
    return ok && MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
}
using json = nlohmann::json;
void loadConfig() {
    auto b = readFile(app.dir + L"\\settings.json"); if (b.empty()) return; json j = json::parse(b.begin(), b.end(), nullptr, false); if (!j.is_object()) { logf("settings.json is damaged, using defaults"); return; }
    Config c; try {
        c.enabled = j.value("enabled", c.enabled); c.matchHands = j.value("match_hands", c.matchHands); c.sheer = j.value("sheer", c.sheer); c.blink = j.value("blink", c.blink); c.avatar = j.value("avatar", c.avatar);
        c.heightScale = std::clamp(j.value("height_scale", 1.0), .8, 1.2); c.physics = std::clamp(j.value("physics", 1.0), 0.0, 2.0); c.drying = std::clamp(j.value("drying", 1.0), .1, 10.0);
        c.texture = j.value("texture", 1024); if (c.texture != 512 && c.texture != 2048) c.texture = 1024; c.rate = j.value("rate", 60); if (c.rate != 30 && c.rate != 0) c.rate = 60;
        c.fabrics = j.value("fabrics", c.fabrics);
    } catch (std::exception& e) { logf("settings.json: %s, using defaults", e.what()); c = {}; }
    app.cfg = c;
}
void saveConfig() {
    auto& c = app.cfg; json j = {{"enabled", c.enabled}, {"match_hands", c.matchHands}, {"sheer", c.sheer}, {"blink", c.blink}, {"avatar", c.avatar}, {"height_scale", c.heightScale}, {"physics", c.physics}, {"drying", c.drying}, {"texture", c.texture}, {"rate", c.rate}, {"fabrics", c.fabrics}};
    if (!writeFile(app.dir + L"\\settings.json", j.dump(2, ' ', false, json::error_handler_t::replace))) logf("could not write settings.json (is the game folder read-only?)");
}

static std::string pretty(std::string n) {  // "N00_002_03_Tops_01_CLOTH_02 (Instance)" -> "Tops"
    if (auto p = n.find(" (Instance)"); p != std::string::npos) n.resize(p);
    std::string raw = n; std::vector<std::string> w; std::string cur; for (char c : n + "_") if (c == '_' || c == ' ') { if (!cur.empty()) w.push_back(cur); cur.clear(); } else cur += c;
    std::string o; for (auto& s : w) { bool num = true, up = s.size() > 1; for (char c : s) { if (!isdigit((unsigned char)c)) num = false; if (!isupper((unsigned char)c)) up = false; } if (num || ((s[0] == 'N' || s[0] == 'F' || s[0] == 'M') && s.size() > 1 && isdigit((unsigned char)s[1])) || (up && (s == "CLOTH" || s == "SKIN" || s == "HAIR" || s == "EYE" || s == "FACE")) || s == "F" || s == "M") continue; o += (o.empty() ? "" : " ") + s; }
    std::string r; for (size_t i = 0; i < o.size(); i++) { if (i && isupper((unsigned char)o[i]) && islower((unsigned char)o[i - 1])) r += ' '; r += o[i]; }
    return r.empty() ? (raw.empty() ? "Texture" : raw) : r;
}
template <class F> static void parallel(int n, F f) {
    int k = std::clamp((int)std::thread::hardware_concurrency() / 2, 1, 6); std::atomic<int> i{0}; std::vector<std::thread> t;
    for (int j = 0; j < k; j++) t.emplace_back([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); for (int q; (q = i++) < n;) f(q); }); 

    for (auto& x : t) x.join();
}
static std::shared_ptr<LoadedAvatar> loadAvatar(const std::string& file, int tex, std::string& err) {
    auto a = std::make_shared<LoadedAvatar>(); a->file = file; a->texture = tex; auto bytes = readFile(app.dir + L"\\Avatars\\" + wide(file));
    if (bytes.empty()) { err = "The file could not be read."; return nullptr; }
    if (!loadVrm(bytes, a->model)) { err = a->model.error; return nullptr; }
    bytes = {}; auto& m = a->model; if (m.sections.size() > 200) { err = "This avatar has too many materials (" + std::to_string(m.sections.size()) + "). Export it with fewer."; return nullptr; }
    m.scale(180 / m.height); a->sec.resize(m.sections.size()); std::map<std::string, int> used, keys;
    for (size_t s = 0; s < a->sec.size(); s++) { auto& M = m.materials[m.sections[s].material]; auto& o = a->sec[s]; o.key = M.name; if (int k = keys[M.name]++) o.key += "#" + std::to_string(k + 1); o.label = pretty(M.name); if (int k = used[o.label]++) o.label += " " + std::to_string(k + 1); }
    std::atomic<int> bad{0};
    parallel((int)a->sec.size(), [&](int s) {
        auto& M = m.materials[m.sections[s].material]; auto& o = a->sec[s]; try {
            if (M.baseTex >= 0 && !decodeImage(m.images[M.baseTex].bytes, tex, o.color)) bad++;
            if (!o.color.w) { o.color.w = o.color.h = 4; o.color.px.assign(64, 255); }
            if (M.normalTex >= 0) decodeImage(m.images[M.normalTex].bytes, tex, o.normal);
            o.mask = limbMask(m, m.sections[s], 256); for (size_t i = 0; i < o.mask.px.size(); i += 4) if (o.mask.px[i] > 40) { o.canSheer = true; break; }
            o.density = texelDensity(m.sections[s], tex); o.thumb = o.color; while (std::max(o.thumb.w, o.thumb.h) > 64 && o.thumb.w > 1 && o.thumb.h > 1) { Bitmap t; t.w = o.thumb.w / 2; t.h = o.thumb.h / 2; t.px.resize((size_t)t.w * t.h * 4); for (int y = 0; y < t.h; y++) for (int x = 0; x < t.w; x++) for (int c = 0; c < 4; c++) { int v = 0; for (int k = 0; k < 4; k++) v += o.thumb.px[((size_t)(y * 2 + k / 2) * o.thumb.w + x * 2 + k % 2) * 4 + c]; t.px[((size_t)y * t.w + x) * 4 + c] = (uint8_t)(v / 4); } o.thumb = std::move(t); }
        } catch (std::exception&) { bad++; }
    });
    if (bad) logf("%d textures could not be read and will show plain", bad.load());
    // Average skin colour, for the tint that shows through wet cloth on arms and legs.
    double c[3] = {}, n = 0; for (size_t s = 0; s < a->sec.size(); s++) { auto& name = m.materials[m.sections[s].material].name; if (name.find("SKIN") == std::string::npos || name.find("Body") == std::string::npos) continue; auto& t = a->sec[s].thumb; for (size_t i = 0; i < t.px.size(); i += 4) if (t.px[i + 3] > 200) { for (int e = 0; e < 3; e++) c[e] += std::pow(t.px[i + e] / 255.0, 2.2); n++; } }
    if (n > 100) for (int e = 0; e < 3; e++) a->skin[e] = (float)(c[e] / n);
    for (auto& i : m.images) i.bytes = {}; return a;
}
static Baked bake(std::shared_ptr<const LoadedAvatar> a, int s, const std::string& fab) {
    Baked b; b.av = a; b.section = s; b.fabric = fab; const Fabric& f = fabric(fab); auto& o = a->sec[s]; auto& M = a->model.materials[a->model.sections[s].material];
    int steps = o.canSheer && f.sheerWet > 0 ? SHEER_STEPS : 1; for (int k = 0; k < steps; k++) b.color.push_back(encodePng(k ? bakeSheer(o.color, o.mask, a->skin, f.sheerWet * k / (steps - 1)) : o.color)); (void)M;
    Bitmap n, r; bakeSurface(f, &o.normal, a->texture, o.density, n, r); linearToSrgb(n); linearToSrgb(r); b.normal = encodePng(n); b.orm = encodePng(r); return b;
}
static void run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); std::string tried; int triedTex = 0;
    for (;;) try {
        std::string file; int tex; std::shared_ptr<const LoadedAvatar> av; std::vector<std::pair<int, std::string>> jobs;
        {
            std::unique_lock l(app.mu);
            app.cv.wait(l, [&] {
                file = app.cfg.avatar; tex = app.cfg.texture; if (file != tried || tex != triedTex) return true;
                av = app.loaded; jobs.clear(); if (av) for (int s = 0; s < (int)av->sec.size(); s++) if (auto f = app.fabricFor(*av, s); app.bakedFabric[s] != f) jobs.push_back({s, f});
                return !jobs.empty(); });
            if (file != tried || tex != triedTex) { tried = file; triedTex = tex; app.loading = !file.empty(); app.loadError.clear(); jobs.clear(); }
        }
        if (jobs.empty()) {
            std::shared_ptr<LoadedAvatar> a; std::string err; if (!file.empty()) { logf("loading avatar %s", file.c_str()); a = loadAvatar(file, tex, err); if (a) logf("loaded: %zu textures, %zu bones, %zu moving parts", a->sec.size(), a->model.bones.size(), a->model.springs.size()); else logf("avatar not usable: %s", err.c_str()); }
            std::lock_guard l(app.mu); app.loading = false; app.loadError = err; app.loaded = a; app.baked.clear(); app.bakedFabric.clear();
        } else {
            parallel((int)jobs.size(), [&](int i) {
                { std::lock_guard l(app.mu); if (app.loaded != av || app.cfg.avatar != av->file) return; }
                try { Baked b = bake(av, jobs[i].first, jobs[i].second); std::lock_guard l(app.mu); if (app.loaded == av) { app.baked.push_back(std::move(b)); app.bakedFabric[jobs[i].first] = jobs[i].second; } } catch (std::exception& e) { logf("texture %d: %s", jobs[i].first, e.what()); std::lock_guard l(app.mu); app.bakedFabric[jobs[i].first] = jobs[i].second; } });
        }
    } catch (std::exception& e) { logf("worker: %s", e.what()); std::lock_guard l(app.mu); app.loading = false; app.loadError = std::string("This avatar could not be loaded: ") + e.what(); app.loaded = nullptr; }
}
void startWorker() { std::thread(run).detach(); }
