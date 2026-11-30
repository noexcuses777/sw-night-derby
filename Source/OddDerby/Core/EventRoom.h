#pragma once
#include "EventFieldSize.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

namespace derby::event {
constexpr int TypeCount = MaxEntrants;
struct Entry {
    std::string type, bio, move, owner, name;
    bool portrait = false;
    std::chrono::steady_clock::time_point expires{};
    bool ready() const { return !name.empty(); }
};
struct Snapshot {
    int capacity = 8;
    uint64_t revision = 1;
    bool open = false, frozen = false;
    std::string code;
    std::array<Entry, TypeCount> entries;
};
std::string NewToken();
std::string JsonString(const std::string& input);
std::string PublicJson(const Snapshot& room, const std::string& owner);
class Room {
public:
    void catalog(const std::array<std::string, TypeCount>& names, const std::array<std::string, TypeCount>& bios,
                 const std::array<std::string, TypeCount>& moves = {});
    void portraits(const std::array<bool, TypeCount>& present);
    void open(int capacity);
    void close();
    Snapshot snapshot() const;
    uint64_t revision() const;
    std::string capacity(int capacity);
    std::string freeze();
    void reopen();
    std::string reserve(const std::string& owner, int kind);
    std::string confirm(const std::string& owner, const std::string& name);
    std::string release(const std::string& owner);
    std::string claimLocal(int kind, const std::string& name);
    std::string renameLocal(int kind, const std::string& name);
    std::string releaseLocal(int kind);
    std::string restoreConfirmed(int capacity, const std::array<Entry, TypeCount>& entries);
private:
    void expireLocked() const;
    int countLocked() const;
    int ownLocked(const std::string& owner) const;
    std::string mutableErrorLocked() const;
    std::string reserveLocked(const std::string& owner, int kind);
    mutable std::mutex mutex;
    mutable Snapshot state;
};
class Listener {
public:
    explicit Listener(Room& room);
    ~Listener();
    bool start(bool loopback, std::string& error,const std::filesystem::path& portraits = {});
    void stop();
    std::string url() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
std::string SaveRegistration(const Room& room,const std::filesystem::path& path);
std::string LoadRegistration(Room& room,const std::filesystem::path& path,bool& usedBackup);
}
