using System;
using System.Globalization;
using System.IO;
using UnityEngine;

namespace LyricPractice
{
    public static class ModPaths
    {
        public static string DataPath => Application.dataPath;
        public static string GameRoot => Path.GetDirectoryName(Application.dataPath);
        public static string ModDir => Path.Combine(GameRoot, "UserData", "LyricPractice");
        public static string SettingsPath => Path.Combine(ModDir, "settings.txt");

        // Custom level folders on PC: Beat Saber_Data/CustomLevels, its WIP pair, and the
        // game root copies some installs use.
        public static string[] LevelRoots()
        {
            string data = Application.dataPath;
            string root = Path.GetDirectoryName(data);
            return new[]
            {
                Path.Combine(data, "CustomLevels"),
                Path.Combine(data, "CustomWIPLevels"),
                Path.Combine(root, "CustomLevels"),
                Path.Combine(root, "CustomWIPLevels"),
            };
        }
    }

    public class ModSettings
    {
        public bool enabled = true;
        public float scale = 1.0f;
        public float brightness = 0.75f;
        public bool moved = false;
        public float posX = 0f, posY = 0f, posZ = 0f;
        public float rotX = 0f, rotY = 0f, rotZ = 0f;

        public static ModSettings Load()
        {
            var s = new ModSettings();
            try
            {
                if (!File.Exists(ModPaths.SettingsPath)) return s;
                foreach (var line in File.ReadAllLines(ModPaths.SettingsPath))
                {
                    int eq = line.IndexOf('=');
                    if (eq < 0) continue;
                    string key = line.Substring(0, eq);
                    string value = line.Substring(eq + 1);
                    float f;
                    switch (key)
                    {
                        case "enabled":
                            s.enabled = value.Length > 0 && value[0] != '0';
                            break;
                        case "scale":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.scale = f;
                            break;
                        case "brightness":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.brightness = f;
                            break;
                        case "moved":
                            s.moved = value.Length > 0 && value[0] != '0';
                            break;
                        case "posX":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.posX = f;
                            break;
                        case "posY":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.posY = f;
                            break;
                        case "posZ":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.posZ = f;
                            break;
                        case "rotX":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.rotX = f;
                            break;
                        case "rotY":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.rotY = f;
                            break;
                        case "rotZ":
                            if (float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) s.rotZ = f;
                            break;
                    }
                }
            }
            catch (Exception e)
            {
                Plugin.Log?.Warn("Could not load settings: " + e.Message);
            }
            if (s.scale < 0.4f) s.scale = 0.4f;
            if (s.scale > 2.0f) s.scale = 2.0f;
            if (s.brightness < 0.4f) s.brightness = 0.4f;
            if (s.brightness > 1.0f) s.brightness = 1.0f;
            Plugin.Log?.Info("Loaded settings: enabled=" + s.enabled + ", scale=" + s.scale.ToString("0.00", CultureInfo.InvariantCulture) + ", brightness=" + s.brightness.ToString("0.00", CultureInfo.InvariantCulture) + ", moved=" + s.moved);
            return s;
        }

        public void Save()
        {
            try
            {
                Directory.CreateDirectory(ModPaths.ModDir);
                var inv = CultureInfo.InvariantCulture;
                File.WriteAllText(ModPaths.SettingsPath,
                    "enabled=" + (enabled ? 1 : 0) + "\n" +
                    "scale=" + scale.ToString("R", inv) + "\n" +
                    "brightness=" + brightness.ToString("R", inv) + "\n" +
                    "moved=" + (moved ? 1 : 0) + "\n" +
                    "posX=" + posX.ToString("R", inv) + "\n" +
                    "posY=" + posY.ToString("R", inv) + "\n" +
                    "posZ=" + posZ.ToString("R", inv) + "\n" +
                    "rotX=" + rotX.ToString("R", inv) + "\n" +
                    "rotY=" + rotY.ToString("R", inv) + "\n" +
                    "rotZ=" + rotZ.ToString("R", inv) + "\n");
            }
            catch (Exception e)
            {
                Plugin.Log?.Warn("Could not save settings: " + e.Message);
            }
        }
    }
}
