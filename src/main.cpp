#include "main.hpp"

#include <ctime>
#include <filesystem>
#include <functional>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "lyrics.hpp"
#include "panel.hpp"
#include "recent_song.hpp"

#include "bsml/shared/BSML.hpp"
#include "custom-types/shared/register.hpp"
#include "scotland2/shared/modloader.h"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/BeatmapLevel.hpp"
#include "GlobalNamespace/GameplayCoreInstaller.hpp"
#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"
#include "GlobalNamespace/PracticeSettings.hpp"
#include "GlobalNamespace/PracticeViewController.hpp"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

Configuration& getConfig() {
    static Configuration config(modInfo);
    return config;
}

namespace {

namespace fs = std::filesystem;

constexpr const char* kModDataDir = "/sdcard/ModData/com.beatgames.beatsaber/Mods/LyricPractice";
constexpr const char* kRecentSongPath = "/sdcard/ModData/com.beatgames.beatsaber/Mods/LyricPractice/recent.txt";

// Custom level folders, newest SongCore location first.
constexpr const char* kLevelRoots[] = {
    "/sdcard/ModData/com.beatgames.beatsaber/Mods/SongCore/CustomLevels",
    "/sdcard/ModData/com.beatgames.beatsaber/Mods/SongCore/CustomWIPLevels",
    "/sdcard/CustomLevels",
};

// Order matters: downloaded synced lyrics (lyrics.lrc) win over hand-written files.
constexpr const char* kLyricsFileNames[] = {"lyrics.lrc", "lyrics.srt", "lyrics.json"};

std::string readTextFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

bool fileExists(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec);
}

// Finds the custom level folder for a song. A folder whose Info.dat contains
// the song name wins, even when it has no lyrics file yet. Without a name
// match, a folder that only has a lyrics file is used as a fallback.
std::string findLevelFolder(const std::string& songName) {
    fs::path bestFolder;
    int bestScore = 0;

    for (const char* rootStr : kLevelRoots) {
        fs::path root(rootStr);
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;

        fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
        if (ec) continue;
        for (const auto& entry : it) {
            std::error_code entryEc;
            if (!entry.is_directory(entryEc)) continue;

            bool hasLyrics = false;
            for (const char* name : kLyricsFileNames) {
                if (fileExists(entry.path() / name)) {
                    hasLyrics = true;
                    break;
                }
            }

            bool nameMatch = false;
            if (!songName.empty()) {
                std::string info = readTextFile(entry.path() / "Info.dat");
                nameMatch = !info.empty() && info.find(songName) != std::string::npos;
            }

            int score = 0;
            if (nameMatch && hasLyrics) score = 4;
            else if (nameMatch) score = 3;
            else if (hasLyrics) score = 1;
            if (score > bestScore) {
                bestScore = score;
                bestFolder = entry.path();
            }
            if (bestScore == 4) break;
        }
        if (bestScore == 4) break;
    }

    if (bestFolder.empty()) return {};
    return bestFolder.string();
}

// Finds the level folder and loads its lyrics file when there is one.
void loadLyricsForSong(const std::string& songName, std::string& folderOut, std::string& lyricsPathOut,
                       std::vector<lyricpractice::LyricLine>& linesOut) {
    folderOut = findLevelFolder(songName);
    if (folderOut.empty()) return;
    for (const char* name : kLyricsFileNames) {
        fs::path candidate = fs::path(folderOut) / name;
        if (fileExists(candidate)) {
            lyricsPathOut = candidate.string();
            break;
        }
    }
    if (!lyricsPathOut.empty()) {
        std::string content = readTextFile(lyricsPathOut);
        linesOut = lyricpractice::parseLyrics(content, fs::path(lyricsPathOut).extension().string());
    }
}

void saveRecentSong(const lyricpractice::SessionInfo& info) {
    std::error_code ec;
    fs::create_directories(kModDataDir, ec);

    lyricpractice::RecentSong recent;
    recent.levelID = info.levelID;
    recent.songName = info.songName;
    recent.songAuthor = info.songAuthor;
    recent.lyricsPath = info.lyricsPath;
    recent.songDuration = info.songDuration;
    recent.playedAt = static_cast<std::uint64_t>(std::time(nullptr));

    std::ofstream out(kRecentSongPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        PaperLogger.warn("Could not write {}", kRecentSongPath);
        return;
    }
    out << lyricpractice::serializeRecentSong(recent);
    PaperLogger.info("Saved recent song: {}", recent.songName);
}

void handleLevelStart(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    if (!setup) return;
    auto* level = setup->___beatmapLevel;
    if (!level) return;

    lyricpractice::SessionInfo info;
    info.levelID = std::string(level->___levelID);
    info.songName = std::string(level->___songName);
    info.songAuthor = std::string(level->___songAuthorName);
    info.songDuration = level->___songDuration;
    info.practice = setup->___practiceSettings != nullptr;
    {
        std::string folder;
        std::vector<lyricpractice::LyricLine> unusedLines;
        loadLyricsForSong(info.songName, folder, info.lyricsPath, unusedLines);
    }
    info.hasLyrics = !info.lyricsPath.empty();

    PaperLogger.info("Level start: {} (practice={}, lyrics file={})", info.songName, info.practice, info.lyricsPath);

    lyricpractice::beginSession(info);
}

} // namespace

// Opens (or rebuilds) the lyrics panel for the practice menu controller.
void openPracticePanel(GlobalNamespace::PracticeViewController* self) {
    if (!self) return;
    lyricpractice::setPracticeMenuActive(true);
    auto* level = self->____beatmapLevel;
    if (!level) {
        PaperLogger.warn("Practice menu opened without a level");
        return;
    }

    std::string songName = std::string(level->___songName);
    std::string songAuthor = std::string(level->___songAuthorName);

    std::string folder;
    std::string lyricsPath;
    std::vector<lyricpractice::LyricLine> lines;
    loadLyricsForSong(songName, folder, lyricsPath, lines);

    PaperLogger.info("Practice menu: {} (lyrics={} lines, file={}, folder={})", songName, lines.size(), lyricsPath, folder);

    lyricpractice::showPracticeMenuLyrics(songName, songAuthor, lines, !lines.empty(), folder, self);
}

// Practice menu opened: list the song's lyrics in the practice setup screen.
MAKE_HOOK_MATCH(PracticeMenuActivate, &GlobalNamespace::PracticeViewController::DidActivate, void,
                GlobalNamespace::PracticeViewController* self, bool firstActivation, bool addedToHierarchy,
                bool screenSystemEnabling) {
    PracticeMenuActivate(self, firstActivation, addedToHierarchy, screenSystemEnabling);

    PaperLogger.info("Practice menu activate: first={} added={} enabling={}", firstActivation, addedToHierarchy,
                     screenSystemEnabling);
    openPracticePanel(self);
}

// Practice menu closed: remove the lyrics panel.
MAKE_HOOK_MATCH(PracticeMenuDeactivate, &GlobalNamespace::PracticeViewController::DidDeactivate, void,
                GlobalNamespace::PracticeViewController* self, bool removedFromHierarchy, bool screenSystemDisabling) {
    PaperLogger.info("Practice menu deactivate: removed={} disabling={}", removedFromHierarchy, screenSystemDisabling);
    lyricpractice::practiceMenuDeactivated(self);
    PracticeMenuDeactivate(self, removedFromHierarchy, screenSystemDisabling);
}

// Gameplay scene start: remember the song for "recently played".
MAKE_HOOK_MATCH(GameplayCoreInstallBindings, &GlobalNamespace::GameplayCoreInstaller::InstallBindings, void,
                GlobalNamespace::GameplayCoreInstaller* self) {
    GameplayCoreInstallBindings(self);
    handleLevelStart(self->____sceneSetupData);
}

// Gameplay end: write the "recently played" record.
MAKE_HOOK_MATCH(AudioTimeSyncDestroy, &GlobalNamespace::AudioTimeSyncController::OnDestroy, void,
                GlobalNamespace::AudioTimeSyncController* self) {
    if (lyricpractice::sessionActive()) {
        saveRecentSong(lyricpractice::currentSession());
        lyricpractice::endSession();
    }
    AudioTimeSyncDestroy(self);
}

MOD_EXTERN_FUNC void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    getConfig().Load();
    Paper::Logger::RegisterFileContextId(PaperLogger.tag);
    PaperLogger.info("LyricPractice setup complete");
}

MOD_EXTERN_FUNC void late_load() noexcept {
    il2cpp_functions::Init();

    custom_types::Register::AutoRegister();
    BSML::Init();

    lyricpractice::loadSettings();
    lyricpractice::setPracticeMenuOpener(&openPracticePanel);
    lyricpractice::initPracticeWatcher();
    BSML::Register::RegisterSettingsMenu(
        "LyricPractice",
        [](HMUI::ViewController* self, bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling) {
            lyricpractice::settingsDidActivate(self, firstActivation, addedToHierarchy, screenSystemEnabling);
        },
        false);

    PaperLogger.info("Installing hooks...");
    INSTALL_HOOK(PaperLogger, PracticeMenuActivate);
    INSTALL_HOOK(PaperLogger, PracticeMenuDeactivate);
    INSTALL_HOOK(PaperLogger, GameplayCoreInstallBindings);
    INSTALL_HOOK(PaperLogger, AudioTimeSyncDestroy);
    PaperLogger.info("Installed all hooks!");
}
