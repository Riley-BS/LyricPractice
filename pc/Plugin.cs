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

        [Init]
        public Plugin(IPALogger logger)
        {
            Log = logger;
            Log.Info("LyricPractice initializing");
        }

        [OnStart]
        public void OnApplicationStart()
        {
            try
            {
                Settings = ModSettings.Load();
                LyricPanel.Init(Settings);
                Harmony = new Harmony("Riley-BS.LyricPractice");
                Harmony.PatchAll(Assembly.GetExecutingAssembly());

                var go = new GameObject("LyricPracticeRunner");
                UnityEngine.Object.DontDestroyOnLoad(go);
                go.AddComponent<Runner>();
                Log.Info("LyricPractice started");
            }
            catch (Exception e)
            {
                Log.Error("LyricPractice start failed: " + e);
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
        static float nextSettingsTry = 0f;
        static SettingsHost settingsHost;

        public static void TryRegisterSettingsMenu()
        {
            if (settingsRegistered) return;
            if (Time.unscaledTime < nextSettingsTry) return;
            nextSettingsTry = Time.unscaledTime + 1f;
            try
            {
                settingsHost = new SettingsHost();
                BeatSaberMarkupLanguage.Settings.BSMLSettings.Instance.AddSettingsMenu(
                    "LyricPractice", "LyricPractice.UI.settings.bsml", settingsHost);
                settingsRegistered = true;
                Log?.Info("Settings menu registered");
            }
            catch (InvalidOperationException)
            {
                // BSML is not ready yet (main menu still loading). Retry later.
            }
            catch (Exception e)
            {
                if (!settingsErrorLogged)
                {
                    settingsErrorLogged = true;
                    Log?.Warn("Could not register settings menu: " + e);
                }
            }
        }
    }

    // Practice menu opened: list the song's lyrics beside the practice setup screen.
    [HarmonyPatch(typeof(PracticeViewController), "DidActivate")]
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
    [HarmonyPatch(typeof(PracticeViewController), "DidDeactivate")]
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
