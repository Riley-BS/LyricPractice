#include "main.hpp"

#include <cctype>
#include <ctime>
#include <filesystem>
#include <functional>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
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
#include "UnityEngine/GameObject.hpp"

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

std::string toLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimAscii(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

void appendUtf8(std::string& out, unsigned int cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            out.push_back('?');
            return;
        }
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back('?');
    }
}

// Reads the string value of a JSON key from a text. Used for Info.dat.
bool jsonStringValue(std::string_view text, std::string_view key, std::string& out) {
    std::string pattern = "\"" + std::string(key) + "\"";
    size_t at = 0;
    while (at < text.size()) {
        size_t found = text.find(pattern, at);
        if (found == std::string_view::npos) return false;
        size_t p = found + pattern.size();
        while (p < text.size() && std::isspace(static_cast<unsigned char>(text[p]))) ++p;
        if (p >= text.size() || text[p] != ':') {
            at = found + pattern.size();
            continue;
        }
        ++p;
        while (p < text.size() && std::isspace(static_cast<unsigned char>(text[p]))) ++p;
        if (p >= text.size() || text[p] != '"') {
            at = found + pattern.size();
            continue;
        }
        ++p;
        std::string value;
        bool closed = false;
        while (p < text.size()) {
            char c = text[p++];
            if (c == '"') {
                closed = true;
                break;
            }
            if (c != '\\') {
                value.push_back(c);
                continue;
            }
            if (p >= text.size()) break;
            char esc = text[p++];
            switch (esc) {
                case '"': value.push_back('"'); break;
                case '\\': value.push_back('\\'); break;
                case '/': value.push_back('/'); break;
                case 'b': value.push_back('\b'); break;
                case 'f': value.push_back('\f'); break;
                case 'n': value.push_back('\n'); break;
                case 'r': value.push_back('\r'); break;
                case 't': value.push_back('\t'); break;
                case 'u': {
                    unsigned int cp = 0;
                    bool ok = true;
                    for (int i = 0; i < 4; ++i) {
                        if (p >= text.size()) {
                            ok = false;
                            break;
                        }
                        char h = text[p++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= static_cast<unsigned int>(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned int>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned int>(h - 'A' + 10);
                        else {
                            ok = false;
                            break;
                        }
                    }
                    if (ok && cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= text.size() && text[p] == '\\' &&
                        text[p + 1] == 'u') {
                        size_t save = p;
                        p += 2;
                        unsigned int lo = 0;
                        bool ok2 = true;
                        for (int i = 0; i < 4; ++i) {
                            if (p >= text.size()) {
                                ok2 = false;
                                break;
                            }
                            char h = text[p++];
                            lo <<= 4;
                            if (h >= '0' && h <= '9') lo |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') lo |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') lo |= static_cast<unsigned int>(h - 'A' + 10);
                            else {
                                ok2 = false;
                                break;
                            }
                        }
                        if (ok2 && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        } else {
                            p = save;
                        }
                    }
                    if (ok) appendUtf8(value, cp);
                    else value.push_back('?');
                    break;
                }
                default: value.push_back(esc); break;
            }
        }
        if (!closed) {
            at = found + pattern.size();
            continue;
        }
        out = value;
        return true;
    }
    return false;
}

struct LevelEntry {
    std::string folder;
    std::string folderName;
    std::string songName;
    bool hasLyrics = false;
};

std::vector<LevelEntry> gLevelIndex;
bool gLevelIndexBuilt = false;
std::unordered_map<std::string, std::string> gFolderCache;

std::string findLyricsPath(const std::string& folder) {
    if (folder.empty()) return {};
    for (const char* name : kLyricsFileNames) {
        fs::path candidate = fs::path(folder) / name;
        if (fileExists(candidate)) return candidate.string();
    }
    return {};
}

// Reads the song name from Info.dat. Supports the v2/v3 keys (_songName) and the
// v4 nested key (song.title).
void readLevelSongName(const fs::path& dir, std::string& songNameOut) {
    songNameOut.clear();
    std::string info = readTextFile(dir / "Info.dat");
    if (info.empty()) info = readTextFile(dir / "info.dat");
    if (info.empty()) return;
    std::string name;
    if (jsonStringValue(info, "_songName", name) && !name.empty()) {
        songNameOut = name;
        return;
    }
    size_t songPos = info.find("\"song\"");
    if (songPos != std::string::npos) {
        size_t brace = info.find('{', songPos);
        if (brace != std::string::npos && jsonStringValue(std::string_view(info).substr(brace), "title", name) &&
            !name.empty()) {
            songNameOut = name;
        }
    }
}

// Reads all level folders once and keeps the list for later lookups, so opening
// the practice menu does not scan every map again.
void buildLevelIndex() {
    gLevelIndex.clear();
    gLevelIndexBuilt = true;
    std::unordered_set<std::string> seen;
    for (const char* rootStr : kLevelRoots) {
        fs::path root(rootStr);
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;
        fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
        if (ec) continue;
        for (const auto& entry : it) {
            std::error_code entryEc;
            if (!entry.is_directory(entryEc)) continue;
            std::error_code canonEc;
            std::string full = fs::weakly_canonical(entry.path(), canonEc).string();
            if (canonEc) full = entry.path().string();
            if (!seen.insert(full).second) continue;
            LevelEntry level;
            level.folder = entry.path().string();
            level.folderName = entry.path().filename().string();
            readLevelSongName(entry.path(), level.songName);
            level.hasLyrics = !findLyricsPath(level.folder).empty();
            gLevelIndex.push_back(std::move(level));
        }
    }
    PaperLogger.info("Custom level index built: {} folders", gLevelIndex.size());
}

// Finds the custom level folder for a song. Matches the song name from Info.dat
// exactly (ignoring case and outer spaces). A folder name match is the fallback
// when Info.dat has no readable song name. There is no random fallback folder.
std::string findLevelFolder(const std::string& songName) {
    std::string key = toLowerAscii(trimAscii(songName));
    if (key.empty()) return {};
    auto cached = gFolderCache.find(key);
    if (cached != gFolderCache.end()) return cached->second;
    if (!gLevelIndexBuilt) buildLevelIndex();

    const LevelEntry* best = nullptr;
    for (const auto& entry : gLevelIndex) {
        if (toLowerAscii(trimAscii(entry.songName)) != key) continue;
        if (!best || (entry.hasLyrics && !best->hasLyrics)) best = &entry;
        if (best->hasLyrics) break;
    }
    if (!best) {
        for (const auto& entry : gLevelIndex) {
            if (toLowerAscii(trimAscii(entry.folderName)) != key) continue;
            if (!best || (entry.hasLyrics && !best->hasLyrics)) best = &entry;
            if (best->hasLyrics) break;
        }
    }
    std::string folder = best ? best->folder : std::string();
    gFolderCache[key] = folder;
    return folder;
}

// Finds the level folder and loads its lyrics file when there is one. If the
// first lyrics file is empty or cannot be parsed, the next file is tried.
void loadLyricsForSong(const std::string& songName, std::string& folderOut, std::string& lyricsPathOut,
                       std::vector<lyricpractice::LyricLine>& linesOut) {
    folderOut = findLevelFolder(songName);
    lyricsPathOut.clear();
    linesOut.clear();
    if (folderOut.empty()) return;
    for (const char* name : kLyricsFileNames) {
        fs::path candidate = fs::path(folderOut) / name;
        if (!fileExists(candidate)) continue;
        std::string content = readTextFile(candidate);
        if (content.empty()) continue;
        try {
            auto parsed = lyricpractice::parseLyrics(content, candidate.extension().string());
            if (!parsed.empty()) {
                lyricsPathOut = candidate.string();
                linesOut = std::move(parsed);
                return;
            }
        } catch (...) {
            PaperLogger.warn("Could not parse lyrics file {}", candidate.string());
        }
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
    info.lyricsPath = findLyricsPath(findLevelFolder(info.songName));
    info.hasLyrics = !info.lyricsPath.empty();

    PaperLogger.info("Level start: {} (practice={}, lyrics file={})", info.songName, info.practice, info.lyricsPath);

    lyricpractice::beginSession(info);
}

} // namespace

// Opens (or rebuilds) the lyrics panel for the practice menu controller.
void openPracticePanel(GlobalNamespace::PracticeViewController* self) {
    if (!self) return;
    lyricpractice::setPracticeMenuController(self);
    lyricpractice::setPracticeMenuActive(true);
    // A missed gameplay-end hook must not block the panel in the next session.
    if (lyricpractice::sessionActive()) lyricpractice::endSession();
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
    bool tabRegistered = BSML::Register::RegisterGameplaySetupTab(
        "LyricPractice",
        [](UnityEngine::GameObject* tab, bool firstActivation) {
            lyricpractice::gameplaySetupDidActivate(tab, firstActivation);
        },
        BSML::MenuType::All);
    PaperLogger.info("Gameplay Setup tab registered: {}", tabRegistered);

    PaperLogger.info("Installing hooks...");
    INSTALL_HOOK(PaperLogger, PracticeMenuActivate);
    INSTALL_HOOK(PaperLogger, PracticeMenuDeactivate);
    INSTALL_HOOK(PaperLogger, GameplayCoreInstallBindings);
    INSTALL_HOOK(PaperLogger, AudioTimeSyncDestroy);
    PaperLogger.info("Installed all hooks!");
}
