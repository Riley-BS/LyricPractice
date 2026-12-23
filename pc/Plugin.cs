using System;
using System.Reflection;
using HarmonyLib;
using IPA;
using UnityEngine;
using IPALogger = IPA.Logging.Logger;

namespace LyricPractice
{
    [Plugin(RuntimeOptions.SingleStartInit)]
    public class Plugin
    {
        internal static IPALogger Log { get; private set; }
        internal static Harmony Harmony { get; private set; }
        internal static ModSettings Settings { get; private set; }
        // True when the Harmony patches applied without an error. The panel can still
        // open without them (the practice menu watcher finds the menu by itself).
        internal static bool PatchesApplied { get; private set; }

        [Init]
        public Plugin(IPALogger logger)
        {
            Log = logger;
            Log.Info("LyricPractice initializing");
        }

        [OnStart]
        public void OnApplicationStart()
        {
            // Every start step has its own try/catch: a failure in one step must not
            // stop the per-frame runner, because the runner also registers the
            // settings tab and opens the panel.
            Log.Info("LyricPractice starting (game " + Application.version + ")");

            try
            {
                Settings = ModSettings.Load();
            }
            catch (Exception e)
            {
                Log.Error("Could not load settings, using defaults: " + e);
            }
            if (Settings == null) Settings = new ModSettings();

            try
            {
                LyricPanel.Init(Settings);
            }
            catch (Exception e)
            {
                Log.Error("LyricPanel.Init failed: " + e);
            }

            try
            {
                Harmony = new Harmony("Riley-BS.LyricPractice");
                Harmony.PatchAll(Assembly.GetExecutingAssembly());
                PatchesApplied = true;
                Log.Info("Harmony patches applied");
            }
            catch (Exception e)
            {
                Log.Error("Harmony patch failed, the panel watcher will open the panel without hooks: " + e);
            }

            try
            {
                var go = new GameObject("LyricPracticeRunner");
                UnityEngine.Object.DontDestroyOnLoad(go);
                go.AddComponent<Runner>();
                Log.Info("LyricPractice started");
            }
            catch (Exception e)
            {
                Log.Error("Could not start the LyricPractice runner: " + e);
            }
        }

        [OnExit]
        public void OnApplicationQuit()
        {
            try { Harmony?.UnpatchSelf(); } catch { }
        }

        // BSML services exist only after the main menu loads, so the settings tab is
        // registered from the per-frame runner as soon as BSMLSettings can be resolved.
        static bool settingsRegistered = false;
        static bool settingsErrorLogged = false;
        static float nextSettingsTry = -1f;
        static SettingsHost settingsHost;

        public static void TryRegisterSettingsMenu()
        {
            if (settingsRegistered) return;
            float now = Time.unscaledTime;
            if (nextSettingsTry >= 0f && now < nextSettingsTry) return;
            nextSettingsTry = now + 0.5f;
            try
            {
                if (settingsHost == null) settingsHost = new SettingsHost();
                var bsmlSettings = BeatSaberMarkupLanguage.Settings.BSMLSettings.Instance;
                if (bsmlSettings == null) return;
                bsmlSettings.AddSettingsMenu("LyricPractice", "LyricPractice.UI.settings.bsml", settingsHost);
                settingsRegistered = true;
                Log?.Info("Settings menu registered");
            }
            catch (Exception e)
            {
                // BSML may not be ready yet (main menu still loading, or BSML is
                // missing). Keep the runner alive and try again on a later frame.
                if (!settingsErrorLogged)
                {
                    settingsErrorLogged = true;
                    Log?.Warn("Could not register settings menu yet: " + e.Message);
                }
            }
        }
    }

    // Practice menu opened: list the song's lyrics beside the practice setup screen.
    [HarmonyPatch(typeof(PracticeViewController), "DidActivate", new Type[] { typeof(bool), typeof(bool), typeof(bool) })]
    internal static class PracticeActivatePatch
    {
        [HarmonyPostfix]
        private static void Postfix(PracticeViewController __instance)
        {
            try { LyricPanel.OnPracticeActivated(__instance); }
            catch (Exception e) { Plugin.Log?.Error("DidActivate patch: " + e); }
        }
    }

    // Practice menu closed: remove the lyrics panel.
    [HarmonyPatch(typeof(PracticeViewController), "DidDeactivate", new Type[] { typeof(bool), typeof(bool) })]
    internal static class PracticeDeactivatePatch
    {
        [HarmonyPostfix]
        private static void Postfix(PracticeViewController __instance)
        {
            try { LyricPanel.OnPracticeDeactivated(__instance); }
            catch (Exception e) { Plugin.Log?.Error("DidDeactivate patch: " + e); }
        }
    }
}
