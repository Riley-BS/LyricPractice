#include "recent_song.hpp"

#include <cstdlib>
#include <sstream>
#include <string>

namespace lyricpractice {

namespace {

std::string escapeValue(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string unescapeValue(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        char c = value[i];
        if (c != '\\' || i + 1 >= value.size()) {
            out.push_back(c);
            continue;
        }
        char esc = value[++i];
        switch (esc) {
            case 'n': out.push_back('\n'); break;
            case 't': out.push_back('\t'); break;
            case '\\': out.push_back('\\'); break;
            default: out.push_back(esc); break;
        }
    }
    return out;
}

} // namespace

// File format: one "key=value" pair per line. Simple to write and to read back.
std::string serializeRecentSong(const RecentSong& song) {
    std::ostringstream out;
    out << "levelID=" << escapeValue(song.levelID) << '\n';
    out << "songName=" << escapeValue(song.songName) << '\n';
    out << "songAuthor=" << escapeValue(song.songAuthor) << '\n';
    out << "lyricsPath=" << escapeValue(song.lyricsPath) << '\n';
    out << "songDuration=" << song.songDuration << '\n';
    out << "playedAt=" << song.playedAt << '\n';
    return out.str();
}

std::optional<RecentSong> parseRecentSong(std::string_view data) {
    RecentSong song;
    bool sawName = false;
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? data.substr(pos) : data.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        size_t eq = line.find('=');
        if (eq != std::string_view::npos) {
            std::string_view key = line.substr(0, eq);
            std::string_view value = line.substr(eq + 1);
            if (key == "levelID") song.levelID = unescapeValue(value);
            else if (key == "songName") {
                song.songName = unescapeValue(value);
                sawName = true;
            } else if (key == "songAuthor") song.songAuthor = unescapeValue(value);
            else if (key == "lyricsPath") song.lyricsPath = unescapeValue(value);
            else if (key == "songDuration") song.songDuration = std::strtof(std::string(value).c_str(), nullptr);
            else if (key == "playedAt") song.playedAt = std::strtoull(std::string(value).c_str(), nullptr, 10);
        }
        if (nl == std::string_view::npos) break;
        pos = nl + 1;
    }
    if (!sawName) return std::nullopt;
    return song;
}

} // namespace lyricpractice
