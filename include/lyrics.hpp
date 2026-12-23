#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace lyricpractice {

// One timed lyric cue. Times are in song seconds (same clock as the audio).
// A negative startTime marks a line with no timing (plain lyrics).
struct LyricLine {
    float startTime = 0.0f;
    float endTime = 0.0f;
    std::string text;
};

// Parses SubRip (.srt) text:
//   1
//   00:00:22,791 --> 00:00:26,229
//   Never gonna give you up
std::vector<LyricLine> parseSrt(std::string_view content);

// Parses LRC text:
//   [00:22.79] Never gonna give you up
// Metadata lines like [ar:...] are skipped. Word tags like <00:22.00> are removed.
std::vector<LyricLine> parseLrc(std::string_view content);

// Parses the BeatSinger lyrics.json format:
//   [{"text": "Never gonna give you up", "time": 10.0, "end": 11.1}, ...]
// "end" is optional.
std::vector<LyricLine> parseJson(std::string_view content);

// Picks the parser from the file name (.srt, .lrc or .json) and returns the
// lines sorted by start time, with end times filled in.
std::vector<LyricLine> parseLyrics(std::string_view content, std::string_view fileName);

// Sorts by start time, drops empty lines, and fills missing/zero end times.
void normalizeLines(std::vector<LyricLine>& lines);

// Index of the line shown at songTime seconds, or -1 when no line is active.
int findActiveLine(const std::vector<LyricLine>& lines, float songTime);

// Index of the next line that starts after songTime, or -1 when there is none.
int findNextLine(const std::vector<LyricLine>& lines, float songTime);

// Converts seconds to "m:ss" for the on-screen seek hint.
std::string formatTime(float seconds);

// ---- Online lyrics (lrclib.net) ----

// Result of a lyric search. lines is empty when nothing was found.
struct OnlineLyrics {
    bool found = false;
    bool synced = false;      // true when lrcText has timestamps
    std::string lrcText;      // LRC text, saved as lyrics.lrc when synced
    std::vector<LyricLine> lines;
};

// Builds the LRCLIB search URL for a track and artist.
std::string buildLrclibSearchUrl(const std::string& trackName, const std::string& artistName);

// Parses an LRCLIB /api/search JSON response. Uses the first record that has
// syncedLyrics; if none has, uses the first record with plainLyrics.
OnlineLyrics parseLrclibResponse(std::string_view json);

} // namespace lyricpractice
