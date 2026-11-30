#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// The runtime and offline verifier both compile this module. All positions are
// course-relative metres. Only the Unreal adapter converts to centimetres.
namespace derby {
constexpr int HorseCount = 8;
constexpr double CourseLength = 1200.0;
constexpr double TurnRadius = 80.0;
constexpr double Step = 0.1;
constexpr unsigned PlanVersion = 1;
using Order = std::array<int, HorseCount>;

struct Rules {
    int version = 1, startPoints = 1000, races = 5;
    int minimum = 50, maximum = 500, unit = 50, defaultStake = 100;
    int deadHeatFull = 1, eventMin = 2, eventMax = 4;
    std::array<int, HorseCount> odds100{300,500,550,600,650,700,800,900};
    std::array<int, HorseCount> paceCm{1660,1656,1653,1650,1648,1646,1644,1642};
    std::array<int, HorseCount> gagDragCm{142,84,104,110,122,61,133,160};
    int MaxStake(std::int64_t balance) const;
    int DefaultStake(std::int64_t balance) const;
    bool Validate(std::string& error) const;
};
bool LoadRules(const std::filesystem::path& path, Rules& out, std::string& error);
bool EnsureRules(const std::filesystem::path& defaults, const std::filesystem::path& external,
                 Rules& out, std::string& error);

struct Pose {
    double x = 0, y = 0, yaw = 0, distance = 0, speed = 0, bank = 0, lateral = 0;
    double finishDistance = CourseLength;
};
Pose TrackAt(double station, double lateral);
struct Event { int horse = 0; double start = 0, duration = 0; };
struct Node { int stationMm = 0, lateralMm = 0; };
struct Plan {
    std::uint32_t seed = 0;
    std::string engine = "standalone-core-1";
    std::array<double, HorseCount> finish{};
    std::vector<std::array<Node, HorseCount>> frames;
    std::vector<Event> events;
    double Duration() const;
    Pose Sample(int horse, double seconds) const;
    Order Ranking(double seconds) const;
    int Place(int horse, double seconds) const;
};
Plan MakePlan(const Rules& rules, std::uint32_t seed);
// Two neighbouring lanes selected from real race plans. Used only by the art rehearsal.
struct Exhibition {
    std::uint32_t seed;
    int rival;
};
constexpr std::array<Exhibition,HorseCount> Exhibitions{{
    {66,7}, {328,3}, {330,6}, {490,7}, {436,2}, {171,3}, {2,3}, {1469,2}
}};
constexpr double ExhibitionSeconds=18.5;
struct Ticket {
    int horse = -1, stake = 0, odds100 = 0;
    std::int64_t payout = 0;
};
enum class Phase { Selecting, Running, Results, Complete };
struct CompletedRace {
    std::uint64_t id = 0;
    Rules rules;
    Ticket ticket;
    Plan plan;
};
struct Series {
    Phase phase = Phase::Selecting;
    int round = 1, roundLimit = 5;
    std::int64_t balance = 1000;
    std::uint64_t seriesId = 0, raceId = 0, revision = 0;
    double elapsed = 0;
    Ticket ticket;
    Rules snapshot;
    Plan plan;
    std::vector<CompletedRace> history;
    void New(const Rules& rules);
    bool Confirm(const Rules& rules, std::uint32_t seed, int horse, int stake, std::string& error);
    void Advance(double seconds);
    bool Settle(std::string& error);
    bool Next(std::string& error);
};
// Write a candidate Series before publishing it to the UI. A failed write
// leaves both the in-memory committed Series and the previous disk slot valid.
bool SaveSeries(const std::filesystem::path& path, Series& s, std::string& error);
bool LoadSeries(const std::filesystem::path& path, Series& out, std::string& error);
bool RestoreBackup(const std::filesystem::path& path, Series& out, std::string& error);
// Recovers only validated, compatible account envelopes with a different
// playback version. Saves the refunded Selecting state before returning it.
bool RefundIncompatible(const std::filesystem::path& path, Series& out, std::string& error);
} // namespace derby
