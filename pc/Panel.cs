using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using BeatSaberMarkupLanguage;
using BeatSaberMarkupLanguage.FloatingScreen;
using TMPro;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.Networking;
using UnityEngine.UI;
using VRUIControls;

namespace LyricPractice
{
    // The in-game lyrics panel shown beside the Practice menu. Same features as the Quest
    // version: synced lyric list, click a line to move the practice start time, LRCLIB
    // download, draggable neon waveform bar, Play preview / Practice / Download buttons,
    // draggable and resizable panel.
    public static class LyricPanel
    {
        const float ScreenWidth = 100f;
        const float ScreenHeight = 80f;
        const string DownloadedFileName = "lyrics.lrc";

        static readonly Color ColorTitle = new Color(0.35f, 0.95f, 1.0f, 1f);
        static readonly Color ColorSong = new Color(0.92f, 0.95f, 1.0f, 1f);
        static readonly Color ColorLyric = new Color(1.0f, 0.90f, 0.55f, 1f);
        static readonly Color ColorSelected = new Color(1.0f, 1.0f, 1.0f, 1f);
        static readonly Color ColorMuted = new Color(0.62f, 0.76f, 0.92f, 1f);
        static readonly Color ColorStatus = new Color(0.60f, 0.95f, 0.85f, 1f);
        static readonly Color ColorTime = new Color(0.40f, 0.90f, 1.0f, 1f);

        static float Brightness => settings != null ? Mathf.Clamp(settings.brightness, 0.4f, 1f) : 0.75f;

        // Scales a color by the panel brightness. Keep colors below the bloom threshold so
        // bloom post-processing and bloom mods do not make the panel too bright or blurry.
        static Color Dim(Color c)
        {
            float b = Brightness;
            return new Color(c.r * b, c.g * b, c.b * b, c.a);
        }

        static string HexColor(Color c) => ColorUtility.ToHtmlStringRGB(c);

        class Row
        {
            public TextMeshProUGUI text;
            public float time;
            public string plain;
        }

        // Saved settings.
        static ModSettings settings;

        // Panel objects.
        static FloatingScreen screen;
        static Transform screenTransform;
        static TextMeshProUGUI headerText, statusText, songText, mapHeader, mapHint, playLabel;
        static RectTransform barRect;
        static Texture2D waveTexture, frameTexture, lineTexture, bgTexture;
        static readonly List<Row> rows = new List<Row>();
        static int selectedRow = -1;

        // Current song and panel state.
        static bool practiceMenuActive = false;
        static PracticeViewController lastController;
        static PracticeViewController thisController;
        static List<LyricLine> thisLines = new List<LyricLine>();
        static string thisSongName = "";
        static string thisSongAuthor = "";
        static string songFolder = "";
        static string status = "";
        static bool thisHasLyrics = false;

        // Lyrics download.
        static UnityWebRequest request;
        static bool downloading = false;

        // Preview playback and waveform bar.
        static bool previewPlaying = false;
        static float previewBaseTime = 0f;
        static float previewRealStart = 0f;
        static float previewNextLogTime = 0f;
        static float mapCenter = -1000f;
        static float barLastTarget = -1000f;
        static float waveAnimPhase = 0f;
        static float waveRedrawLast = -100f;
        static int shownPct = -1;
        static readonly WaveDecoder wave = new WaveDecoder();

        // Panel grab state.
        static bool panelDragging = false;
        static VRController dragController;
        static Vector3 grabOffset;
        static Quaternion grabRot;

        // Free bar drag state: follows the controller ray every frame.
        static bool barDragging = false;
        static VRController barController;
        static bool barTriggerSeen = false;

        static float lastWatchTime = -100f;

        public static void Init(ModSettings s)
        {
            settings = s;
        }

        // ---- Called from the plugin and the per-frame runner ----

        public static void OnPracticeActivated(PracticeViewController controller)
        {
            if (controller == null) return;
            practiceMenuActive = true;
            lastController = controller;
            Plugin.Log?.Info("Practice menu activate");
            if (controller._beatmapLevel != null) OpenForController(controller);
        }

        public static void OnPracticeDeactivated(PracticeViewController controller)
        {
            if (thisController != null && controller != null && thisController != controller)
            {
                Plugin.Log?.Info("Practice menu deactivate ignored (old controller)");
                return;
            }
            practiceMenuActive = false;
            Hide();
        }

        public static void Tick()
        {
            try
            {
                UpdatePanelDrag();
                UpdateBarDragFromRay();
                PollPreview();
                PollDownload();
                WatchPracticeMenu();
            }
            catch (Exception e)
            {
                Plugin.Log?.Error("LyricPractice update failed: " + e);
            }
        }

        static void OpenForController(PracticeViewController controller)
        {
            var level = controller._beatmapLevel;
            if (level == null)
            {
                Plugin.Log?.Warn("Practice menu opened without a level");
                return;
            }
            string songName = level.songName ?? "";
            string songAuthor = level.songAuthorName ?? "";
            string folder;
            var lines = LyricsUtil.LoadLyricsForSong(songName, out folder);
            Plugin.Log?.Info("Practice menu: " + songName + " (lyrics=" + lines.Count + " lines, folder=" + folder + ")");
            Show(songName, songAuthor, lines, lines.Count > 0, folder, controller);
        }

        static void WatchPracticeMenu()
        {
            if (settings == null || !settings.enabled) return;
            float now = Time.time;
            if (now - lastWatchTime < 0.5f) return;
            lastWatchTime = now;
            if (screen != null && (!practiceMenuActive || thisController == null))
            {
                Plugin.Log?.Info("Practice watcher: closing the lyrics panel");
                Hide();
                return;
            }
            if (screen != null) return;
            if (!practiceMenuActive || lastController == null) return;
            var controller = lastController;
            if (controller == null) return;
            var go = controller.gameObject;
            if (go == null || !go.activeInHierarchy) return;
            if (controller._beatmapLevel == null || controller._practiceSettings == null) return;
            Plugin.Log?.Info("Practice watcher: practice menu is active, opening the lyrics panel");
            OpenForController(controller);
        }

        // ---- Settings tab actions ----

        public static string SettingsSummary()
        {
            if (settings == null) return "LyricPractice";
            return "Panel: " + (settings.enabled ? "On" : "Off") +
                   "   Size: " + settings.scale.ToString("0.00", CultureInfo.InvariantCulture) +
                   "x   Brightness: " + Brightness.ToString("0.00", CultureInfo.InvariantCulture) +
                   "   Position: " + (settings.moved ? "custom" : "auto");
        }

        public static void ToggleEnabledSetting()
        {
            if (settings == null) return;
            settings.enabled = !settings.enabled;
            settings.Save();
            if (!settings.enabled)
            {
                Hide();
            }
            else if (thisController != null)
            {
                RebuildPanel(thisLines, "");
            }
        }

        public static void ScaleSetting(float delta)
        {
            if (settings == null) return;
            settings.scale += delta;
            if (settings.scale > 1.8f) settings.scale = 1.8f;
            if (settings.scale < 0.5f) settings.scale = 0.5f;
            settings.Save();
            ApplyPanelScale();
        }

        public static void BrightnessSetting(float delta)
        {
            if (settings == null) return;
            settings.brightness = Mathf.Clamp(settings.brightness + delta, 0.4f, 1f);
            settings.Save();
            if (thisController != null)
            {
                RebuildPanel(thisLines, "");
            }
        }

        public static void ResetPositionSetting()
        {
            if (settings == null) return;
            settings.moved = false;
            settings.Save();
            if (thisController != null)
            {
                RebuildPanel(thisLines, "Panel position reset.");
            }
        }

        static void ApplyPanelScale()
        {
            if (screen == null || settings == null) return;
            float s = 0.02f * settings.scale;
            screen.transform.localScale = new Vector3(s, s, s);
        }

        static void SavePanelPose()
        {
            if (screen == null || settings == null) return;
            var transform = screen.transform;
            Vector3 pos = transform.position;
            Vector3 euler = transform.rotation.eulerAngles;
            settings.moved = true;
            settings.posX = pos.x;
            settings.posY = pos.y;
            settings.posZ = pos.z;
            settings.rotX = euler.x;
            settings.rotY = euler.y;
            settings.rotZ = euler.z;
            settings.Save();
            Plugin.Log?.Info("Panel moved to (" + pos.x.ToString("0.00") + ", " + pos.y.ToString("0.00") + ", " + pos.z.ToString("0.00") + ")");
        }

        // ---- Status and lyric rows ----

        static void SetStatus(string text)
        {
            status = text ?? "";
            if (statusText != null)
            {
                statusText.text = status;
                statusText.color = Dim(string.IsNullOrEmpty(status) ? ColorMuted : ColorStatus);
            }
            if (!string.IsNullOrEmpty(status)) Plugin.Log?.Info("Lyrics: " + status);
        }

        static string RowLabel(string plain, float time, bool selected)
        {
            // Keep the time indented from the list edge so it is never clipped.
            return (selected ? ">  " : "   ") + "<color=#" + HexColor(Dim(ColorTime)) + ">" + LyricsUtil.FormatTime(time) + "</color>   " + plain;
        }

        static string FlattenText(string text)
        {
            if (string.IsNullOrEmpty(text)) return "";
            return text.Replace("\r\n", "\n").Replace('\r', '\n').Replace("\n", " / ");
        }

        static void SelectRow(int index)
        {
            selectedRow = index;
            for (int i = 0; i < rows.Count; i++)
            {
                var row = rows[i];
                if (row.text == null) continue;
                bool selected = i == index;
                row.text.text = RowLabel(row.plain, row.time, selected);
                row.text.color = Dim(selected ? ColorSelected : ColorLyric);
            }
        }

        // ---- Panel show / hide ----

        static void RebuildPanel(List<LyricLine> lines, string statusTextAfter)
        {
            // Copy first: Show overwrites the panel state.
            string name = thisSongName;
            string author = thisSongAuthor;
            string folder = songFolder;
            var controller = thisController;
            Show(name, author, lines, true, folder, controller);
            SetStatus(statusTextAfter);
        }

        public static void Show(string songName, string songAuthor, List<LyricLine> lines, bool hasLyrics, string folder, PracticeViewController controller)
        {
            Hide();

            thisSongName = songName ?? "";
            thisSongAuthor = songAuthor ?? "";
            songFolder = folder ?? "";
            thisLines = lines ?? new List<LyricLine>();
            thisHasLyrics = hasLyrics && thisLines.Count > 0;
            thisController = controller;
            lastController = controller;
            status = "";

            if (settings == null || !settings.enabled) return;

            // Put the panel next to the practice menu, in the same plane and at the
            // same angle as the menu. A saved position (after the user drags it) wins.
            Vector3 position = new Vector3(1.35f, 1.95f, 1.75f);
            Quaternion rotation = Quaternion.identity;
            bool placed = false;
            if (settings.moved)
            {
                position = new Vector3(settings.posX, settings.posY, settings.posZ);
                rotation = Quaternion.Euler(settings.rotX, settings.rotY, settings.rotZ);
                placed = true;
            }
            if (!placed && controller != null)
            {
                Transform vcTransform = controller.transform;
                if (vcTransform != null)
                {
                    Vector3 vcPos = vcTransform.position;
                    Quaternion vcRot = vcTransform.rotation;
                    Vector3 vcRight = vcTransform.right;
                    float worldWidth = 0f;
                    var vcRect = vcTransform.GetComponent<RectTransform>();
                    if (vcRect != null)
                    {
                        Vector3 scale = vcRect.lossyScale;
                        worldWidth = Mathf.Abs(vcRect.rect.width * scale.x);
                    }
                    bool widthOk = worldWidth > 0.5f && worldWidth < 12f;
                    if (!widthOk) worldWidth = 3.2f;
                    // Same height and angle as the menu, beside its right edge and a
                    // little closer to the player so the lyrics are easy to read.
                    float side = worldWidth * 0.36f;
                    if (side < 1.3f) side = 1.3f;
                    if (side > 2.1f) side = 2.1f;
                    float towardPlayer = 1.25f;
                    position = vcPos + vcRight * side;
                    Vector3 vcForward = vcTransform.forward;
                    position += vcForward * (-towardPlayer);
                    rotation = vcRot;
                    placed = true;
                    Vector3 euler = vcRot.eulerAngles;
                    Plugin.Log?.Info("Panel beside menu: vc=(" + vcPos.x.ToString("0.00") + "," + vcPos.y.ToString("0.00") + "," +
                                     vcPos.z.ToString("0.00") + ") width=" + worldWidth.ToString("0.00") + " widthOk=" + widthOk +
                                     " panel=(" + position.x.ToString("0.00") + "," + position.y.ToString("0.00") + "," +
                                     position.z.ToString("0.00") + ") euler=(" + euler.x.ToString("0") + "," + euler.y.ToString("0") + "," +
                                     euler.z.ToString("0") + ")");
                }
            }
            if (!placed)
            {
                // Fallback: in front of the player, level (yaw only), a bit to the right.
                Camera camera = Camera.main;
                if (camera != null)
                {
                    Transform camTransform = camera.transform;
                    Vector3 camEuler = camTransform.rotation.eulerAngles;
                    rotation = Quaternion.Euler(0f, camEuler.y, 0f);
                    position = camTransform.position;
                    position += camTransform.forward * 2.2f;
                    position += camTransform.right * 0.85f;
                }
            }

            try
            {
                screen = FloatingScreen.CreateFloatingScreen(new Vector2(ScreenWidth, ScreenHeight), false, position, rotation);
            }
            catch (Exception e)
            {
                Plugin.Log?.Error("Could not create the practice lyrics panel: " + e);
                screen = null;
                return;
            }
            if (screen == null)
            {
                Plugin.Log?.Warn("Could not create the practice lyrics panel");
                return;
            }
            screenTransform = screen.transform;
            ApplyPanelScale();

            // Neon night gradient background. The background also takes the grab press,
            // so the player can hold trigger and move the panel.
            bgTexture = WaveTex.MakePanelBackgroundTexture();
            frameTexture = WaveTex.MakePanelFrameTexture();
            lineTexture = WaveTex.MakeGlowLineTexture();
            var bgRaw = CreateRaw(screenTransform, "Background", bgTexture, true);
            Stretch(bgRaw.rectTransform);
            bgRaw.gameObject.AddComponent<PanelGrabber>();

            // Neon frame around the whole panel, drawn just above the background.
            var frameRaw = CreateRaw(screenTransform, "NeonFrame", frameTexture, false);
            Stretch(frameRaw.rectTransform);

            // Top row: gradient title, then the song name.
            string titleText = WaveTex.GradientText("LYRICPRACTICE", Brightness);
            headerText = CreateText(screenTransform, titleText, 5.4f, new Vector2(0f, 35.4f), new Vector2(92f, 6.2f),
                                    Color.white, TextAlignmentOptions.Center, true, false);
            headerText.raycastTarget = false;

            string songLine = string.IsNullOrEmpty(thisSongName) ? "Tap a line for start time" : FlattenText(thisSongName);
            if (songLine.Length > 24) songLine = songLine.Substring(0, 21) + "...";
            songText = CreateText(screenTransform, songLine, 3.7f, new Vector2(0f, 28.8f), new Vector2(88f, 4.8f),
                                  ColorSong, TextAlignmentOptions.Left, false, false);

            // Thin neon lines: one under the title, one above the button row.
            AddGlowLine(screenTransform, 31.8f, 90f);
            AddGlowLine(screenTransform, -29.3f, 88f);

            // Scroll view fills the area between the song line and the button row.
            RectTransform content = CreateScrollView(screenTransform);

            rows.Clear();
            selectedRow = -1;
            if (!thisHasLyrics)
            {
                string hintLabel = "No lyrics yet.\nPress Download lyrics.";
                var hintRow = new GameObject("HintRow", typeof(RectTransform));
                hintRow.layer = 5;
                var hintRt = (RectTransform)hintRow.transform;
                hintRt.SetParent(content, false);
                hintRt.anchorMin = new Vector2(0.5f, 0.5f);
                hintRt.anchorMax = new Vector2(0.5f, 0.5f);
                hintRt.pivot = new Vector2(0.5f, 0.5f);
                var hintLayout = hintRow.AddComponent<LayoutElement>();
                hintLayout.preferredHeight = 16f;
                var hint = CreateText(hintRt, hintLabel, 3.5f, Vector2.zero, new Vector2(80f, 14f), ColorMuted,
                                      TextAlignmentOptions.Center, false, true);
                Stretch(hint.rectTransform, 2f, 1f);
            }
            else
            {
                foreach (var line in thisLines)
                {
                    if (line.startTime < 0f)
                    {
                        // Plain lyrics: show the text, no jump possible.
                        AddRow(content, "   " + FlattenText(line.text), 4.2f, ColorMuted, false, 0f, "");
                        continue;
                    }
                    float lineTime = line.startTime;
                    string plain = FlattenText(line.text);
                    AddRow(content, RowLabel(plain, lineTime, false), 4.2f, ColorLyric, true, lineTime, plain);
                }
            }

            // Preview bar label above the waveform.
            mapHeader = CreateText(screenTransform, "PREVIEW 0:00", 3.1f, new Vector2(0f, -10.4f), new Vector2(88f, 3.4f),
                                   ColorTitle, TextAlignmentOptions.Center, true, false);

            // Horizontal waveform bar across the bottom: drag it to select the start time.
            waveTexture = WaveTex.MakeWaveTexture();
            var barRaw = CreateRaw(screenTransform, "PreviewBar", waveTexture, true);
            barRect = barRaw.rectTransform;
            barRect.anchoredPosition = new Vector2(0f, -19.6f);
            barRect.sizeDelta = new Vector2(88f, 13.4f);
            barRaw.gameObject.AddComponent<PreviewBarGrabber>();

            mapHint = CreateText(screenTransform, "Loading preview...", 3.0f, new Vector2(0f, -19.6f), new Vector2(80f, 6f),
                                 ColorMuted, TextAlignmentOptions.Center, false, false);

            // Play button: plays or stops the song preview from the current start time.
            var playButton = CreateButton(screenTransform, "Play", new Vector2(-33f, -35.3f), new Vector2(22f, 7.4f), 3.6f,
                new Color(0.42f, 0.22f, 0.80f, 1f), new Color(0.68f, 0.48f, 1f, 1f), new Color(0.26f, 0.12f, 0.55f, 1f),
                TogglePreviewPlayback);
            playLabel = playButton != null ? playButton.GetComponentInChildren<TextMeshProUGUI>() : null;

            // Practice button: starts Practice Mode from the current start time.
            CreateButton(screenTransform, "Practice", new Vector2(-8f, -35.3f), new Vector2(24f, 7.4f), 3.4f,
                new Color(0.05f, 0.55f, 0.25f, 1f), new Color(0.20f, 0.90f, 0.45f, 1f), new Color(0.02f, 0.35f, 0.15f, 1f),
                StartPracticeFromPanel);

            // Download button at the bottom, next to Practice.
            CreateButton(screenTransform, "Download lyrics", new Vector2(25f, -35.3f), new Vector2(38f, 7.4f), 3.2f,
                new Color(0.02f, 0.52f, 0.72f, 1f), new Color(0.15f, 0.85f, 1f, 1f), new Color(0f, 0.32f, 0.50f, 1f),
                StartDownload);

            // Status line under the song name.
            statusText = CreateText(screenTransform, "", 3.1f, new Vector2(0f, 22.8f), new Vector2(ScreenWidth - 8f, 4.2f),
                                    ColorMuted, TextAlignmentOptions.Center, false, false);

            // Draw the preview waveform around the current start time.
            mapCenter = -1000f;
            wave.Reset();
            UpdatePreviewHint();
            float startNow = 0f;
            if (thisController != null && thisController._practiceSettings != null)
            {
                startNow = thisController._practiceSettings.startSongTime;
            }
            SetWaveTime(startNow, 0f);

            string audio = LyricsUtil.FindSongAudioFile(songFolder);
            if (!string.IsNullOrEmpty(audio))
            {
                wave.Begin(audio);
            }
            else
            {
                wave.Failed = true;
                UpdatePreviewHint();
            }
        }

        public static void Hide()
        {
            CancelDownload();
            panelDragging = false;
            dragController = null;
            barDragging = false;
            barController = null;
            barTriggerSeen = false;
            if (previewPlaying && thisController != null)
            {
                var player = thisController._songPreviewPlayer;
                if (player != null) player.FadeOut(0.25f);
            }
            previewPlaying = false;
            mapHeader = null;
            mapHint = null;
            playLabel = null;
            headerText = null;
            statusText = null;
            songText = null;
            barRect = null;
            barLastTarget = -1000f;
            mapCenter = -1000f;
            shownPct = -1;
            wave.Reset();
            DestroyTexture(ref waveTexture);
            DestroyTexture(ref frameTexture);
            DestroyTexture(ref lineTexture);
            DestroyTexture(ref bgTexture);
            if (screen != null)
            {
                screen.gameObject.SetActive(false);
                UnityEngine.Object.Destroy(screen.gameObject);
            }
            screen = null;
            screenTransform = null;
            rows.Clear();
            selectedRow = -1;
            thisLines = new List<LyricLine>();
            thisSongName = "";
            thisSongAuthor = "";
            songFolder = "";
            thisController = null;
            thisHasLyrics = false;
            status = "";
        }

        static void DestroyTexture(ref Texture2D tex)
        {
            if (tex != null) UnityEngine.Object.Destroy(tex);
            tex = null;
        }

        // ---- UI construction helpers ----

        static RectTransform NewRect(Transform parent, string name)
        {
            var go = new GameObject(name, typeof(RectTransform));
            go.layer = 5;
            var rt = (RectTransform)go.transform;
            rt.SetParent(parent, false);
            rt.anchorMin = new Vector2(0.5f, 0.5f);
            rt.anchorMax = new Vector2(0.5f, 0.5f);
            rt.pivot = new Vector2(0.5f, 0.5f);
            rt.anchoredPosition = Vector2.zero;
            rt.sizeDelta = Vector2.zero;
            return rt;
        }

        static void Stretch(RectTransform rt, float padX = 0f, float padY = 0f)
        {
            rt.anchorMin = Vector2.zero;
            rt.anchorMax = Vector2.one;
            rt.pivot = new Vector2(0.5f, 0.5f);
            rt.offsetMin = new Vector2(padX, padY);
            rt.offsetMax = new Vector2(-padX, -padY);
            rt.anchoredPosition = Vector2.zero;
        }

        static TextMeshProUGUI CreateText(Transform parent, string text, float fontSize, Vector2 pos, Vector2 size,
                                          Color color, TextAlignmentOptions align, bool bold, bool wrap)
        {
            var rt = NewRect(parent, "Text");
            rt.anchoredPosition = pos;
            rt.sizeDelta = size;
            var tmp = rt.gameObject.AddComponent<TextMeshProUGUI>();
            try
            {
                if (BeatSaberUI.MainTextFont != null) tmp.font = BeatSaberUI.MainTextFont;
                if (BeatSaberUI.MainUIFontMaterial != null) tmp.fontSharedMaterial = BeatSaberUI.MainUIFontMaterial;
            }
            catch { }
            tmp.fontSize = fontSize;
            if (bold) tmp.fontStyle = FontStyles.Bold;
            tmp.color = Dim(color);
            tmp.alignment = align;
            tmp.enableWordWrapping = wrap;
            tmp.raycastTarget = false;
            tmp.text = text ?? "";
            return tmp;
        }

        static RawImage CreateRaw(Transform parent, string name, Texture tex, bool raycast)
        {
            var rt = NewRect(parent, name);
            var raw = rt.gameObject.AddComponent<RawImage>();
            raw.texture = tex;
            float tint = Brightness;
            raw.color = new Color(tint, tint, tint, 1f);
            raw.raycastTarget = raycast;
            return raw;
        }

        static void AddGlowLine(Transform parent, float y, float width)
        {
            if (lineTexture == null) return;
            var raw = CreateRaw(parent, "GlowLine", lineTexture, false);
            raw.rectTransform.anchoredPosition = new Vector2(0f, y);
            raw.rectTransform.sizeDelta = new Vector2(width, 1.2f);
        }

        static Button CreateButton(Transform parent, string label, Vector2 pos, Vector2 size, float fontSize,
                                   Color normal, Color highlighted, Color pressed, Action onClick)
        {
            var rt = NewRect(parent, "Button");
            rt.anchoredPosition = pos;
            rt.sizeDelta = size;
            var img = rt.gameObject.AddComponent<Image>();
            img.color = Color.white;
            img.raycastTarget = true;
            var btn = rt.gameObject.AddComponent<Button>();
            btn.targetGraphic = img;
            btn.transition = Selectable.Transition.ColorTint;
            var cb = btn.colors;
            cb.normalColor = Dim(normal);
            cb.highlightedColor = Dim(highlighted);
            cb.pressedColor = Dim(pressed);
            cb.selectedColor = Dim(highlighted);
            cb.disabledColor = Dim(new Color(0.35f, 0.38f, 0.42f, 0.6f));
            cb.colorMultiplier = 1f;
            cb.fadeDuration = 0.1f;
            btn.colors = cb;
            btn.navigation = new Navigation { mode = Navigation.Mode.None };
            btn.onClick.AddListener(() =>
            {
                try { onClick?.Invoke(); }
                catch (Exception e) { Plugin.Log?.Error("Button action failed: " + e); }
            });
            var txt = CreateText(rt, label, fontSize, Vector2.zero, size, Color.white, TextAlignmentOptions.Center, true, false);
            Stretch(txt.rectTransform, 1f, 1f);
            return btn;
        }

        static RectTransform CreateScrollView(Transform parent)
        {
            var scrollGo = NewRect(parent, "ScrollView");
            var svRect = scrollGo;
            svRect.anchorMin = Vector2.zero;
            svRect.anchorMax = Vector2.one;
            svRect.pivot = new Vector2(0.5f, 0.5f);
            svRect.anchoredPosition = new Vector2(0f, 6.2f);
            svRect.sizeDelta = new Vector2(-14f, -51f);
            var scroll = scrollGo.gameObject.AddComponent<ScrollRect>();
            scroll.horizontal = false;
            scroll.vertical = true;
            scroll.movementType = ScrollRect.MovementType.Clamped;
            scroll.scrollSensitivity = 25f;
            scroll.inertia = true;
            scroll.decelerationRate = 0.1f;

            var viewport = NewRect(scrollGo, "Viewport");
            viewport.anchorMin = Vector2.zero;
            viewport.anchorMax = Vector2.one;
            viewport.pivot = new Vector2(0.5f, 0.5f);
            viewport.offsetMin = Vector2.zero;
            viewport.offsetMax = Vector2.zero;
            viewport.anchoredPosition = Vector2.zero;
            var vpImage = viewport.gameObject.AddComponent<Image>();
            vpImage.color = new Color(0f, 0f, 0f, 0.001f);
            vpImage.raycastTarget = true;
            viewport.gameObject.AddComponent<RectMask2D>();

            var content = NewRect(viewport, "Content");
            content.anchorMin = new Vector2(0f, 1f);
            content.anchorMax = new Vector2(1f, 1f);
            content.pivot = new Vector2(0.5f, 1f);
            content.anchoredPosition = Vector2.zero;
            content.sizeDelta = new Vector2(0f, 0f);
            var layout = content.gameObject.AddComponent<VerticalLayoutGroup>();
            layout.childControlWidth = true;
            layout.childForceExpandWidth = true;
            layout.childControlHeight = false;
            layout.childForceExpandHeight = false;
            layout.spacing = 0f;
            var fitter = content.gameObject.AddComponent<ContentSizeFitter>();
            fitter.horizontalFit = ContentSizeFitter.FitMode.Unconstrained;
            fitter.verticalFit = ContentSizeFitter.FitMode.PreferredSize;

            scroll.viewport = viewport;
            scroll.content = content;
            return content;
        }

        static void AddRow(RectTransform content, string label, float fontSize, Color color, bool clickable, float lineTime, string plain)
        {
            var rowGo = new GameObject("Row", typeof(RectTransform));
            rowGo.layer = 5;
            var rowRt = (RectTransform)rowGo.transform;
            rowRt.SetParent(content, false);
            rowRt.anchorMin = new Vector2(0.5f, 0.5f);
            rowRt.anchorMax = new Vector2(0.5f, 0.5f);
            rowRt.pivot = new Vector2(0.5f, 0.5f);

            var img = rowGo.AddComponent<Image>();
            img.color = new Color(0f, 0f, 0f, 0.001f);
            img.raycastTarget = clickable;

            var txt = CreateText(rowRt, label, fontSize, Vector2.zero, new Vector2(78f, 8.5f), color,
                                 TextAlignmentOptions.Left, false, true);
            Stretch(txt.rectTransform, 2f, 0.6f);

            // Grow the row for wrapped lines so text never overlaps the next row.
            float pref = 0f;
            try { pref = txt.GetPreferredValues(label, 78f, 1000f).y; } catch { }
            if (float.IsNaN(pref) || pref <= 0f) pref = 6f;
            float rowHeight = Mathf.Clamp(pref + 1.8f, 8.5f, 60f);
            var le = rowGo.AddComponent<LayoutElement>();
            le.preferredHeight = rowHeight;

            if (clickable)
            {
                int idx = rows.Count;
                var click = rowGo.AddComponent<RowClick>();
                click.onClick = () =>
                {
                    SelectRow(idx);
                    SeekPracticeMenuTo(lineTime);
                };
                rows.Add(new Row { text = txt, time = lineTime, plain = plain });
            }
        }

        // ---- Practice start time, preview playback ----

        static void SeekPracticeMenuTo(float seconds)
        {
            var controller = thisController;
            if (controller == null)
            {
                SetStatus("Practice menu not open.");
                return;
            }
            float maxStart = controller._maxStartSongTime;
            float target = seconds;
            if (target < 0f) target = 0f;
            if (maxStart > 0f && target > maxStart) target = maxStart;

            // Set the practice settings directly: this is the value the Play button reads.
            var practiceSettings = controller._practiceSettings;

            // Move the slider through its normalized value: this is the same path as a
            // drag, so the handle, the time label and the preview all follow.
            // Do NOT change min/max: the practice menu keeps this slider at 0..1 and
            // maps that value to song time itself.
            var slider = controller._songStartSlider;
            float minV = -1f, maxV = -1f, normalized = -1f;
            if (slider != null)
            {
                minV = slider.minValue;
                maxV = slider.maxValue;
                float span = maxStart;
                if (span <= 0f) span = controller._songLength;
                if (span <= 0f) span = 1f;
                if (minV >= -0.5f && maxV <= 1.5f)
                {
                    // Normalized slider: 0..1 maps to 0..maxStartSongTime.
                    if (maxV > minV) normalized = (target / span - minV) / (maxV - minV);
                    else normalized = target / span;
                }
                else if (maxV > minV)
                {
                    // Seconds slider: 0..song length.
                    normalized = (target - minV) / (maxV - minV);
                }
                normalized = Mathf.Clamp01(normalized);
                slider.normalizedValue = normalized;
                float after = slider.value;
                // Send the same value a drag sends, so the menu updates its start time.
                controller.HandleSongStartSliderValueDidChange(slider, after);
            }

            // Make sure the practice settings hold the exact time even if the menu
            // handler works on the slider value directly.
            if (practiceSettings != null) practiceSettings.startSongTime = target;
            controller._currentPlayingStartTime = target;
            if (previewPlaying) StopPreview(true);
            SetWaveTime(target, 0f);

            Plugin.Log?.Info("Seek to " + target.ToString("0.00") + "s (maxStart=" + maxStart.ToString("0.00") +
                             ", min=" + minV.ToString("0.00") + ", max=" + maxV.ToString("0.00") +
                             ", norm=" + normalized.ToString("0.000") + ", settingsStart=" +
                             (practiceSettings != null ? practiceSettings.startSongTime.ToString("0.00") : "-1"));
            SetStatus("Practice start set to " + LyricsUtil.FormatTime(target) + ".");
        }

        static void StartPracticeFromPanel()
        {
            var controller = thisController;
            if (controller == null)
            {
                SetStatus("Practice menu not open.");
                return;
            }
            var practiceSettings = controller._practiceSettings;
            float start = practiceSettings != null ? practiceSettings.startSongTime : 0f;
            controller.HandlePlayButtonPressed();
            Plugin.Log?.Info("Play button pressed (start=" + start.ToString("0.00") + "s)");
            SetStatus("Starting practice at " + LyricsUtil.FormatTime(start) + "...");
        }

        static float PreviewSongLength()
        {
            if (wave.Duration > 1f) return wave.Duration;
            if (thisController != null)
            {
                float len = thisController._songLength;
                if (len > 1f) return len;
                float maxStart = thisController._maxStartSongTime;
                if (maxStart > 1f) return maxStart + 5f;
            }
            return 60f;
        }

        static void TogglePreviewPlayback()
        {
            var controller = thisController;
            if (controller == null)
            {
                SetStatus("Practice menu not open.");
                return;
            }
            if (previewPlaying)
            {
                StopPreview(true);
                SetStatus("Preview stopped.");
                return;
            }
            var practiceSettings = controller._practiceSettings;
            float start = practiceSettings != null ? practiceSettings.startSongTime : 0f;
            if (start < 0f) start = 0f;
            controller._currentPlayingStartTime = start;
            controller.PlayPreview();
            previewPlaying = true;
            previewBaseTime = start;
            previewRealStart = Time.time;
            previewNextLogTime = 0f;
            if (playLabel != null) playLabel.text = "Stop";
            Plugin.Log?.Info("Preview play at " + start.ToString("0.00") + "s");
            SetStatus("Playing preview from " + LyricsUtil.FormatTime(start) + ".");
        }

        static void StopPreview(bool fade)
        {
            if (fade && thisController != null)
            {
                var player = thisController._songPreviewPlayer;
                if (player != null) player.FadeOut(0.25f);
            }
            previewPlaying = false;
            if (playLabel != null) playLabel.text = "Play";
        }

        static void PollPreview()
        {
            bool wasActive = wave.Active;
            wave.Poll();
            if (wasActive && !wave.Active)
            {
                UpdatePreviewHint();
                if (waveTexture != null && wave.Ready)
                {
                    waveAnimPhase = Time.time;
                    DrawWaveNow();
                    UpdatePreviewLabel(mapCenter < 0f ? 0f : mapCenter);
                }
            }
            if (mapHint != null && wave.Active)
            {
                int pct = wave.Progress;
                if (pct > 99) pct = 99;
                if (pct < 0) pct = 0;
                if (pct != shownPct)
                {
                    shownPct = pct;
                    mapHint.text = "Loading preview... " + pct + "%";
                }
            }

            var controller = thisController;
            if (controller == null) return;
            var practiceSettings = controller._practiceSettings;
            float startNow = practiceSettings != null ? practiceSettings.startSongTime : 0f;
            float now = Time.time;
            if (previewPlaying && Mathf.Abs(startNow - previewBaseTime) > 0.15f)
            {
                // The base practice menu changed the start time (its slider was pulled):
                // stop our preview and follow the new time.
                StopPreview(true);
                SetStatus("Start time synced with practice menu.");
            }
            if (previewPlaying)
            {
                float ourTime = previewBaseTime + (now - previewRealStart);
                float t = ourTime;
                float baseTime = controller.GetSongTime();
                // The base practice mode knows the real preview position. Follow it when
                // it matches our timer, so the bar moves with the audio.
                if (baseTime > 0.01f && baseTime >= previewBaseTime - 0.5f && Mathf.Abs(baseTime - ourTime) < 4f) t = baseTime;
                if (now >= previewNextLogTime)
                {
                    previewNextLogTime = now + 1f;
                    Plugin.Log?.Info("Preview time: base=" + baseTime.ToString("0.00") + " ours=" + ourTime.ToString("0.00"));
                }
                float songEnd = controller._songLength;
                if (songEnd < 1f) songEnd = controller._maxStartSongTime;
                if (songEnd > 1f && t >= songEnd)
                {
                    t = songEnd;
                    StopPreview(true);
                }
                SetWaveTime(t, 0.04f);
            }
            else if (practiceSettings != null)
            {
                // Follow the start time of the base practice mode (its slider).
                SetWaveTime(startNow, 0.04f);
            }
            // Animate the waveform at about 20 frames per second.
            if (waveTexture != null && wave.Ready && now - waveRedrawLast >= 0.05f)
            {
                waveRedrawLast = now;
                waveAnimPhase = now;
                DrawWaveNow();
            }
        }

        static void DrawWaveNow()
        {
            if (waveTexture == null) return;
            float cur = mapCenter < 0f ? 0f : mapCenter;
            WaveTex.DrawWave(waveTexture, wave.Peaks, PreviewSongLength(), cur, waveAnimPhase, previewPlaying);
        }

        static void UpdatePreviewLabel(float time)
        {
            if (mapHeader == null) return;
            if (time < 0f) time = 0f;
            mapHeader.text = "<color=#" + HexColor(Dim(ColorTime)) + ">PREVIEW</color>  " + LyricsUtil.FormatTime(time) + "  /  " +
                             LyricsUtil.FormatTime(PreviewSongLength());
        }

        static void SetWaveTime(float time, float minStep)
        {
            if (time < 0f) time = 0f;
            if (minStep > 0f && Mathf.Abs(time - mapCenter) < minStep) return;
            mapCenter = time;
            UpdatePreviewLabel(time);
            if (waveTexture != null) DrawWaveNow();
        }

        static void UpdatePreviewHint()
        {
            if (mapHint == null) return;
            shownPct = -1;
            if (wave.Ready)
            {
                mapHint.gameObject.SetActive(false);
            }
            else
            {
                mapHint.gameObject.SetActive(true);
                mapHint.text = wave.Failed ? "No preview." : "Loading preview...";
            }
        }

        // ---- Lyrics download ----

        static void CancelDownload()
        {
            if (request != null)
            {
                var req = request;
                request = null;
                try { req.Dispose(); } catch { }
            }
            downloading = false;
        }

        static void StartDownload()
        {
            if (downloading) return;
            if (string.IsNullOrEmpty(thisSongName))
            {
                SetStatus("No song selected.");
                return;
            }
            string url = LyricsUtil.BuildLrclibSearchUrl(thisSongName, thisSongAuthor);
            Plugin.Log?.Info("Requesting lyrics: " + url);
            try
            {
                var req = UnityWebRequest.Get(url);
                if (req == null)
                {
                    SetStatus("Could not start the download.");
                    return;
                }
                req.timeout = 15;
                request = req;
                downloading = true;
                SetStatus("Downloading lyrics...");
                req.SendWebRequest();
            }
            catch (Exception e)
            {
                SetStatus("Could not start the download.");
                Plugin.Log?.Warn("Download start failed: " + e.Message);
            }
        }

        static void PollDownload()
        {
            if (!downloading || request == null) return;
            var req = request;
            if (!req.isDone) return;

            bool ok = req.result == UnityWebRequest.Result.Success;
            string body = ok ? req.downloadHandler.text : null;
            try { req.Dispose(); } catch { }
            request = null;
            downloading = false;

            if (!ok)
            {
                SetStatus("Download failed. Check Wi-Fi and try again.");
                return;
            }

            OnlineLyrics online = LyricsUtil.ParseLrclibResponse(body);
            if (!online.found || online.lines.Count == 0)
            {
                SetStatus("No lyrics found for this song.");
                return;
            }

            string message;
            if (online.synced && !string.IsNullOrEmpty(songFolder))
            {
                try
                {
                    string savePath = Path.Combine(songFolder, DownloadedFileName);
                    File.WriteAllText(savePath, online.lrcText);
                    message = "Synced lyrics saved as lyrics.lrc.";
                    Plugin.Log?.Info("Saved lyrics to " + savePath);
                }
                catch (Exception e)
                {
                    message = "Synced lyrics loaded (could not save them).";
                    Plugin.Log?.Warn("Could not write lyrics.lrc: " + e.Message);
                }
            }
            else if (online.synced)
            {
                message = "Synced lyrics loaded (song folder not found).";
            }
            else
            {
                message = "Only plain lyrics found (no timings).";
            }

            RebuildPanel(online.lines, message);
        }

        // ---- Waveform bar pointer and free ray drag ----

        static VRController CurrentVrController()
        {
            var eventSystem = EventSystem.current;
            if (eventSystem == null) return null;
            var vrInputModule = eventSystem.currentInputModule as VRInputModule;
            if (vrInputModule == null) return null;
            var vrPointer = vrInputModule.vrPointer;
            if (vrPointer == null) return null;
            return vrPointer.lastSelectedVrController;
        }

        static void ApplyBarPointer(PointerEventData eventData)
        {
            var controller = thisController;
            if (controller == null || eventData == null) return;
            if (barRect == null) return;
            Camera cam = eventData.pressEventCamera;
            if (cam == null) cam = eventData.enterEventCamera;
            Vector2 local;
            if (!RectTransformUtility.ScreenPointToLocalPointInRectangle(barRect, eventData.position, cam, out local)) return;
            ApplyBarFraction(local, 0.08f);
        }

        static void ApplyBarFraction(Vector2 local, float minChange)
        {
            var controller = thisController;
            if (controller == null) return;
            Rect rect = barRect.rect;
            float width = rect.width;
            if (!(width > 0.001f)) return;
            float frac = (local.x - rect.xMin) / width;
            if (frac < 0f) frac = 0f;
            if (frac > 1f) frac = 1f;
            float limit = PreviewSongLength();
            float maxStart = controller._maxStartSongTime;
            if (maxStart > 0f && maxStart < limit) limit = maxStart;
            if (!(limit > 0.1f)) return;
            float target = frac * limit;
            if (Mathf.Abs(target - barLastTarget) < minChange) return;
            barLastTarget = target;
            SeekPracticeMenuTo(target);
        }

        public static void BeginBarDrag(PointerEventData eventData)
        {
            barLastTarget = -1000f;
            ApplyBarPointer(eventData);
            // Remember the controller so the bar follows the pointer ray every frame.
            barController = null;
            barDragging = false;
            barTriggerSeen = false;
            if (barRect != null)
            {
                barController = CurrentVrController();
                barDragging = barController != null;
            }
            Plugin.Log?.Info("Preview bar drag start (ray=" + barDragging + ")");
        }

        public static void UpdateBarDrag(PointerEventData eventData)
        {
            ApplyBarPointer(eventData);
        }

        // Free drag: every frame, find where the controller ray hits the bar plane and
        // move the playhead (and the base practice time) to that point.
        static void UpdateBarDragFromRay()
        {
            if (!barDragging) return;
            var controller = thisController;
            if (controller == null || barRect == null || barController == null)
            {
                barDragging = false;
                barController = null;
                return;
            }
            float trigger = barController.triggerValue;
            if (trigger > 0.5f) barTriggerSeen = true;
            if (barTriggerSeen && trigger < 0.15f)
            {
                barDragging = false;
                barController = null;
                barTriggerSeen = false;
                Plugin.Log?.Info("Preview bar drag end (trigger released)");
                return;
            }
            Transform anchor = barController.viewAnchorTransform;
            if (anchor == null)
            {
                barDragging = false;
                barController = null;
                return;
            }
            Vector3 origin = anchor.position;
            Vector3 dir = anchor.forward;
            Vector3 planePoint = barRect.position;
            Vector3 normal = barRect.forward;
            float denom = Vector3.Dot(dir, normal);
            if (Mathf.Abs(denom) < 0.0005f) return;
            float tHit = Vector3.Dot(planePoint - origin, normal) / denom;
            if (tHit <= 0.02f || tHit > 20f) return;
            Vector3 hit = origin + dir * tHit;
            Vector3 local = barRect.InverseTransformPoint(hit);
            ApplyBarFraction(new Vector2(local.x, local.y), 0.04f);
        }

        public static void EndBarDrag(PointerEventData eventData)
        {
            if (barDragging) UpdateBarDragFromRay();
            barDragging = false;
            barController = null;
            barTriggerSeen = false;
            Plugin.Log?.Info("Preview bar drag end");
        }

        // ---- Panel grab (hold trigger on the panel background) ----

        public static void BeginPanelDrag()
        {
            if (screen == null || panelDragging) return;
            var vrController = CurrentVrController();
            if (vrController == null) return;
            Transform anchor = vrController.viewAnchorTransform;
            if (anchor == null) return;
            Transform screenT = screen.transform;
            grabOffset = Quaternion.Inverse(anchor.rotation) * (screenT.position - anchor.position);
            grabRot = Quaternion.Inverse(anchor.rotation) * screenT.rotation;
            dragController = vrController;
            panelDragging = true;
            Plugin.Log?.Info("Panel grab started");
        }

        public static void EndPanelDrag()
        {
            if (!panelDragging) return;
            panelDragging = false;
            dragController = null;
            SavePanelPose();
            SetStatus("Panel position saved.");
        }

        static void UpdatePanelDrag()
        {
            if (!panelDragging) return;
            if (screen == null || dragController == null)
            {
                panelDragging = false;
                dragController = null;
                return;
            }
            Transform anchor = dragController.viewAnchorTransform;
            if (anchor == null)
            {
                EndPanelDrag();
                return;
            }
            Transform screenT = screen.transform;
            Vector3 anchorPos = anchor.position;
            Quaternion anchorRot = anchor.rotation;
            Vector3 targetPos = anchorPos + anchorRot * grabOffset;
            Quaternion targetRot = anchorRot * grabRot;
            float dt = Time.unscaledDeltaTime;
            float posT = 10f * dt;
            if (posT > 1f) posT = 1f;
            float rotT = 5f * dt;
            if (rotT > 1f) rotT = 1f;
            screenT.SetPositionAndRotation(Vector3.Lerp(screenT.position, targetPos, posT),
                                           Quaternion.Lerp(screenT.rotation, targetRot, rotT));
        }
    }

    // Runs every frame for the whole game: panel updates, download polling and watcher.
    public class Runner : MonoBehaviour
    {
        void Update()
        {
            Plugin.TryRegisterSettingsMenu();
            LyricPanel.Tick();
        }
    }

    // Sits on the panel background and starts a grab when the player presses it.
    public class PanelGrabber : MonoBehaviour, IPointerDownHandler, IPointerUpHandler
    {
        public void OnPointerDown(PointerEventData eventData)
        {
            LyricPanel.BeginPanelDrag();
        }

        public void OnPointerUp(PointerEventData eventData)
        {
            LyricPanel.EndPanelDrag();
        }
    }

    // Sits on the preview waveform bar and drags the selected start time.
    public class PreviewBarGrabber : MonoBehaviour, IPointerDownHandler, IDragHandler, IPointerUpHandler
    {
        public void OnPointerDown(PointerEventData eventData)
        {
            LyricPanel.BeginBarDrag(eventData);
        }

        public void OnDrag(PointerEventData eventData)
        {
            LyricPanel.UpdateBarDrag(eventData);
        }

        public void OnPointerUp(PointerEventData eventData)
        {
            LyricPanel.EndBarDrag(eventData);
        }
    }

    // Sits on a clickable lyric row.
    public class RowClick : MonoBehaviour, IPointerClickHandler
    {
        public Action onClick;

        public void OnPointerClick(PointerEventData eventData)
        {
            onClick?.Invoke();
        }
    }
}
