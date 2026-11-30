#pragma once

#include "DerbyCore.h"
#include "EventFieldSize.h"

namespace derby::event {
constexpr double SampleStep = 0.05;
constexpr unsigned RecordingVersion = 1;
constexpr unsigned CompetitionRulesVersion = 7;
constexpr double TurfRailOffset = 9.1;
double RunnerHalfWidth(int type);

enum class CueKind { Signature, Tumble, Finale, Encore, LineBeat, Rival, Response };
struct Cue {
    int slot = 0;
    double start = 0, duration = 0;
    CueKind kind = CueKind::Signature;
    bool runningSplit = false;
    double Progress(double clock) const;
    double TimeAtProgress(double progress) const;
};

struct SampleKey {
    int stationMm = 0, lateralMm = 0, travelMm = 0;
};

// Public indices are roster slots. A slot's jersey number is slot + 1 and
// types[slot] selects its visual rig. Frames store only actual entrants.
struct RacePlan {
    std::uint32_t seed = 0;
    std::string engine = "standalone-event-core";
    unsigned rulesVersion = CompetitionRulesVersion;
    std::vector<int> types;
    std::vector<double> finish;
    std::vector<Cue> events;
    std::vector<SampleKey> keys;
    double RaceDistance() const { return rulesVersion >= 6 ? 2. * CourseLength : CourseLength; }
    Pose Sample(int slot, double clock) const;
    double TravelMetres(int slot, double clock) const;
    std::vector<int> Ranking(double clock) const;
    int Place(int slot, double clock) const;
    const Cue* CueAt(int slot, double clock) const;
    double WinnerTime() const;
    double Duration() const;
    double PhotoStart() const;
    double PhotoEnd() const;
};

RacePlan MakePlan(const std::vector<int>& types, std::uint32_t seed);
bool SaveRecording(const std::filesystem::path& path, const RacePlan& plan,
                   const std::vector<std::string>& horseNamesUtf8, double elapsed, std::string& error);
bool LoadRecording(const std::filesystem::path& path, RacePlan& plan,
                   std::vector<std::string>& horseNamesUtf8, double& elapsed, std::string& error);
}
