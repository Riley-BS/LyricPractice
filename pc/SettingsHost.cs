using BeatSaberMarkupLanguage.Attributes;
using TMPro;

namespace LyricPractice
{
    // Host object for the BSML settings tab (UI/settings.bsml).
    public class SettingsHost
    {
        [UIComponent("infoText")]
        private TextMeshProUGUI infoText = null;

        [UIAction("#post-parse")]
        public void PostParse()
        {
            RefreshInfo();
        }

        [UIAction("toggleEnabled")]
        public void ToggleEnabled()
        {
            LyricPanel.ToggleEnabledSetting();
            RefreshInfo();
        }

        [UIAction("bigger")]
        public void Bigger()
        {
            LyricPanel.ScaleSetting(0.1f);
            RefreshInfo();
        }

        [UIAction("smaller")]
        public void Smaller()
        {
            LyricPanel.ScaleSetting(-0.1f);
            RefreshInfo();
        }

        [UIAction("brighter")]
        public void Brighter()
        {
            LyricPanel.BrightnessSetting(0.05f);
            RefreshInfo();
        }

        [UIAction("dimmer")]
        public void Dimmer()
        {
            LyricPanel.BrightnessSetting(-0.05f);
            RefreshInfo();
        }

        [UIAction("resetPos")]
        public void ResetPos()
        {
            LyricPanel.ResetPositionSetting();
            RefreshInfo();
        }

        private void RefreshInfo()
        {
            if (infoText != null) infoText.text = LyricPanel.SettingsSummary();
        }
    }
}
