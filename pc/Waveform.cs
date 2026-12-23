using System;
using System.Text;
using System.Threading.Tasks;
using NVorbis;
using UnityEngine;

namespace LyricPractice
{
    // Textures and drawing for the panel look (neon frame, gradient background, glow lines)
    // and the animated waveform preview bar.
    public static class WaveTex
    {
        public const int WaveW = 512;
        public const int WaveH = 80;
        public const float BucketsPerSec = 30f;
        public const float PreviewBandSeconds = 10f;

        // cyan -> violet -> pink across 0..1
        public static Color NeonGradient(float f)
        {
            if (f < 0f) f = 0f;
            if (f > 1f) f = 1f;
            if (f < 0.5f)
            {
                float m = f * 2f;
                return new Color(0.25f + 0.40f * m, 0.92f - 0.42f * m, 1f, 1f);
            }
            float m2 = (f - 0.5f) * 2f;
            return new Color(0.65f + 0.35f * m2, 0.50f - 0.32f * m2, 1f, 1f);
        }

        static string ToHex2(int v)
        {
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            return v.ToString("X2");
        }

        public static string GradientText(string text, float brightness = 1f)
        {
            var sb = new StringBuilder();
            int n = text.Length;
            for (int i = 0; i < n; i++)
            {
                float f = n > 1 ? (float)i / (n - 1) : 0f;
                Color c = NeonGradient(f);
                sb.Append("<color=#");
                sb.Append(ToHex2((int)(c.r * brightness * 255f + 0.5f)));
                sb.Append(ToHex2((int)(c.g * brightness * 255f + 0.5f)));
                sb.Append(ToHex2((int)(c.b * brightness * 255f + 0.5f)));
                sb.Append('>');
                sb.Append(text[i]);
                sb.Append("</color>");
            }
            return sb.ToString();
        }

        // Neon frame texture for the whole panel: glowing rounded border, clear center.
        public static Texture2D MakePanelFrameTexture()
        {
            const int W = 200;
            const int H = 160;
            var tex = new Texture2D(W, H, TextureFormat.RGBA32, false);
            tex.wrapMode = TextureWrapMode.Clamp;
            tex.filterMode = FilterMode.Bilinear;
            var colors = new Color[W * H];
            const float r = 17f;
            float cx = (W - 1) * 0.5f;
            float cy = (H - 1) * 0.5f;
            float hx = cx - r;
            float hy = cy - r;
            for (int y = 0; y < H; y++)
            {
                for (int x = 0; x < W; x++)
                {
                    float dx = Mathf.Abs(x - cx) - hx;
                    float dy = Mathf.Abs(y - cy) - hy;
                    float ox = dx > 0f ? dx : 0f;
                    float oy = dy > 0f ? dy : 0f;
                    float q = Mathf.Sqrt(ox * ox + oy * oy) + Mathf.Min(Mathf.Max(dx, dy), 0f) - r;
                    Color c = new Color(0f, 0f, 0f, 0f);
                    if (q < 1.2f)
                    {
                        Color baseC = NeonGradient((float)x / (W - 1));
                        if (q > 0f)
                        {
                            c = new Color(baseC.r, baseC.g, baseC.b, (1.2f - q) / 1.2f * 0.85f);
                        }
                        else
                        {
                            float inside = -q;
                            float border = inside < 2f ? 1f : 0f;
                            if (inside >= 1.4f && inside < 2.2f) border = 1f - (inside - 1.4f) / 0.8f;
                            float glow = Mathf.Exp(-inside * 0.15f) * 0.34f;
                            float a = border * 0.95f;
                            if (glow > a) a = glow;
                            c = new Color(baseC.r, baseC.g, baseC.b, a);
                        }
                    }
                    colors[y * W + x] = c;
                }
            }
            tex.SetPixels(colors);
            tex.Apply(false);
            return tex;
        }

        // Night gradient with rounded corners, used behind the neon frame.
        public static Texture2D MakePanelBackgroundTexture()
        {
            const int W = 200;
            const int H = 160;
            var tex = new Texture2D(W, H, TextureFormat.RGBA32, false);
            tex.wrapMode = TextureWrapMode.Clamp;
            tex.filterMode = FilterMode.Bilinear;
            var colors = new Color[W * H];
            const float r = 17f;
            float cx = (W - 1) * 0.5f;
            float cy = (H - 1) * 0.5f;
            float hx = cx - r;
            float hy = cy - r;
            Color c0 = new Color(0.035f, 0.075f, 0.23f, 1f);
            Color c1 = new Color(0.15f, 0.035f, 0.32f, 1f);
            for (int y = 0; y < H; y++)
            {
                for (int x = 0; x < W; x++)
                {
                    float dx = Mathf.Abs(x - cx) - hx;
                    float dy = Mathf.Abs(y - cy) - hy;
                    float ox = dx > 0f ? dx : 0f;
                    float oy = dy > 0f ? dy : 0f;
                    float q = Mathf.Sqrt(ox * ox + oy * oy) + Mathf.Min(Mathf.Max(dx, dy), 0f) - r;
                    float a = Mathf.Clamp01(1f - q);
                    float t = Mathf.Clamp01((float)x / (W - 1) * 0.35f + (float)y / (H - 1) * 0.65f);
                    Color c = Color.Lerp(c0, c1, t);
                    c.a = 0.97f * a;
                    colors[y * W + x] = c;
                }
            }
            tex.SetPixels(colors);
            tex.Apply(false);
            return tex;
        }

        // Thin glowing line texture (cyan -> violet -> pink, fades at both ends).
        public static Texture2D MakeGlowLineTexture()
        {
            const int W = 128;
            const int H = 8;
            var tex = new Texture2D(W, H, TextureFormat.RGBA32, false);
            tex.wrapMode = TextureWrapMode.Clamp;
            tex.filterMode = FilterMode.Bilinear;
            var colors = new Color[W * H];
            for (int y = 0; y < H; y++)
            {
                float fy = 1f - Mathf.Abs((float)y / (H - 1) - 0.5f) * 2f;
                float core = Mathf.Pow(fy, 6f);
                float glow = Mathf.Pow(fy, 1.6f);
                for (int x = 0; x < W; x++)
                {
                    float fx = (float)x / (W - 1);
                    float e = Mathf.Min(fx, 1f - fx) * 2f;
                    float taper = e * e * (3f - 2f * e);
                    Color baseC = NeonGradient(fx);
                    float a = (core * 0.95f + glow * 0.32f) * taper;
                    colors[y * W + x] = new Color(baseC.r, baseC.g, baseC.b, a);
                }
            }
            tex.SetPixels(colors);
            tex.Apply(false);
            return tex;
        }

        public static Texture2D MakeWaveTexture()
        {
            var tex = new Texture2D(WaveW, WaveH, TextureFormat.RGBA32, false);
            tex.wrapMode = TextureWrapMode.Clamp;
            tex.filterMode = FilterMode.Bilinear;
            return tex;
        }

        // Reused pixel buffer: DrawWave runs many times per second, so it must not
        // allocate a new Color array on every call.
        static readonly Color[] waveColors = new Color[WaveW * WaveH];

        static void BlendWave(int x, int y, Color c, float a)
        {
            if (x < 0 || x >= WaveW || y < 0 || y >= WaveH) return;
            if (a <= 0f) return;
            if (a > 1f) a = 1f;
            int idx = y * WaveW + x;
            Color dst = waveColors[idx];
            dst.r = dst.r * (1f - a) + c.r * a;
            dst.g = dst.g * (1f - a) + c.g * a;
            dst.b = dst.b * (1f - a) + c.b * a;
            dst.a = 1f;
            waveColors[idx] = dst;
        }

        // Neon waveform bar for the whole song: glowing orange/red bars with a warm core,
        // dimmed outside the preview range, soft selection band, glowing cyan playhead
        // with a top marker, and a rounded neon frame. Animated over time.
        public static void DrawWave(Texture2D tex, float[] peaks, float songLen, float cur, float anim, bool playing)
        {
            if (tex == null) return;
            const int W = WaveW;
            const int H = WaveH;
            if (!(songLen > 0.01f)) songLen = 60f;
            float beatPulse = 0.5f + 0.5f * Mathf.Sin(anim * 2.4f);
            float playPulse = 0.5f + 0.5f * Mathf.Sin(anim * (playing ? 9f : 3.2f));
            Color[] colors = waveColors;

            // Background: deep space gradient with a soft center glow.
            for (int y = 0; y < H; y++)
            {
                float fy = (float)y / (H - 1);
                float edge = Mathf.Abs(fy - 0.5f) * 2f;
                float glow = 1f - edge;
                glow *= glow;
                for (int x = 0; x < W; x++)
                {
                    float fx = (float)x / (W - 1);
                    colors[y * W + x] = new Color(0.020f + 0.055f * glow + 0.015f * fx, 0.030f + 0.022f * glow,
                                                  0.095f + 0.105f * glow + 0.085f * (1f - fx), 1f);
                }
            }

            void blend(int x, int y, Color c, float a) => BlendWave(x, y, c, a);

            int mid = H / 2;
            // Playhead position and preview band in texture columns.
            float curT = cur < 0f ? 0f : cur;
            if (curT > songLen) curT = songLen;
            int px = (int)(curT / songLen * (W - 1));
            float bandEnd = curT + PreviewBandSeconds;
            if (bandEnd > songLen) bandEnd = songLen;
            int bx1 = (int)(bandEnd / songLen * (W - 1));
            if (bx1 <= px) bx1 = px + 1;
            if (bx1 > W - 1) bx1 = W - 1;

            // Subtle time grid (one line each 10 seconds).
            for (float gt = 10f; gt < songLen; gt += 10f)
            {
                int gx = (int)(gt / songLen * (W - 1));
                for (int y = 3; y < H - 3; y++) blend(gx, y, new Color(0.45f, 0.75f, 1f, 1f), 0.055f);
            }

            // Waveform bars.
            if (peaks != null && peaks.Length > 0)
            {
                int buckets = peaks.Length;
                int maxHalf = mid - 5;
                for (int x = 0; x < W; x++)
                {
                    float t0 = (float)x / W * songLen;
                    float t1 = (float)(x + 1) / W * songLen;
                    int b0 = (int)(t0 * BucketsPerSec);
                    int b1 = (int)(t1 * BucketsPerSec);
                    if (b1 <= b0) b1 = b0 + 1;
                    if (b0 < 0) b0 = 0;
                    if (b1 > buckets) b1 = buckets;
                    float v = 0f;
                    for (int b = b0; b < b1; b++)
                    {
                        float p = peaks[b];
                        if (p > v) v = p;
                    }
                    if (v <= 0.02f) continue;
                    float shimmer = 0.92f + 0.08f * Mathf.Sin(anim * 3f + x * 0.06f);
                    int half = (int)(Mathf.Pow(v, 0.85f) * maxHalf);
                    if (half < 1) half = 1;
                    // Soft glow around the bar.
                    const int glowExt = 9;
                    for (int dy = -half - glowExt; dy <= half + glowExt; dy++)
                    {
                        int yy = mid + dy;
                        if (yy < 3 || yy >= H - 3) continue;
                        int ad = dy < 0 ? -dy : dy;
                        if (ad > half)
                        {
                            float g = 1f - (float)(ad - half) / (glowExt + 1);
                            blend(x, yy, new Color(0.78f, 0.18f, 0.32f, 1f), 0.26f * g * g * (0.35f + 0.65f * v));
                            continue;
                        }
                        float k = 1f - (float)ad / (half + 1);
                        Color c;
                        if (k > 0.5f)
                        {
                            float m = (k - 0.5f) * 2f;
                            c = new Color(0.90f, 0.46f + 0.30f * m, 0.16f + 0.16f * m, 1f);
                        }
                        else
                        {
                            float m = k * 2f;
                            c = new Color(0.70f + 0.20f * m, 0.10f + 0.28f * m, 0.34f - 0.18f * m, 1f);
                        }
                        float bright = shimmer * (0.94f + 0.06f * beatPulse);
                        c.r = Mathf.Min(1f, c.r * bright);
                        c.g = Mathf.Min(1f, c.g * bright);
                        c.b = Mathf.Min(1f, c.b * bright);
                        blend(x, yy, c, ad == half ? 0.60f : 0.96f);
                    }
                }
            }

            // Dim the part outside the preview range so the band pops.
            for (int x = 0; x < W; x++)
            {
                if (x >= px && x <= bx1) continue;
                for (int y = 3; y < H - 3; y++)
                {
                    int idx = y * W + x;
                    Color c = colors[idx];
                    c.r = c.r * 0.50f + 0.012f;
                    c.g = c.g * 0.50f + 0.014f;
                    c.b = c.b * 0.58f + 0.035f;
                    colors[idx] = c;
                }
            }

            // Selection band.
            int bandW = bx1 - px > 0 ? bx1 - px : 1;
            for (int x = px; x <= bx1 && x < W; x++)
            {
                float u = (float)(x - px) / bandW;
                float taper = 1f - u;
                for (int y = 3; y < H - 3; y++)
                {
                    float fy = (float)y / (H - 1);
                    float vfade = 1f - Mathf.Abs(fy - 0.5f) * 2f;
                    float a = 0.08f + 0.11f * taper + 0.06f * vfade;
                    blend(x, y, new Color(0.55f, 0.90f, 1f, 1f), a);
                }
                float edgeA = 0.45f + 0.35f * taper;
                blend(x, 3, new Color(0.55f, 0.95f, 1f, 1f), edgeA);
                blend(x, 4, new Color(0.55f, 0.95f, 1f, 1f), edgeA * 0.4f);
                blend(x, H - 4, new Color(0.55f, 0.95f, 1f, 1f), edgeA);
                blend(x, H - 5, new Color(0.55f, 0.95f, 1f, 1f), edgeA * 0.4f);
            }

            // Playhead glow line.
            for (int y = 3; y < H - 3; y++)
            {
                for (int dx = -6; dx <= 6; dx++)
                {
                    float g = 1f - Mathf.Abs(dx) / 7f;
                    blend(px + dx, y, new Color(0.16f, 0.60f, 0.84f, 1f), 0.36f * g * g * (0.65f + 0.35f * playPulse));
                }
                blend(px - 1, y, new Color(0.24f, 0.62f, 0.82f, 1f), 0.60f);
                blend(px, y, new Color(0.42f, 0.76f, 0.92f, 1f), 1f);
                blend(px + 1, y, new Color(0.24f, 0.62f, 0.82f, 1f), 0.60f);
            }

            // Top marker: bright triangle pointing down at the playhead.
            const int markH = 10;
            for (int my = 0; my < markH; my++)
            {
                int halfW = (markH - my) / 2 + 1;
                for (int dx = -halfW; dx <= halfW; dx++)
                {
                    bool core = Mathf.Abs(dx) <= 1;
                    blend(px + dx, 4 + my, new Color(core ? 0.46f : 0.24f, core ? 0.76f : 0.55f, 0.92f, 1f), core ? 1f : 0.85f);
                }
            }

            // Rounded corners + neon frame.
            const float rad = 9f;
            float fcx = (W - 1) * 0.5f;
            float fcy = (H - 1) * 0.5f;
            float fhx = fcx - rad;
            float fhy = fcy - rad;
            for (int y = 0; y < H; y++)
            {
                for (int x = 0; x < W; x++)
                {
                    float dx = Mathf.Abs(x - fcx) - fhx;
                    float dy = Mathf.Abs(y - fcy) - fhy;
                    float ox = dx > 0f ? dx : 0f;
                    float oy = dy > 0f ? dy : 0f;
                    float q = Mathf.Sqrt(ox * ox + oy * oy) + Mathf.Min(Mathf.Max(dx, dy), 0f) - rad;
                    int idx = y * W + x;
                    Color c = colors[idx];
                    if (q >= 1f)
                    {
                        c.a = 0f;
                        colors[idx] = c;
                        continue;
                    }
                    if (q > 0f)
                    {
                        c.a = 1f - q;
                        colors[idx] = c;
                        continue;
                    }
                    float inside = -q;
                    if (inside < 2.4f)
                    {
                        Color baseC = NeonGradient((float)x / (W - 1));
                        float border = 1f;
                        if (inside >= 1.5f && inside < 2.4f) border = 1f - (inside - 1.5f) / 0.9f;
                        float glow = Mathf.Exp(-inside * 0.30f) * (0.20f + 0.10f * beatPulse);
                        float a = border * 0.95f;
                        if (glow > a) a = glow;
                        c.r = c.r * (1f - a) + baseC.r * a;
                        c.g = c.g * (1f - a) + baseC.g * a;
                        c.b = c.b * (1f - a) + baseC.b * a;
                    }
                    c.a = 1f;
                    colors[idx] = c;
                }
            }
            tex.SetPixels(colors);
            tex.Apply(false);
        }
    }

    // Decodes the song's Ogg Vorbis audio (song.egg / .ogg) on a worker thread and turns
    // it into 30 peaks per second for the waveform bar.
    public class WaveDecoder
    {
        public float[] Peaks;
        public float Duration;
        public bool Ready;
        public bool Failed;
        public bool Active;

        volatile int _progress;
        Task _task;
        volatile int _generation;

        public int Progress => _progress;

        public void Reset()
        {
            _generation++;
            Peaks = null;
            Duration = 0f;
            Ready = false;
            Failed = false;
            Active = false;
            _progress = 0;
            _task = null;
        }

        public void Begin(string audioPath)
        {
            Reset();
            if (string.IsNullOrEmpty(audioPath))
            {
                Failed = true;
                return;
            }
            int gen = _generation;
            Active = true;
            _task = Task.Run(() =>
            {
                try
                {
                    float[] peaks;
                    float duration;
                    Decode(audioPath, gen, out peaks, out duration);
                    if (gen != _generation) return;
                    Peaks = peaks;
                    Duration = duration;
                    _progress = 100;
                }
                catch (Exception e)
                {
                    if (gen != _generation) return;
                    Plugin.Log?.Warn("Preview waveform decode failed: " + e.Message);
                    Failed = true;
                    Peaks = null;
                }
            });
        }

        // Call every frame on the main thread. Moves a finished decode into Ready/Failed.
        public void Poll()
        {
            if (!Active) return;
            var task = _task;
            if (task == null || !task.IsCompleted) return;
            // Wait(0) makes sure the worker writes are visible here before we read them.
            try { task.Wait(0); } catch { }
            Active = false;
            if (!Failed && Peaks != null && Peaks.Length > 0)
            {
                Ready = true;
                Plugin.Log?.Info("Preview waveform ready: buckets=" + Peaks.Length + " duration=" +
                                 Duration.ToString("0.00") + "s");
            }
            else
            {
                Failed = true;
            }
        }

        void Decode(string path, int gen, out float[] peaksOut, out float duration)
        {
            using (var reader = new VorbisReader(path))
            {
                int channels = reader.Channels;
                if (channels < 1) channels = 1;
                int rate = reader.SampleRate;
                if (rate < 1) throw new Exception("bad sample rate");

                double totalSeconds = 0.0;
                try { totalSeconds = reader.TotalTime.TotalSeconds; } catch { }
                long totalSamples = 0;
                try { totalSamples = reader.TotalSamples; } catch { }

                int capacity = 256;
                if (totalSeconds > 0.1 && totalSeconds < 7200.0)
                {
                    capacity = Math.Max(64, (int)Math.Ceiling(totalSeconds * WaveTex.BucketsPerSec) + 4);
                }
                var peaks = new float[capacity];
                int usedBuckets = 0;
                float maxPeak = 0f;
                long frame = 0;
                float[] buffer = new float[channels * 4096];

                while (true)
                {
                    // Stop early when a newer decode (or Reset) replaced this one.
                    if (gen != _generation)
                    {
                        peaksOut = null;
                        duration = 0f;
                        return;
                    }
                    int read = reader.ReadSamples(buffer, 0, buffer.Length);
                    if (read <= 0) break;
                    for (int i = 0; i + channels <= read; i += channels)
                    {
                        float p = 0f;
                        for (int c = 0; c < channels; c++)
                        {
                            float v = buffer[i + c];
                            if (v < 0f) v = -v;
                            if (v > p) p = v;
                        }
                        int bucket = (int)(frame * WaveTex.BucketsPerSec / rate);
                        if (bucket >= peaks.Length)
                        {
                            Array.Resize(ref peaks, Math.Max(peaks.Length * 2, bucket + 64));
                        }
                        if (p > peaks[bucket]) peaks[bucket] = p;
                        if (bucket + 1 > usedBuckets) usedBuckets = bucket + 1;
                        if (p > maxPeak) maxPeak = p;
                        frame++;
                    }
                    if (totalSamples > 0)
                    {
                        int prog = (int)(frame * 100 / totalSamples);
                        if (prog > 99) prog = 99;
                        if (prog < 0) prog = 0;
                        if (gen == _generation) _progress = prog;
                    }
                }
                if (frame <= 0) throw new Exception("audio file has no data");
                if (usedBuckets < peaks.Length) Array.Resize(ref peaks, usedBuckets);
                if (maxPeak > 0.0001f)
                {
                    for (int i = 0; i < peaks.Length; i++)
                    {
                        float n = peaks[i] / maxPeak;
                        if (n < 0f) n = 0f;
                        if (n > 1f) n = 1f;
                        peaks[i] = (float)Math.Sqrt(n);
                    }
                }
                peaksOut = peaks;
                duration = (float)frame / rate;
            }
        }
    }
}
