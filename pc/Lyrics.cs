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
            @"(\d+):(\d+):(\d+)[,.]([0-9]+)\s*-->\s*(\d+):(\d+):(\d+)[,.]([0-9]+)", RegexOptions.Compiled);

        public static string FormatTime(float seconds)
        {
            if (float.IsNaN(seconds) || seconds < 0f) seconds = 0f;
            if (seconds > 360000f) seconds = 360000f;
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

        static int SafeInt(string s, int max)
        {
            int v;
            if (!int.TryParse(s, NumberStyles.Integer, CultureInfo.InvariantCulture, out v) || v < 0) return 0;
            if (v > max) v = max;
            return v;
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
                if (!(char.IsDigit(c) || c == ':' || c == '.' || c == ',')) return false;
            }
            int colon = tag.IndexOf(':');
            if (colon <= 0 || colon >= tag.Length - 1) return false;
            int minutes;
            if (!int.TryParse(tag.Substring(0, colon), NumberStyles.Integer, CultureInfo.InvariantCulture, out minutes)) return false;
            if (minutes < 0) return false;
            if (minutes > 9999) minutes = 9999;
            string rest = tag.Substring(colon + 1);
            // Seconds part, with an optional fraction after '.' or a second ':'.
            int sep = rest.IndexOfAny(new[] { '.', ':', ',' });
            string secPart = sep >= 0 ? rest.Substring(0, sep) : rest;
            string fracPart = sep >= 0 ? rest.Substring(sep + 1) : "";
            int secs;
            if (!int.TryParse(secPart, NumberStyles.Integer, CultureInfo.InvariantCulture, out secs)) return false;
            if (secs < 0) return false;
            if (secs > 9999) secs = 9999;
            if (fracPart.Length > 6) fracPart = fracPart.Substring(0, 6);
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

        // Removes inline word tags like <00:12.00> but keeps ordinary '<' text (for
        // example "I <3 this song").
        static string StripWordTags(string s, int start)
        {
            var sb = new StringBuilder();
            for (int i = start; i < s.Length; i++)
            {
                char c = s[i];
                if (c == '<')
                {
                    int close = s.IndexOf('>', i + 1);
                    if (close > i + 1)
                    {
                        bool isTag = true;
                        for (int j = i + 1; j < close; j++)
                        {
                            char t = s[j];
                            if (!(char.IsDigit(t) || t == ':' || t == '.' || t == ',')) { isTag = false; break; }
                        }
                        bool hasDigit = false;
                        for (int j = i + 1; j < close; j++)
                        {
                            if (char.IsDigit(s[j])) { hasDigit = true; break; }
                        }
                        if (isTag && hasDigit)
                        {
                            i = close;
                            continue;
                        }
                    }
                }
                sb.Append(c);
            }
            return sb.ToString();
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

                string cleaned = StripWordTags(line, p).Trim();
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
            int h = SafeInt(m.Groups[firstGroup].Value, 99);
            int min = SafeInt(m.Groups[firstGroup + 1].Value, 59);
            int s = SafeInt(m.Groups[firstGroup + 2].Value, 59);
            string fracStr = m.Groups[firstGroup + 3].Value;
            if (fracStr.Length > 6) fracStr = fracStr.Substring(0, 6);
            int fracInt = fracStr.Length > 0 ? SafeInt(fracStr, 999999) : 0;
            float frac = fracStr.Length > 0 ? fracInt / (float)Math.Pow(10, fracStr.Length) : 0f;
            return h * 3600f + min * 60f + s + frac;
        }

        static bool IsDigitsOnly(string s)
        {
            if (string.IsNullOrEmpty(s)) return false;
            foreach (char c in s)
            {
                if (!char.IsDigit(c)) return false;
            }
            return true;
        }

        public static List<LyricLine> ParseSrt(string content)
        {
            var lines = new List<LyricLine>();
            if (content == null) return lines;
            if (content.Length > 0 && content[0] == '\uFEFF') content = content.Substring(1);

            string[] rawLines = content.Replace("\r", "").Split('\n');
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

            for (int i = 0; i < rawLines.Length; i++)
            {
                string line = rawLines[i].Trim();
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
                // A cue number without a blank line before the next timestamp: do not
                // add it to the lyric text.
                if (IsDigitsOnly(line) && i + 1 < rawLines.Length && SrtTime.IsMatch(rawLines[i + 1].Trim()))
                {
                    flush();
                    continue;
                }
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
                try { value = (float)tok; } catch { return false; }
            }
            else if (tok.Type == JTokenType.String)
            {
                if (!float.TryParse((string)tok, NumberStyles.Float, CultureInfo.InvariantCulture, out value)) return false;
            }
            else
            {
                return false;
            }
            return !float.IsNaN(value) && !float.IsInfinity(value);
        }

        // Sorts by start time, drops empty lines, fills in missing end times. Untimed plain
        // lyric lines keep their negative start time so the panel shows them without a time.
        public static void NormalizeLines(List<LyricLine> lines)
        {
            lines.RemoveAll(l => l == null || string.IsNullOrWhiteSpace(l.text) ||
                                 float.IsNaN(l.startTime) || float.IsInfinity(l.startTime));
            lines.Sort((a, b) => a.startTime.CompareTo(b.startTime));
            for (int i = 0; i < lines.Count; i++)
            {
                var line = lines[i];
                if (line.startTime < 0f) continue;
                float nextStart = (i + 1 < lines.Count && lines[i + 1].startTime > 0f) ? lines[i + 1].startTime : -1f;
                if (!(line.endTime > line.startTime))
                {
                    line.endTime = nextStart > 0f ? nextStart : line.startTime + 10f;
                }
            }
        }

        // ---- Online lyrics (lrclib.net) ----

        public static string BuildLrclibSearchUrl(string trackName, string artistName)
        {
            string url = "https://lrclib.net/api/search?track_name=" + Uri.EscapeDataString(trackName ?? "");
            if (!string.IsNullOrWhiteSpace(artistName))
            {
                url += "&artist_name=" + Uri.EscapeDataString(artistName);
            }
            return url;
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

        class LevelEntry
        {
            public string folder;
            public string folderName;
            public string songName;
            public bool hasLyrics;
        }

        static List<LevelEntry> levelIndex;
        static readonly Dictionary<string, string> levelFolderCache = new Dictionary<string, string>(StringComparer.Ordinal);

        static string NormalizeSongKey(string s)
        {
            return (s ?? "").Trim().ToLowerInvariant();
        }

        static string JsonString(JObject obj, string key)
        {
            if (obj == null) return null;
            var tok = obj[key];
            return tok != null && tok.Type == JTokenType.String ? (string)tok : null;
        }

        // Reads the song name and audio file names from Info.dat (v2/v3 keys and v4
        // nested keys).
        static void ReadLevelInfo(string dir, out string songName, out string audioName, out string previewName)
        {
            songName = null;
            audioName = null;
            previewName = null;
            string info = ReadTextFile(Path.Combine(dir, "Info.dat")) ?? ReadTextFile(Path.Combine(dir, "info.dat"));
            if (string.IsNullOrEmpty(info)) return;
            try
            {
                var obj = JObject.Parse(info);
                songName = JsonString(obj, "_songName");
                audioName = JsonString(obj, "_songFilename");
                var songObj = obj["song"] as JObject;
                if (songObj != null && string.IsNullOrEmpty(songName)) songName = JsonString(songObj, "title");
                var audioObj = obj["audio"] as JObject;
                if (audioObj != null)
                {
                    string main = JsonString(audioObj, "songFilename");
                    if (!string.IsNullOrEmpty(main)) audioName = main;
                    previewName = JsonString(audioObj, "songPreviewFilename");
                }
                if (string.IsNullOrEmpty(audioName)) audioName = JsonString(obj, "songFilename");
            }
            catch { }
        }

        static List<LevelEntry> BuildLevelIndex()
        {
            var list = new List<LevelEntry>();
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string root in ModPaths.LevelRoots())
            {
                string[] dirs;
                try
                {
                    if (!Directory.Exists(root)) continue;
                    dirs = Directory.GetDirectories(root);
                }
                catch { continue; }
                foreach (string dir in dirs)
                {
                    string full;
                    try { full = Path.GetFullPath(dir); } catch { full = dir; }
                    if (!seen.Add(full)) continue;
                    string songName, audioName, previewName;
                    ReadLevelInfo(dir, out songName, out audioName, out previewName);
                    bool hasLyrics = false;
                    foreach (string name in LyricsFileNames)
                    {
                        if (FileExists(Path.Combine(dir, name))) { hasLyrics = true; break; }
                    }
                    string folderName = "";
                    try { folderName = Path.GetFileName(dir.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)); }
                    catch { }
                    list.Add(new LevelEntry { folder = dir, folderName = folderName, songName = songName, hasLyrics = hasLyrics });
                }
            }
            return list;
        }

        static List<LevelEntry> GetLevelIndex()
        {
            if (levelIndex == null) levelIndex = BuildLevelIndex();
            return levelIndex;
        }

        // Finds the custom level folder for a song. Matches the song name from Info.dat
        // exactly (ignoring case and outer spaces). A folder name match is the fallback
        // when Info.dat has no readable song name. There is no random fallback folder.
        public static string FindLevelFolder(string songName)
        {
            string key = NormalizeSongKey(songName);
            if (key.Length == 0) return null;
            string cached;
            if (levelFolderCache.TryGetValue(key, out cached)) return cached;

            var index = GetLevelIndex();
            LevelEntry best = null;
            foreach (var e in index)
            {
                if (NormalizeSongKey(e.songName) != key) continue;
                if (best == null || (e.hasLyrics && !best.hasLyrics)) best = e;
                if (best.hasLyrics) break;
            }
            if (best == null)
            {
                foreach (var e in index)
                {
                    if (NormalizeSongKey(e.folderName) != key) continue;
                    if (best == null || (e.hasLyrics && !best.hasLyrics)) best = e;
                    if (best.hasLyrics) break;
                }
            }
            string folder = best != null ? best.folder : null;
            levelFolderCache[key] = folder;
            return folder;
        }

        // Finds the level folder and loads its lyrics file when there is one. If the
        // first lyrics file is empty or cannot be parsed, the next file is tried.
        public static List<LyricLine> LoadLyricsForSong(string songName, out string folder)
        {
            folder = FindLevelFolder(songName);
            if (string.IsNullOrEmpty(folder)) return new List<LyricLine>();
            foreach (string name in LyricsFileNames)
            {
                string candidate = Path.Combine(folder, name);
                if (!FileExists(candidate)) continue;
                string content = ReadTextFile(candidate);
                if (content == null) continue;
                try
                {
                    var lines = ParseLyrics(content, Path.GetExtension(candidate));
                    if (lines != null && lines.Count > 0) return lines;
                }
                catch (Exception e)
                {
                    Plugin.Log?.Warn("Could not parse " + candidate + ": " + e.Message);
                }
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
                string songName, audioName, previewName;
                ReadLevelInfo(folder, out songName, out audioName, out previewName);
                if (!string.IsNullOrEmpty(audioName) && isOgg(audioName))
                {
                    string candidate = Path.Combine(folder, audioName);
                    if (FileExists(candidate)) return candidate;
                }
                if (!string.IsNullOrEmpty(previewName) && isOgg(previewName))
                {
                    string candidate = Path.Combine(folder, previewName);
                    if (FileExists(candidate)) return candidate;
                }
                string[] files = Directory.GetFiles(folder);
                Array.Sort(files, StringComparer.OrdinalIgnoreCase);
                foreach (string file in files)
                {
                    if (isOgg(Path.GetFileName(file))) return file;
                }
            }
            catch { }
            return null;
        }
    }
}
