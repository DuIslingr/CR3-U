#pragma once
// Options > Graphics > Vita3K Texture Pack: the pack picked in the game - a phone's way to it, Android 11 and later
// having no folder a player can reach (the game folder's textures/vita3k/ the desktop's) -, its .zip, .7z or .rar
// through the system's file picker (a content:// URI on Android: read through SDL_IOFromFile), copied into
// textures/vita3k/ as picked-pack.<its kind> (the one picked before replaced), then converted into the HD textures'
// folder (assets/vita3k_pack.hpp) on a thread of its own while the game goes on, from a copy of the game's data opened
// for it alone (the game's archive is read on its own thread). The Options' row shows how far it is; pressed while it
// works, it cancels (the next start, or the next pick, carries on). The picker's callback, the copy and the conversion
// run on other threads; poll() - the game's thread, every frame - hands back what finished.
#include "assets/language.hpp"
#include "assets/vita3k_pack.hpp"

#include <SDL3/SDL.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cr3 {
class Database;

class Vita3kPick {
public:
    // the game's data opened again, `language`'s overlay on (main.cpp's): for the conversion's thread alone
    using OpenCopy = std::function<std::unique_ptr<Database>(Language language, std::string& error)>;
    enum class State { Idle, Picking, Copying, Converting, Done };

    ~Vita3kPick();
    // where the pack goes (textures/vita3k/), the pictures (the HD textures' folder), how the copy is opened
    // (`language`: the one the game shows now - its pictures are the ones matched)
    void configure(std::string packDir, std::string outDir, OpenCopy open, std::function<Language()> language);
    bool configured() const { return !packDir_.empty() && open_ != nullptr; }
    State state() const { return state_; }
    bool working() const { return state_ == State::Picking || state_ == State::Copying || state_ == State::Converting; }
    // the picker (`window` its parent); while it works: cancelled
    void press(SDL_Window* window);
    // every frame, the game's thread: true once a conversion wrote HD textures (the caller reloads them)
    bool poll();
    // the Options row's value and help
    std::string value() const;
    std::string help() const;

private:
    struct Shared {
        std::mutex m;
        bool picked = false;
        std::string path, pickError;
        std::atomic<bool> cancel{false}, finished{false};
        std::atomic<int> percent{0};
        std::atomic<int> stage{-1}; // (-1 copying; else vita3k::Stage)
        vita3k::Outcome outcome = vita3k::Outcome::NoPack;
        vita3k::Summary summary;
        const char* errorPattern = nullptr; // (the copy's failure: its English, translated on the game's thread)
        std::vector<std::string> errorArgs;
        bool copyCancelled = false; // (cancelled while it copied)
    };
    void start(const std::string& picked);
    void join();

    std::string packDir_, outDir_;
    OpenCopy open_;
    std::function<Language()> language_;
    State state_ = State::Idle;
    std::shared_ptr<Shared> shared_;
    std::thread worker_;
    std::string message_; // (Done's)
};
// --selftest-vita3k-pick: a pack's .zip picked (a test's path, no picker), copied, converted from CR3_DATA's pictures
int vita3kPickSelfTest();
} // namespace cr3
