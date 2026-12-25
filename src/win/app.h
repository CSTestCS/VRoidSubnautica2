// State shared by the game thread (game.cpp), the background worker (worker.cpp) and the settings window (ui.cpp).
#pragma once
#include "../core/avatar.h"
#include "log.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
struct Config {
    bool enabled = true, matchHands = true, sheer = true, blink = true;
    std::string avatar;                                          // file name inside Avatars, UTF-8
    double heightScale = 1, physics = 1, drying = 1; int texture = 1024, rate = 60;
    std::map<std::string, std::map<std::string, std::string>> fabrics;  // avatar file -> texture key -> fabric id
};
struct AvatarSection { std::string key, label; Bitmap color, normal, mask, thumb; double density = 10; bool canSheer = false; };
struct LoadedAvatar { std::string file; int texture = 0; VrmModel model; std::vector<AvatarSection> sec; float skin[3] = {.75f, .5f, .4f}; };
enum { SHEER_STEPS = 5 };
struct Baked { std::shared_ptr<const LoadedAvatar> av; int section; std::string fabric; std::vector<std::vector<uint8_t>> color; std::vector<uint8_t> normal, orm; };  // PNG files; color[0] is dry
struct App {
    std::mutex mu; std::condition_variable cv;
    Config cfg; int cfgVersion = 0;
    std::shared_ptr<const LoadedAvatar> loaded; std::string loadError; bool loading = false;
    std::deque<Baked> baked; std::map<int, std::string> bakedFabric;   // what the worker has produced for `loaded`
    std::string status = "Waiting for the game..."; std::string wetInfo;
    std::wstring dir;                                            // mod folder
    bool safeMode = false;
    std::string fabricFor(const LoadedAvatar& a, int s) { auto i = cfg.fabrics.find(a.file); if (i != cfg.fabrics.end()) if (auto j = i->second.find(a.sec[s].key); j != i->second.end()) return j->second; return guessFabric(a.model.materials[a.model.sections[s].material].name); }
    void setStatus(const std::string& s) { std::lock_guard l(mu); if (s != status) { status = s; } }
};
extern App app;
std::vector<uint8_t> readFile(const std::wstring& p); bool writeFile(const std::wstring& p, const std::string& s);
void loadConfig(); void saveConfig();                            // call with app.mu held
void startWorker(); void startUi(); void openUi();
void gameTick();
