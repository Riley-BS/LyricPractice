#include "lyrics.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>

namespace lyricpractice {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
        s.remove_suffix(1);
    return s;
}

bool parseUnsigned(std::string_view s, size_t& pos, int& out, int maxDigits) {
    int value = 0;
    int digits = 0;
    while (pos < s.size() && digits < maxDigits && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        value = value * 10 + (s[pos] - '0');
        ++pos;
        ++digits;
    }
    if (digits == 0) return false;
    out = value;
    return true;
}

// Parses one "HH:MM:SS,mmm" timestamp starting at pos. Returns false on bad input.
bool parseTimestamp(std::string_view s, size_t& pos, float& secondsOut) {
    int hours = 0, minutes = 0, secs = 0, millis = 0;
    if (!parseUnsigned(s, pos, hours, 4)) return false;
    if (pos >= s.size() || s[pos] != ':') return false;
    ++pos;
    if (!parseUnsigned(s, pos, minutes, 2)) return false;
    if (pos >= s.size() || s[pos] != ':') return false;
    ++pos;
    if (!parseUnsigned(s, pos, secs, 2)) return false;
    if (pos < s.size() && (s[pos] == ',' || s[pos] == '.')) ++pos;
    // Milliseconds are optional in some files; parse what is there.
    size_t millisStart = pos;
    parseUnsigned(s, pos, millis, 3);
    int digits = static_cast<int>(pos - millisStart);
    for (int i = digits; i < 3; ++i) millis *= 10;
    secondsOut = static_cast<float>(hours * 3600 + minutes * 60 + secs) + static_cast<float>(millis) / 1000.0f;
    return true;
}

bool parseSrtCueLine(std::string_view line, float& start, float& end) {
    size_t arrow = line.find("-->");
    if (arrow == std::string_view::npos) return false;
    std::string_view left = trim(line.substr(0, arrow));
    std::string_view right = trim(line.substr(arrow + 3));
    size_t pos = 0;
    if (!parseTimestamp(left, pos, start)) return false;
    pos = 0;
    if (!parseTimestamp(right, pos, end)) return false;
    return true;
}

// Parses one LRC timestamp "[mm:ss.xx]" or "[mm:ss]" at pos. Returns false if
// the bracket content is not a timestamp (for example "[ar:Artist]").
bool parseLrcTag(std::string_view s, size_t& pos, float& secondsOut) {
    if (pos >= s.size() || s[pos] != '[') return false;
    size_t close = s.find(']', pos + 1);
    if (close == std::string_view::npos) return false;
    std::string_view inner = s.substr(pos + 1, close - pos - 1);
    size_t p = 0;
    int minutes = 0, secs = 0, frac = 0;
    if (!parseUnsigned(inner, p, minutes, 4)) return false;
    if (p >= inner.size() || inner[p] != ':') return false;
    ++p;
    if (!parseUnsigned(inner, p, secs, 2)) return false;
    int fracDigits = 0;
    if (p < inner.size() && (inner[p] == '.' || inner[p] == ',')) {
        ++p;
        size_t fracStart = p;
        parseUnsigned(inner, p, frac, 3);
        fracDigits = static_cast<int>(p - fracStart);
    }
    // Only digits may remain inside the tag.
    while (p < inner.size() && std::isspace(static_cast<unsigned char>(inner[p]))) ++p;
    if (p != inner.size()) return false;
    for (int i = fracDigits; i < 3; ++i) frac *= 10;
    secondsOut = static_cast<float>(minutes * 60 + secs) + static_cast<float>(frac) / 1000.0f;
    pos = close + 1;
    return true;
}

void appendUtf8(std::string& out, unsigned int cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            out.push_back('?'); // lone UTF-16 surrogate is not valid UTF-8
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

// Reads a JSON string starting at the opening quote. Advances pos past the closing quote.
bool readJsonString(std::string_view s, size_t& pos, std::string& out) {
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size()) {
        char c = s[pos++];
        if (c == '"') return true;
        if (c != '\\') {
            out.push_back(c);
            continue;
        }
        if (pos >= s.size()) return false;
        char esc = s[pos++];
        switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                auto readHex4 = [&](unsigned int& value) -> bool {
                    value = 0;
                    for (int i = 0; i < 4; ++i) {
                        if (pos >= s.size()) return false;
                        char h = s[pos++];
                        value <<= 4;
                        if (h >= '0' && h <= '9') value |= static_cast<unsigned int>(h - '0');
                        else if (h >= 'a' && h <= 'f') value |= static_cast<unsigned int>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') value |= static_cast<unsigned int>(h - 'A' + 10);
                        else return false;
                    }
                    return true;
                };
                unsigned int cp = 0;
                if (!readHex4(cp)) return false;
                // Combine a UTF-16 surrogate pair into one code point.
                if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                    size_t save = pos;
                    pos += 2;
                    unsigned int lo = 0;
                    if (readHex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else {
                        pos = save;
                    }
                }
                appendUtf8(out, cp);
                break;
            }
            default: out.push_back(esc); break;
        }
    }
    return false;
}

void skipJsonWhitespace(std::string_view s, size_t& pos) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n'))
        ++pos;
}

bool readJsonNumber(std::string_view s, size_t& pos, float& out) {
    skipJsonWhitespace(s, pos);
    bool quoted = false;
    if (pos < s.size() && s[pos] == '"') {
        quoted = true;
        ++pos;
    }
    size_t start = pos;
    if (pos < s.size() && (s[pos] == '-' || s[pos] == '+')) ++pos;
    bool any = false;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) { any = true; ++pos; }
    if (pos < s.size() && s[pos] == '.') {
        ++pos;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) { any = true; ++pos; }
    }
    if (any && pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
        size_t save = pos;
        ++pos;
        if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
        bool expDigits = false;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) { expDigits = true; ++pos; }
        if (!expDigits) pos = save;
    }
    if (!any) return false;
    std::string token(s.substr(start, pos - start));
    if (quoted) {
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
    }
    out = std::strtof(token.c_str(), nullptr);
    return true;
}

// Removes inline word tags like <00:12.00> but keeps ordinary '<' text (for
// example "I <3 this song").
std::string stripWordTags(std::string_view line, size_t start) {
    std::string out;
    for (size_t i = start; i < line.size(); ++i) {
        char c = line[i];
        if (c == '<') {
            size_t close = line.find('>', i + 1);
            bool isTag = close != std::string_view::npos && close > i + 1;
            bool hasDigit = false;
            if (isTag) {
                for (size_t j = i + 1; j < close; ++j) {
                    char t = line[j];
                    if (t >= '0' && t <= '9') hasDigit = true;
                    else if (t != ':' && t != '.' && t != ',') { isTag = false; break; }
                }
            }
            if (isTag && hasDigit) {
                i = close;
                continue;
            }
        }
        out.push_back(c);
    }
    return out;
}

} // namespace

std::vector<LyricLine> parseSrt(std::string_view content) {
    std::vector<LyricLine> lines;
    // Strip UTF-8 BOM.
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF) {
        content.remove_prefix(3);
    }

    bool haveCue = false;
    LyricLine cue;
    std::string text;
    bool havePendingDigits = false;
    std::string pendingDigits;

    auto appendText = [&](std::string_view value) {
        if (!text.empty()) text.push_back('\n');
        text.append(value.data(), value.size());
    };
    auto flush = [&]() {
        if (!haveCue) return;
        std::string cleaned = std::string(trim(text));
        if (!cleaned.empty()) {
            cue.text = cleaned;
            lines.push_back(cue);
        }
        haveCue = false;
        cue = LyricLine{};
        text.clear();
    };
    auto isAllDigits = [](std::string_view value) {
        if (value.empty()) return false;
        for (char c : value) {
            if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        }
        return true;
    };

    size_t pos = 0;
    while (pos <= content.size()) {
        size_t nl = content.find('\n', pos);
        std::string_view raw = (nl == std::string_view::npos) ? content.substr(pos) : content.substr(pos, nl - pos);
        std::string_view line = trim(raw);
        float start = 0.0f, end = 0.0f;
        if (line.empty()) {
            if (havePendingDigits) {
                if (haveCue) appendText(pendingDigits);
                havePendingDigits = false;
                pendingDigits.clear();
            }
            flush();
        } else if (!haveCue) {
            if (parseSrtCueLine(line, start, end)) {
                haveCue = true;
                cue.startTime = start;
                cue.endTime = end;
            }
            // Otherwise it is the cue number or a stray line: skip it.
        } else if (havePendingDigits) {
            // The held line was a cue number when the next line is a timestamp.
            if (parseSrtCueLine(line, start, end)) {
                flush();
                haveCue = true;
                cue.startTime = start;
                cue.endTime = end;
            } else {
                appendText(pendingDigits);
                appendText(line);
            }
            havePendingDigits = false;
            pendingDigits.clear();
        } else if (parseSrtCueLine(line, start, end)) {
            // A new cue without a blank line after the previous cue.
            flush();
            haveCue = true;
            cue.startTime = start;
            cue.endTime = end;
        } else if (isAllDigits(line)) {
            // Hold a possible cue number until the next line is known.
            pendingDigits = std::string(line);
            havePendingDigits = true;
        } else {
            appendText(line);
        }
        if (nl == std::string_view::npos) break;
        pos = nl + 1;
    }
    if (havePendingDigits) {
        if (haveCue) appendText(pendingDigits);
        havePendingDigits = false;
    }
    flush();
    normalizeLines(lines);
    return lines;
}

std::vector<LyricLine> parseLrc(std::string_view content) {
    std::vector<LyricLine> lines;
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF) {
        content.remove_prefix(3);
    }

    size_t pos = 0;
    while (pos < content.size()) {
        size_t nl = content.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? content.substr(pos) : content.substr(pos, nl - pos);
        line = trim(line);
        pos = (nl == std::string_view::npos) ? content.size() : nl + 1;
        if (line.empty()) continue;

        std::vector<float> times;
        size_t p = 0;
        float t = 0.0f;
        while (parseLrcTag(line, p, t)) {
            times.push_back(t);
        }
        if (times.empty()) continue; // metadata like [ar:...] or [ti:...]

        // Remove inline word tags like <00:12.00> from the text.
        std::string cleaned(trim(stripWordTags(line, p)));
        if (cleaned.empty()) continue;

        for (float start : times) {
            LyricLine l;
            l.startTime = start;
            l.endTime = 0.0f;
            l.text = cleaned;
            lines.push_back(l);
        }
    }
    normalizeLines(lines);
    return lines;
}

std::vector<LyricLine> parseJson(std::string_view content) {
    std::vector<LyricLine> lines;
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF) {
        content.remove_prefix(3);
    }

    size_t pos = 0;
    while (pos < content.size()) {
        // Find the start of the next object.
        while (pos < content.size() && content[pos] != '{') ++pos;
        if (pos >= content.size()) break;
        ++pos;

        bool hasText = false;
        bool hasTime = false;
        std::string text;
        float time = 0.0f;
        float end = 0.0f;

        // Walk key/value pairs until the closing brace.
        while (pos < content.size()) {
            skipJsonWhitespace(content, pos);
            if (pos >= content.size()) break;
            if (content[pos] == '}') {
                ++pos;
                break;
            }
            if (content[pos] == ',') {
                ++pos;
                continue;
            }
            std::string key;
            if (content[pos] != '"' || !readJsonString(content, pos, key)) {
                ++pos;
                continue;
            }
            skipJsonWhitespace(content, pos);
            if (pos >= content.size() || content[pos] != ':') continue;
            ++pos;
            skipJsonWhitespace(content, pos);
            if (pos >= content.size()) break;

            if (content[pos] == '"') {
                std::string value;
                if (!readJsonString(content, pos, value)) break;
                if (key == "text") {
                    text = value;
                    hasText = true;
                } else if (key == "time") {
                    char* endPtr = nullptr;
                    float parsed = std::strtof(value.c_str(), &endPtr);
                    if (endPtr != value.c_str() && std::isfinite(parsed)) {
                        time = parsed;
                        hasTime = true;
                    }
                } else if (key == "end") {
                    char* endPtr = nullptr;
                    float parsed = std::strtof(value.c_str(), &endPtr);
                    if (endPtr != value.c_str() && std::isfinite(parsed)) end = parsed;
                }
            } else {
                float number = 0.0f;
                if (readJsonNumber(content, pos, number)) {
                    if (std::isfinite(number)) {
                        if (key == "time") {
                            time = number;
                            hasTime = true;
                        } else if (key == "end") {
                            end = number;
                        }
                    }
                } else {
                    // Skip an unknown value (nested object or array) to the next comma/brace.
                    while (pos < content.size() && content[pos] != ',' && content[pos] != '}') ++pos;
                }
            }
        }

        if (hasText && hasTime && !text.empty()) {
            LyricLine line;
            line.startTime = time;
            line.endTime = end;
            line.text = text;
            lines.push_back(line);
        }
    }
    normalizeLines(lines);
    return lines;
}

std::vector<LyricLine> parseLyrics(std::string_view content, std::string_view fileName) {
    auto lower = std::string(fileName);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.size() >= 5 && lower.compare(lower.size() - 5, 5, ".json") == 0) {
        return parseJson(content);
    }
    if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".lrc") == 0) {
        return parseLrc(content);
    }
    return parseSrt(content);
}

void normalizeLines(std::vector<LyricLine>& lines) {
    lines.erase(std::remove_if(lines.begin(), lines.end(),
                               [](const LyricLine& l) {
                                   return l.text.empty() || !std::isfinite(l.startTime) ||
                                          std::all_of(l.text.begin(), l.text.end(), [](unsigned char c) { return std::isspace(c) != 0; });
                               }),
                lines.end());
    std::sort(lines.begin(), lines.end(), [](const LyricLine& a, const LyricLine& b) { return a.startTime < b.startTime; });

    for (size_t i = 0; i < lines.size(); ++i) {
        LyricLine& line = lines[i];
        if (line.startTime < 0.0f) line.startTime = 0.0f;
        if (!std::isfinite(line.endTime)) line.endTime = 0.0f;
        float nextStart = (i + 1 < lines.size()) ? lines[i + 1].startTime : -1.0f;
        if (!(line.endTime > line.startTime)) {
            // No usable end time: hold the line until the next one, or for a while at the end.
            line.endTime = (nextStart > 0.0f) ? nextStart : line.startTime + 10.0f;
        }
    }
}

int findActiveLine(const std::vector<LyricLine>& lines, float songTime) {
    int active = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (songTime < lines[i].startTime) break;
        if (songTime < lines[i].endTime) active = static_cast<int>(i);
    }
    return active;
}

int findNextLine(const std::vector<LyricLine>& lines, float songTime) {
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].startTime > songTime) return static_cast<int>(i);
    }
    return -1;
}

std::string formatTime(float seconds) {
    if (seconds < 0.0f) seconds = 0.0f;
    int total = static_cast<int>(seconds);
    int minutes = total / 60;
    int secs = total % 60;
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d", minutes, secs);
    return std::string(buffer);
}

std::string buildLrclibSearchUrl(const std::string& trackName, const std::string& artistName) {
    auto encode = [](const std::string& in) {
        static const char* hex = "0123456789ABCDEF";
        std::string out;
        out.reserve(in.size() * 3);
        for (unsigned char c : in) {
            if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                out.push_back(static_cast<char>(c));
            } else {
                out.push_back('%');
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 0x0F]);
            }
        }
        return out;
    };
    std::string url = "https://lrclib.net/api/search?track_name=" + encode(trackName);
    if (!trim(artistName).empty()) url += "&artist_name=" + encode(artistName);
    return url;
}

OnlineLyrics parseLrclibResponse(std::string_view json) {
    OnlineLyrics result;

    // Returns the index of the first character of a string value after "key": ,
    // starting the search at `from`. Returns npos when the value is null or
    // not a string.
    auto findStringValue = [&](size_t from, std::string_view key, size_t& outStart) -> size_t {
        std::string pattern = "\"";
        pattern += std::string(key);
        pattern += "\"";
        size_t at = json.find(pattern, from);
        if (at == std::string_view::npos) return std::string_view::npos;
        size_t p = at + pattern.size();
        skipJsonWhitespace(json, p);
        if (p >= json.size() || json[p] != ':') return p; // caller moves on
        ++p;
        skipJsonWhitespace(json, p);
        if (p >= json.size() || json[p] != '"') return p; // null or other value
        outStart = p;
        return at;
    };

    // First choice: the first non-empty syncedLyrics.
    {
        size_t searchFrom = 0;
        size_t valueStart = 0;
        while (true) {
            size_t keyAt = findStringValue(searchFrom, "syncedLyrics", valueStart);
            if (keyAt == std::string_view::npos) break;
            if (valueStart != std::string_view::npos && valueStart > keyAt) {
                std::string value;
                size_t p = valueStart;
                if (readJsonString(json, p, value) && !trim(value).empty()) {
                    result = OnlineLyrics{};
                    result.found = true;
                    result.synced = true;
                    result.lrcText = value;
                    result.lines = parseLrc(result.lrcText);
                    if (!result.lines.empty()) return result;
                    result = OnlineLyrics{};
                }
                searchFrom = p;
            } else {
                searchFrom = keyAt + 14; // length of the key text, past it
            }
            valueStart = std::string_view::npos;
        }
    }

    // Second choice: the first non-empty plainLyrics.
    {
        size_t searchFrom = 0;
        size_t valueStart = 0;
        while (true) {
            size_t keyAt = findStringValue(searchFrom, "plainLyrics", valueStart);
            if (keyAt == std::string_view::npos) break;
            if (valueStart != std::string_view::npos && valueStart > keyAt) {
                std::string value;
                size_t p = valueStart;
                if (readJsonString(json, p, value) && !trim(value).empty()) {
                    // Plain lyrics have no timings: split into untimed lines.
                    size_t pos = 0;
                    while (pos < value.size()) {
                        size_t nl = value.find('\n', pos);
                        std::string_view raw = (nl == std::string::npos) ? std::string_view(value).substr(pos)
                                                                          : std::string_view(value).substr(pos, nl - pos);
                        std::string_view clean = trim(raw);
                        if (!clean.empty()) {
                            LyricLine line;
                            line.startTime = -1.0f;
                            line.endTime = -1.0f;
                            line.text = std::string(clean);
                            result.lines.push_back(line);
                        }
                        if (nl == std::string::npos) break;
                        pos = nl + 1;
                    }
                    if (!result.lines.empty()) {
                        result.found = true;
                        result.synced = false;
                        return result;
                    }
                }
                searchFrom = p;
            } else {
                searchFrom = keyAt + 13; // length of the key text, past it
            }
            valueStart = std::string_view::npos;
        }
    }

    return result;
}

} // namespace lyricpractice
