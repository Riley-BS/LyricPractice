using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using BeatSaberMarkupLanguage;
using BeatSaberMarkupLanguage.FloatingScreen;
using HMUI;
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

        // Wraps player text in a TMP noparse block so '<' or '>' in lyrics and song
        // names show as normal text and do not change the text style.
        static string NoParse(string text)
        {
            if (string.IsNullOrEmpty(text)) return "";
            return "<noparse>" + text.Replace("</noparse>", "<\\/noparse>") + "</noparse>";
        }

        static string TruncateText(string s, int maxChars)
        {
            if (string.IsNullOrEmpty(s) || s.Length <= maxChars) return s ?? "";
            int cut = maxChars;
            if (cut > 0 && char.IsHighSurrogate(s[cut - 1])) cut--;
            return s.Substring(0, cut);
        }

        static bool IsFinite(float f) => !float.IsNaN(f) && !float.IsInfinity(f);

        static bool IsFinite(Vector3 v) => IsFinite(v.x) && IsFinite(v.y) && IsFinite(v.z);

        static bool IsFinite(Quaternion q) => IsFinite(q.x) && IsFinite(q.y) && IsFinite(q.z) && IsFinite(q.w);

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

        static bool panelTriggerSeen = false;

        // Free bar drag state: follows the controller ray every frame.
        static bool barDragging = false;
        static VRController barController;
        static bool barTriggerSeen = false;
        static float barDragStart = 0f;

        static float lastWatchTime = -100f;
        static float lastDeactivateTime = -100f;
        static float lastNoMenuTime = -100f;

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
            lastDeactivateTime = Time.unscaledTime;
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

        static PracticeViewController FindActivePracticeController()
        {
            var all = Resources.FindObjectsOfTypeAll<PracticeViewController>();
            if (all == null) return null;
            for (int i = 0; i < all.Length; i++)
            {
                var c = all[i];
                if (c == null) continue;
                var go = c.gameObject;
                if (go == null || !go.activeInHierarchy || !c.isActiveAndEnabled) continue;
                return c;
            }
            return null;
        }

        static void WatchPracticeMenu()
        {
            if (settings == null) return;
            float now = Time.unscaledTime;
            if (now - lastWatchTime < 0.25f) return;
            lastWatchTime = now;

            // Do not depend only on the Harmony hooks: find an active practice menu
            // controller here too. This also opens the panel when DidActivate ran
            // before the song level or practice settings were ready.
            var activeController = FindActivePracticeController();
            if (activeController != null)
            {
                lastController = activeController;
                practiceMenuActive = true;
                lastNoMenuTime = -100f;
            }
            else if (lastNoMenuTime < 0f)
            {
                lastNoMenuTime = now;
            }

            if (!settings.enabled)
            {
                if (screen != null) Hide();
                return;
            }
            if (screen != null && (!practiceMenuActive || thisController == null))
            {
                Plugin.Log?.Info("Practice watcher: closing the lyrics panel");
                Hide();
                return;
            }
            // No active practice menu for a while: close the panel even if a hook
            // was skipped somehow.
            if (screen != null && activeController == null && now - lastNoMenuTime > 1.5f)
            {
                Plugin.Log?.Info("Practice watcher: practice menu is gone, closing the lyrics panel");
                practiceMenuActive = false;
                Hide();
                return;
            }
            if (screen != null) return;
            if (!practiceMenuActive) return;
            var controller = activeController != null ? activeController : lastController;
            if (controller == null) return;
            var go = controller.gameObject;
            if (go == null || !go.activeInHierarchy) return;
            if (controller._beatmapLevel == null || controller._practiceSettings == null) return;
            if (activeController == null && now - lastDeactivateTime < 1.0f) return;
            Plugin.Log?.Info("Practice watcher: practice menu is active, opening the lyrics panel");
            OpenForController(controller);
        }

        // True when all four corners of the panel are inside a 40 degree cone in
        // front of the camera. Used to keep the panel on screen.
        static bool PanelInView(Vector3 pos, Quaternion rot, Camera camera, float halfW, float halfH)
        {
            if (camera == null) return false;
            Transform ct = camera.transform;
            Vector3 camPos = ct.position;
            Vector3 fwd = ct.forward, right = ct.right, up = ct.up;
            for (int sx = -1; sx <= 1; sx += 2)
            {
                for (int sy = -1; sy <= 1; sy += 2)
                {
                    Vector3 corner = pos + rot * new Vector3(sx * halfW, sy * halfH, 0f);
                    Vector3 d = corner - camPos;
                    float depth = Vector3.Dot(d, fwd);
                    if (depth < 0.4f) return false;
                    float tx = Mathf.Abs(Vector3.Dot(d, right)) / depth;
                    float ty = Mathf.Abs(Vector3.Dot(d, up)) / depth;
                    if (tx > 0.84f || ty > 0.84f) return false;
                }
            }
            return true;
        }

        static bool IsUsableCamera(Camera c)
        {
            return c != null && c.isActiveAndEnabled && c.targetTexture == null &&
                   c.gameObject != null && c.gameObject.activeInHierarchy;
        }

        // Finds the camera that the player sees through. The VR eye camera wins over
        // other cameras (menu, screenshots, desktop view).
        static Camera FindPlayerCamera()
        {
            var all = Camera.allCameras;
            if (all != null)
            {
                for (int i = 0; i < all.Length; i++)
                {
                    var c = all[i];
                    if (IsUsableCamera(c) && c.stereoTargetEye == StereoTargetEyeMask.Both) return c;
                }
                for (int i = 0; i < all.Length; i++)
                {
                    var c = all[i];
                    if (IsUsableCamera(c) && c.stereoTargetEye != StereoTargetEyeMask.None) return c;
                }
            }
            var main = Camera.main;
            if (IsUsableCamera(main)) return main;
            if (all != null)
            {
                for (int i = 0; i < all.Length; i++)
                {
                    var c = all[i];
                    if (IsUsableCamera(c) && c.name != null && c.name.IndexOf("Main", StringComparison.OrdinalIgnoreCase) >= 0) return c;
                }
                for (int i = 0; i < all.Length; i++)
                {
                    if (IsUsableCamera(all[i])) return all[i];
                }
            }
            var found = Resources.FindObjectsOfTypeAll<Camera>();
            if (found != null)
            {
                for (int i = 0; i < found.Length; i++)
                {
                    var c = found[i];
                    if (IsUsableCamera(c) && c.stereoTargetEye != StereoTargetEyeMask.None) return c;
                }
            }
            return null;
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
            return (selected ? ">  " : "   ") + "<color=#" + HexColor(Dim(ColorTime)) + ">" + LyricsUtil.FormatTime(time) + "</color>   " + NoParse(plain);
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
            try
            {
                ShowCore(songName, songAuthor, lines, hasLyrics, folder, controller);
            }
            catch (Exception e)
            {
                // Do not leave a half-built panel behind: reset everything so the
                // watcher can open it again on a later frame.
                Plugin.Log?.Error("Could not build the lyrics panel: " + e);
                try { Hide(); } catch { }
            }
        }

        static bool SavedPoseUsable(Vector3 pos, Quaternion rot, Camera camera)
        {
            if (!IsFinite(pos) || !IsFinite(rot)) return false;
            if (camera == null) return true;
            Vector3 d = pos - camera.transform.position;
            float depth = Vector3.Dot(d, camera.transform.forward);
            float dist = d.magnitude;
            return depth > 0.2f && dist > 0.25f && dist < 9f;
        }

        static void ShowCore(string songName, string songAuthor, List<LyricLine> lines, bool hasLyrics, string folder, PracticeViewController controller)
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

            // Put the panel in the player's view. A saved position (after the user
            // drags it) wins. Otherwise try beside the practice menu, and fall back
            // to a fixed spot in front of the player's camera. Every automatic spot
            // is checked to be inside the view so the panel can not be off-screen.
            float panelHalfW = ScreenWidth * 0.01f * settings.scale;
            float panelHalfH = ScreenHeight * 0.01f * settings.scale;
            Camera camera = FindPlayerCamera();
            Vector3 camPos = camera != null ? camera.transform.position : Vector3.zero;
            Vector3 camFwd = camera != null ? camera.transform.forward : Vector3.forward;
            Vector3 camRight = camera != null ? camera.transform.right : Vector3.right;
            float camYaw = camera != null ? camera.transform.rotation.eulerAngles.y : 0f;

            Vector3 position = new Vector3(1.35f, 1.95f, 1.75f);
            Quaternion rotation = Quaternion.identity;
            bool placed = false;
            string placeSource = "default";
            if (settings.moved)
            {
                Vector3 savedPos = new Vector3(settings.posX, settings.posY, settings.posZ);
                Quaternion savedRot = Quaternion.Euler(settings.rotX, settings.rotY, settings.rotZ);
                if (SavedPoseUsable(savedPos, savedRot, camera))
                {
                    position = savedPos;
                    rotation = savedRot;
                    placed = true;
                    placeSource = "saved";
                }
                else
                {
                    Plugin.Log?.Warn("Saved panel position is not usable, using auto placement");
                }
            }
            if (!placed && controller != null && camera != null)
            {
                Transform vcTransform = controller.transform;
                if (vcTransform != null)
                {
                    Vector3 vcPos = vcTransform.position;
                    Vector3 vcFwd = vcTransform.forward;
                    Vector3 vcRight = vcTransform.right;
                    Vector3 toMenu = vcPos - camPos;
                    float menuDist = toMenu.magnitude;
                    // Only trust the practice menu transform when it sits in front of
                    // the player, faces the player and its right side matches the
                    // player's right side. Other setups fall back to the camera spot.
                    bool menuOk = menuDist > 0.4f && menuDist < 8f &&
                                  Vector3.Dot(toMenu, camFwd) > 0.35f &&
                                  Vector3.Dot(vcFwd, camFwd) > 0.25f &&
                                  Vector3.Dot(vcRight, camRight) > 0.25f;
                    if (menuOk)
                    {
                        float worldWidth = 0f;
                        var vcRect = vcTransform.GetComponent<RectTransform>();
                        if (vcRect != null)
                        {
                            Vector3 scale = vcRect.lossyScale;
                            worldWidth = Mathf.Abs(vcRect.rect.width * scale.x);
                        }
                        bool widthOk = worldWidth > 0.5f && worldWidth < 12f;
                        if (!widthOk) worldWidth = 3.2f;
                        float side = worldWidth * 0.36f;
                        if (side < 1.3f) side = 1.3f;
                        if (side > 2.1f) side = 2.1f;
                        // Level angle facing the player, beside the menu and a little
                        // closer to the player so the lyrics are easy to read.
                        Quaternion besideRot = Quaternion.Euler(0f, camYaw, 0f);
                        Vector3 besidePos = vcPos + camRight * side - camFwd * 0.55f;
                        if (PanelInView(besidePos, besideRot, camera, panelHalfW, panelHalfH))
                        {
                            position = besidePos;
                            rotation = besideRot;
                            placed = true;
                            placeSource = "beside menu";
                            Plugin.Log?.Info("Panel beside menu: vc=(" + vcPos.x.ToString("0.00") + "," + vcPos.y.ToString("0.00") + "," +
                                             vcPos.z.ToString("0.00") + ") width=" + worldWidth.ToString("0.00") + " widthOk=" + widthOk +
                                             " side=" + side.ToString("0.00") + " panel=(" + position.x.ToString("0.00") + "," +
                                             position.y.ToString("0.00") + "," + position.z.ToString("0.00") + ")");
                        }
                        else
                        {
                            Plugin.Log?.Info("Panel beside menu is outside the view, using the camera spot");
                        }
                    }
                }
            }
            if (!placed)
            {
                if (camera != null)
                {
                    // In front of the player, level (yaw only), right of center.
                    rotation = Quaternion.Euler(0f, camYaw, 0f);
                    position = camPos + camFwd * 2.2f + camRight * 0.75f;
                    placed = PanelInView(position, rotation, camera, panelHalfW, panelHalfH);
                    if (!placed)
                    {
                        // Closer to the center if the first spot is outside the view.
                        position = camPos + camFwd * 2.2f + camRight * 0.35f;
                        placed = PanelInView(position, rotation, camera, panelHalfW, panelHalfH);
                    }
                    if (!placed)
                    {
                        position = camPos + camFwd * 2.6f;
                        rotation = Quaternion.Euler(0f, camYaw, 0f);
                    }
                    placeSource = "camera";
                }
                else
                {
                    // Last fallback: fixed spot in front (same as the Quest version).
                    position = new Vector3(1.35f, 1.95f, 1.75f);
                    rotation = Quaternion.identity;
                    placeSource = "fixed";
                }
            }
            Plugin.Log?.Info("Panel placement (" + placeSource + "): pos=(" + position.x.ToString("0.00") + "," +
                             position.y.ToString("0.00") + "," + position.z.ToString("0.00") + ") rot=(" +
                             rotation.eulerAngles.x.ToString("0") + "," + rotation.eulerAngles.y.ToString("0") + "," +
                             rotation.eulerAngles.z.ToString("0") + ") scale=" + settings.scale.ToString("0.00") +
                             " camera=" + (camera != null ? camera.name : "none"));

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
            if (songLine.Length > 24) songLine = TruncateText(songLine, 21) + "...";
            songText = CreateText(screenTransform, NoParse(songLine), 3.7f, new Vector2(0f, 28.8f), new Vector2(88f, 4.8f),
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
                        AddRow(content, "   " + NoParse(FlattenText(line.text)), 4.2f, ColorMuted, false, 0f, "");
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
            float waveBright = Brightness * 0.66f;
            barRaw.color = new Color(waveBright, waveBright, waveBright, 1f);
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
            panelTriggerSeen = false;
            barDragging = false;
            barController = null;
            barTriggerSeen = false;
            barDragStart = 0f;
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
            // CurvedTextMeshPro draws correctly on the curved floating screen canvas.
            var tmp = rt.gameObject.AddComponent<CurvedTextMeshPro>();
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
            // Animate at 20 frames per second while a preview plays, and at 4 frames
            // per second when idle, to save CPU and battery.
            float redrawInterval = previewPlaying ? 0.05f : 0.25f;
            if (waveTexture != null && wave.Ready && now - waveRedrawLast >= redrawInterval)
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
                try { req.Abort(); } catch { }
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
            UnityWebRequest req = null;
            try
            {
                req = UnityWebRequest.Get(url);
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
                // Clear the state, otherwise every later click would return early
                // because 'downloading' stayed true.
                if (req != null)
                {
                    try { req.Abort(); } catch { }
                    try { req.Dispose(); } catch { }
                }
                if (request == req) request = null;
                downloading = false;
                SetStatus("Could not start the download.");
                Plugin.Log?.Warn("Download start failed: " + e.Message);
            }
        }

        static void PollDownload()
        {
            if (!downloading || request == null) return;
            var req = request;
            bool done;
            try { done = req.isDone; } catch { done = true; }
            if (!done) return;

            bool ok = false;
            string body = null;
            try
            {
                ok = req.result == UnityWebRequest.Result.Success;
                if (ok && req.downloadHandler != null) body = req.downloadHandler.text;
            }
            catch (Exception e)
            {
                ok = false;
                Plugin.Log?.Warn("Download result read failed: " + e.Message);
            }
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
            barDragStart = Time.unscaledTime;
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
            // Safety: if no trigger press is seen shortly after the pointer down,
            // stop the free drag so it cannot stay active by itself.
            if (!barTriggerSeen && Time.unscaledTime - barDragStart > 0.4f)
            {
                barDragging = false;
                barController = null;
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
            barDragStart = 0f;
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
            panelTriggerSeen = vrController.triggerValue > 0.5f;
            Plugin.Log?.Info("Panel grab started");
        }

        public static void EndPanelDrag()
        {
            if (!panelDragging) return;
            panelDragging = false;
            dragController = null;
            panelTriggerSeen = false;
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
                panelTriggerSeen = false;
                return;
            }
            float trigger = dragController.triggerValue;
            if (trigger > 0.5f) panelTriggerSeen = true;
            if (panelTriggerSeen && trigger < 0.15f)
            {
                // The trigger was released but the pointer-up event was missed.
                EndPanelDrag();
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
            try { Plugin.TryRegisterSettingsMenu(); }
            catch (Exception e) { Plugin.Log?.Error("Settings menu check failed: " + e); }
            try { LyricPanel.Tick(); }
            catch (Exception e) { Plugin.Log?.Error("Runner update failed: " + e); }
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
