using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using Newtonsoft.Json.Linq;

namespace LyricPractice
{
    public class LyricLine
    {
        public float startTime = 0f;
        public float endTime = 0f;
        public string text = "";
    }

    public class OnlineLyrics
    {
        public bool found = false;
        public bool synced = false;
        public string lrcText = "";
        public List<LyricLine> lines = new List<LyricLine>();
    }

    public static class LyricsUtil
    {
        static readonly string[] LyricsFileNames = { "lyrics.lrc", "lyrics.srt", "lyrics.json" };
        static readonly Regex SrtTime = new Regex(
            @"(\d+):(\d+):(\d+)[,.](\d+)\s*-->\s*(\d+):(\d+):(\d+)[,.](\d+)", RegexOptions.Compiled);

        public static string FormatTime(float seconds)
        {
            if (seconds < 0f) seconds = 0f;
            int total = (int)seconds;
            return (total / 60) + ":" + (total % 60).ToString("00");
        }

        // ---- Local lyric files ----

        public static List<LyricLine> ParseLyrics(string content, string fileName)
        {
            if (content == null) return new List<LyricLine>();
            if (content.Length > 0 && content[0] == '\uFEFF') content = content.Substring(1);
            string lower = (fileName ?? "").ToLowerInvariant();
            if (lower.EndsWith(".json")) return ParseJsonLyrics(content);
            if (lower.EndsWith(".lrc")) return ParseLrc(content);
            return ParseSrt(content);
        }

        static float ParseDecimal(string s)
        {
            float f;
            float.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out f);
            return f;
        }

        static bool ParseLrcTag(string line, ref int pos, out float seconds)
        {
            seconds = 0f;
            if (pos >= line.Length || line[pos] != '[') return false;
            int close = line.IndexOf(']', pos + 1);
            if (close < 0) return false;
            string tag = line.Substring(pos + 1, close - pos - 1);
            if (tag.Length == 0) return false;
            foreach (char c in tag)
            {
                if (!(char.IsDigit(c) || c == ':' || c == '.')) return false;
            }
            int colon = tag.IndexOf(':');
            if (colon <= 0 || colon >= tag.Length - 1) return false;
            int minutes;
            if (!int.TryParse(tag.Substring(0, colon), NumberStyles.Integer, CultureInfo.InvariantCulture, out minutes)) return false;
            string rest = tag.Substring(colon + 1);
            // Seconds part, with an optional fraction after '.' or a second ':'.
            int sep = rest.IndexOfAny(new[] { '.', ':' });
            string secPart = sep >= 0 ? rest.Substring(0, sep) : rest;
            string fracPart = sep >= 0 ? rest.Substring(sep + 1) : "";
            int secs;
            if (!int.TryParse(secPart, NumberStyles.Integer, CultureInfo.InvariantCulture, out secs)) return false;
            float frac = 0f;
            if (fracPart.Length > 0)
            {
                int fracInt;
                if (!int.TryParse(fracPart, NumberStyles.Integer, CultureInfo.InvariantCulture, out fracInt)) return false;
                frac = fracInt / (float)Math.Pow(10, fracPart.Length);
            }
            seconds = minutes * 60f + secs + frac;
            pos = close + 1;
            return true;
        }

        public static List<LyricLine> ParseLrc(string content)
        {
            var lines = new List<LyricLine>();
            if (content == null) return lines;
            if (content.Length > 0 && content[0] == '\uFEFF') content = content.Substring(1);
            foreach (string rawLine in content.Split('\n'))
            {
                string line = rawLine.Trim();
                if (line.Length == 0) continue;
                var times = new List<float>();
                int p = 0;
                float t;
                while (ParseLrcTag(line, ref p, out t)) times.Add(t);
                if (times.Count == 0) continue; // metadata like [ar:...] or [ti:...]

                // Remove inline word tags like <00:12.00> from the text.
                var sb = new StringBuilder();
                bool inTag = false;
                for (int i = p; i < line.Length; i++)
                {
                    char c = line[i];
                    if (c == '<') { inTag = true; continue; }
                    if (c == '>') { inTag = false; continue; }
                    if (!inTag) sb.Append(c);
                }
                string cleaned = sb.ToString().Trim();
                if (cleaned.Length == 0) continue;
                foreach (float start in times)
                {
                    lines.Add(new LyricLine { startTime = start, endTime = 0f, text = cleaned });
                }
            }
            NormalizeLines(lines);
            return lines;
        }

        static float HmsToSeconds(Match m, int firstGroup)
        {
            int h = int.Parse(m.Groups[firstGroup].Value, CultureInfo.InvariantCulture);
            int min = int.Parse(m.Groups[firstGroup + 1].Value, CultureInfo.InvariantCulture);
            int s = int.Parse(m.Groups[firstGroup + 2].Value, CultureInfo.InvariantCulture);
            string fracStr = m.Groups[firstGroup + 3].Value;
            int fracInt = fracStr.Length > 0 ? int.Parse(fracStr, CultureInfo.InvariantCulture) : 0;
            float frac = fracInt / (float)Math.Pow(10, fracStr.Length);
            return h * 3600f + min * 60f + s + frac;
        }

        public static List<LyricLine> ParseSrt(string content)
        {
            var lines = new List<LyricLine>();
            if (content == null) return lines;
            if (content.Length > 0 && content[0] == '\uFEFF') content = content.Substring(1);

            float start = -1f, end = 0f;
            var text = new StringBuilder();
            Action flush = () =>
            {
                if (start >= 0f && text.Length > 0)
                {
                    lines.Add(new LyricLine { startTime = start, endTime = end, text = text.ToString() });
                }
                start = -1f;
                end = 0f;
                text.Length = 0;
            };

            foreach (string rawLine in content.Replace("\r", "").Split('\n'))
            {
                string line = rawLine.Trim();
                if (line.Length == 0)
                {
                    flush();
                    continue;
                }
                Match m = SrtTime.Match(line);
                if (m.Success)
                {
                    flush();
                    start = HmsToSeconds(m, 1);
                    end = HmsToSeconds(m, 5);
                    continue;
                }
                if (start < 0f) continue; // cue number or stray line
                if (text.Length > 0) text.Append('\n');
                text.Append(line);
            }
            flush();
            NormalizeLines(lines);
            return lines;
        }

        public static List<LyricLine> ParseJsonLyrics(string content)
        {
            var lines = new List<LyricLine>();
            if (content == null) return lines;
            JArray arr;
            try { arr = JArray.Parse(content); } catch { return lines; }
            foreach (var tok in arr)
            {
                var obj = tok as JObject;
                if (obj == null) continue;
                var textTok = obj["text"];
                if (textTok == null || textTok.Type != JTokenType.String) continue;
                string text = (string)textTok;
                if (string.IsNullOrWhiteSpace(text)) continue;
                var timeTok = obj["time"];
                if (timeTok == null) continue;
                float time;
                if (!TryFloat(timeTok, out time)) continue;
                float end = 0f;
                TryFloat(obj["end"], out end);
                lines.Add(new LyricLine { startTime = time, endTime = end, text = text });
            }
            NormalizeLines(lines);
            return lines;
        }

        static bool TryFloat(JToken tok, out float value)
        {
            value = 0f;
            if (tok == null) return false;
            if (tok.Type == JTokenType.Float || tok.Type == JTokenType.Integer)
            {
                value = (float)tok;
                return true;
            }
            if (tok.Type == JTokenType.String)
            {
                return float.TryParse((string)tok, NumberStyles.Float, CultureInfo.InvariantCulture, out value);
            }
            return false;
        }

        // Sorts by start time, drops empty lines, fills in missing end times. Untimed plain
        // lyric lines keep their negative start time so the panel shows them without a time.
        public static void NormalizeLines(List<LyricLine> lines)
        {
            lines.RemoveAll(l => l == null || string.IsNullOrWhiteSpace(l.text));
            lines.Sort((a, b) => a.startTime.CompareTo(b.startTime));
            for (int i = 0; i < lines.Count; i++)
            {
                var line = lines[i];
                if (line.startTime < 0f) continue;
                float nextStart = (i + 1 < lines.Count && lines[i + 1].startTime > 0f) ? lines[i + 1].startTime : -1f;
                if (line.endTime <= line.startTime)
                {
                    line.endTime = nextStart > 0f ? nextStart : line.startTime + 10f;
                }
            }
        }

        // ---- Online lyrics (lrclib.net) ----

        public static string BuildLrclibSearchUrl(string trackName, string artistName)
        {
            return "https://lrclib.net/api/search?track_name=" + Uri.EscapeDataString(trackName ?? "") +
                   "&artist_name=" + Uri.EscapeDataString(artistName ?? "");
        }

        public static OnlineLyrics ParseLrclibResponse(string json)
        {
            var result = new OnlineLyrics();
            JArray arr;
            try { arr = JArray.Parse(json); } catch { return result; }

            // First choice: the first record with usable syncedLyrics.
            foreach (var tok in arr)
            {
                var obj = tok as JObject;
                if (obj == null) continue;
                var syncedTok = obj["syncedLyrics"];
                if (syncedTok == null || syncedTok.Type != JTokenType.String) continue;
                string synced = (string)syncedTok;
                if (string.IsNullOrWhiteSpace(synced)) continue;
                var lines = ParseLrc(synced);
                if (lines.Count == 0) continue;
                result.found = true;
                result.synced = true;
                result.lrcText = synced;
                result.lines = lines;
                return result;
            }

            // Second choice: the first record with plainLyrics.
            foreach (var tok in arr)
            {
                var obj = tok as JObject;
                if (obj == null) continue;
                var plainTok = obj["plainLyrics"];
                if (plainTok == null || plainTok.Type != JTokenType.String) continue;
                string plain = (string)plainTok;
                if (string.IsNullOrWhiteSpace(plain)) continue;
                var lines = new List<LyricLine>();
                foreach (string raw in plain.Replace("\r", "").Split('\n'))
                {
                    string clean = raw.Trim();
                    if (clean.Length == 0) continue;
                    lines.Add(new LyricLine { startTime = -1f, endTime = -1f, text = clean });
                }
                if (lines.Count > 0)
                {
                    result.found = true;
                    result.synced = false;
                    result.lines = lines;
                    return result;
                }
            }
            return result;
        }

        // ---- Custom level folder lookup ----

        static string ReadTextFile(string path)
        {
            try { return File.Exists(path) ? File.ReadAllText(path) : null; } catch { return null; }
        }

        static bool FileExists(string path)
        {
            try { return File.Exists(path); } catch { return false; }
        }

        // Finds the custom level folder for a song. A folder whose Info.dat contains the
        // song name wins, even when it has no lyrics file yet. Without a name match, a
        // folder that only has a lyrics file is used as a fallback.
        public static string FindLevelFolder(string songName)
        {
            string best = null;
            int bestScore = 0;
            foreach (string root in ModPaths.LevelRoots())
            {
                if (!Directory.Exists(root)) continue;
                string[] dirs;
                try { dirs = Directory.GetDirectories(root); } catch { continue; }
                foreach (string dir in dirs)
                {
                    bool hasLyrics = false;
                    foreach (string name in LyricsFileNames)
                    {
                        if (FileExists(Path.Combine(dir, name))) { hasLyrics = true; break; }
                    }
                    bool nameMatch = false;
                    if (!string.IsNullOrEmpty(songName))
                    {
                        string info = ReadTextFile(Path.Combine(dir, "Info.dat")) ?? ReadTextFile(Path.Combine(dir, "info.dat"));
                        nameMatch = !string.IsNullOrEmpty(info) && info.IndexOf(songName, StringComparison.OrdinalIgnoreCase) >= 0;
                    }
                    int score = 0;
                    if (nameMatch && hasLyrics) score = 4;
                    else if (nameMatch) score = 3;
                    else if (hasLyrics) score = 1;
                    if (score > bestScore)
                    {
                        bestScore = score;
                        best = dir;
                    }
                    if (bestScore == 4) break;
                }
                if (bestScore == 4) break;
            }
            return best;
        }

        // Finds the level folder and loads its lyrics file when there is one.
        public static List<LyricLine> LoadLyricsForSong(string songName, out string folder)
        {
            folder = FindLevelFolder(songName);
            if (string.IsNullOrEmpty(folder)) return new List<LyricLine>();
            foreach (string name in LyricsFileNames)
            {
                string candidate = Path.Combine(folder, name);
                if (!FileExists(candidate)) continue;
                string content = ReadTextFile(candidate);
                if (content != null) return ParseLyrics(content, Path.GetExtension(candidate));
            }
            return new List<LyricLine>();
        }

        // Finds the song audio file (Ogg Vorbis .egg/.ogg) in a custom level folder.
        public static string FindSongAudioFile(string folder)
        {
            if (string.IsNullOrEmpty(folder)) return null;
            Func<string, bool> isOgg = n =>
            {
                n = (n ?? "").ToLowerInvariant();
                return n.EndsWith(".egg") || n.EndsWith(".ogg");
            };
            try
            {
                string info = ReadTextFile(Path.Combine(folder, "Info.dat")) ?? ReadTextFile(Path.Combine(folder, "info.dat"));
                if (!string.IsNullOrEmpty(info))
                {
                    try
                    {
                        var obj = JObject.Parse(info);
                        string name = (string)obj["_songFilename"] ?? (string)obj["songFilename"];
                        if (!string.IsNullOrEmpty(name) && isOgg(name))
                        {
                            string candidate = Path.Combine(folder, name);
                            if (File.Exists(candidate)) return candidate;
                        }
                    }
                    catch { }
                }
                foreach (string file in Directory.GetFiles(folder))
                {
                    if (isOgg(Path.GetFileName(file))) return file;
                }
            }
            catch { }
            return null;
        }
    }
}
