#include "panel.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "main.hpp"
#include "preview_audio.hpp"

#include "custom-types/shared/macros.hpp"

#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/FloatingScreen/FloatingScreen.hpp"
#include "bsml/shared/BSML/Components/ExternalComponents.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "bsml/shared/BSML-Lite/Creation/Buttons.hpp"
#include "TMPro/TMP_Text.hpp"
#include "TMPro/TextMeshProUGUI.hpp"
#include "HMUI/ImageView.hpp"
#include "HMUI/TextSlider.hpp"
#include "HMUI/TimeSlider.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/UI/ColorBlock.hpp"
#include "bsml/shared/BSML-Lite/Creation/Layout.hpp"
#include "bsml/shared/BSML-Lite/Creation/Text.hpp"
#include "bsml/shared/BSML-Lite/Creation/Settings.hpp"
#include "HMUI/CurvedTextMeshPro.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"
#include "UnityEngine/UI/Button.hpp"
#include "UnityEngine/UI/VerticalLayoutGroup.hpp"
#include "UnityEngine/Networking/DownloadHandler.hpp"
#include "UnityEngine/Networking/UnityWebRequest.hpp"
#include "UnityEngine/FilterMode.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/TextureFormat.hpp"
#include "UnityEngine/TextureWrapMode.hpp"
#include "UnityEngine/UI/RawImage.hpp"
#include "UnityEngine/EventSystems/EventSystem.hpp"
#include "UnityEngine/EventSystems/IEventSystemHandler.hpp"
#include "UnityEngine/EventSystems/IPointerDownHandler.hpp"
#include "UnityEngine/EventSystems/IPointerUpHandler.hpp"
#include "UnityEngine/EventSystems/PointerEventData.hpp"
#include "UnityEngine/EventSystems/IDragHandler.hpp"
#include "UnityEngine/RectTransformUtility.hpp"
#include "UnityEngine/Rect.hpp"
#include "UnityEngine/UI/ContentSizeFitter.hpp"
#include "UnityEngine/UI/LayoutElement.hpp"
#include "GlobalNamespace/SongPreviewPlayer.hpp"
#include "GlobalNamespace/VRController.hpp"
#include "UnityEngine/AudioClip.hpp"
#include "VRUIControls/VRInputModule.hpp"
#include "VRUIControls/VRPointer.hpp"

#include "GlobalNamespace/PracticeSettings.hpp"
#include "GlobalNamespace/PracticeViewController.hpp"
#include "HMUI/RangeValuesTextSlider.hpp"
#include "HMUI/ViewController.hpp"

// Called every frame by the panel object while the practice lyrics panel exists.
DECLARE_CLASS_CODEGEN(LyricPractice, DownloadPoller, UnityEngine::MonoBehaviour) {
public:
    DECLARE_INSTANCE_METHOD(void, Update);
    DECLARE_DEFAULT_CTOR();
};

DEFINE_TYPE(LyricPractice, DownloadPoller);

namespace lyricpractice {
void beginPanelDrag();
void endPanelDrag();
void updatePanelDrag();
void beginBarDrag(UnityEngine::EventSystems::PointerEventData* eventData);
void updateBarDrag(UnityEngine::EventSystems::PointerEventData* eventData);
void updateBarDragFromRay();
void endBarDrag(UnityEngine::EventSystems::PointerEventData* eventData);
void watchPracticeMenu();
}

void LyricPractice::DownloadPoller::Update() {
    try {
        lyricpractice::updatePanelDrag();
        lyricpractice::updateBarDragFromRay();
        lyricpractice::pollLyricsDownload();
    } catch (...) {
        // Never let a C++ exception escape into Unity's Update callback.
    }
}

// Sits on the panel background and starts a grab when the player presses it.
DECLARE_CLASS_CODEGEN_INTERFACES(LyricPractice, PanelGrabber, UnityEngine::MonoBehaviour,
                                 UnityEngine::EventSystems::IPointerDownHandler*,
                                 UnityEngine::EventSystems::IPointerUpHandler*,
                                 UnityEngine::EventSystems::IEventSystemHandler*) {
public:
    DECLARE_OVERRIDE_METHOD_MATCH(void, OnPointerDown, &::UnityEngine::EventSystems::IPointerDownHandler::OnPointerDown,
                                  UnityEngine::EventSystems::PointerEventData* eventData);
    DECLARE_OVERRIDE_METHOD_MATCH(void, OnPointerUp, &::UnityEngine::EventSystems::IPointerUpHandler::OnPointerUp,
                                  UnityEngine::EventSystems::PointerEventData* eventData);
    DECLARE_DEFAULT_CTOR();
};

DEFINE_TYPE(LyricPractice, PanelGrabber);

void LyricPractice::PanelGrabber::OnPointerDown(UnityEngine::EventSystems::PointerEventData* eventData) {
    lyricpractice::beginPanelDrag();
}

void LyricPractice::PanelGrabber::OnPointerUp(UnityEngine::EventSystems::PointerEventData* eventData) {
    lyricpractice::endPanelDrag();
}

// Sits on the preview waveform bar and drags the selected start time.
DECLARE_CLASS_CODEGEN_INTERFACES(LyricPractice, PreviewBarGrabber, UnityEngine::MonoBehaviour,
                                 UnityEngine::EventSystems::IPointerDownHandler*,
                                 UnityEngine::EventSystems::IDragHandler*,
                                 UnityEngine::EventSystems::IPointerUpHandler*,
                                 UnityEngine::EventSystems::IEventSystemHandler*) {
public:
    DECLARE_OVERRIDE_METHOD_MATCH(void, OnPointerDown, &::UnityEngine::EventSystems::IPointerDownHandler::OnPointerDown,
                                  UnityEngine::EventSystems::PointerEventData* eventData);
    DECLARE_OVERRIDE_METHOD_MATCH(void, OnDrag, &::UnityEngine::EventSystems::IDragHandler::OnDrag,
                                  UnityEngine::EventSystems::PointerEventData* eventData);
    DECLARE_OVERRIDE_METHOD_MATCH(void, OnPointerUp, &::UnityEngine::EventSystems::IPointerUpHandler::OnPointerUp,
                                  UnityEngine::EventSystems::PointerEventData* eventData);
    DECLARE_DEFAULT_CTOR();
};

DEFINE_TYPE(LyricPractice, PreviewBarGrabber);

void LyricPractice::PreviewBarGrabber::OnPointerDown(UnityEngine::EventSystems::PointerEventData* eventData) {
    lyricpractice::beginBarDrag(eventData);
}

void LyricPractice::PreviewBarGrabber::OnDrag(UnityEngine::EventSystems::PointerEventData* eventData) {
    lyricpractice::updateBarDrag(eventData);
}

void LyricPractice::PreviewBarGrabber::OnPointerUp(UnityEngine::EventSystems::PointerEventData* eventData) {
    lyricpractice::endBarDrag(eventData);
}

// Runs for the whole game: brings the lyrics panel back when the practice menu returns after gameplay.
DECLARE_CLASS_CODEGEN(LyricPractice, PracticeWatcher, UnityEngine::MonoBehaviour) {
public:
    DECLARE_INSTANCE_METHOD(void, Update);
    DECLARE_DEFAULT_CTOR();
};

DEFINE_TYPE(LyricPractice, PracticeWatcher);

void LyricPractice::PracticeWatcher::Update() {
    try {
        lyricpractice::watchPracticeMenu();
    } catch (...) {
        // Never let a C++ exception escape into Unity's Update callback.
    }
}

namespace lyricpractice {

namespace {

// SafePtrUnity::ptr() throws when the object is dead. Check first and return null.
template <typename T>
T* alive(SafePtrUnity<T>& ptr) {
    return ptr ? ptr.ptr() : nullptr;
}

SessionInfo gInfo;
bool gActive = false;

SafePtrUnity<BSML::FloatingScreen> gScreen;
bool gPanelVisible = false;
SafePtrUnity<HMUI::CurvedTextMeshPro> gHeaderText;
SafePtrUnity<HMUI::CurvedTextMeshPro> gStatusText;
SafePtr<UnityEngine::Networking::UnityWebRequest> gRequest;
SafePtrUnity<GlobalNamespace::PracticeViewController> gController;
SafePtrUnity<GlobalNamespace::PracticeViewController> gLastController;
SafePtrUnity<UnityEngine::RectTransform> gBarRect;
float gBarLastTarget = -1000.0f;
// Free bar drag state: follows the controller ray every frame.
bool gBarDragging = false;
UnityW<GlobalNamespace::VRController> gBarController;
bool gBarTriggerSeen = false;
float gPreviewNextLogTime = 0.0f;
bool gWatcherCreated = false;
bool gPracticeMenuActive = false;
PracticeMenuOpener gPracticeOpener = nullptr;
float gLastWatchTime = -100.0f;
bool gDownloading = false;

// Panel grab state.
bool gDragging = false;
UnityW<GlobalNamespace::VRController> gDragController;
bool gPanelTriggerSeen = false;
UnityEngine::Vector3 gGrabOffset;
UnityEngine::Quaternion gGrabRot;
float gBarDragStart = 0.0f;

// Beatmap preview data ("map") and its texture.
struct MapNote {
    float time = 0.0f;
    int lane = 0;
    int color = 0; // 0 red, 1 blue, 2 bomb
    int direction = 8; // cut direction 0..7, 8 = any
    int row = 1; // 0 bottom, 1 middle, 2 top
};
struct MapWall {
    float time = 0.0f;
    float duration = 0.0f;
    int x = 0;
    int width = 1;
};
std::vector<MapNote> gMapNotes;
std::vector<MapWall> gMapWalls;
bool gHasMap = false;
float gMapBpm = 0.0f;
float gMapOffset = 0.0f;
float gMapNjs = 0.0f;
std::string gMapPreviewKey;
constexpr int kMapTexW = 128;
constexpr int kMapTexH = 384;
constexpr float kMapWindow = 24.0f;
constexpr int kWaveTexW = 512;
constexpr int kWaveTexH = 120;
// Beat map preview strip at the top of the waveform bar (texture rows).
constexpr int kNoteStripH = 40;
constexpr float kPreviewBandSeconds = 10.0f;
// Detailed beat map screen next to the main panel.
constexpr int kMapDetailW = 192;
constexpr int kMapDetailH = 288;
constexpr float kMapDetailPast = 0.15f;
constexpr float kMapDetailAhead = 3.60f;
constexpr int kMapOverviewW = 256;
constexpr int kMapOverviewH = 24;
SafePtrUnity<BSML::FloatingScreen> gMapScreen;
SafePtrUnity<UnityEngine::Texture2D> gMapDetailTexture;
SafePtrUnity<UnityEngine::Texture2D> gMapOverviewTexture;
SafePtrUnity<HMUI::CurvedTextMeshPro> gMapDetailHeader;
SafePtrUnity<HMUI::CurvedTextMeshPro> gMapDetailInfoText;
float gMapDetailLastTime = -1000.0f;
float gMapScreenSide = 1.0f;
bool gMapScreenActive = false;
SafePtrUnity<UnityEngine::Texture2D> gMapTexture;
SafePtrUnity<UnityEngine::Texture2D> gFrameTexture;
SafePtrUnity<UnityEngine::Texture2D> gLineTexture;
float gWaveAnimPhase = 0.0f;
float gWaveRedrawLast = -100.0f;
SafePtrUnity<HMUI::CurvedTextMeshPro> gMapHeaderText;
SafePtrUnity<HMUI::CurvedTextMeshPro> gMapHintText;
SafePtrUnity<TMPro::TextMeshProUGUI> gPlayButtonLabel;
float gMapCenter = -1000.0f;

// Song preview waveform, decoded from the song audio file in the level folder.
constexpr int kWaveBucketsPerSec = 30;
std::vector<float> gWavePeaks;
void* gWaveDecoder = nullptr;
float gWaveMax = 0.0f;
float gWaveDuration = 0.0f;
bool gWaveActive = false;
bool gWaveReady = false;
bool gWaveFailed = false;
int gWaveTotalBuckets = 0;
int gWaveShownPct = -1;
bool gPreviewPlaying = false;
float gPreviewBaseTime = 0.0f;
float gPreviewRealStart = 0.0f;

std::string gSongName;
std::string gSongAuthor;
std::string gSongFolder;
std::string gAutoDownloadKey;
std::vector<LyricLine> gLines;
bool gHasLyrics = false;
std::string gStatus;

// Saved settings.
struct ModSettings {
    bool enabled = true;
    float scale = 1.0f;
    bool moved = false;
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f;
    float brightness = 0.75f;
    float bgOpacity = 0.97f;
    bool showFrame = true;
    bool showLines = true;
    bool showTitle = true;
    bool showSong = true;
    bool showStatus = true;
    bool showPreview = true;
    bool showMapNotes = true;
    bool showMapScreen = true;
    bool autoLeft = false;
    float autoHeight = 0.0f;
    float autoCloser = 1.25f;
    float fontSize = 4.2f;
    float lineSpacing = 1.0f;
    float lyricOffset = 0.0f;
    float leadIn = 0.0f;
    bool followPreview = true;
    bool timestamps = true;
    bool centerText = false;
    bool boldText = false;
    float waveHeight = 1.0f;
    bool waveAnimate = true;
    float previewBand = 10.0f;
    int waveTheme = 0;
    bool autoDownload = false;
    UnityEngine::Color bgColor0;
    UnityEngine::Color bgColor1;
    UnityEngine::Color lyricColor;
    UnityEngine::Color selectedColor;
    UnityEngine::Color timeColor;
    UnityEngine::Color songColor;
    UnityEngine::Color accentA;
    UnityEngine::Color accentB;

    ModSettings()
        : bgColor0(0.035f, 0.075f, 0.23f, 1.0f),
          bgColor1(0.15f, 0.035f, 0.32f, 1.0f),
          lyricColor(1.0f, 0.90f, 0.55f, 1.0f),
          selectedColor(1.0f, 1.0f, 1.0f, 1.0f),
          timeColor(0.40f, 0.90f, 1.0f, 1.0f),
          songColor(0.92f, 0.95f, 1.0f, 1.0f),
          accentA(0.25f, 0.92f, 1.0f, 1.0f),
          accentB(1.0f, 0.18f, 1.0f, 1.0f) {}
};
ModSettings gSettings;

constexpr const char* kModDataDir = "/sdcard/ModData/com.beatgames.beatsaber/Mods/LyricPractice";
constexpr const char* kSettingsPath = "/sdcard/ModData/com.beatgames.beatsaber/Mods/LyricPractice/settings.txt";
constexpr const char* kDownloadedFileName = "lyrics.lrc";

// Panel geometry (canvas units; the screen is scaled by 0.02 * gSettings.scale).
constexpr float kScreenWidth = 100.0f;
constexpr float kScreenHeight = 80.0f;

const UnityEngine::Color kColorTitle(0.35f, 0.95f, 1.0f, 1.0f);
const UnityEngine::Color kColorSong(0.92f, 0.95f, 1.0f, 1.0f);
const UnityEngine::Color kColorLyric(1.0f, 0.90f, 0.55f, 1.0f);
const UnityEngine::Color kColorSelected(1.0f, 1.0f, 1.0f, 1.0f);
const UnityEngine::Color kColorMuted(0.62f, 0.76f, 0.92f, 1.0f);
const UnityEngine::Color kColorStatus(0.60f, 0.95f, 0.85f, 1.0f);
const UnityEngine::Color kColorHighlight(1.0f, 1.0f, 1.0f, 1.0f);
const UnityEngine::Color kColorTime(0.40f, 0.90f, 1.0f, 1.0f);

float panelBrightness() {
    float b = gSettings.brightness;
    if (b < 0.4f) b = 0.4f;
    if (b > 1.0f) b = 1.0f;
    return b;
}

// Scales a color by the panel brightness. Keep colors below the bloom threshold so
// bloom post-processing and bloom mods do not make the panel too bright or blurry.
UnityEngine::Color dim(UnityEngine::Color c) {
    float b = panelBrightness();
    return UnityEngine::Color(c.r * b, c.g * b, c.b * b, c.a);
}

// RawImage tint for textures (frame, glow lines, waveform bar).
UnityEngine::Color textureTint() {
    float b = panelBrightness();
    return UnityEngine::Color(b, b, b, 1.0f);
}

// Beat Saber's bloom (and GraphicsTweaks Bloom) reads the framebuffer alpha channel
// as glow. Unity's default UI material writes alpha 1 for our opaque textures, so the
// raw images glow white. Use the game's no-glow UI material, which blends the color
// normally but writes no glow alpha.
void useNoGlowMaterial(UnityEngine::UI::RawImage* raw) {
    if (!raw) return;
    auto* material = BSML::Helpers::GetUINoGlowMat();
    if (material) raw->set_material(material);
}

std::string hexColor(UnityEngine::Color c) {
    static const char* digits = "0123456789ABCDEF";
    auto toHex2 = [](int v) {
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        std::string s;
        s.push_back(digits[(v >> 4) & 0xF]);
        s.push_back(digits[v & 0xF]);
        return s;
    };
    return toHex2(static_cast<int>(c.r * 255.0f + 0.5f)) + toHex2(static_cast<int>(c.g * 255.0f + 0.5f)) +
           toHex2(static_cast<int>(c.b * 255.0f + 0.5f));
}

// Clickable lyric rows, so the chosen line can be highlighted.
struct LyricRow {
    SafePtrUnity<BSML::ClickableText> widget;
    float time = 0.0f;
    std::string plain;
};
std::vector<LyricRow> gRows;
int gSelectedRow = -1;
SafePtrUnity<UnityEngine::Transform> gSettingsTabTransform;
SafePtrUnity<UnityEngine::GameObject> gSettingsContainer;

// Wraps player text in a TMP noparse block so '<' or '>' in lyrics and song names
// show as normal text and do not change the text style.
std::string noParse(const std::string& text) {
    const std::string closeTag = "</noparse>";
    std::string safe;
    safe.reserve(text.size());
    size_t pos = 0;
    while (pos < text.size()) {
        size_t found = text.find(closeTag, pos);
        if (found == std::string::npos) {
            safe.append(text, pos, std::string::npos);
            break;
        }
        safe.append(text, pos, found - pos);
        safe += "<\\/noparse>";
        pos = found + closeTag.size();
    }
    return "<noparse>" + safe + "</noparse>";
}

// Cuts UTF-8 text to at most maxBytes without cutting inside a character.
std::string truncateUtf8(const std::string& text, size_t maxBytes) {
    if (text.size() <= maxBytes) return text;
    size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
    return text.substr(0, cut);
}

bool parseSettingFloat(const std::string& value, float& out) {
    if (value.empty()) return false;
    char* end = nullptr;
    float parsed = std::strtof(value.c_str(), &end);
    if (end == value.c_str()) return false;
    while (end && *end != '\0' && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    if (end && *end != '\0') return false;
    if (!std::isfinite(parsed)) return false;
    out = parsed;
    return true;
}

float clampFloat(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool parseHexColor(const std::string& value, UnityEngine::Color& out) {
    size_t start = 0;
    if (value.size() == 7 && value[0] == '#') start = 1;
    if (value.size() - start != 6) return false;
    int parts[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        int hi = hexNibble(value[start + static_cast<size_t>(i) * 2]);
        int lo = hexNibble(value[start + static_cast<size_t>(i) * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        parts[i] = hi * 16 + lo;
    }
    out = UnityEngine::Color(parts[0] / 255.0f, parts[1] / 255.0f, parts[2] / 255.0f, 1.0f);
    return true;
}

std::string rowLabel(const std::string& plain, float time, bool selected) {
    std::string label;
    if (!gSettings.centerText) label = selected ? ">  " : "   ";
    else if (selected) label = "> ";
    if (gSettings.timestamps) {
        label += "<color=#" + hexColor(dim(gSettings.timeColor)) + ">" + formatTime(time) + "</color>   ";
    }
    label += noParse(plain);
    return label;
}

void selectRow(int index) {
    gSelectedRow = index;
    for (size_t i = 0; i < gRows.size(); ++i) {
        auto& row = gRows[i];
        if (!row.widget) continue;
        bool selected = static_cast<int>(i) == index;
        row.widget->set_text(StringW(rowLabel(row.plain, row.time, selected)));
        const UnityEngine::Color color = selected ? gSettings.selectedColor : gSettings.lyricColor;
        row.widget->set_color(dim(color));
        row.widget->set_defaultColor(dim(color));
    }
}

// Highlights the last lyric line whose time is at or before the preview time.
void highlightRowForTime(float time) {
    int best = -1;
    for (size_t i = 0; i < gRows.size(); ++i) {
        if (gRows[i].time <= time + 0.05f) best = static_cast<int>(i);
    }
    if (best != gSelectedRow) selectRow(best);
}

// Replaces line breaks so one cue stays on one line of the list.
std::string flattenText(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '\n' || c == '\r') out += " / ";
        else out.push_back(c);
    }
    return out;
}

void setStatus(const std::string& status) {
    gStatus = status;
    if (gStatusText) {
        gStatusText->set_text(StringW(gStatus));
        gStatusText->set_color(dim(gStatus.empty() ? kColorMuted : kColorStatus));
    }
    if (!gStatus.empty()) PaperLogger.info("Lyrics: {}", gStatus);
}

void saveSettings() {
    std::error_code ec;
    std::filesystem::create_directories(kModDataDir, ec);
    std::ofstream out(kSettingsPath, std::ios::binary | std::ios::trunc);
    if (!out) return;
    auto flag = [](bool v) { return v ? 1 : 0; };
    out << "enabled=" << flag(gSettings.enabled) << '\n';
    out << "scale=" << gSettings.scale << '\n';
    out << "brightness=" << gSettings.brightness << '\n';
    out << "moved=" << flag(gSettings.moved) << '\n';
    out << "posX=" << gSettings.posX << '\n';
    out << "posY=" << gSettings.posY << '\n';
    out << "posZ=" << gSettings.posZ << '\n';
    out << "rotX=" << gSettings.rotX << '\n';
    out << "rotY=" << gSettings.rotY << '\n';
    out << "rotZ=" << gSettings.rotZ << '\n';
    out << "bgOpacity=" << gSettings.bgOpacity << '\n';
    out << "bgColor0=" << hexColor(gSettings.bgColor0) << '\n';
    out << "bgColor1=" << hexColor(gSettings.bgColor1) << '\n';
    out << "showFrame=" << flag(gSettings.showFrame) << '\n';
    out << "showLines=" << flag(gSettings.showLines) << '\n';
    out << "showTitle=" << flag(gSettings.showTitle) << '\n';
    out << "showSong=" << flag(gSettings.showSong) << '\n';
    out << "showStatus=" << flag(gSettings.showStatus) << '\n';
    out << "showPreview=" << flag(gSettings.showPreview) << '\n';
    out << "autoLeft=" << flag(gSettings.autoLeft) << '\n';
    out << "autoHeight=" << gSettings.autoHeight << '\n';
    out << "autoCloser=" << gSettings.autoCloser << '\n';
    out << "fontSize=" << gSettings.fontSize << '\n';
    out << "lineSpacing=" << gSettings.lineSpacing << '\n';
    out << "lyricOffset=" << gSettings.lyricOffset << '\n';
    out << "leadIn=" << gSettings.leadIn << '\n';
    out << "followPreview=" << flag(gSettings.followPreview) << '\n';
    out << "timestamps=" << flag(gSettings.timestamps) << '\n';
    out << "centerText=" << flag(gSettings.centerText) << '\n';
    out << "boldText=" << flag(gSettings.boldText) << '\n';
    out << "waveHeight=" << gSettings.waveHeight << '\n';
    out << "waveAnimate=" << flag(gSettings.waveAnimate) << '\n';
    out << "previewBand=" << gSettings.previewBand << '\n';
    out << "showMapNotes=" << flag(gSettings.showMapNotes) << '\n';
    out << "showMapScreen=" << flag(gSettings.showMapScreen) << '\n';
    out << "waveTheme=" << gSettings.waveTheme << '\n';
    out << "autoDownload=" << flag(gSettings.autoDownload) << '\n';
    out << "lyricColor=" << hexColor(gSettings.lyricColor) << '\n';
    out << "selectedColor=" << hexColor(gSettings.selectedColor) << '\n';
    out << "timeColor=" << hexColor(gSettings.timeColor) << '\n';
    out << "songColor=" << hexColor(gSettings.songColor) << '\n';
    out << "accentA=" << hexColor(gSettings.accentA) << '\n';
    out << "accentB=" << hexColor(gSettings.accentB) << '\n';
}

void savePanelPose() {
    if (!gScreen) return;
    auto transform = gScreen->get_transform();
    auto pos = transform->get_position();
    auto euler = transform->get_rotation().get_eulerAngles();
    gSettings.moved = true;
    gSettings.posX = pos.x;
    gSettings.posY = pos.y;
    gSettings.posZ = pos.z;
    gSettings.rotX = euler.x;
    gSettings.rotY = euler.y;
    gSettings.rotZ = euler.z;
    saveSettings();
    PaperLogger.info("Panel moved to ({:.2f}, {:.2f}, {:.2f})", pos.x, pos.y, pos.z);
}

void applyPanelScale() {
    if (!gScreen) return;
    float s = 0.02f * gSettings.scale;
    gScreen->get_transform()->set_localScale({s, s, s});
}

// Moves the panel closer to or farther from the player, like a scroll wheel.
// The panel stays on the same line from the player's view and keeps its angle.
void adjustPanelDistance(float delta) {
    if (!std::isfinite(delta) || delta == 0.0f) return;
    auto* screen = alive(gScreen);
    if (!screen || !gPanelVisible) return;
    auto screenTransform = screen->get_transform();
    if (!screenTransform) return;
    auto camera = UnityEngine::Camera::get_main();
    if (!camera) return;
    auto cameraTransform = camera->get_transform();
    if (!cameraTransform) return;

    UnityEngine::Vector3 cameraPos = cameraTransform->get_position();
    UnityEngine::Vector3 panelPos = screenTransform->get_position();
    UnityEngine::Vector3 offset = UnityEngine::Vector3::op_Subtraction(panelPos, cameraPos);
    float distance = offset.get_magnitude();
    if (!(distance > 0.05f)) {
        offset = UnityEngine::Vector3::op_Multiply(cameraTransform->get_forward(), 1.25f);
        distance = 1.25f;
    }
    float newDistance = clampFloat(distance + delta, 0.6f, 8.0f, 1.25f);
    char message[64];
    if (std::fabs(newDistance - distance) < 0.001f) {
        std::snprintf(message, sizeof(message), "Panel distance: %.2f m (limit).", distance);
        setStatus(message);
        return;
    }
    UnityEngine::Vector3 nextPos = UnityEngine::Vector3::op_Addition(
        cameraPos, UnityEngine::Vector3::op_Multiply(offset, newDistance / distance));
    screenTransform->set_position(nextPos);
    savePanelPose();
    std::snprintf(message, sizeof(message), "Panel distance: %.2f m.", newDistance);
    setStatus(message);
}

void cancelDownload() {
    if (gRequest) {
        auto* req = gRequest.ptr();
        gRequest = nullptr;
        if (req) {
            try {
                req->Dispose();
            } catch (...) {
            }
        }
    }
    gDownloading = false;
}

void startDownload() {
    if (gDownloading) return;
    if (gSongName.empty()) {
        setStatus("No song selected.");
        return;
    }

    std::string url = buildLrclibSearchUrl(gSongName, gSongAuthor);
    PaperLogger.info("Requesting lyrics: {}", url);

    try {
        auto* request = UnityEngine::Networking::UnityWebRequest::Get(StringW(url));
        if (!request) {
            setStatus("Could not start the download.");
            return;
        }
        request->set_timeout(15);
        gRequest = request;
        gDownloading = true;
        setStatus("Downloading lyrics...");
        request->SendWebRequest();
    } catch (...) {
        cancelDownload();
        setStatus("Could not start the download.");
        PaperLogger.warn("Download start failed");
    }
}

void rebuildPanel(const std::vector<LyricLine>& lines, const std::string& status) {
    // Copy first: the lines can be gLines itself, and showPracticeMenuLyrics clears it.
    std::vector<LyricLine> linesCopy = lines;
    std::string songName = gSongName;
    std::string songAuthor = gSongAuthor;
    std::string folder = gSongFolder;
    auto* controller = alive(gController);
    showPracticeMenuLyrics(songName, songAuthor, linesCopy, true, folder, controller);
    setStatus(status);
}

// Rebuilds the open lyrics panel so a settings change shows at once.
void refreshPanelLive(const std::string& status = "") {
    if (!gPanelVisible) return;
    if (!alive(gController)) return;
    rebuildPanel(gLines, status);
}

std::string readWholeFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

// Reads a file with a size cap so a bad or huge map file cannot use too much memory.
std::string readWholeFileLimited(const std::filesystem::path& path, size_t maxBytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string out;
    char buffer[8192];
    while (in && out.size() < maxBytes) {
        size_t want = std::min(sizeof(buffer), maxBytes - out.size());
        in.read(buffer, static_cast<std::streamsize>(want));
        std::streamsize got = in.gcount();
        if (got <= 0) break;
        out.append(buffer, static_cast<size_t>(got));
    }
    if (out.size() >= maxBytes) return {};
    return out;
}

bool parseNumberAt(std::string_view s, size_t& pos, double& out) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) ++pos;
    size_t start = pos;
    if (pos < s.size() && s[pos] == '-') ++pos;
    bool digits = false;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        ++pos;
        digits = true;
    }
    if (pos < s.size() && s[pos] == '.') {
        ++pos;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
            ++pos;
            digits = true;
        }
    }
    if (!digits) {
        pos = start;
        return false;
    }
    if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
        size_t save = pos;
        ++pos;
        if (pos < s.size() && (s[pos] == '-' || s[pos] == '+')) ++pos;
        size_t expStart = pos;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        if (pos == expStart) pos = save;
    }
    std::string number(s.substr(start, pos - start));
    out = std::strtod(number.c_str(), nullptr);
    return true;
}

bool jsonFieldNumber(std::string_view obj, std::string_view key, double& out) {
    std::string pattern = "\"" + std::string(key) + "\"";
    size_t pos = 0;
    while ((pos = obj.find(pattern, pos)) != std::string_view::npos) {
        size_t p = pos + pattern.size();
        while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\r' || obj[p] == '\n' || obj[p] == '\t')) ++p;
        if (p < obj.size() && obj[p] == ':') {
            ++p;
            if (parseNumberAt(obj, p, out)) return true;
        }
        pos += pattern.size();
    }
    return false;
}

bool jsonFieldString(std::string_view obj, std::string_view key, std::string& out) {
    std::string pattern = "\"" + std::string(key) + "\"";
    size_t pos = 0;
    while ((pos = obj.find(pattern, pos)) != std::string_view::npos) {
        size_t p = pos + pattern.size();
        while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\r' || obj[p] == '\n' || obj[p] == '\t')) ++p;
        if (p < obj.size() && obj[p] == ':') {
            ++p;
            while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\r' || obj[p] == '\n' || obj[p] == '\t')) ++p;
            if (p < obj.size() && obj[p] == '"') {
                ++p;
                out.clear();
                while (p < obj.size() && obj[p] != '"') {
                    if (obj[p] == '\\' && p + 1 < obj.size()) ++p;
                    out.push_back(obj[p]);
                    ++p;
                }
                return true;
            }
        }
        pos += pattern.size();
    }
    return false;
}

// Calls fn for each object inside the JSON array stored under key.
template <typename Fn>
bool forEachJsonObject(std::string_view text, std::string_view key, Fn&& fn) {
    std::string pattern = "\"" + std::string(key) + "\"";
    size_t search = 0;
    while ((search = text.find(pattern, search)) != std::string_view::npos) {
        size_t p = search + pattern.size();
        while (p < text.size() && std::isspace(static_cast<unsigned char>(text[p]))) ++p;
        if (p >= text.size() || text[p] != ':') {
            search += pattern.size();
            continue;
        }
        ++p;
        while (p < text.size() && std::isspace(static_cast<unsigned char>(text[p]))) ++p;
        if (p >= text.size() || text[p] != '[') {
            search += pattern.size();
            continue;
        }
        ++p;
        int count = 0;
        while (p < text.size()) {
            while (p < text.size() && (text[p] == ',' || std::isspace(static_cast<unsigned char>(text[p])))) ++p;
            if (p >= text.size() || text[p] == ']') break;
            if (text[p] != '{') {
                ++p;
                continue;
            }
            size_t objStart = p;
            int depth = 0;
            bool inStr = false, esc = false;
            while (p < text.size()) {
                char c = text[p];
                if (inStr) {
                    if (esc) esc = false;
                    else if (c == '\\') esc = true;
                    else if (c == '"') inStr = false;
                } else if (c == '"') {
                    inStr = true;
                } else if (c == '{') {
                    ++depth;
                } else if (c == '}') {
                    --depth;
                    if (depth == 0) {
                        ++p;
                        break;
                    }
                }
                ++p;
            }
            fn(text.substr(objStart, p - objStart));
            ++count;
        }
        return count > 0;
    }
    return false;
}

int clampLane(double value) {
    if (!std::isfinite(value) || value <= 0.0) return 0;
    if (value >= 3.0) return 3;
    return static_cast<int>(value);
}

int clampDirection(double value) {
    if (!std::isfinite(value) || value < 0.0 || value > 8.0) return 8;
    return static_cast<int>(value);
}

int clampRow(double value) {
    if (!std::isfinite(value) || value <= 0.0) return 0;
    if (value >= 2.0) return 2;
    return static_cast<int>(value);
}

bool loadBeatmapData(const std::string& folder, int difficulty, std::vector<MapNote>& notesOut,
                     std::vector<MapWall>& wallsOut, float& bpmOut, float& offsetOut, float& njsOut,
                     std::string& fileOut) {
    notesOut.clear();
    wallsOut.clear();
    fileOut.clear();
    bpmOut = 0.0f;
    offsetOut = 0.0f;
    njsOut = 0.0f;
    if (folder.empty()) return false;

    std::filesystem::path dir(folder);
    std::string info = readWholeFileLimited(dir / "Info.dat", 4 * 1024 * 1024);
    if (info.empty()) info = readWholeFileLimited(dir / "info.dat", 4 * 1024 * 1024);
    if (info.empty()) return false;

    double bpm = 0.0, offset = 0.0, njs = 0.0;
    if (!jsonFieldNumber(info, "_beatsPerMinute", bpm)) jsonFieldNumber(info, "bpm", bpm);
    jsonFieldNumber(info, "_songTimeOffset", offset);
    if (!std::isfinite(bpm) || !(bpm > 10.0) || !(bpm < 2000.0)) return false;
    if (!std::isfinite(offset) || offset < -30.0 || offset > 30.0) offset = 0.0;

    static const char* kDifficultyNames[5] = {"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};
    std::string wanted = (difficulty >= 0 && difficulty < 5) ? kDifficultyNames[difficulty] : kDifficultyNames[4];

    std::string beatmapFile;
    bool standardFound = false;
    forEachJsonObject(info, "_difficultyBeatmapSets", [&](std::string_view setObj) {
        if (standardFound) return;
        std::string characteristic;
        jsonFieldString(setObj, "_beatmapCharacteristicName", characteristic);
        bool isStandard = characteristic == "Standard";
        forEachJsonObject(setObj, "_difficultyBeatmaps", [&](std::string_view mapObj) {
            if (standardFound) return;
            std::string diff, file;
            if (!jsonFieldString(mapObj, "_difficulty", diff) || diff != wanted) return;
            if (!jsonFieldString(mapObj, "_beatmapFilename", file) &&
                !jsonFieldString(mapObj, "beatmapDataFilename", file))
                return;
            if (isStandard || beatmapFile.empty()) {
                beatmapFile = file;
                double n = 0.0;
                if (jsonFieldNumber(mapObj, "_noteJumpMovementSpeed", n) || jsonFieldNumber(mapObj, "noteJumpSpeed", n) ||
                    jsonFieldNumber(mapObj, "noteJumpMovementSpeed", n))
                    njs = n;
                if (isStandard) standardFound = true;
            }
        });
    });
    if (beatmapFile.empty()) {
        forEachJsonObject(info, "difficultyBeatmaps", [&](std::string_view mapObj) {
            if (standardFound) return;
            std::string diff, file, characteristic;
            if (!jsonFieldString(mapObj, "difficulty", diff)) {
                double diffNum = -1.0;
                if (!jsonFieldNumber(mapObj, "difficulty", diffNum)) return;
                int di = static_cast<int>(diffNum);
                if (di < 0 || di > 4) return;
                diff = kDifficultyNames[di];
            }
            if (diff != wanted) return;
            if (!jsonFieldString(mapObj, "beatmapDataFilename", file) &&
                !jsonFieldString(mapObj, "beatmapFilename", file))
                return;
            jsonFieldString(mapObj, "characteristic", characteristic);
            bool isStandard = characteristic.empty() || characteristic == "Standard";
            if (isStandard || beatmapFile.empty()) {
                beatmapFile = file;
                double n = 0.0;
                if (jsonFieldNumber(mapObj, "noteJumpSpeed", n) || jsonFieldNumber(mapObj, "_noteJumpMovementSpeed", n) ||
                    jsonFieldNumber(mapObj, "noteJumpMovementSpeed", n))
                    njs = n;
                if (isStandard) standardFound = true;
            }
        });
    }
    if (beatmapFile.empty()) return false;
    if (beatmapFile.find("..") != std::string::npos || beatmapFile.find(':') != std::string::npos ||
        beatmapFile.front() == '/' || beatmapFile.front() == '\\') {
        PaperLogger.warn("Map preview: skipped unsafe beat map file name");
        return false;
    }

    std::string data = readWholeFileLimited(dir / beatmapFile, 16 * 1024 * 1024);
    if (data.empty()) return false;

    constexpr size_t kMaxMapNotes = 12000;
    constexpr size_t kMaxMapWalls = 2000;
    float secondsPerBeat = static_cast<float>(60.0 / bpm);
    auto beatToSeconds = [&](double beat) {
        return static_cast<float>(beat) * secondsPerBeat + static_cast<float>(offset);
    };
    auto validTime = [](float t) { return std::isfinite(t) && t >= -5.0f && t <= 7200.0f; };
    auto addWall = [&](double beat, double duration, double x, double w) {
        if (wallsOut.size() >= kMaxMapWalls) return;
        MapWall wall;
        wall.time = beatToSeconds(beat);
        if (!validTime(wall.time)) return;
        float seconds = static_cast<float>(duration) * secondsPerBeat;
        if (!std::isfinite(seconds) || seconds < 0.0f) seconds = 0.0f;
        if (seconds > 120.0f) seconds = 120.0f;
        wall.duration = seconds;
        wall.x = clampLane(x);
        double widthValue = std::isfinite(w) ? w : 1.0;
        if (widthValue < 1.0) widthValue = 1.0;
        if (widthValue > 4.0) widthValue = 4.0;
        int width = static_cast<int>(widthValue);
        if (wall.x + width > 4) width = 4 - wall.x;
        if (width < 1) width = 1;
        wall.width = width;
        wallsOut.push_back(wall);
    };

    // Newer maps (version 4) keep shared data tables and note entries point at them by index.
    struct V4NoteData {
        int lane = 0;
        int row = 1;
        int color = 0;
        int direction = 8;
    };
    struct V4WallData {
        double x = 0.0;
        double d = 0.0;
        double w = 1.0;
    };
    std::vector<V4NoteData> v4ColorNotes;
    std::vector<V4NoteData> v4BombNotes;
    std::vector<V4WallData> v4Obstacles;
    forEachJsonObject(data, "colorNotesData", [&](std::string_view obj) {
        if (v4ColorNotes.size() >= 50000) return;
        V4NoteData nd;
        double v = 0.0;
        if (jsonFieldNumber(obj, "x", v)) nd.lane = clampLane(v);
        if (jsonFieldNumber(obj, "y", v)) nd.row = clampRow(v);
        if (jsonFieldNumber(obj, "c", v)) nd.color = v >= 0.5 ? 1 : 0;
        v = 8.0;
        if (jsonFieldNumber(obj, "d", v)) nd.direction = clampDirection(v);
        v4ColorNotes.push_back(nd);
    });
    forEachJsonObject(data, "bombNotesData", [&](std::string_view obj) {
        if (v4BombNotes.size() >= 50000) return;
        V4NoteData nd;
        nd.color = 2;
        double v = 0.0;
        if (jsonFieldNumber(obj, "x", v)) nd.lane = clampLane(v);
        if (jsonFieldNumber(obj, "y", v)) nd.row = clampRow(v);
        v4BombNotes.push_back(nd);
    });
    forEachJsonObject(data, "obstaclesData", [&](std::string_view obj) {
        if (v4Obstacles.size() >= 50000) return;
        V4WallData wd;
        double v = 0.0;
        if (jsonFieldNumber(obj, "x", v)) wd.x = v;
        if (jsonFieldNumber(obj, "d", v)) wd.d = v;
        v = 1.0;
        if (jsonFieldNumber(obj, "w", v)) wd.w = v;
        v4Obstacles.push_back(wd);
    });
    const bool hasV4Data = !v4ColorNotes.empty() || !v4BombNotes.empty() || !v4Obstacles.empty();

    forEachJsonObject(data, "colorNotes", [&](std::string_view obj) {
        if (notesOut.size() >= kMaxMapNotes) return;
        double b = 0.0, x = 0.0, y = 0.0, c = 0.0, d = 8.0, idx = -1.0;
        if (!jsonFieldNumber(obj, "b", b)) return;
        MapNote note;
        note.time = beatToSeconds(b);
        if (!validTime(note.time)) return;
        if (jsonFieldNumber(obj, "x", x)) {
            jsonFieldNumber(obj, "y", y);
            jsonFieldNumber(obj, "c", c);
            jsonFieldNumber(obj, "d", d);
            note.lane = clampLane(x);
            note.row = clampRow(y);
            note.color = c >= 0.5 ? 1 : 0;
            note.direction = clampDirection(d);
        } else if (jsonFieldNumber(obj, "i", idx) && idx >= 0.0) {
            size_t at = static_cast<size_t>(idx);
            if (at >= v4ColorNotes.size()) return;
            const auto& nd = v4ColorNotes[at];
            note.lane = nd.lane;
            note.row = nd.row;
            note.color = nd.color;
            note.direction = nd.direction;
        } else {
            return;
        }
        notesOut.push_back(note);
    });
    forEachJsonObject(data, "bombNotes", [&](std::string_view obj) {
        if (notesOut.size() >= kMaxMapNotes) return;
        double b = 0.0, x = 0.0, y = 0.0, idx = -1.0;
        if (!jsonFieldNumber(obj, "b", b)) return;
        MapNote note;
        note.time = beatToSeconds(b);
        if (!validTime(note.time)) return;
        note.color = 2;
        if (jsonFieldNumber(obj, "x", x)) {
            jsonFieldNumber(obj, "y", y);
            note.lane = clampLane(x);
            note.row = clampRow(y);
        } else if (jsonFieldNumber(obj, "i", idx) && idx >= 0.0) {
            size_t at = static_cast<size_t>(idx);
            if (at >= v4BombNotes.size()) return;
            const auto& nd = v4BombNotes[at];
            note.lane = nd.lane;
            note.row = nd.row;
        } else {
            return;
        }
        notesOut.push_back(note);
    });
    forEachJsonObject(data, "obstacles", [&](std::string_view obj) {
        double b = 0.0, d = 0.0, x = 0.0, w = 1.0, idx = -1.0;
        if (!jsonFieldNumber(obj, "b", b)) return;
        if (!jsonFieldNumber(obj, "d", d)) {
            if (!hasV4Data || !jsonFieldNumber(obj, "i", idx) || idx < 0.0) return;
            size_t at = static_cast<size_t>(idx);
            if (at >= v4Obstacles.size()) return;
            const auto& wd = v4Obstacles[at];
            d = wd.d;
            x = wd.x;
            w = wd.w;
        } else {
            jsonFieldNumber(obj, "x", x);
            jsonFieldNumber(obj, "w", w);
        }
        addWall(b, d, x, w);
    });
    forEachJsonObject(data, "_notes", [&](std::string_view obj) {
        if (notesOut.size() >= kMaxMapNotes) return;
        double t = 0.0, line = 0.0, layer = 0.0, type = 0.0, dir = 8.0;
        if (!jsonFieldNumber(obj, "_time", t)) return;
        jsonFieldNumber(obj, "_lineIndex", line);
        jsonFieldNumber(obj, "_lineLayer", layer);
        jsonFieldNumber(obj, "_type", type);
        jsonFieldNumber(obj, "_cutDirection", dir);
        MapNote note;
        note.time = beatToSeconds(t);
        if (!validTime(note.time)) return;
        note.lane = clampLane(line);
        note.row = clampRow(layer);
        note.color = type < 0.5 ? 0 : (type < 1.5 ? 1 : 2);
        note.direction = clampDirection(dir);
        notesOut.push_back(note);
    });
    forEachJsonObject(data, "_obstacles", [&](std::string_view obj) {
        double t = 0.0, d = 0.0, line = 0.0, w = 1.0;
        if (!jsonFieldNumber(obj, "_time", t)) return;
        jsonFieldNumber(obj, "_duration", d);
        jsonFieldNumber(obj, "_lineIndex", line);
        jsonFieldNumber(obj, "_width", w);
        addWall(t, d, line, w);
    });

    fileOut = beatmapFile;
    bpmOut = static_cast<float>(bpm);
    offsetOut = static_cast<float>(offset);
    njsOut = (std::isfinite(njs) && njs > 0.1 && njs < 200.0) ? static_cast<float>(njs) : 0.0f;
    return true;
}

// Loads beat map notes for the current song and difficulty, once per change.
// Errors are ignored, so the waveform preview still works without a beat map.
void loadMapPreviewFor(const std::string& folder, GlobalNamespace::PracticeViewController* controller) {
    int difficulty = 4;
    if (controller) {
        int d = static_cast<int>(controller->____beatmapKey.difficulty.value__);
        if (d >= 0 && d <= 4) difficulty = d;
    }
    std::string key = folder + "|" + std::to_string(difficulty);
    if (key == gMapPreviewKey) return;
    gMapPreviewKey = key;
    gHasMap = false;
    gMapNotes.clear();
    gMapWalls.clear();
    gMapBpm = 0.0f;
    gMapOffset = 0.0f;
    gMapNjs = 0.0f;
    if (folder.empty()) return;
    try {
        std::vector<MapNote> notes;
        std::vector<MapWall> walls;
        float bpm = 0.0f;
        float offset = 0.0f;
        float njs = 0.0f;
        std::string file;
        if (!loadBeatmapData(folder, difficulty, notes, walls, bpm, offset, njs, file)) {
            PaperLogger.info("Map preview: no beat map data (difficulty={})", difficulty);
            return;
        }
        gMapNotes = std::move(notes);
        gMapWalls = std::move(walls);
        gMapBpm = bpm;
        gMapOffset = offset;
        gMapNjs = njs;
        gHasMap = !gMapNotes.empty();
        size_t red = 0, blue = 0, bombs = 0;
        for (const auto& note : gMapNotes) {
            if (note.color == 0) ++red;
            else if (note.color == 1) ++blue;
            else ++bombs;
        }
        PaperLogger.info("Map preview: {} notes ({} red, {} blue, {} bombs), {} walls (difficulty={}, bpm={:.1f}, njs={:.1f}, file={})",
                         gMapNotes.size(), red, blue, bombs, gMapWalls.size(), difficulty, bpm, njs, file);
    } catch (...) {
        gHasMap = false;
        gMapNotes.clear();
        gMapWalls.clear();
        gMapBpm = 0.0f;
        gMapOffset = 0.0f;
        gMapNjs = 0.0f;
        PaperLogger.warn("Map preview: beat map read failed");
    }
}

void centerButtonRect(UnityEngine::UI::Button* button, UnityEngine::Vector2 position, UnityEngine::Vector2 size) {
    if (!button) return;
    auto* rect = button->get_transform()->GetComponent<UnityEngine::RectTransform*>();
    if (!rect) return;
    rect->set_anchorMin(UnityEngine::Vector2(0.5f, 0.5f));
    rect->set_anchorMax(UnityEngine::Vector2(0.5f, 0.5f));
    rect->set_pivot(UnityEngine::Vector2(0.5f, 0.5f));
    rect->set_localRotation(UnityEngine::Quaternion::get_identity());
    rect->set_localScale(UnityEngine::Vector3(1.0f, 1.0f, 1.0f));
    rect->set_anchoredPosition(position);
    rect->set_sizeDelta(size);
}

void drawMapTexture() {
    if (!gMapTexture) return;
    const int W = kMapTexW;
    const int H = kMapTexH;
    float start = gMapCenter - kMapWindow * 0.5f;
    if (start < 0.0f) start = 0.0f;
    const float end = start + kMapWindow;

    auto colors = ArrayW<UnityEngine::Color>(static_cast<il2cpp_array_size_t>(W * H));
    for (int y = 0; y < H; ++y) {
        float fy = static_cast<float>(y) / static_cast<float>(H - 1);
        UnityEngine::Color row(0.03f + 0.06f * fy, 0.06f + 0.03f * fy, 0.18f + 0.10f * fy, 1.0f);
        for (int x = 0; x < W; ++x) colors[y * W + x] = row;
    }
    auto blend = [&](int x, int y, const UnityEngine::Color& c, float a) {
        if (x < 0 || x >= W || y < 0 || y >= H) return;
        auto& dst = colors[y * W + x];
        dst.r = dst.r * (1.0f - a) + c.r * a;
        dst.g = dst.g * (1.0f - a) + c.g * a;
        dst.b = dst.b * (1.0f - a) + c.b * a;
        dst.a = 1.0f;
    };
    auto fillRect = [&](int x0, int y0, int x1, int y1, const UnityEngine::Color& c, float a) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) blend(x, y, c, a);
    };
    auto timeToY = [&](float t) {
        float f = (t - start) / kMapWindow;
        return static_cast<int>((1.0f - f) * static_cast<float>(H - 1));
    };

    // Lane lines.
    for (int lane = 1; lane < 4; ++lane) {
        int lx = (W * lane) / 4;
        for (int y = 0; y < H; ++y) blend(lx, y, UnityEngine::Color(0.40f, 0.60f, 1.0f, 1.0f), 0.35f);
    }
    // One line per second; brighter every 5 seconds.
    int firstSec = static_cast<int>(std::floor(start));
    int lastSec = static_cast<int>(std::ceil(end));
    for (int s = firstSec; s <= lastSec; ++s) {
        float ft = (static_cast<float>(s) - start) / kMapWindow;
        if (ft < 0.0f || ft > 1.0f) continue;
        int py = static_cast<int>((1.0f - ft) * static_cast<float>(H - 1));
        float a = (s % 5 == 0) ? 0.45f : 0.18f;
        for (int x = 0; x < W; ++x) blend(x, py, UnityEngine::Color(0.45f, 0.65f, 1.0f, 1.0f), a);
    }
    // Walls.
    for (const auto& wall : gMapWalls) {
        float t0 = wall.time;
        float t1 = wall.time + (wall.duration > 0.05f ? wall.duration : 0.05f);
        if (t1 < start || t0 > end) continue;
        int yTop = timeToY(t1 < end ? t1 : end);
        int yBot = timeToY(t0 > start ? t0 : start);
        if (yTop > yBot) {
            int tmp = yTop;
            yTop = yBot;
            yBot = tmp;
        }
        int x0 = (wall.x * W) / 4 + 2;
        int x1 = ((wall.x + wall.width) * W) / 4 - 2;
        if (x1 <= x0) x1 = x0 + 8;
        fillRect(x0, yTop, x1, yBot, UnityEngine::Color(0.65f, 0.35f, 0.95f, 1.0f), 0.28f);
    }
    // Notes and bombs.
    for (const auto& note : gMapNotes) {
        if (note.time < start || note.time > end) continue;
        int cx = static_cast<int>((note.lane + 0.5f) * W / 4.0f);
        int cy = timeToY(note.time);
        bool bomb = note.color == 2;
        int hw = bomb ? 5 : 7;
        int hh = bomb ? 4 : 5;
        UnityEngine::Color glow = bomb ? UnityEngine::Color(0.45f, 0.45f, 0.55f, 1.0f)
                             : (note.color == 0 ? UnityEngine::Color(1.0f, 0.40f, 0.45f, 1.0f)
                                                : UnityEngine::Color(0.45f, 0.75f, 1.0f, 1.0f));
        UnityEngine::Color core = bomb ? UnityEngine::Color(0.12f, 0.12f, 0.16f, 1.0f)
                             : (note.color == 0 ? UnityEngine::Color(1.0f, 0.16f, 0.24f, 1.0f)
                                                : UnityEngine::Color(0.16f, 0.50f, 1.0f, 1.0f));
        fillRect(cx - hw - 2, cy - hh - 2, cx + hw + 2, cy + hh + 2, glow, 0.5f);
        fillRect(cx - hw, cy - hh, cx + hw, cy + hh, core, 1.0f);
    }
    // Current start time line.
    float f = (gMapCenter - start) / kMapWindow;
    if (f >= 0.0f && f <= 1.0f) {
        int ly = static_cast<int>((1.0f - f) * static_cast<float>(H - 1));
        for (int x = 0; x < W; ++x) {
            blend(x, ly, UnityEngine::Color(0.35f, 0.95f, 1.0f, 1.0f), 0.95f);
            blend(x, ly + 1, UnityEngine::Color(0.35f, 0.95f, 1.0f, 1.0f), 0.55f);
            blend(x, ly - 1, UnityEngine::Color(0.35f, 0.95f, 1.0f, 1.0f), 0.55f);
        }
    }
    gMapTexture->SetPixels(colors);
    gMapTexture->Apply();
}

void setMapTime(float time, bool force) {
    if (time < 0.0f) time = 0.0f;
    if (!force && std::fabs(time - gMapCenter) < 0.25f) return;
    gMapCenter = time;
    if (gMapHeaderText) gMapHeaderText->set_text(StringW("MAP " + formatTime(time)));
    if (gMapTexture && gHasMap) drawMapTexture();
}

void startPracticeFromPanel() {
    auto* controller = alive(gController);
    if (!controller) {
        setStatus("Practice menu not open.");
        return;
    }
    auto* settings = controller->____practiceSettings;
    float start = settings ? settings->get_startSongTime() : 0.0f;
    controller->HandlePlayButtonPressed();
    PaperLogger.info("Play button pressed (start={:.2f}s)", start);
    setStatus("Starting practice at " + formatTime(start) + "...");
}

float previewSongLength() {
    if (gWaveDuration > 1.0f) return gWaveDuration;
    if (gController) {
        float len = gController->____songLength;
        if (len > 1.0f) return len;
        float maxStart = gController->____maxStartSongTime;
        if (maxStart > 1.0f) return maxStart + 5.0f;
    }
    return 60.0f;
}

UnityEngine::Color neonGradient(float f) {
    // Blends the two accent colors across 0..1.
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    const auto& a = gSettings.accentA;
    const auto& b = gSettings.accentB;
    return UnityEngine::Color(a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, 1.0f);
}

std::string gradientText(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    auto toHex2 = [](int v) {
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        std::string s;
        s.push_back(hex[(v >> 4) & 0xF]);
        s.push_back(hex[v & 0xF]);
        return s;
    };
    std::string out;
    size_t n = text.size();
    for (size_t i = 0; i < n; ++i) {
        float f = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) : 0.0f;
        auto c = neonGradient(f);
        float brightness = panelBrightness();
        c.r *= brightness;
        c.g *= brightness;
        c.b *= brightness;
        out += "<color=#" + toHex2(static_cast<int>(c.r * 255.0f + 0.5f)) + toHex2(static_cast<int>(c.g * 255.0f + 0.5f)) +
               toHex2(static_cast<int>(c.b * 255.0f + 0.5f)) + ">";
        out.push_back(text[i]);
        out += "</color>";
    }
    return out;
}

// Neon frame texture for the whole panel: glowing rounded border, clear center.
UnityEngine::Texture2D* makePanelFrameTexture() {
    const int W = 200;
    const int H = 160;
    auto tex = UnityEngine::Texture2D::New_ctor(W, H, UnityEngine::TextureFormat::RGBA32, false);
    if (!tex) return nullptr;
    tex->set_wrapMode(UnityEngine::TextureWrapMode::Clamp);
    tex->set_filterMode(UnityEngine::FilterMode::Bilinear);
    auto colors = ArrayW<UnityEngine::Color>(static_cast<il2cpp_array_size_t>(W * H));
    const float r = 17.0f;
    const float cx = static_cast<float>(W - 1) * 0.5f;
    const float cy = static_cast<float>(H - 1) * 0.5f;
    const float hx = cx - r;
    const float hy = cy - r;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = std::fabs(static_cast<float>(x) - cx) - hx;
            float dy = std::fabs(static_cast<float>(y) - cy) - hy;
            float ox = dx > 0.0f ? dx : 0.0f;
            float oy = dy > 0.0f ? dy : 0.0f;
            float q = std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - r;
            UnityEngine::Color c(0.0f, 0.0f, 0.0f, 0.0f);
            if (q < 1.2f) {
                auto base = neonGradient(static_cast<float>(x) / static_cast<float>(W - 1));
                if (q > 0.0f) {
                    c = UnityEngine::Color(base.r, base.g, base.b, (1.2f - q) / 1.2f * 0.85f);
                } else {
                    float inside = -q;
                    float border = inside < 2.0f ? 1.0f : 0.0f;
                    if (inside >= 1.4f && inside < 2.2f) border = 1.0f - (inside - 1.4f) / 0.8f;
                    float glow = std::exp(-inside * 0.15f) * 0.34f;
                    float a = border * 0.95f;
                    if (glow > a) a = glow;
                    c = UnityEngine::Color(base.r, base.g, base.b, a);
                }
            }
            colors[y * W + x] = c;
        }
    }
    tex->SetPixels(colors);
    tex->Apply();
    return tex;
}

// Thin glowing line texture (cyan -> violet -> pink, fades at both ends).
UnityEngine::Texture2D* makeGlowLineTexture() {
    const int W = 128;
    const int H = 8;
    auto tex = UnityEngine::Texture2D::New_ctor(W, H, UnityEngine::TextureFormat::RGBA32, false);
    if (!tex) return nullptr;
    tex->set_wrapMode(UnityEngine::TextureWrapMode::Clamp);
    tex->set_filterMode(UnityEngine::FilterMode::Bilinear);
    auto colors = ArrayW<UnityEngine::Color>(static_cast<il2cpp_array_size_t>(W * H));
    for (int y = 0; y < H; ++y) {
        float fy = 1.0f - std::fabs(static_cast<float>(y) / static_cast<float>(H - 1) - 0.5f) * 2.0f;
        float core = std::pow(fy, 6.0f);
        float glow = std::pow(fy, 1.6f);
        for (int x = 0; x < W; ++x) {
            float fx = static_cast<float>(x) / static_cast<float>(W - 1);
            float e = std::min(fx, 1.0f - fx) * 2.0f;
            float taper = e * e * (3.0f - 2.0f * e);
            auto base = neonGradient(fx);
            float a = (core * 0.95f + glow * 0.32f) * taper;
            colors[y * W + x] = UnityEngine::Color(base.r, base.g, base.b, a);
        }
    }
    tex->SetPixels(colors);
    tex->Apply();
    return tex;
}

void addGlowLine(UnityEngine::Transform* parent, UnityEngine::Texture2D* tex, float y, float width) {
    if (!parent || !tex) return;
    auto components = ArrayW<System::Type*>(static_cast<il2cpp_array_size_t>(2));
    components[0] = csTypeOf(UnityEngine::RectTransform*);
    components[1] = csTypeOf(UnityEngine::UI::RawImage*);
    auto* go = UnityEngine::GameObject::New_ctor(StringW("GlowLine"), components);
    if (!go) return;
    go->set_layer(5);
    go->get_transform()->SetParent(parent, false);
    auto* rect = go->GetComponent<UnityEngine::RectTransform*>();
    if (rect) {
        rect->set_anchorMin(UnityEngine::Vector2(0.5f, 0.5f));
        rect->set_anchorMax(UnityEngine::Vector2(0.5f, 0.5f));
        rect->set_pivot(UnityEngine::Vector2(0.5f, 0.5f));
        rect->set_anchoredPosition(UnityEngine::Vector2(0.0f, y));
        rect->set_sizeDelta(UnityEngine::Vector2(width, 1.2f));
    }
    auto* raw = go->GetComponent<UnityEngine::UI::RawImage*>();
    if (raw) {
        raw->set_texture(tex);
        raw->set_raycastTarget(false);
        raw->set_color(textureTint());
        useNoGlowMaterial(raw);
    }
    go->SetActive(true);
}

void updatePreviewLabel(float time) {
    if (!gMapHeaderText) return;
    if (time < 0.0f) time = 0.0f;
    gMapHeaderText->set_text(StringW("<color=#" + hexColor(dim(gSettings.timeColor)) + ">PREVIEW</color>  " + formatTime(time) + "  /  " +
                                     formatTime(previewSongLength())));
}

struct WavePalette {
    UnityEngine::Color glow;
    UnityEngine::Color innerA;
    UnityEngine::Color innerB;
    UnityEngine::Color outerA;
    UnityEngine::Color outerB;
};

WavePalette currentWavePalette() {
    WavePalette p;
    switch (gSettings.waveTheme) {
        case 1: // Ocean
            p.glow = UnityEngine::Color(0.18f, 0.40f, 0.78f, 1.0f);
            p.innerA = UnityEngine::Color(0.10f, 0.25f, 0.70f, 1.0f);
            p.innerB = UnityEngine::Color(0.16f, 0.55f, 0.90f, 1.0f);
            p.outerA = UnityEngine::Color(0.16f, 0.65f, 0.90f, 1.0f);
            p.outerB = UnityEngine::Color(0.32f, 0.90f, 1.0f, 1.0f);
            break;
        case 2: // Matrix
            p.glow = UnityEngine::Color(0.18f, 0.78f, 0.30f, 1.0f);
            p.innerA = UnityEngine::Color(0.08f, 0.55f, 0.20f, 1.0f);
            p.innerB = UnityEngine::Color(0.16f, 0.85f, 0.40f, 1.0f);
            p.outerA = UnityEngine::Color(0.16f, 0.85f, 0.40f, 1.0f);
            p.outerB = UnityEngine::Color(0.55f, 1.0f, 0.55f, 1.0f);
            break;
        case 3: // Candy
            p.glow = UnityEngine::Color(0.75f, 0.25f, 0.75f, 1.0f);
            p.innerA = UnityEngine::Color(0.70f, 0.15f, 0.65f, 1.0f);
            p.innerB = UnityEngine::Color(0.95f, 0.35f, 0.80f, 1.0f);
            p.outerA = UnityEngine::Color(0.95f, 0.35f, 0.80f, 1.0f);
            p.outerB = UnityEngine::Color(1.0f, 0.65f, 0.92f, 1.0f);
            break;
        case 4: // Mono
            p.glow = UnityEngine::Color(0.55f, 0.55f, 0.55f, 1.0f);
            p.innerA = UnityEngine::Color(0.45f, 0.45f, 0.45f, 1.0f);
            p.innerB = UnityEngine::Color(0.85f, 0.85f, 0.85f, 1.0f);
            p.outerA = UnityEngine::Color(0.85f, 0.85f, 0.85f, 1.0f);
            p.outerB = UnityEngine::Color(1.0f, 1.0f, 1.0f, 1.0f);
            break;
        default: // Fire
            p.glow = UnityEngine::Color(0.78f, 0.18f, 0.32f, 1.0f);
            p.innerA = UnityEngine::Color(0.70f, 0.10f, 0.34f, 1.0f);
            p.innerB = UnityEngine::Color(0.90f, 0.38f, 0.16f, 1.0f);
            p.outerA = UnityEngine::Color(0.90f, 0.46f, 0.16f, 1.0f);
            p.outerB = UnityEngine::Color(0.90f, 0.76f, 0.32f, 1.0f);
            break;
    }
    return p;
}

// Neon waveform bar for the whole song: glowing theme bars with a hot core,
// dimmed outside the preview range, soft selection band, glowing playhead with
// a top marker, and a rounded accent frame. Animated over time.
void drawWaveTexture() {
    if (!gMapTexture) return;
    const int W = kWaveTexW;
    const int H = kWaveTexH;
    const bool showNotes = gSettings.showMapNotes;
    const int waveH = showNotes ? H - kNoteStripH : H;
    const float songLen = previewSongLength();
    const float anim = gWaveAnimPhase;
    const WavePalette pal = currentWavePalette();
    const UnityEngine::Color accentA = gSettings.accentA;
    const UnityEngine::Color accentLight(std::min(1.0f, accentA.r + 0.25f), std::min(1.0f, accentA.g + 0.25f),
                                        std::min(1.0f, accentA.b + 0.25f), 1.0f);
    const UnityEngine::Color accentDark(accentA.r * 0.55f, accentA.g * 0.55f, accentA.b * 0.55f, 1.0f);
    const float beatPulse = 0.5f + 0.5f * std::sin(anim * 2.4f);
    const float playPulse = 0.5f + 0.5f * std::sin(anim * (gPreviewPlaying ? 9.0f : 3.2f));
    auto colors = ArrayW<UnityEngine::Color>(static_cast<il2cpp_array_size_t>(W * H));
    // Background: deep space gradient with a soft center glow.
    for (int y = 0; y < H; ++y) {
        float fy = static_cast<float>(y) / static_cast<float>(H - 1);
        float edge = std::fabs(fy - 0.5f) * 2.0f;
        float glow = 1.0f - edge;
        glow *= glow;
        for (int x = 0; x < W; ++x) {
            float fx = static_cast<float>(x) / static_cast<float>(W - 1);
            colors[y * W + x] = UnityEngine::Color(0.020f + 0.055f * glow + 0.015f * fx, 0.030f + 0.022f * glow,
                                                   0.095f + 0.105f * glow + 0.085f * (1.0f - fx), 1.0f);
        }
    }
    auto blend = [&](int x, int y, const UnityEngine::Color& c, float a) {
        if (x < 0 || x >= W || y < 0 || y >= H) return;
        if (a <= 0.0f) return;
        if (a > 1.0f) a = 1.0f;
        auto& dst = colors[y * W + x];
        dst.r = dst.r * (1.0f - a) + c.r * a;
        dst.g = dst.g * (1.0f - a) + c.g * a;
        dst.b = dst.b * (1.0f - a) + c.b * a;
        dst.a = 1.0f;
    };
    const int mid = waveH / 2;
    // Playhead position and preview band in texture columns.
    float cur = gMapCenter < 0.0f ? 0.0f : gMapCenter;
    if (cur > songLen) cur = songLen;
    int px = static_cast<int>(cur / songLen * static_cast<float>(W - 1));
    float bandEnd = cur + clampFloat(gSettings.previewBand, 4.0f, 30.0f, 10.0f);
    if (bandEnd > songLen) bandEnd = songLen;
    int bx1 = static_cast<int>(bandEnd / songLen * static_cast<float>(W - 1));
    if (bx1 <= px) bx1 = px + 1;
    if (bx1 > W - 1) bx1 = W - 1;
    // Subtle time grid (one line each 10 seconds).
    for (float gt = 10.0f; gt < songLen; gt += 10.0f) {
        int gx = static_cast<int>(gt / songLen * static_cast<float>(W - 1));
        for (int y = 3; y < H - 3; ++y) blend(gx, y, accentA, 0.055f);
    }
    // Waveform bars.
    if (gWaveReady && !gWavePeaks.empty()) {
        int buckets = static_cast<int>(gWavePeaks.size());
        const int maxHalf = mid - 5;
        for (int x = 0; x < W; ++x) {
            float t0 = static_cast<float>(x) / static_cast<float>(W) * songLen;
            float t1 = static_cast<float>(x + 1) / static_cast<float>(W) * songLen;
            int b0 = static_cast<int>(t0 * kWaveBucketsPerSec);
            int b1 = static_cast<int>(t1 * kWaveBucketsPerSec);
            if (b1 <= b0) b1 = b0 + 1;
            if (b0 < 0) b0 = 0;
            if (b1 > buckets) b1 = buckets;
            float v = 0.0f;
            for (int b = b0; b < b1; ++b) {
                float p = gWavePeaks[static_cast<size_t>(b)];
                if (p > v) v = p;
            }
            if (v <= 0.02f) continue;
            float shimmer = 0.92f + 0.08f * std::sin(anim * 3.0f + static_cast<float>(x) * 0.06f);
            int half = static_cast<int>(std::pow(v, 0.85f) * static_cast<float>(maxHalf));
            if (half < 1) half = 1;
            // Soft glow around the bar.
            const int glowExt = 9;
            for (int dy = -half - glowExt; dy <= half + glowExt; ++dy) {
                int yy = mid + dy;
                if (yy < 3 || yy >= waveH - 2) continue;
                int ad = std::abs(dy);
                if (ad > half) {
                    float g = 1.0f - static_cast<float>(ad - half) / static_cast<float>(glowExt + 1);
                    blend(x, yy, pal.glow, 0.26f * g * g * (0.35f + 0.65f * v));
                    continue;
                }
                float k = 1.0f - static_cast<float>(ad) / static_cast<float>(half + 1);
                UnityEngine::Color c;
                if (k > 0.5f) {
                    float m = (k - 0.5f) * 2.0f;
                    c = UnityEngine::Color(pal.outerA.r + (pal.outerB.r - pal.outerA.r) * m,
                                           pal.outerA.g + (pal.outerB.g - pal.outerA.g) * m,
                                           pal.outerA.b + (pal.outerB.b - pal.outerA.b) * m, 1.0f);
                } else {
                    float m = k * 2.0f;
                    c = UnityEngine::Color(pal.innerA.r + (pal.innerB.r - pal.innerA.r) * m,
                                           pal.innerA.g + (pal.innerB.g - pal.innerA.g) * m,
                                           pal.innerA.b + (pal.innerB.b - pal.innerA.b) * m, 1.0f);
                }
                float bright = shimmer * (0.94f + 0.06f * beatPulse);
                c.r = std::min(1.0f, c.r * bright);
                c.g = std::min(1.0f, c.g * bright);
                c.b = std::min(1.0f, c.b * bright);
                blend(x, yy, c, ad == half ? 0.60f : 0.96f);
            }
        }
    }
    // Dim the part outside the preview range so the band pops.
    for (int x = 0; x < W; ++x) {
        if (x >= px && x <= bx1) continue;
        for (int y = 3; y < H - 3; ++y) {
            auto& c = colors[y * W + x];
            c.r = c.r * 0.50f + 0.012f;
            c.g = c.g * 0.50f + 0.014f;
            c.b = c.b * 0.58f + 0.035f;
        }
    }
    // Selection band.
    int bandW = bx1 - px > 0 ? bx1 - px : 1;
    for (int x = px; x <= bx1 && x < W; ++x) {
        float u = static_cast<float>(x - px) / static_cast<float>(bandW);
        float taper = 1.0f - u;
        for (int y = 3; y < H - 3; ++y) {
            float fy = static_cast<float>(y) / static_cast<float>(H - 1);
            float vfade = 1.0f - std::fabs(fy - 0.5f) * 2.0f;
            float a = 0.08f + 0.11f * taper + 0.06f * vfade;
            blend(x, y, accentLight, a);
        }
        float edgeA = 0.45f + 0.35f * taper;
        blend(x, 3, accentLight, edgeA);
        blend(x, 4, accentLight, edgeA * 0.4f);
        blend(x, H - 4, accentLight, edgeA);
        blend(x, H - 5, accentLight, edgeA * 0.4f);
    }
    // Beat map note strip: shows the notes in the next preview window.
    if (showNotes) {
        const int stripTop = waveH;
        for (int y = stripTop; y < H; ++y) {
            for (int x = 2; x < W - 2; ++x) blend(x, y, UnityEngine::Color(0.020f, 0.030f, 0.080f, 1.0f), 0.92f);
        }
        for (int x = 2; x < W - 2; ++x) blend(x, stripTop, accentA, 0.55f);
        if (gHasMap && !gMapNotes.empty()) {
            const float noteBand = clampFloat(gSettings.previewBand, 4.0f, 30.0f, 10.0f);
            const float noteEnd = cur + noteBand;
            const int innerTop = stripTop + 3;
            const int laneH = (H - 4 - innerTop) / 4;
            if (laneH >= 4) {
                for (const auto& note : gMapNotes) {
                    if (!std::isfinite(note.time)) continue;
                    if (note.time < cur || note.time > noteEnd) continue;
                    float f = (note.time - cur) / noteBand;
                    if (f < 0.0f || f > 1.0f) continue;
                    int lane = note.lane;
                    if (lane < 0) lane = 0;
                    if (lane > 3) lane = 3;
                    int cx = 4 + static_cast<int>(f * static_cast<float>(W - 9)) + 3;
                    int cy = innerTop + lane * laneH + laneH / 2;
                    bool bomb = note.color == 2;
                    int hw = bomb ? 3 : 4;
                    int hh = bomb ? 2 : 3;
                    const UnityEngine::Color glow =
                        bomb ? UnityEngine::Color(0.55f, 0.48f, 0.20f, 1.0f)
                             : (note.color == 0 ? UnityEngine::Color(0.80f, 0.15f, 0.20f, 1.0f)
                                                : UnityEngine::Color(0.18f, 0.42f, 0.85f, 1.0f));
                    const UnityEngine::Color core =
                        bomb ? UnityEngine::Color(0.95f, 0.85f, 0.30f, 1.0f)
                             : (note.color == 0 ? UnityEngine::Color(1.0f, 0.22f, 0.28f, 1.0f)
                                                : UnityEngine::Color(0.25f, 0.58f, 1.0f, 1.0f));
                    for (int yy = cy - hh - 2; yy <= cy + hh + 2; ++yy)
                        for (int xx = cx - hw - 2; xx <= cx + hw + 2; ++xx) blend(xx, yy, glow, 0.35f);
                    for (int yy = cy - hh; yy <= cy + hh; ++yy)
                        for (int xx = cx - hw; xx <= cx + hw; ++xx) blend(xx, yy, core, 0.98f);
                }
            }
        }
        for (int y = stripTop + 2; y < H - 3; ++y) {
            blend(3, y, accentLight, 0.85f);
            blend(4, y, accentLight, 0.85f);
        }
    }
    // Playhead glow line.
    for (int y = 3; y < waveH - 2; ++y) {
        for (int dx = -6; dx <= 6; ++dx) {
            float g = 1.0f - static_cast<float>(std::abs(dx)) / 7.0f;
            blend(px + dx, y, accentDark, 0.36f * g * g * (0.65f + 0.35f * playPulse));
        }
        blend(px - 1, y, accentA, 0.60f);
        blend(px, y, accentLight, 1.0f);
        blend(px + 1, y, accentA, 0.60f);
    }
    // Top marker: bright triangle pointing down at the playhead.
    const int markH = 10;
    const int markerTop = showNotes ? (waveH - markH - 1) : 4;
    for (int my = 0; my < markH; ++my) {
        int halfW = (markH - my) / 2 + 1;
        for (int dx = -halfW; dx <= halfW; ++dx) {
            bool core = std::abs(dx) <= 1;
            blend(px + dx, markerTop + my, core ? accentLight : accentA, core ? 1.0f : 0.85f);
        }
    }
    // Rounded corners + neon frame.
    const float rad = 9.0f;
    const float fcx = static_cast<float>(W - 1) * 0.5f;
    const float fcy = static_cast<float>(H - 1) * 0.5f;
    const float fhx = fcx - rad;
    const float fhy = fcy - rad;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = std::fabs(static_cast<float>(x) - fcx) - fhx;
            float dy = std::fabs(static_cast<float>(y) - fcy) - fhy;
            float ox = dx > 0.0f ? dx : 0.0f;
            float oy = dy > 0.0f ? dy : 0.0f;
            float q = std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - rad;
            auto& c = colors[y * W + x];
            if (q >= 1.0f) {
                c.a = 0.0f;
                continue;
            }
            if (q > 0.0f) {
                c.a = 1.0f - q;
                continue;
            }
            float inside = -q;
            if (inside < 2.4f) {
                auto base = neonGradient(static_cast<float>(x) / static_cast<float>(W - 1));
                float border = 1.0f;
                if (inside >= 1.5f && inside < 2.4f) border = 1.0f - (inside - 1.5f) / 0.9f;
                float glow = std::exp(-inside * 0.30f) * (0.20f + 0.10f * beatPulse);
                float a = border * 0.95f;
                if (glow > a) a = glow;
                c.r = c.r * (1.0f - a) + base.r * a;
                c.g = c.g * (1.0f - a) + base.g * a;
                c.b = c.b * (1.0f - a) + base.b * a;
            }
            c.a = 1.0f;
        }
    }
    gMapTexture->SetPixels(colors);
    gMapTexture->Apply();
}

// Detailed beat map view: a clean Beat Saber style 3D view of the 4 lanes and 3 rows.
// Future notes come toward the player at the bottom of the screen.
void drawMapDetailTexture(float cur) {
    if (!gMapDetailTexture) return;
    const int W = kMapDetailW;
    const int H = kMapDetailH;
    const float nearT = cur - kMapDetailPast;
    const float span = kMapDetailPast + kMapDetailAhead;
    const float farT = nearT + span;
    const float cx = 0.5f * static_cast<float>(W - 1);
    const float lanePx = 42.0f;
    const float rowPx = 46.0f;
    const float yNear = 14.0f;
    const float yFar = 202.0f;
    const float depthK = 2.2f;
    const float qFar = 1.0f / (1.0f + depthK);
    auto qAt = [&](float u) {
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        float q = 1.0f / (1.0f + depthK * u);
        return (q - qFar) / (1.0f - qFar);
    };
    auto scaleAt = [&](float u) { return 0.30f + 0.70f * qAt(u); };
    auto floorAt = [&](float u) { return yNear + (yFar - yNear) * (1.0f - qAt(u)); };
    auto uAt = [&](float t) { return (t - nearT) / span; };

    auto colors = ArrayW<UnityEngine::Color>(static_cast<il2cpp_array_size_t>(W * H));
    for (int y = 0; y < H; ++y) {
        float fy = static_cast<float>(y) / static_cast<float>(H - 1);
        for (int x = 0; x < W; ++x) {
            float fx = (static_cast<float>(x) - cx) / static_cast<float>(W);
            float horizon = std::exp(-fx * fx * 5.0f) * (fy > 0.6f ? (fy - 0.6f) / 0.4f : 0.0f) * 0.45f;
            colors[y * W + x] = UnityEngine::Color(0.018f + 0.014f * fy + 0.006f * horizon,
                                                   0.026f + 0.024f * fy + 0.016f * horizon,
                                                   0.075f + 0.075f * fy + 0.040f * horizon, 1.0f);
        }
    }
    auto blend = [&](int x, int y, const UnityEngine::Color& c, float a) {
        if (x < 0 || x >= W || y < 0 || y >= H) return;
        if (a <= 0.0f) return;
        if (a > 1.0f) a = 1.0f;
        auto& dst = colors[y * W + x];
        dst.r = dst.r * (1.0f - a) + c.r * a;
        dst.g = dst.g * (1.0f - a) + c.g * a;
        dst.b = dst.b * (1.0f - a) + c.b * a;
        dst.a = 1.0f;
    };
    auto fillPoly = [&](const float* px, const float* py, int n, const UnityEngine::Color& c, float a) {
        float minY = py[0], maxY = py[0];
        for (int i = 1; i < n; ++i) {
            if (py[i] < minY) minY = py[i];
            if (py[i] > maxY) maxY = py[i];
        }
        int y0 = static_cast<int>(std::floor(minY));
        int y1 = static_cast<int>(std::ceil(maxY));
        if (y0 < 0) y0 = 0;
        if (y1 >= H) y1 = H - 1;
        for (int y = y0; y <= y1; ++y) {
            float sy = static_cast<float>(y) + 0.5f;
            float xs[8];
            int cnt = 0;
            for (int i = 0; i < n && cnt < 8; ++i) {
                int j = (i + 1) % n;
                float ya = py[i], yb = py[j];
                if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy)) {
                    float xa = px[i], xb = px[j];
                    xs[cnt++] = xa + (xb - xa) * (sy - ya) / (yb - ya);
                }
            }
            if (cnt < 2) continue;
            float lo = xs[0], hi = xs[0];
            for (int k = 1; k < cnt; ++k) {
                if (xs[k] < lo) lo = xs[k];
                if (xs[k] > hi) hi = xs[k];
            }
            int ix0 = static_cast<int>(std::floor(lo));
            int ix1 = static_cast<int>(std::ceil(hi));
            if (ix0 < 0) ix0 = 0;
            if (ix1 >= W) ix1 = W - 1;
            for (int x = ix0; x <= ix1; ++x) blend(x, y, c, a);
        }
    };
    auto fillRoundRect = [&](float px0, float py0, float hw, float hh, float rad, const UnityEngine::Color& c, float a) {
        int x0 = static_cast<int>(std::floor(px0 - hw));
        int x1 = static_cast<int>(std::ceil(px0 + hw));
        int y0 = static_cast<int>(std::floor(py0 - hh));
        int y1 = static_cast<int>(std::ceil(py0 + hh));
        if (rad > hw) rad = hw;
        if (rad > hh) rad = hh;
        if (rad < 0.0f) rad = 0.0f;
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (x < 0 || x >= W || y < 0 || y >= H) continue;
                float dx = std::fabs(static_cast<float>(x) + 0.5f - px0) - (hw - rad);
                float dy = std::fabs(static_cast<float>(y) + 0.5f - py0) - (hh - rad);
                float ox = dx > 0.0f ? dx : 0.0f;
                float oy = dy > 0.0f ? dy : 0.0f;
                float dist = std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - rad;
                if (dist <= 0.0f) blend(x, y, c, a);
            }
        }
    };
    auto drawLine = [&](float x0, float y0, float x1, float y1, float thick, const UnityEngine::Color& c, float a) {
        float dx = x1 - x0, dy = y1 - y0;
        float steps = std::max(std::fabs(dx), std::fabs(dy));
        int n = static_cast<int>(steps);
        if (n < 1) n = 1;
        if (thick < 1.0f) thick = 1.0f;
        for (int i = 0; i <= n; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(n);
            float px = x0 + dx * t, py = y0 + dy * t;
            int ix0 = static_cast<int>(std::floor(px - thick * 0.5f));
            int ix1 = static_cast<int>(std::floor(px + thick * 0.5f));
            int iy0 = static_cast<int>(std::floor(py - thick * 0.5f));
            int iy1 = static_cast<int>(std::floor(py + thick * 0.5f));
            for (int yy = iy0; yy <= iy1; ++yy)
                for (int xx = ix0; xx <= ix1; ++xx) blend(xx, yy, c, a);
        }
    };

    // Receding floor: 4 lanes wide, 3 rows high, built in depth strips. Calm, dark blue.
    const int kStrips = 10;
    for (int st = 0; st < kStrips; ++st) {
        float uA = static_cast<float>(st) / static_cast<float>(kStrips);
        float uB = static_cast<float>(st + 1) / static_cast<float>(kStrips);
        float sA = scaleAt(uA), sB = scaleAt(uB);
        float fA = floorAt(uA), fB = floorAt(uB);
        float tA = fA + 3.0f * rowPx * sA, tB = fB + 3.0f * rowPx * sB;
        for (int lane = 0; lane < 4; ++lane) {
            float x0 = static_cast<float>(lane - 2), x1 = static_cast<float>(lane - 1);
            float px[6] = { cx + x0 * lanePx * sA, cx + x1 * lanePx * sA, cx + x1 * lanePx * sA,
                            cx + x1 * lanePx * sB, cx + x0 * lanePx * sB, cx + x0 * lanePx * sA };
            float py[6] = { fA, fA, tA, tB, tB, tA };
            float shade = (lane % 2 == 0) ? 0.0f : 1.0f;
            fillPoly(px, py, 6, UnityEngine::Color(0.040f + 0.008f * shade, 0.062f + 0.010f * shade,
                                                  0.125f + 0.020f * shade, 1.0f), 1.0f);
        }
    }

    // Only the outer side rails (red left, blue right) and the 3 lane dividers on the floor.
    const int kSamples = 10;
    for (int wy = 0; wy <= 3; wy += 3) {
        for (int side = -1; side <= 1; side += 2) {
            const UnityEngine::Color col = side < 0 ? UnityEngine::Color(1.0f, 0.30f, 0.38f, 1.0f)
                                                   : UnityEngine::Color(0.30f, 0.58f, 1.0f, 1.0f);
            for (int i = 0; i < kSamples; ++i) {
                float uA = static_cast<float>(i) / static_cast<float>(kSamples);
                float uB = static_cast<float>(i + 1) / static_cast<float>(kSamples);
                float sA = scaleAt(uA), sB = scaleAt(uB);
                float xA = cx + static_cast<float>(side) * 2.0f * lanePx * sA;
                float xB = cx + static_cast<float>(side) * 2.0f * lanePx * sB;
                float yA = floorAt(uA) + static_cast<float>(wy) * rowPx * sA;
                float yB = floorAt(uB) + static_cast<float>(wy) * rowPx * sB;
                drawLine(xA, yA, xB, yB, 1.2f, col, 0.55f);
            }
        }
    }
    for (int laneLine = -1; laneLine <= 1; ++laneLine) {
        for (int i = 0; i < kSamples; ++i) {
            float uA = static_cast<float>(i) / static_cast<float>(kSamples);
            float uB = static_cast<float>(i + 1) / static_cast<float>(kSamples);
            float sA = scaleAt(uA), sB = scaleAt(uB);
            float xA = cx + static_cast<float>(laneLine) * lanePx * sA;
            float xB = cx + static_cast<float>(laneLine) * lanePx * sB;
            drawLine(xA, floorAt(uA), xB, floorAt(uB), 1.0f, UnityEngine::Color(0.42f, 0.62f, 1.0f, 1.0f), 0.22f);
        }
    }

    // One soft line every 4 beats. Falls back to 1 second lines.
    auto drawBeatAt = [&](float t, float alpha) {
        float u = uAt(t);
        if (u < 0.0f || u > 1.0f) return;
        float s = scaleAt(u);
        float halfW = 2.0f * lanePx * s;
        float y = floorAt(u) + 1.5f * rowPx * s;
        drawLine(cx - halfW, y, cx + halfW, y, std::max(1.0f, 1.0f + 0.8f * s),
                 UnityEngine::Color(0.50f, 0.72f, 1.0f, 1.0f), alpha);
    };
    float bpm = gMapBpm;
    if (std::isfinite(bpm) && bpm > 10.0f && bpm < 2000.0f) {
        float period = 60.0f / bpm;
        long long firstBeat = static_cast<long long>(std::floor((nearT - gMapOffset) / period));
        for (int i = 0; i < 2000; ++i) {
            long long beatIndex = firstBeat + i;
            float t = gMapOffset + static_cast<float>(beatIndex) * period;
            if (t > farT) break;
            if (t < nearT) continue;
            if (beatIndex % 4 != 0) continue;
            drawBeatAt(t, 0.30f);
        }
    } else {
        int firstSec = static_cast<int>(std::floor(nearT));
        for (int sec = firstSec; sec <= static_cast<int>(std::ceil(farT)); ++sec) {
            float t = static_cast<float>(sec);
            if (t >= nearT && t <= farT) drawBeatAt(t, 0.12f);
        }
    }

    // Walls: subtle translucent purple blocks.
    for (const auto& wall : gMapWalls) {
        if (!std::isfinite(wall.time) || !std::isfinite(wall.duration)) continue;
        float t0 = wall.time;
        float t1 = wall.time + (wall.duration > 0.05f ? wall.duration : 0.05f);
        if (t1 < nearT || t0 > farT) continue;
        if (t0 < nearT) t0 = nearT;
        if (t1 > farT) t1 = farT;
        int laneX = wall.x;
        if (laneX < 0) laneX = 0;
        if (laneX > 3) laneX = 3;
        int wallW = wall.width;
        if (wallW < 1) wallW = 1;
        if (laneX + wallW > 4) wallW = 4 - laneX;
        if (wallW < 1) wallW = 1;
        float x0 = static_cast<float>(laneX - 2), x1 = static_cast<float>(laneX + wallW - 2);
        float u0 = uAt(t0), u1 = uAt(t1);
        float s0 = scaleAt(u0), s1 = scaleAt(u1);
        float f0 = floorAt(u0), f1 = floorAt(u1);
        float top0 = f0 + 3.0f * rowPx * s0;
        float top1 = f1 + 3.0f * rowPx * s1;
        float xL0 = cx + x0 * lanePx * s0, xR0 = cx + x1 * lanePx * s0;
        float xL1 = cx + x0 * lanePx * s1, xR1 = cx + x1 * lanePx * s1;
        float px[6] = { xL0, xR0, xR1, xR1, xL1, xL0 };
        float py[6] = { f0, f0, f1, top1, top1, top0 };
        fillPoly(px, py, 6, UnityEngine::Color(0.62f, 0.32f, 0.95f, 1.0f), 0.15f);
        UnityEngine::Color edge(0.80f, 0.58f, 1.0f, 1.0f);
        for (int i = 0; i < 6; ++i) {
            int j = (i + 1) % 6;
            drawLine(px[i], py[i], px[j], py[j], 1.0f, edge, 0.40f);
        }
    }

    // Playhead: one bright cyan line at the current time on the floor.
    {
        float u = uAt(cur);
        if (u >= 0.0f && u <= 1.0f) {
            float s = scaleAt(u);
            float f = floorAt(u);
            float halfW = 2.0f * lanePx * s;
            drawLine(cx - halfW, f, cx + halfW, f, 2.0f + 1.2f * s, UnityEngine::Color(0.35f, 0.95f, 1.0f, 1.0f), 0.20f);
            drawLine(cx - halfW, f, cx + halfW, f, std::max(1.2f, 0.8f + 1.4f * s),
                     UnityEngine::Color(0.55f, 1.0f, 1.0f, 1.0f), 0.95f);
        }
    }

    // Notes and bombs, far to near so near notes stay on top.
    auto drawArrow = [&](float px0, float py0, int dir, float size, const UnityEngine::Color& c) {
        if (dir < 0 || dir > 7) {
            float r = std::max(1.2f, size * 0.22f);
            fillRoundRect(px0, py0, r, r, r, c, 0.95f);
            return;
        }
        static const float dirs[8][2] = { {0.0f, 1.0f},  {0.0f, -1.0f}, {-1.0f, 0.0f}, {1.0f, 0.0f},
                                          {-0.707f, 0.707f}, {0.707f, 0.707f}, {-0.707f, -0.707f}, {0.707f, -0.707f} };
        float dx = dirs[dir][0], dy = dirs[dir][1];
        float len = size * 0.80f;
        float thick = std::max(1.0f, size * 0.26f);
        float endX = px0 + dx * len, endY = py0 + dy * len;
        drawLine(px0 - dx * len * 0.8f, py0 - dy * len * 0.8f, endX, endY, thick, c, 0.96f);
        float pxn = -dy, pyn = dx;
        float headBack = size * 0.55f, headSide = size * 0.46f;
        drawLine(endX, endY, endX - dx * headBack + pxn * headSide, endY - dy * headBack + pyn * headSide, thick, c, 0.96f);
        drawLine(endX, endY, endX - dx * headBack - pxn * headSide, endY - dy * headBack - pyn * headSide, thick, c, 0.96f);
    };
    std::vector<const MapNote*> visible;
    visible.reserve(gMapNotes.size());
    for (const auto& note : gMapNotes) {
        if (!std::isfinite(note.time)) continue;
        if (note.time < nearT || note.time > farT) continue;
        visible.push_back(&note);
    }
    std::sort(visible.begin(), visible.end(), [](const MapNote* a, const MapNote* b) { return a->time > b->time; });
    for (const MapNote* note : visible) {
        float u = uAt(note->time);
        float s = scaleAt(u);
        int lane = note->lane;
        if (lane < 0) lane = 0;
        if (lane > 3) lane = 3;
        int row = note->row;
        if (row < 0) row = 0;
        if (row > 2) row = 2;
        float wx = static_cast<float>(lane) + 0.5f - 2.0f;
        float wy = static_cast<float>(row) + 0.5f;
        float px0 = cx + wx * lanePx * s;
        float py0 = floorAt(u) + wy * rowPx * s;
        float hw = std::max(4.6f, 15.5f * s);
        float hh = std::max(4.6f, 16.5f * s);
        float rad = std::max(1.5f, std::min(hw, hh) * 0.34f);
        bool bomb = note->color == 2;
        if (bomb) {
            fillRoundRect(px0, py0, hw + 1.2f, hh + 1.2f, rad + 1.0f, UnityEngine::Color(0.06f, 0.05f, 0.03f, 1.0f), 0.85f);
            fillRoundRect(px0, py0, hw, hh, rad, UnityEngine::Color(0.98f, 0.86f, 0.25f, 1.0f), 0.98f);
            float dot = std::max(1.6f, std::min(hw, hh) * 0.30f);
            fillRoundRect(px0, py0, dot, dot, dot, UnityEngine::Color(0.16f, 0.13f, 0.06f, 1.0f), 0.88f);
            continue;
        }
        bool blue = note->color == 1;
        UnityEngine::Color core = blue ? UnityEngine::Color(0.22f, 0.55f, 1.0f, 1.0f)
                                       : UnityEngine::Color(1.0f, 0.22f, 0.28f, 1.0f);
        fillRoundRect(px0, py0, hw + 1.2f, hh + 1.2f, rad + 1.0f, UnityEngine::Color(0.05f, 0.05f, 0.10f, 1.0f), 0.85f);
        fillRoundRect(px0, py0, hw, hh, rad, core, 0.98f);
        float arrowSize = std::min(hw, hh) * 0.62f;
        if (arrowSize < 2.0f) arrowSize = 2.0f;
        drawArrow(px0, py0, note->direction, arrowSize, UnityEngine::Color(1.0f, 0.97f, 0.90f, 1.0f));
    }

    // Rounded corners + thin neon frame.
    const float rad = 8.0f;
    const float fcx = static_cast<float>(W - 1) * 0.5f;
    const float fcy = static_cast<float>(H - 1) * 0.5f;
    const float fhx = fcx - rad;
    const float fhy = fcy - rad;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = std::fabs(static_cast<float>(x) - fcx) - fhx;
            float dy = std::fabs(static_cast<float>(y) - fcy) - fhy;
            float ox = dx > 0.0f ? dx : 0.0f;
            float oy = dy > 0.0f ? dy : 0.0f;
            float q = std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - rad;
            auto& c = colors[y * W + x];
            if (q >= 1.0f) {
                c.a = 0.0f;
                continue;
            }
            if (q > 0.0f) {
                c.a = 1.0f - q;
                continue;
            }
            float inside = -q;
            if (inside < 1.6f) {
                auto base = neonGradient(static_cast<float>(x) / static_cast<float>(W - 1));
                float border = inside < 1.0f ? 1.0f : 1.0f - (inside - 1.0f) / 0.6f;
                float a = border * 0.85f;
                c.r = c.r * (1.0f - a) + base.r * a;
                c.g = c.g * (1.0f - a) + base.g * a;
                c.b = c.b * (1.0f - a) + base.b * a;
            }
            c.a = 1.0f;
        }
    }
    gMapDetailTexture->SetPixels(colors);
    gMapDetailTexture->Apply();
}

// Full song overview strip: every note in the song from start to end with a playhead.
void drawMapOverviewTexture(float cur) {
    if (!gMapOverviewTexture) return;
    const int W = kMapOverviewW;
    const int H = kMapOverviewH;
    auto colors = ArrayW<UnityEngine::Color>(static_cast<il2cpp_array_size_t>(W * H));
    for (int y = 0; y < H; ++y) {
        float fy = static_cast<float>(y) / static_cast<float>(H - 1);
        for (int x = 0; x < W; ++x) {
            colors[y * W + x] = UnityEngine::Color(0.035f + 0.015f * fy, 0.055f + 0.025f * fy,
                                                   0.110f + 0.035f * fy, 1.0f);
        }
    }
    auto blend = [&](int x, int y, const UnityEngine::Color& c, float a) {
        if (x < 0 || x >= W || y < 0 || y >= H) return;
        if (a <= 0.0f) return;
        if (a > 1.0f) a = 1.0f;
        auto& dst = colors[y * W + x];
        dst.r = dst.r * (1.0f - a) + c.r * a;
        dst.g = dst.g * (1.0f - a) + c.g * a;
        dst.b = dst.b * (1.0f - a) + c.b * a;
        dst.a = 1.0f;
    };
    auto fillRect = [&](int x0, int y0, int x1, int y1, const UnityEngine::Color& c, float a) {
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
        if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) blend(x, y, c, a);
    };
    float len = previewSongLength();
    if (!std::isfinite(len) || len < 1.0f) {
        len = 0.0f;
        for (const auto& note : gMapNotes) {
            if (std::isfinite(note.time) && note.time > len) len = note.time;
        }
        for (const auto& wall : gMapWalls) {
            if (!std::isfinite(wall.time) || !std::isfinite(wall.duration)) continue;
            float end = wall.time + wall.duration;
            if (end > len) len = end;
        }
        if (len < 1.0f) len = 1.0f;
    }
    auto mapX = [&](float t) {
        float p = t / len;
        if (p < 0.0f) p = 0.0f;
        if (p > 1.0f) p = 1.0f;
        return 2.0f + p * static_cast<float>(W - 5);
    };
    // Walls as thin purple bars.
    for (const auto& wall : gMapWalls) {
        if (!std::isfinite(wall.time) || !std::isfinite(wall.duration)) continue;
        float t0 = wall.time, t1 = wall.time + (wall.duration > 0.05f ? wall.duration : 0.05f);
        if (t1 < 0.0f || t0 > len) continue;
        int x0 = static_cast<int>(mapX(t0 > 0.0f ? t0 : 0.0f));
        int x1 = static_cast<int>(mapX(t1 < len ? t1 : len));
        if (x1 <= x0) x1 = x0 + 1;
        fillRect(x0, 3, x1, H - 4, UnityEngine::Color(0.62f, 0.32f, 0.95f, 1.0f), 0.20f);
    }
    // Soft window marker for the 3D view range.
    {
        int xa = static_cast<int>(mapX(cur - kMapDetailPast));
        int xb = static_cast<int>(mapX(cur + kMapDetailAhead));
        if (xb <= xa) xb = xa + 1;
        fillRect(xa, 2, xb, H - 3, UnityEngine::Color(0.35f, 0.95f, 1.0f, 1.0f), 0.10f);
    }
    // Notes: red and blue blocks by row, yellow bombs.
    for (const auto& note : gMapNotes) {
        if (!std::isfinite(note.time)) continue;
        if (note.time < 0.0f || note.time > len) continue;
        int x = static_cast<int>(mapX(note.time));
        int row = note.row;
        if (row < 0) row = 0;
        if (row > 2) row = 2;
        int cy = 5 + row * 7;
        if (note.color == 2) fillRect(x - 1, cy - 1, x + 1, cy + 1, UnityEngine::Color(0.98f, 0.86f, 0.25f, 1.0f), 0.95f);
        else if (note.color == 1) fillRect(x - 1, cy - 2, x + 1, cy + 2, UnityEngine::Color(0.28f, 0.58f, 1.0f, 1.0f), 0.95f);
        else fillRect(x - 1, cy - 2, x + 1, cy + 2, UnityEngine::Color(1.0f, 0.25f, 0.32f, 1.0f), 0.95f);
    }
    // Playhead line at the current time.
    {
        int x = static_cast<int>(mapX(cur));
        fillRect(x - 1, 2, x + 1, H - 3, UnityEngine::Color(0.35f, 0.95f, 1.0f, 1.0f), 0.25f);
        fillRect(x, 2, x, H - 3, UnityEngine::Color(0.55f, 1.0f, 1.0f, 1.0f), 0.95f);
    }
    // Rounded corners and thin border.
    const float rad = 4.0f;
    const float fcx = static_cast<float>(W - 1) * 0.5f;
    const float fcy = static_cast<float>(H - 1) * 0.5f;
    const float fhx = fcx - rad;
    const float fhy = fcy - rad;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = std::fabs(static_cast<float>(x) - fcx) - fhx;
            float dy = std::fabs(static_cast<float>(y) - fcy) - fhy;
            float ox = dx > 0.0f ? dx : 0.0f;
            float oy = dy > 0.0f ? dy : 0.0f;
            float q = std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - rad;
            auto& c = colors[y * W + x];
            if (q >= 1.0f) {
                c.a = 0.0f;
                continue;
            }
            if (q > 0.0f) {
                c.a = 1.0f - q;
                continue;
            }
            float inside = -q;
            if (inside < 1.4f) {
                auto base = neonGradient(static_cast<float>(x) / static_cast<float>(W - 1));
                float a = inside < 0.9f ? 0.75f : 0.75f * (1.0f - (inside - 0.9f) / 0.5f);
                c.r = c.r * (1.0f - a) + base.r * a;
                c.g = c.g * (1.0f - a) + base.g * a;
                c.b = c.b * (1.0f - a) + base.b * a;
            }
            c.a = 1.0f;
        }
    }
    gMapOverviewTexture->SetPixels(colors);
    gMapOverviewTexture->Apply();
}

void updateMapDetail(float time, bool force) {
    if (!gMapScreenActive || !gMapDetailTexture) return;
    if (!std::isfinite(time) || time < 0.0f) time = 0.0f;
    if (!force && std::fabs(time - gMapDetailLastTime) < 0.08f) return;
    gMapDetailLastTime = time;
    drawMapDetailTexture(time);
    drawMapOverviewTexture(time);
    if (gMapDetailHeader) {
        gMapDetailHeader->set_text(StringW("BEAT MAP  " + formatTime(time) + " / " + formatTime(previewSongLength())));
    }
}

void updateMapScreenPose() {
    if (!gMapScreenActive) return;
    auto* mapScreen = alive(gMapScreen);
    auto* mainScreen = alive(gScreen);
    if (!mapScreen || !mainScreen) return;
    auto mainT = mainScreen->get_transform();
    auto mapT = mapScreen->get_transform();
    if (!mainT || !mapT) return;
    float scale = 0.02f * clampFloat(gSettings.scale, 0.4f, 2.0f, 1.0f);
    // Main panel half width 50 units, gap 5 units, map half width 21 units.
    float offsetX = (50.0f + 5.0f + 21.0f) * scale * gMapScreenSide;
    UnityEngine::Vector3 pos = UnityEngine::Vector3::op_Addition(
        mainT->get_position(), UnityEngine::Vector3::op_Multiply(mainT->get_right(), offsetX));
    mapT->set_position(pos);
    mapT->set_rotation(mainT->get_rotation());
    mapT->set_localScale(UnityEngine::Vector3(scale, scale, scale));
}

void hideMapDetailScreen() {
    gMapScreenActive = false;
    gMapDetailHeader = nullptr;
    gMapDetailInfoText = nullptr;
    gMapDetailLastTime = -1000.0f;
    if (gMapDetailTexture) {
        auto* tex = alive(gMapDetailTexture);
        if (tex) UnityEngine::Object::Destroy(tex);
        gMapDetailTexture = nullptr;
    }
    if (gMapOverviewTexture) {
        auto* otex = alive(gMapOverviewTexture);
        if (otex) UnityEngine::Object::Destroy(otex);
        gMapOverviewTexture = nullptr;
    }
    if (gMapScreen) {
        auto* screen = alive(gMapScreen);
        if (screen) {
            auto go = screen->get_gameObject();
            if (go) go->SetActive(false);
        }
    }
}

void setupMapDetailScreen() {
    auto* mainScreen = alive(gScreen);
    if (!gSettings.showMapScreen || !gHasMap || gMapNotes.empty() || !gPanelVisible || !mainScreen) {
        hideMapDetailScreen();
        return;
    }
    auto mainT = mainScreen->get_transform();
    if (!mainT) {
        hideMapDetailScreen();
        return;
    }
    // Put the map screen on the side of the lyrics panel that faces the view center.
    gMapScreenSide = 1.0f;
    auto camera = UnityEngine::Camera::get_main();
    if (camera) {
        auto camT = camera->get_transform();
        if (camT) {
            UnityEngine::Vector3 rel = UnityEngine::Vector3::op_Subtraction(mainT->get_position(), camT->get_position());
            if (UnityEngine::Vector3::Dot(rel, camT->get_right()) > 0.15f) gMapScreenSide = -1.0f;
        }
    }

    const UnityEngine::Vector2 mapSize(42.0f, 82.0f);
    auto* mapScreen = alive(gMapScreen);
    bool newScreen = false;
    if (!mapScreen) {
        float scale = 0.02f * clampFloat(gSettings.scale, 0.4f, 2.0f, 1.0f);
        float offsetX = (50.0f + 5.0f + 21.0f) * scale * gMapScreenSide;
        UnityEngine::Vector3 pos = UnityEngine::Vector3::op_Addition(
            mainT->get_position(), UnityEngine::Vector3::op_Multiply(mainT->get_right(), offsetX));
        mapScreen = BSML::Lite::CreateFloatingScreen(mapSize, pos, mainT->get_rotation().get_eulerAngles(), 0.0f, true, false,
                                                     BSML::Side::Full);
        if (!mapScreen) {
            PaperLogger.warn("Could not create the beat map screen");
            return;
        }
        auto createdGo = mapScreen->get_gameObject();
        if (!createdGo) return;
        createdGo->set_name(StringW("LyricPracticeMapScreen"));
        gMapScreen = mapScreen;
        newScreen = true;
    }
    auto mapGo = mapScreen->get_gameObject();
    auto mapTransform = mapScreen->get_transform();
    if (!mapGo || !mapTransform) {
        hideMapDetailScreen();
        return;
    }

    // Remove old UI children, but keep the BSML background ("bg").
    auto bgTransform = mapTransform->Find(StringW("bg"));
    UnityEngine::GameObject* bgGo = bgTransform ? bgTransform->get_gameObject() : nullptr;
    {
        std::vector<UnityW<UnityEngine::Transform>> stale;
        int childCount = mapTransform->get_childCount();
        for (int i = 0; i < childCount; ++i) {
            auto child = mapTransform->GetChild(i);
            if (!child) continue;
            auto childGo = child->get_gameObject();
            if (childGo && bgGo && childGo.unsafePtr() == bgGo) continue;
            stale.push_back(child);
        }
        for (auto& child : stale) {
            if (!child) continue;
            auto childGo = child->get_gameObject();
            if (childGo) {
                childGo->SetActive(false);
                UnityEngine::Object::Destroy(childGo);
            }
        }
    }
    gMapDetailHeader = nullptr;
    gMapDetailInfoText = nullptr;
    if (gMapDetailTexture) {
        auto* oldTex = alive(gMapDetailTexture);
        if (oldTex) UnityEngine::Object::Destroy(oldTex);
        gMapDetailTexture = nullptr;
    }
    if (gMapOverviewTexture) {
        auto* oldOtex = alive(gMapOverviewTexture);
        if (oldOtex) UnityEngine::Object::Destroy(oldOtex);
        gMapOverviewTexture = nullptr;
    }

    // Match the main panel background.
    if (bgTransform) {
        auto* bgImage = bgTransform->GetComponent<HMUI::ImageView*>();
        if (bgImage) {
            float opacity = clampFloat(gSettings.bgOpacity, 0.0f, 1.0f, 0.97f);
            bgImage->set_gradient(true);
            bgImage->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, opacity)));
            bgImage->set_color0(dim(UnityEngine::Color(gSettings.bgColor0.r, gSettings.bgColor0.g, gSettings.bgColor0.b, opacity)));
            bgImage->set_color1(dim(UnityEngine::Color(gSettings.bgColor1.r, gSettings.bgColor1.g, gSettings.bgColor1.b, opacity)));
            bgImage->set_raycastTarget(false);
        }
    }

    auto* mapRect = mapTransform->GetComponent<UnityEngine::RectTransform*>();
    if (mapRect) mapRect->set_sizeDelta(mapSize);
    gMapScreenActive = true;
    updateMapScreenPose();
    mapGo->SetActive(true);

    auto* header = BSML::Lite::CreateText(
        BSML::Lite::TransformWrapper(mapTransform), StringW("BEAT MAP"), TMPro::FontStyles::Bold, 2.4f,
        UnityEngine::Vector2(0.0f, 38.6f), UnityEngine::Vector2(38.0f, 3.2f));
    if (header) {
        header->set_alignment(TMPro::TextAlignmentOptions::Center);
        header->set_enableWordWrapping(false);
        header->set_color(dim(gSettings.accentA));
        header->set_raycastTarget(false);
        gMapDetailHeader = header;
    }

    // BPM and NJS line under the header.
    char bpmBuf[32] = {};
    if (std::isfinite(gMapBpm) && gMapBpm > 0.0f) {
        if (std::fabs(gMapBpm - std::round(gMapBpm)) < 0.05f) std::snprintf(bpmBuf, sizeof(bpmBuf), "%.0f", gMapBpm);
        else std::snprintf(bpmBuf, sizeof(bpmBuf), "%.1f", gMapBpm);
    }
    std::string infoLine = std::string("BPM ") + (bpmBuf[0] ? bpmBuf : "-");
    if (std::isfinite(gMapNjs) && gMapNjs > 0.01f) {
        char njsBuf[32] = {};
        if (std::fabs(gMapNjs - std::round(gMapNjs)) < 0.05f) std::snprintf(njsBuf, sizeof(njsBuf), "%.0f", gMapNjs);
        else std::snprintf(njsBuf, sizeof(njsBuf), "%.1f", gMapNjs);
        infoLine += "   NJS ";
        infoLine += njsBuf;
    }
    auto* infoText = BSML::Lite::CreateText(
        BSML::Lite::TransformWrapper(mapTransform), StringW(infoLine), TMPro::FontStyles::Normal, 2.0f,
        UnityEngine::Vector2(0.0f, 35.5f), UnityEngine::Vector2(38.0f, 2.8f));
    if (infoText) {
        infoText->set_alignment(TMPro::TextAlignmentOptions::Center);
        infoText->set_enableWordWrapping(false);
        infoText->set_color(dim(kColorMuted));
        infoText->set_raycastTarget(false);
        gMapDetailInfoText = infoText;
    }

    // Full song overview strip above the 3D map view.
    auto* otex = UnityEngine::Texture2D::New_ctor(kMapOverviewW, kMapOverviewH, UnityEngine::TextureFormat::RGBA32, false);
    if (otex) {
        otex->set_wrapMode(UnityEngine::TextureWrapMode::Clamp);
        otex->set_filterMode(UnityEngine::FilterMode::Bilinear);
        gMapOverviewTexture = otex;
        auto components = ArrayW<System::Type*>(static_cast<il2cpp_array_size_t>(2));
        components[0] = csTypeOf(UnityEngine::RectTransform*);
        components[1] = csTypeOf(UnityEngine::UI::RawImage*);
        auto* ovGo = UnityEngine::GameObject::New_ctor(StringW("MapOverviewImage"), components);
        if (ovGo) {
            ovGo->set_layer(5);
            ovGo->get_transform()->SetParent(mapTransform, false);
            auto* rect = ovGo->GetComponent<UnityEngine::RectTransform*>();
            if (rect) {
                rect->set_anchorMin(UnityEngine::Vector2(0.5f, 0.5f));
                rect->set_anchorMax(UnityEngine::Vector2(0.5f, 0.5f));
                rect->set_pivot(UnityEngine::Vector2(0.5f, 0.5f));
                rect->set_anchoredPosition(UnityEngine::Vector2(0.0f, 30.6f));
                rect->set_sizeDelta(UnityEngine::Vector2(38.0f, 6.0f));
            }
            auto* raw = ovGo->GetComponent<UnityEngine::UI::RawImage*>();
            if (raw) {
                raw->set_texture(otex);
                raw->set_raycastTarget(false);
                raw->set_color(textureTint());
                useNoGlowMaterial(raw);
            }
            ovGo->SetActive(true);
        }
    }

    auto* tex = UnityEngine::Texture2D::New_ctor(kMapDetailW, kMapDetailH, UnityEngine::TextureFormat::RGBA32, false);
    if (tex) {
        tex->set_wrapMode(UnityEngine::TextureWrapMode::Clamp);
        tex->set_filterMode(UnityEngine::FilterMode::Bilinear);
        gMapDetailTexture = tex;
        auto components = ArrayW<System::Type*>(static_cast<il2cpp_array_size_t>(2));
        components[0] = csTypeOf(UnityEngine::RectTransform*);
        components[1] = csTypeOf(UnityEngine::UI::RawImage*);
        auto* imgGo = UnityEngine::GameObject::New_ctor(StringW("MapDetailImage"), components);
        if (imgGo) {
            imgGo->set_layer(5);
            imgGo->get_transform()->SetParent(mapTransform, false);
            auto* rect = imgGo->GetComponent<UnityEngine::RectTransform*>();
            if (rect) {
                rect->set_anchorMin(UnityEngine::Vector2(0.5f, 0.5f));
                rect->set_anchorMax(UnityEngine::Vector2(0.5f, 0.5f));
                rect->set_pivot(UnityEngine::Vector2(0.5f, 0.5f));
                rect->set_anchoredPosition(UnityEngine::Vector2(0.0f, -5.6f));
                rect->set_sizeDelta(UnityEngine::Vector2(38.0f, 57.0f));
            }
            auto* raw = imgGo->GetComponent<UnityEngine::UI::RawImage*>();
            if (raw) {
                raw->set_texture(tex);
                raw->set_raycastTarget(false);
                raw->set_color(textureTint());
                useNoGlowMaterial(raw);
            }
            imgGo->SetActive(true);
        }
    }
    if (newScreen) PaperLogger.info("Beat map screen created");
    float startTime = gMapCenter < 0.0f ? 0.0f : gMapCenter;
    gMapDetailLastTime = -1000.0f;
    updateMapDetail(startTime, true);
}

void setWaveTime(float time, float minStep) {
    if (time < 0.0f) time = 0.0f;
    if (minStep > 0.0f && std::fabs(time - gMapCenter) < minStep) return;
    gMapCenter = time;
    updatePreviewLabel(time);
    if (gMapTexture) drawWaveTexture();
    updateMapDetail(time, false);
}

void updatePreviewHint() {
    if (!gMapHintText) return;
    gWaveShownPct = -1;
    if (gWaveReady) {
        gMapHintText->get_gameObject()->SetActive(false);
    } else {
        gMapHintText->get_gameObject()->SetActive(true);
        gMapHintText->set_text(StringW(gWaveFailed ? "No preview." : "Loading preview..."));
    }
}

// Finds the song audio file (Ogg Vorbis .egg/.ogg) in a custom level folder.
std::string findSongAudioFile(const std::string& folder) {
    if (folder.empty()) return {};
    std::filesystem::path dir(folder);
    auto isOggName = [](std::string name) {
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name.size() < 4) return false;
        return name.compare(name.size() - 4, 4, ".egg") == 0 || name.compare(name.size() - 4, 4, ".ogg") == 0;
    };
    std::string info = readWholeFile(dir / "Info.dat");
    if (info.empty()) info = readWholeFile(dir / "info.dat");
    if (!info.empty()) {
        std::string name;
        if (!jsonFieldString(info, "_songFilename", name)) jsonFieldString(info, "songFilename", name);
        if (!name.empty() && isOggName(name)) {
            std::error_code ec;
            std::filesystem::path candidate = dir / name;
            if (std::filesystem::is_regular_file(candidate, ec)) return candidate.string();
        }
    }
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec);
    if (ec) return {};
    for (const auto& entry : it) {
        std::error_code entryEc;
        if (!entry.is_regular_file(entryEc)) continue;
        std::string fileName = entry.path().filename().string();
        if (isOggName(fileName)) return entry.path().string();
    }
    return {};
}

void resetWaveform() {
    if (gWaveDecoder) {
        lp_wave_close(gWaveDecoder);
        gWaveDecoder = nullptr;
    }
    gWavePeaks.clear();
    gWaveMax = 0.0f;
    gWaveDuration = 0.0f;
    gWaveActive = false;
    gWaveReady = false;
    gWaveFailed = false;
    gWaveTotalBuckets = 0;
    gWaveShownPct = -1;
}

void startWaveformDecode() {
    std::string audioPath = findSongAudioFile(gSongFolder);
    if (audioPath.empty()) {
        gWaveFailed = true;
        PaperLogger.warn("Preview waveform: no .egg/.ogg audio file found in '{}'", gSongFolder);
        updatePreviewHint();
        return;
    }
    int channels = 0, sampleRate = 0, framesPerBucket = 0;
    long long totalFrames = 0;
    void* decoder = lp_wave_open(audioPath.c_str(), kWaveBucketsPerSec, &channels, &sampleRate, &framesPerBucket,
                                 &totalFrames);
    if (!decoder) {
        gWaveFailed = true;
        PaperLogger.warn("Preview waveform: could not open audio file '{}'", audioPath);
        updatePreviewHint();
        return;
    }
    gWaveDecoder = decoder;
    gWaveDuration = (totalFrames > 0 && sampleRate > 0) ? static_cast<float>(totalFrames) / static_cast<float>(sampleRate) : 0.0f;
    gWaveTotalBuckets = (totalFrames > 0 && framesPerBucket > 0) ? static_cast<int>(totalFrames / framesPerBucket) : 0;
    gWavePeaks.clear();
    gWavePeaks.reserve(gWaveTotalBuckets > 0 ? static_cast<size_t>(gWaveTotalBuckets + 2) : 6000);
    gWaveMax = 0.0f;
    gWaveActive = true;
    gWaveReady = false;
    gWaveFailed = false;
    PaperLogger.info("Preview waveform start: file='{}' channels={} freq={} frames={} buckets={}", audioPath, channels,
                     sampleRate, totalFrames, gWaveTotalBuckets);
}

void pollWaveform() {
    if (!gController) return;
    if (!gWaveActive && !gWaveReady && !gWaveFailed) {
        startWaveformDecode();
        return;
    }
    if (!gWaveActive || gWaveReady || gWaveFailed || !gWaveDecoder) return;
    const auto startTime = std::chrono::steady_clock::now();
    const int kReadBuckets = 8;
    const long long kBudgetUs = 6000;
    float chunk[kReadBuckets];
    while (gWaveActive) {
        int got = lp_wave_read(gWaveDecoder, chunk, kReadBuckets);
        for (int i = 0; i < got; ++i) {
            gWavePeaks.push_back(chunk[i]);
            if (chunk[i] > gWaveMax) gWaveMax = chunk[i];
        }
        if (lp_wave_done(gWaveDecoder)) {
            lp_wave_close(gWaveDecoder);
            gWaveDecoder = nullptr;
            gWaveActive = false;
            if (gWavePeaks.empty()) {
                gWaveFailed = true;
                PaperLogger.warn("Preview waveform: audio file has no data");
                updatePreviewHint();
                return;
            }
            if (gWaveDuration <= 0.0f) {
                gWaveDuration = static_cast<float>(gWavePeaks.size()) / static_cast<float>(kWaveBucketsPerSec);
            }
            if (gWaveMax > 0.0001f) {
                for (auto& v : gWavePeaks) {
                    float n = v / gWaveMax;
                    if (n < 0.0f) n = 0.0f;
                    if (n > 1.0f) n = 1.0f;
                    v = std::sqrt(n);
                }
            }
            gWaveReady = true;
            PaperLogger.info("Preview waveform ready: buckets={} duration={:.2f}s maxPeak={:.3f}", gWavePeaks.size(),
                             gWaveDuration, gWaveMax);
            updatePreviewHint();
            drawWaveTexture();
            updatePreviewLabel(gMapCenter < 0.0f ? 0.0f : gMapCenter);
            return;
        }
        long long elapsedUs =
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTime).count();
        if (elapsedUs >= kBudgetUs) break;
    }
    if (gMapHintText && gWaveTotalBuckets > 0) {
        int pct = static_cast<int>(gWavePeaks.size() * 100 / static_cast<size_t>(gWaveTotalBuckets));
        if (pct > 99) pct = 99;
        if (pct < 0) pct = 0;
        if (pct != gWaveShownPct) {
            gWaveShownPct = pct;
            gMapHintText->set_text(StringW("Loading preview... " + std::to_string(pct) + "%"));
        }
    }
}

void stopPreviewPlayback(bool fade) {
    if (fade && gController) {
        auto player = gController->____songPreviewPlayer;
        if (player) player->FadeOut(0.25f);
    }
    gPreviewPlaying = false;
    if (gPlayButtonLabel) gPlayButtonLabel->set_text(StringW("Play"));
}

void togglePreviewPlayback() {
    auto* controller = alive(gController);
    if (!controller) {
        setStatus("Practice menu not open.");
        return;
    }
    if (gPreviewPlaying) {
        stopPreviewPlayback(true);
        setStatus("Preview stopped.");
        return;
    }
    auto* settings = controller->____practiceSettings;
    float start = settings ? settings->get_startSongTime() : 0.0f;
    if (start < 0.0f) start = 0.0f;
    controller->____currentPlayingStartTime = start;
    controller->PlayPreview();
    gPreviewPlaying = true;
    gPreviewBaseTime = start;
    gPreviewRealStart = UnityEngine::Time::get_time();
    gPreviewNextLogTime = 0.0f;
    if (gPlayButtonLabel) gPlayButtonLabel->set_text(StringW("Stop"));
    PaperLogger.info("Preview play at {:.2f}s", start);
    setStatus("Playing preview from " + formatTime(start) + ".");
}

// Some songs open the base practice menu before its song audio is ready. The
// game then leaves the start-time slider without bounds, so the base menu shows
// "-- s" and its slider cannot move. Once the preview waveform knows the song
// length, give that length to the base practice menu.
void repairBasePracticeTiming() {
    auto* controller = alive(gController);
    if (!controller || !gPracticeMenuActive) return;
    auto sliderRef = controller->____songStartSlider;
    auto* slider = sliderRef ? sliderRef.ptr() : nullptr;
    if (!slider) return;
    if (controller->____maxStartSongTime > 0.5f && slider->____valuesValid) return;

    float duration = gWaveDuration;
    if (!(duration > 1.0f) || !std::isfinite(duration)) {
        duration = 0.0f;
        auto* level = controller->____beatmapLevel;
        if (level) duration = level->___songDuration;
    }
    if (!(duration > 1.0f) || !std::isfinite(duration)) return;

    auto* settings = controller->____practiceSettings;
    float currentStart = settings ? settings->get_startSongTime() : 0.0f;
    if (!(currentStart > 0.0f) || !std::isfinite(currentStart)) currentStart = 0.0f;

    PaperLogger.warn("Base practice timing missing (maxStart={:.2f}, songLength={:.2f}, sliderValid={}); repairing with {:.2f}s",
                     controller->____maxStartSongTime, controller->____songLength, slider->____valuesValid, duration);
    try {
        controller->SetSongLength(duration);
        sliderRef = controller->____songStartSlider;
        slider = sliderRef ? sliderRef.ptr() : nullptr;
        if (!slider) return;
        float maxStart = controller->____maxStartSongTime;
        if (!(maxStart > 0.5f)) {
            maxStart = duration - 1.0f;
            if (maxStart < 0.5f) maxStart = duration * 0.5f;
            controller->____songLength = duration;
            controller->____maxStartSongTime = maxStart;
        }
        if (!slider->____valuesValid || !(slider->____upperValue > 0.5f)) {
            slider->SetBounds(true, 0.0f, maxStart);
        }
    } catch (...) {
        PaperLogger.warn("Base practice timing repair failed");
        return;
    }

    float maxStart = controller->____maxStartSongTime;
    if (!(maxStart > 0.0f)) return;
    if (currentStart > maxStart) currentStart = maxStart;
    if (currentStart < 0.0f) currentStart = 0.0f;
    float normalized = currentStart / maxStart;
    if (!std::isfinite(normalized)) normalized = 0.0f;
    if (normalized < 0.0f) normalized = 0.0f;
    if (normalized > 1.0f) normalized = 1.0f;
    slider->set_normalizedValue(normalized);
    float sliderValue = slider->get_value();
    controller->HandleSongStartSliderValueDidChange(slider, sliderValue);
    if (settings) settings->set_startSongTime(currentStart);
    controller->____currentPlayingStartTime = currentStart;

    std::string labelText = controller->____value ? std::string(controller->____value->get_text()) : std::string();
    PaperLogger.info("Base practice timing repaired: songLength={:.2f}, maxStart={:.2f}, sliderValid={}, bounds={:.2f}..{:.2f}, value={:.3f}, label='{}'",
                     controller->____songLength, maxStart, slider->____valuesValid, slider->____lowerValue,
                     slider->____upperValue, sliderValue, labelText);
}

void pollPreview() {
    updateMapScreenPose();
    if (gSettings.showPreview) pollWaveform();
    repairBasePracticeTiming();
    auto* controller = alive(gController);
    if (!controller) return;
    auto* settings = controller->____practiceSettings;
    float startNow = settings ? settings->get_startSongTime() : 0.0f;
    float now = UnityEngine::Time::get_time();
    if (gPreviewPlaying && std::fabs(startNow - gPreviewBaseTime) > 0.15f) {
        // The base practice menu changed the start time (its slider was pulled):
        // stop our preview and follow the new time.
        stopPreviewPlayback(true);
        setStatus("Start time synced with practice menu.");
    }
    if (gPreviewPlaying) {
        float ourTime = gPreviewBaseTime + (now - gPreviewRealStart);
        float t = ourTime;
        float baseTime = controller->GetSongTime();
        // The base practice mode knows the real preview position. Follow it when
        // it matches our timer, so the bar moves with the audio.
        if (baseTime > 0.01f && baseTime >= gPreviewBaseTime - 0.5f && std::fabs(baseTime - ourTime) < 4.0f) t = baseTime;
        if (now >= gPreviewNextLogTime) {
            gPreviewNextLogTime = now + 1.0f;
            PaperLogger.info("Preview time: base={:.2f} ours={:.2f}", baseTime, ourTime);
        }
        float songEnd = controller->____songLength;
        if (songEnd < 1.0f) songEnd = controller->____maxStartSongTime;
        if (songEnd > 1.0f && t >= songEnd) {
            t = songEnd;
            stopPreviewPlayback(true);
        }
        setWaveTime(t, 0.04f);
        if (gSettings.followPreview) highlightRowForTime(t);
    } else if (settings) {
        // Follow the start time of the base practice mode (its slider).
        setWaveTime(startNow, 0.04f);
    }
    // Animate at 20 frames per second while a preview plays, and at 4 frames per
    // second when idle, to save CPU and battery.
    float redrawInterval = gPreviewPlaying ? 0.05f : 0.25f;
    if (gMapTexture && gWaveReady && now - gWaveRedrawLast >= redrawInterval) {
        gWaveRedrawLast = now;
        gWaveAnimPhase = gSettings.waveAnimate ? now : 0.0f;
        drawWaveTexture();
    }
}

// Turns a pointer event on the preview bar into a song time and seeks there.
void applyBarPointer(UnityEngine::EventSystems::PointerEventData* eventData) {
    auto* controller = alive(gController);
    auto* rectTransform = alive(gBarRect);
    if (!controller || !eventData || !rectTransform) return;
    auto camW = eventData->get_pressEventCamera();
    if (!camW) camW = eventData->get_enterEventCamera();
    UnityEngine::Camera* cam = nullptr;
    if (camW) cam = camW.ptr();
    UnityEngine::Vector2 local(0.0f, 0.0f);
    if (!UnityEngine::RectTransformUtility::ScreenPointToLocalPointInRectangle(rectTransform, eventData->get_position(), cam,
                                                                               local)) {
        return;
    }
    auto rect = rectTransform->get_rect();
    float width = rect.get_width();
    if (!(width > 0.001f)) return;
    float frac = (local.x - rect.get_xMin()) / width;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    float limit = previewSongLength();
    float maxStart = controller->____maxStartSongTime;
    if (maxStart > 0.0f && maxStart < limit) limit = maxStart;
    if (!(limit > 0.1f)) return;
    float target = frac * limit;
    if (std::fabs(target - gBarLastTarget) < 0.08f) return;
    gBarLastTarget = target;
    seekPracticeMenuTo(target);
}

} // namespace

void beginPanelDrag() {
    if (!gScreen || gDragging) return;
    auto eventSystem = UnityEngine::EventSystems::EventSystem::get_current();
    if (!eventSystem) return;
    auto vrInputModule = eventSystem->get_currentInputModule().try_cast<VRUIControls::VRInputModule>().value_or(nullptr);
    if (!vrInputModule) return;
    auto vrPointer = vrInputModule->_vrPointer;
    if (!vrPointer) return;
    auto vrController = vrPointer->_lastSelectedVrController;
    if (!vrController) return;
    auto anchor = vrController->_viewAnchorTransform;
    if (!anchor) return;

    auto screenTransform = gScreen->get_transform();
    auto anchorPos = anchor->get_position();
    auto anchorRot = anchor->get_rotation();
    gGrabOffset = UnityEngine::Quaternion::op_Multiply(
        UnityEngine::Quaternion::Inverse(anchorRot),
        UnityEngine::Vector3::op_Subtraction(screenTransform->get_position(), anchorPos));
    gGrabRot = UnityEngine::Quaternion::op_Multiply(UnityEngine::Quaternion::Inverse(anchorRot),
                                                   screenTransform->get_rotation());
    gDragController = vrController;
    gPanelTriggerSeen = false;
    if (vrController) {
        float trigger = vrController->get_triggerValue();
        gPanelTriggerSeen = trigger > 0.5f;
    }
    gDragging = true;
    PaperLogger.info("Panel grab started");
}

void endPanelDrag() {
    if (!gDragging) return;
    gDragging = false;
    gDragController = nullptr;
    gPanelTriggerSeen = false;
    savePanelPose();
    setStatus("Panel position saved.");
}

void updatePanelDrag() {
    if (!gDragging) return;
    if (!gScreen || !gDragController) {
        gDragging = false;
        gDragController = nullptr;
        gPanelTriggerSeen = false;
        return;
    }
    float trigger = gDragController->get_triggerValue();
    if (trigger > 0.5f) gPanelTriggerSeen = true;
    if (gPanelTriggerSeen && trigger < 0.15f) {
        // The trigger was released but the pointer-up event was missed.
        endPanelDrag();
        return;
    }
    auto anchor = gDragController->_viewAnchorTransform;
    if (!anchor) {
        endPanelDrag();
        return;
    }

    auto screenTransform = gScreen->get_transform();
    auto anchorPos = anchor->get_position();
    auto anchorRot = anchor->get_rotation();
    auto targetPos = UnityEngine::Vector3::op_Addition(anchorPos, UnityEngine::Quaternion::op_Multiply(anchorRot, gGrabOffset));
    auto targetRot = UnityEngine::Quaternion::op_Multiply(anchorRot, gGrabRot);

    float dt = UnityEngine::Time::get_unscaledDeltaTime();
    float posT = 10.0f * dt;
    if (posT > 1.0f) posT = 1.0f;
    float rotT = 5.0f * dt;
    if (rotT > 1.0f) rotT = 1.0f;
    screenTransform->SetPositionAndRotation(
        UnityEngine::Vector3::Lerp(screenTransform->get_position(), targetPos, posT),
        UnityEngine::Quaternion::Lerp(screenTransform->get_rotation(), targetRot, rotT));
}

void beginBarDrag(UnityEngine::EventSystems::PointerEventData* eventData) {
    gBarLastTarget = -1000.0f;
    applyBarPointer(eventData);
    // Remember the controller so the bar follows the pointer ray every frame.
    gBarController = nullptr;
    gBarDragging = false;
    gBarTriggerSeen = false;
    gBarDragStart = UnityEngine::Time::get_unscaledTime();
    if (gBarRect) {
        auto eventSystem = UnityEngine::EventSystems::EventSystem::get_current();
        if (eventSystem) {
            auto vrInputModule =
                eventSystem->get_currentInputModule().try_cast<VRUIControls::VRInputModule>().value_or(nullptr);
            if (vrInputModule) {
                auto vrPointer = vrInputModule->_vrPointer;
                if (vrPointer) {
                    gBarController = vrPointer->_lastSelectedVrController;
                    gBarDragging = gBarController != nullptr;
                }
            }
        }
    }
    PaperLogger.info("Preview bar drag start (ray={})", gBarDragging);
}

void updateBarDrag(UnityEngine::EventSystems::PointerEventData* eventData) {
    applyBarPointer(eventData);
}

// Free drag: every frame, find where the controller ray hits the bar plane and
// move the playhead (and the base practice time) to that point.
void updateBarDragFromRay() {
    if (!gBarDragging) return;
    auto* controller = alive(gController);
    auto* rectTransform = alive(gBarRect);
    if (!controller || !rectTransform || !gBarController) {
        gBarDragging = false;
        gBarController = nullptr;
        gBarTriggerSeen = false;
        return;
    }
    float trigger = gBarController->get_triggerValue();
    if (trigger > 0.5f) gBarTriggerSeen = true;
    if (gBarTriggerSeen && trigger < 0.15f) {
        gBarDragging = false;
        gBarController = nullptr;
        gBarTriggerSeen = false;
        PaperLogger.info("Preview bar drag end (trigger released)");
        return;
    }
    // Safety: if no trigger press is seen shortly after the pointer down, stop
    // the free drag so it cannot stay active by itself.
    if (!gBarTriggerSeen && UnityEngine::Time::get_unscaledTime() - gBarDragStart > 0.4f) {
        gBarDragging = false;
        gBarController = nullptr;
        return;
    }
    auto anchor = gBarController->_viewAnchorTransform;
    if (!anchor) {
        gBarDragging = false;
        gBarController = nullptr;
        return;
    }
    UnityEngine::Vector3 origin = anchor->get_position();
    UnityEngine::Vector3 dir = anchor->get_forward();
    UnityEngine::Vector3 planePoint = rectTransform->get_position();
    UnityEngine::Vector3 normal = rectTransform->get_forward();
    float denom = UnityEngine::Vector3::Dot(dir, normal);
    if (std::fabs(denom) < 0.0005f) return;
    float tHit = UnityEngine::Vector3::Dot(UnityEngine::Vector3::op_Subtraction(planePoint, origin), normal) / denom;
    if (tHit <= 0.02f || tHit > 20.0f) return;
    UnityEngine::Vector3 hit = UnityEngine::Vector3::op_Addition(origin, UnityEngine::Vector3::op_Multiply(dir, tHit));
    UnityEngine::Vector3 local = rectTransform->InverseTransformPoint(hit);
    auto rect = rectTransform->get_rect();
    float width = rect.get_width();
    if (!(width > 0.001f)) return;
    float frac = (local.x - rect.get_xMin()) / width;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    float limit = previewSongLength();
    float maxStart = controller->____maxStartSongTime;
    if (maxStart > 0.0f && maxStart < limit) limit = maxStart;
    if (!(limit > 0.1f)) return;
    float target = frac * limit;
    if (std::fabs(target - gBarLastTarget) < 0.04f) return;
    gBarLastTarget = target;
    seekPracticeMenuTo(target);
}

void endBarDrag(UnityEngine::EventSystems::PointerEventData* eventData) {
    if (gBarDragging) updateBarDragFromRay();
    gBarDragging = false;
    gBarController = nullptr;
    gBarTriggerSeen = false;
    gBarDragStart = 0.0f;
    PaperLogger.info("Preview bar drag end");
}

void setPracticeMenuOpener(PracticeMenuOpener opener) {
    gPracticeOpener = opener;
}

void setPracticeMenuActive(bool active) {
    gPracticeMenuActive = active;
}

void setPracticeMenuController(GlobalNamespace::PracticeViewController* controller) {
    if (controller) gLastController = controller;
}

void initPracticeWatcher() {
    if (gWatcherCreated) return;
    auto components = ArrayW<System::Type*>(static_cast<il2cpp_array_size_t>(1));
    components[0] = csTypeOf(UnityEngine::Transform*);
    auto* go = UnityEngine::GameObject::New_ctor(StringW("LyricPracticeWatcher"), components);
    if (!go) return;
    go->AddComponent<LyricPractice::PracticeWatcher*>();
    UnityEngine::Object::DontDestroyOnLoad(go);
    gWatcherCreated = true;
    PaperLogger.info("Practice watcher created");
}

// Called every frame by the watcher. The panel shows only in the practice menu:
// hide it when the practice menu is not active or a song is running, and open
// it again if the practice menu is active but the panel is gone.
void watchPracticeMenu() {
    if (gPanelVisible && !gScreen) {
        PaperLogger.info("Practice watcher: panel object is gone, resetting panel state");
        hidePracticeMenuLyrics();
    }
    if (!gSettings.enabled) {
        if (gPanelVisible) hidePracticeMenuLyrics();
        return;
    }
    float now = UnityEngine::Time::get_time();
    if (now - gLastWatchTime < 0.5f) return;
    gLastWatchTime = now;
    bool inSong = sessionActive();
    if (gPanelVisible && (!gPracticeMenuActive || inSong)) {
        PaperLogger.info("Practice watcher: closing the lyrics panel (menu active={}, song={})", gPracticeMenuActive, inSong);
        hidePracticeMenuLyrics();
        return;
    }
    if (gPanelVisible) return;
    if (!gPracticeOpener || !gPracticeMenuActive || inSong) return;
    auto* controller = alive(gLastController);
    if (!controller) return;
    auto go = controller->get_gameObject();
    if (!go || !go->get_activeInHierarchy()) return;
    if (!controller->____beatmapLevel || !controller->____practiceSettings) return;
    PaperLogger.info("Practice watcher: practice menu is active, opening the lyrics panel");
    gPracticeOpener(controller);
}

void loadSettings() {
    std::ifstream in(kSettingsPath, std::ios::binary);
    if (!in) return;
    std::string line;
    auto readFlag = [](const std::string& value) { return !value.empty() && value[0] != '0'; };
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        float parsed = 0.0f;
        if (key == "enabled") gSettings.enabled = readFlag(value);
        else if (key == "scale") { if (parseSettingFloat(value, parsed)) gSettings.scale = parsed; }
        else if (key == "moved") gSettings.moved = readFlag(value);
        else if (key == "posX") { if (parseSettingFloat(value, parsed)) gSettings.posX = parsed; }
        else if (key == "posY") { if (parseSettingFloat(value, parsed)) gSettings.posY = parsed; }
        else if (key == "posZ") { if (parseSettingFloat(value, parsed)) gSettings.posZ = parsed; }
        else if (key == "rotX") { if (parseSettingFloat(value, parsed)) gSettings.rotX = parsed; }
        else if (key == "rotY") { if (parseSettingFloat(value, parsed)) gSettings.rotY = parsed; }
        else if (key == "rotZ") { if (parseSettingFloat(value, parsed)) gSettings.rotZ = parsed; }
        else if (key == "brightness") { if (parseSettingFloat(value, parsed)) gSettings.brightness = parsed; }
        else if (key == "bgOpacity") { if (parseSettingFloat(value, parsed)) gSettings.bgOpacity = parsed; }
        else if (key == "bgColor0") parseHexColor(value, gSettings.bgColor0);
        else if (key == "bgColor1") parseHexColor(value, gSettings.bgColor1);
        else if (key == "showFrame") gSettings.showFrame = readFlag(value);
        else if (key == "showLines") gSettings.showLines = readFlag(value);
        else if (key == "showTitle") gSettings.showTitle = readFlag(value);
        else if (key == "showSong") gSettings.showSong = readFlag(value);
        else if (key == "showStatus") gSettings.showStatus = readFlag(value);
        else if (key == "showPreview") gSettings.showPreview = readFlag(value);
        else if (key == "autoLeft") gSettings.autoLeft = readFlag(value);
        else if (key == "autoHeight") { if (parseSettingFloat(value, parsed)) gSettings.autoHeight = parsed; }
        else if (key == "autoCloser") { if (parseSettingFloat(value, parsed)) gSettings.autoCloser = parsed; }
        else if (key == "fontSize") { if (parseSettingFloat(value, parsed)) gSettings.fontSize = parsed; }
        else if (key == "lineSpacing") { if (parseSettingFloat(value, parsed)) gSettings.lineSpacing = parsed; }
        else if (key == "lyricOffset") { if (parseSettingFloat(value, parsed)) gSettings.lyricOffset = parsed; }
        else if (key == "leadIn") { if (parseSettingFloat(value, parsed)) gSettings.leadIn = parsed; }
        else if (key == "followPreview") gSettings.followPreview = readFlag(value);
        else if (key == "timestamps") gSettings.timestamps = readFlag(value);
        else if (key == "centerText") gSettings.centerText = readFlag(value);
        else if (key == "boldText") gSettings.boldText = readFlag(value);
        else if (key == "waveHeight") { if (parseSettingFloat(value, parsed)) gSettings.waveHeight = parsed; }
        else if (key == "waveAnimate") gSettings.waveAnimate = readFlag(value);
        else if (key == "previewBand") { if (parseSettingFloat(value, parsed)) gSettings.previewBand = parsed; }
        else if (key == "showMapNotes") gSettings.showMapNotes = readFlag(value);
        else if (key == "showMapScreen") gSettings.showMapScreen = readFlag(value);
        else if (key == "waveTheme") { if (parseSettingFloat(value, parsed)) gSettings.waveTheme = static_cast<int>(parsed); }
        else if (key == "autoDownload") gSettings.autoDownload = readFlag(value);
        else if (key == "lyricColor") parseHexColor(value, gSettings.lyricColor);
        else if (key == "selectedColor") parseHexColor(value, gSettings.selectedColor);
        else if (key == "timeColor") parseHexColor(value, gSettings.timeColor);
        else if (key == "songColor") parseHexColor(value, gSettings.songColor);
        else if (key == "accentA") parseHexColor(value, gSettings.accentA);
        else if (key == "accentB") parseHexColor(value, gSettings.accentB);
    }
    gSettings.scale = clampFloat(gSettings.scale, 0.4f, 2.0f, 1.0f);
    gSettings.brightness = clampFloat(gSettings.brightness, 0.4f, 1.0f, 0.75f);
    gSettings.bgOpacity = clampFloat(gSettings.bgOpacity, 0.0f, 1.0f, 0.97f);
    gSettings.autoHeight = clampFloat(gSettings.autoHeight, -0.6f, 0.6f, 0.0f);
    gSettings.autoCloser = clampFloat(gSettings.autoCloser, 0.6f, 2.4f, 1.25f);
    gSettings.fontSize = clampFloat(gSettings.fontSize, 2.4f, 6.5f, 4.2f);
    gSettings.lineSpacing = clampFloat(gSettings.lineSpacing, 0.6f, 2.0f, 1.0f);
    gSettings.lyricOffset = clampFloat(gSettings.lyricOffset, -2.0f, 2.0f, 0.0f);
    gSettings.leadIn = clampFloat(gSettings.leadIn, 0.0f, 5.0f, 0.0f);
    gSettings.waveHeight = clampFloat(gSettings.waveHeight, 0.5f, 1.8f, 1.0f);
    gSettings.previewBand = clampFloat(gSettings.previewBand, 4.0f, 30.0f, 10.0f);
    if (gSettings.waveTheme < 0) gSettings.waveTheme = 0;
    if (gSettings.waveTheme > 4) gSettings.waveTheme = 4;
    if (gSettings.moved && (!std::isfinite(gSettings.posX) || !std::isfinite(gSettings.posY) ||
                            !std::isfinite(gSettings.posZ) || !std::isfinite(gSettings.rotX) ||
                            !std::isfinite(gSettings.rotY) || !std::isfinite(gSettings.rotZ))) {
        gSettings.moved = false;
    }
    PaperLogger.info("Loaded settings: enabled={}, scale={:.2f}, brightness={:.2f}, font={:.1f}, spacing={:.2f}, waveTheme={}, moved={}",
                     gSettings.enabled, gSettings.scale, gSettings.brightness, gSettings.fontSize, gSettings.lineSpacing,
                     gSettings.waveTheme, gSettings.moved);
}

void buildGameplaySetupTab() {
    auto* tabTransform = gSettingsTabTransform.ptr();
    if (!tabTransform) return;
    if (gSettingsContainer) {
        auto* old = gSettingsContainer.ptr();
        if (old) {
            old->SetActive(false);
            UnityEngine::Object::Destroy(old);
        }
        gSettingsContainer = nullptr;
    }

    auto* container = BSML::Lite::CreateScrollableSettingsContainer(BSML::Lite::TransformWrapper(tabTransform));
    if (!container) return;
    gSettingsContainer = container;
    auto parent = BSML::Lite::TransformWrapper(container->get_transform());

    auto addHeading = [&parent](const char* label) {
        auto* text = BSML::Lite::CreateText(parent, StringW(label), TMPro::FontStyles::Bold, 4.2f,
                                           UnityEngine::Vector2(0.0f, 0.0f), UnityEngine::Vector2(70.0f, 8.0f));
        if (text) {
            text->set_alignment(TMPro::TextAlignmentOptions::Center);
            text->set_color(dim(gSettings.accentA));
            text->set_raycastTarget(false);
        }
    };
    auto addToggle = [&parent](const char* label, bool value, std::function<void(bool)> onChange) {
        BSML::Lite::CreateToggle(parent, StringW(label), value, std::move(onChange));
    };
    auto addSlider = [&parent](const char* label, float increment, float value, float minValue, float maxValue,
                               std::function<void(float)> onChange) {
        BSML::Lite::CreateSliderSetting(parent, StringW(label), increment, value, minValue, maxValue, std::move(onChange));
    };
    auto addColor = [&parent](const char* label, const UnityEngine::Color& color,
                              std::function<void(UnityEngine::Color)> onChange) {
        BSML::Lite::CreateColorPicker(parent, StringW(label), color, std::move(onChange));
    };

    addHeading("LYRICPRACTICE SETTINGS");
    auto* info = BSML::Lite::CreateText(parent, StringW("Settings save automatically."), 3.2f,
                                        UnityEngine::Vector2(0.0f, 0.0f), UnityEngine::Vector2(70.0f, 6.0f));
    if (info) {
        info->set_alignment(TMPro::TextAlignmentOptions::Center);
        info->set_color(dim(kColorMuted));
        info->set_raycastTarget(false);
    }

    addHeading("PANEL");
    addToggle("Show lyrics panel", gSettings.enabled, [](bool v) {
        gSettings.enabled = v;
        saveSettings();
        if (!v) {
            hidePracticeMenuLyrics();
        } else {
            refreshPanelLive();
        }
    });
    addSlider("Panel size", 0.05f, gSettings.scale, 0.4f, 2.0f, [](float v) {
        gSettings.scale = clampFloat(v, 0.4f, 2.0f, 1.0f);
        saveSettings();
        applyPanelScale();
    });
    addSlider("Brightness", 0.05f, gSettings.brightness, 0.4f, 1.0f, [](float v) {
        gSettings.brightness = clampFloat(v, 0.4f, 1.0f, 0.75f);
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Background opacity", 0.05f, gSettings.bgOpacity, 0.0f, 1.0f, [](float v) {
        gSettings.bgOpacity = clampFloat(v, 0.0f, 1.0f, 0.97f);
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show neon frame", gSettings.showFrame, [](bool v) {
        gSettings.showFrame = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show glow lines", gSettings.showLines, [](bool v) {
        gSettings.showLines = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show title", gSettings.showTitle, [](bool v) {
        gSettings.showTitle = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show song name", gSettings.showSong, [](bool v) {
        gSettings.showSong = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show status line", gSettings.showStatus, [](bool v) {
        gSettings.showStatus = v;
        saveSettings();
        refreshPanelLive();
    });
    BSML::Lite::CreateUIButton(parent, StringW("Reset panel position"), UnityEngine::Vector2(0.0f, 0.0f),
                               UnityEngine::Vector2(60.0f, 8.0f), []() {
                                   gSettings.moved = false;
                                   saveSettings();
                                   refreshPanelLive("Panel position reset.");
                               });

    addHeading("PLACEMENT (AUTO)");
    addToggle("Place panel on left", gSettings.autoLeft, [](bool v) {
        gSettings.autoLeft = v;
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Auto height offset (m)", 0.05f, gSettings.autoHeight, -0.6f, 0.6f, [](float v) {
        gSettings.autoHeight = clampFloat(v, -0.6f, 0.6f, 0.0f);
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Auto distance to player (m)", 0.05f, gSettings.autoCloser, 0.6f, 2.4f, [](float v) {
        gSettings.autoCloser = clampFloat(v, 0.6f, 2.4f, 1.25f);
        saveSettings();
        refreshPanelLive();
    });

    addHeading("LYRICS TEXT");
    addSlider("Lyrics font size", 0.1f, gSettings.fontSize, 2.4f, 6.5f, [](float v) {
        gSettings.fontSize = clampFloat(v, 2.4f, 6.5f, 4.2f);
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Line spacing", 0.05f, gSettings.lineSpacing, 0.6f, 2.0f, [](float v) {
        gSettings.lineSpacing = clampFloat(v, 0.6f, 2.0f, 1.0f);
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Lyric timing offset (s)", 0.05f, gSettings.lyricOffset, -2.0f, 2.0f, [](float v) {
        gSettings.lyricOffset = clampFloat(v, -2.0f, 2.0f, 0.0f);
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Lead-in before tapped line (s)", 0.1f, gSettings.leadIn, 0.0f, 5.0f, [](float v) {
        gSettings.leadIn = clampFloat(v, 0.0f, 5.0f, 0.0f);
        saveSettings();
    });
    addToggle("Follow preview playhead in list", gSettings.followPreview, [](bool v) {
        gSettings.followPreview = v;
        saveSettings();
    });
    addToggle("Show time stamps", gSettings.timestamps, [](bool v) {
        gSettings.timestamps = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Center lyrics", gSettings.centerText, [](bool v) {
        gSettings.centerText = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Bold lyrics", gSettings.boldText, [](bool v) {
        gSettings.boldText = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Auto-download missing lyrics", gSettings.autoDownload, [](bool v) {
        gSettings.autoDownload = v;
        saveSettings();
    });

    addHeading("COLORS");
    addColor("Lyrics color", gSettings.lyricColor, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.lyricColor = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Selected line color", gSettings.selectedColor, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.selectedColor = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Time stamp color", gSettings.timeColor, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.timeColor = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Song name color", gSettings.songColor, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.songColor = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Accent color A", gSettings.accentA, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.accentA = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Accent color B", gSettings.accentB, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.accentB = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Background color top", gSettings.bgColor0, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.bgColor0 = c;
        saveSettings();
        refreshPanelLive();
    });
    addColor("Background color bottom", gSettings.bgColor1, [](UnityEngine::Color c) {
        c.a = 1.0f;
        gSettings.bgColor1 = c;
        saveSettings();
        refreshPanelLive();
    });

    addHeading("PREVIEW BAR");
    addToggle("Show preview bar", gSettings.showPreview, [](bool v) {
        gSettings.showPreview = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show beat map notes", gSettings.showMapNotes, [](bool v) {
        gSettings.showMapNotes = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Show detailed beat map screen", gSettings.showMapScreen, [](bool v) {
        gSettings.showMapScreen = v;
        saveSettings();
        refreshPanelLive();
    });
    addToggle("Animate waveform", gSettings.waveAnimate, [](bool v) {
        gSettings.waveAnimate = v;
        saveSettings();
    });
    std::array<std::string_view, 5> themeNames = {"Fire", "Ocean", "Matrix", "Candy", "Mono"};
    int themeIndex = gSettings.waveTheme;
    if (themeIndex < 0) themeIndex = 0;
    if (themeIndex > 4) themeIndex = 4;
    BSML::Lite::CreateDropdown(
        parent, StringW("Waveform theme"), StringW(std::string(themeNames[static_cast<size_t>(themeIndex)])),
        std::span<std::string_view>(themeNames.data(), themeNames.size()), [](StringW value) {
            std::string name(value);
            int idx = 0;
            if (name == "Ocean") idx = 1;
            else if (name == "Matrix") idx = 2;
            else if (name == "Candy") idx = 3;
            else if (name == "Mono") idx = 4;
            gSettings.waveTheme = idx;
            saveSettings();
            if (gMapTexture) drawWaveTexture();
        });
    addSlider("Waveform bar height", 0.05f, gSettings.waveHeight, 0.5f, 1.8f, [](float v) {
        gSettings.waveHeight = clampFloat(v, 0.5f, 1.8f, 1.0f);
        saveSettings();
        refreshPanelLive();
    });
    addSlider("Preview window (seconds)", 1.0f, gSettings.previewBand, 4.0f, 30.0f, [](float v) {
        gSettings.previewBand = clampFloat(v, 4.0f, 30.0f, 10.0f);
        saveSettings();
        if (gMapTexture) drawWaveTexture();
    });

    addHeading("RESET");
    BSML::Lite::CreateUIButton(parent, StringW("Reset all settings to defaults"), UnityEngine::Vector2(0.0f, 0.0f),
                               UnityEngine::Vector2(70.0f, 8.0f), []() {
                                   gSettings = ModSettings();
                                   saveSettings();
                                   applyPanelScale();
                                   refreshPanelLive("All settings reset to defaults.");
                                   buildGameplaySetupTab();
                               });
}

void gameplaySetupDidActivate(UnityEngine::GameObject* tab, bool firstActivation) {
    if (!tab || !firstActivation) return;
    gSettingsTabTransform = tab->get_transform();
    buildGameplaySetupTab();
}

void beginSession(const SessionInfo& info) {
    gInfo = info;
    gActive = true;
}

bool sessionActive() { return gActive; }

const SessionInfo& currentSession() { return gInfo; }

void endSession() {
    gInfo = SessionInfo{};
    gActive = false;
}

void seekPracticeMenuTo(float seconds) {
    auto* controller = alive(gController);
    if (!controller) {
        setStatus("Practice menu not open.");
        return;
    }

    float maxStart = controller->____maxStartSongTime;
    float target = seconds;
    if (target < 0.0f) target = 0.0f;
    if (maxStart > 0.0f && target > maxStart) target = maxStart;

    // Set the practice settings directly: this is the value the Play button reads.
    auto* settings = controller->____practiceSettings;
    float settingsBefore = settings ? settings->get_startSongTime() : -1.0f;

    // Move the slider through its normalized value: this is the same path as a
    // drag, so the handle, the time label and the preview all follow.
    // Do NOT change min/max: the practice menu keeps this slider at 0..1 and
    // maps that value to song time itself.
    auto slider = controller->____songStartSlider;
    float minV = -1.0f, maxV = -1.0f, before = -1.0f, after = -1.0f, normalized = -1.0f;
    int32_t timeType = -1;
    bool valuesValid = false;
    float lower = -1.0f, upper = -1.0f;
    std::string textBefore, textAfter, labelBefore, labelAfter;
    if (slider) {
        auto* sliderPtr = slider.ptr();
        minV = sliderPtr->get_minValue();
        maxV = sliderPtr->get_maxValue();
        before = sliderPtr->get_value();
        timeType = static_cast<int32_t>(sliderPtr->____timeType);
        valuesValid = sliderPtr->____valuesValid;
        lower = sliderPtr->____lowerValue;
        upper = sliderPtr->____upperValue;
        if (sliderPtr->____valueText) textBefore = std::string(sliderPtr->____valueText->get_text());
        if (controller->____value) labelBefore = std::string(controller->____value->get_text());

        float span = maxStart;
        if (span <= 0.0f) span = controller->____songLength;
        if (span <= 0.0f) span = 1.0f;
        if (minV >= -0.5f && maxV <= 1.5f) {
            // Normalized slider: 0..1 maps to 0..maxStartSongTime.
            if (maxV > minV) normalized = (target / span - minV) / (maxV - minV);
            else normalized = target / span;
        } else if (maxV > minV) {
            // Seconds slider: 0..song length.
            normalized = (target - minV) / (maxV - minV);
        }
        if (normalized < 0.0f) normalized = 0.0f;
        if (normalized > 1.0f) normalized = 1.0f;
        sliderPtr->set_normalizedValue(normalized);
        after = sliderPtr->get_value();
        // Send the same value a drag sends, so the menu updates its start time.
        controller->HandleSongStartSliderValueDidChange(sliderPtr, after);
        if (sliderPtr->____valueText) textAfter = std::string(sliderPtr->____valueText->get_text());
        if (controller->____value) labelAfter = std::string(controller->____value->get_text());
    }

    // Make sure the practice settings hold the exact time even if the menu
    // handler works on the slider value directly.
    if (settings) settings->set_startSongTime(target);
    controller->____currentPlayingStartTime = target;
    if (gPreviewPlaying) stopPreviewPlayback(true);
    setWaveTime(target, 0.0f);

    PaperLogger.info("Seek to {:.2f}s (maxStart={:.2f}, type={}, valid={}, bounds={:.2f}..{:.2f}, min={:.2f}, max={:.2f}, before={:.2f}, norm={:.3f}, after={:.2f}, textBefore='{}', textAfter='{}', labelBefore='{}', labelAfter='{}', settingsBefore={:.2f}, settingsStart={:.2f})",
                     target, maxStart, timeType, valuesValid, lower, upper, minV, maxV, before, normalized, after,
                     textBefore, textAfter, labelBefore, labelAfter, settingsBefore,
                     settings ? settings->get_startSongTime() : -1.0f);
    setStatus("Practice start set to " + formatTime(target) + ".");
}

void showPracticeMenuLyrics(const std::string& songName, const std::string& songAuthor,
                            const std::vector<LyricLine>& lines, bool hasLyrics,
                            const std::string& songFolder,
                            GlobalNamespace::PracticeViewController* controller) {
    std::vector<LyricLine> linesCopy(lines);
    hidePracticeMenuLyrics();

    gSongName = songName;
    gSongAuthor = songAuthor;
    gSongFolder = songFolder;
    gLines = std::move(linesCopy);
    gHasLyrics = hasLyrics && !gLines.empty();
    gController = controller;
    if (controller) gLastController = controller;
    gStatus.clear();

    if (!gSettings.enabled) return;
    loadMapPreviewFor(gSongFolder, controller);

    auto addScaled = [](UnityEngine::Vector3 base, UnityEngine::Vector3 dir, float amount) {
        return UnityEngine::Vector3(base.x + dir.x * amount, base.y + dir.y * amount, base.z + dir.z * amount);
    };

    // Put the panel next to the practice menu, in the same plane and at the
    // same angle as the menu. A saved position (after the user drags it) wins.
    UnityEngine::Vector3 position(1.35f, 1.95f, 1.75f);
    UnityEngine::Quaternion rotation = UnityEngine::Quaternion::get_identity();
    bool placed = false;
    if (gSettings.moved && std::isfinite(gSettings.posX) && std::isfinite(gSettings.posY) &&
        std::isfinite(gSettings.posZ) && std::isfinite(gSettings.rotX) && std::isfinite(gSettings.rotY) &&
        std::isfinite(gSettings.rotZ)) {
        position = UnityEngine::Vector3(gSettings.posX, gSettings.posY, gSettings.posZ);
        rotation = UnityEngine::Quaternion::Euler(gSettings.rotX, gSettings.rotY, gSettings.rotZ);
        placed = true;
    }
    if (!placed && controller) {
        auto vcTransform = controller->get_transform();
        if (vcTransform) {
            auto vcPos = vcTransform->get_position();
            auto vcRot = vcTransform->get_rotation();
            auto vcRight = vcTransform->get_right();
            float worldWidth = 0.0f;
            auto* vcRect = vcTransform->GetComponent<UnityEngine::RectTransform*>();
            if (vcRect) {
                auto scale = vcRect->get_lossyScale();
                worldWidth = std::abs(vcRect->get_rect().get_width() * scale.x);
            }
            bool widthOk = worldWidth > 0.5f && worldWidth < 12.0f;
            if (!widthOk) worldWidth = 3.2f;
            // Same height and angle as the menu, beside its edge and closer to
            // the player so the lyrics are easy to read.
            float side = worldWidth * 0.36f;
            if (side < 1.3f) side = 1.3f;
            if (side > 2.1f) side = 2.1f;
            float sideSign = gSettings.autoLeft ? -1.0f : 1.0f;
            float towardPlayer = clampFloat(gSettings.autoCloser, 0.6f, 2.4f, 1.25f);
            float heightOffset = clampFloat(gSettings.autoHeight, -0.6f, 0.6f, 0.0f);
            position = addScaled(vcPos, vcRight, side * sideSign);
            auto vcForward = vcTransform->get_forward();
            position = addScaled(position, vcForward, -towardPlayer);
            auto vcUp = vcTransform->get_up();
            position = addScaled(position, vcUp, heightOffset);
            rotation = vcRot;
            placed = true;
            auto euler = vcRot.get_eulerAngles();
            PaperLogger.info("Panel beside menu: vc=({:.2f},{:.2f},{:.2f}) width={:.2f} widthOk={} side={:.2f} left={} closer={:.2f} height={:.2f} panel=({:.2f},{:.2f},{:.2f}) euler=({:.0f},{:.0f},{:.0f})",
                             vcPos.x, vcPos.y, vcPos.z, worldWidth, widthOk, side, gSettings.autoLeft, towardPlayer,
                             heightOffset, position.x, position.y, position.z, euler.x, euler.y, euler.z);
        }
    }
    if (!placed) {
        // Fallback: in front of the player, level (yaw only), a bit to the side.
        auto camera = UnityEngine::Camera::get_main();
        if (camera) {
            auto camTransform = camera->get_transform();
            auto camEuler = camTransform->get_rotation().get_eulerAngles();
            rotation = UnityEngine::Quaternion::Euler(0.0f, camEuler.y, 0.0f);
            position = camTransform->get_position();
            float sideSign = gSettings.autoLeft ? -1.0f : 1.0f;
            float heightOffset = clampFloat(gSettings.autoHeight, -0.6f, 0.6f, 0.0f);
            position = addScaled(position, camTransform->get_forward(), 2.2f);
            position = addScaled(position, camTransform->get_right(), 0.85f * sideSign);
            position = addScaled(position, camTransform->get_up(), heightOffset);
        }
    }

    const UnityEngine::Vector2 screenSize(kScreenWidth, kScreenHeight);

    // Keep one panel object for the whole session: rebuild it in place instead of
    // making a new screen each time, so two panels can never show at once. Only
    // make a new one if the game destroyed the old screen (for example after a scene load).
    BSML::FloatingScreen* screen = nullptr;
    UnityEngine::GameObject* screenGo = nullptr;
    if (gScreen) {
        screen = gScreen.ptr();
        if (screen) screenGo = screen->get_gameObject();
    }
    bool newScreen = false;
    if (!screenGo) {
        // The panel is moved by our own grab handler on the background, so no
        // BSML handle object is needed.
        screen = BSML::Lite::CreateFloatingScreen(screenSize, position, rotation.get_eulerAngles(), 0.0f, true, false,
                                                  BSML::Side::Full);
        if (!screen) {
            PaperLogger.warn("Could not create the practice lyrics panel");
            return;
        }
        screenGo = screen->get_gameObject();
        if (!screenGo) return;
        screenGo->set_name(StringW("LyricPracticePanel"));
        gScreen = screen;
        newScreen = true;
    }
    auto screenTransform = screen->get_transform();

    // Remove the UI children of the previous build, but keep the BSML background ("bg").
    auto bgTransform = screenTransform->Find(StringW("bg"));
    UnityEngine::GameObject* bgGo = bgTransform ? bgTransform->get_gameObject() : nullptr;
    {
        std::vector<UnityW<UnityEngine::Transform>> stale;
        int childCount = screenTransform->get_childCount();
        for (int i = 0; i < childCount; ++i) {
            auto child = screenTransform->GetChild(i);
            if (!child) continue;
            auto childGo = child->get_gameObject();
            if (childGo && bgGo && childGo.unsafePtr() == bgGo) continue;
            stale.push_back(child);
        }
        for (auto& child : stale) {
            if (!child) continue;
            auto childGo = child->get_gameObject();
            if (childGo) {
                childGo->SetActive(false);
                UnityEngine::Object::Destroy(childGo);
            }
        }
    }

    screenTransform->set_position(position);
    screenTransform->set_rotation(rotation);
    auto* screenRect = screenTransform->GetComponent<UnityEngine::RectTransform*>();
    if (screenRect) screenRect->set_sizeDelta(screenSize);
    applyPanelScale();
    screenGo->SetActive(true);
    if (!screenGo->GetComponent<LyricPractice::DownloadPoller*>()) {
        screenGo->AddComponent<LyricPractice::DownloadPoller*>();
    }
    gPanelVisible = true;
    if (newScreen) PaperLogger.info("Practice panel created");

    // Neon night gradient on the panel background. The background also takes
    // the grab press, so the player can hold trigger and move the panel.
    if (bgTransform) {
        auto* bgImage = bgTransform->GetComponent<HMUI::ImageView*>();
        if (bgImage) {
            float opacity = clampFloat(gSettings.bgOpacity, 0.0f, 1.0f, 0.97f);
            bgImage->set_gradient(true);
            bgImage->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, opacity)));
            bgImage->set_color0(dim(UnityEngine::Color(gSettings.bgColor0.r, gSettings.bgColor0.g, gSettings.bgColor0.b, opacity)));
            bgImage->set_color1(dim(UnityEngine::Color(gSettings.bgColor1.r, gSettings.bgColor1.g, gSettings.bgColor1.b, opacity)));
            bgImage->set_raycastTarget(true);
            if (bgGo && !bgGo->GetComponent<LyricPractice::PanelGrabber*>()) {
                bgGo->AddComponent<LyricPractice::PanelGrabber*>();
            }
        }
    }

    // Neon frame around the whole panel, drawn just above the background.
    if (gSettings.showFrame) {
        gFrameTexture = makePanelFrameTexture();
    } else {
        gFrameTexture = nullptr;
    }
    if (gSettings.showLines) {
        gLineTexture = makeGlowLineTexture();
    } else {
        gLineTexture = nullptr;
    }
    if (gFrameTexture) {
        auto components = ArrayW<System::Type*>(static_cast<il2cpp_array_size_t>(2));
        components[0] = csTypeOf(UnityEngine::RectTransform*);
        components[1] = csTypeOf(UnityEngine::UI::RawImage*);
        auto* frameGo = UnityEngine::GameObject::New_ctor(StringW("NeonFrame"), components);
        if (frameGo) {
            frameGo->set_layer(5);
            auto frameTransform = frameGo->get_transform();
            frameTransform->SetParent(screen->get_transform(), false);
            if (bgTransform) frameTransform->SetSiblingIndex(bgTransform->GetSiblingIndex() + 1);
            auto* frameRect = frameGo->GetComponent<UnityEngine::RectTransform*>();
            if (frameRect) {
                frameRect->set_anchorMin(UnityEngine::Vector2(0.0f, 0.0f));
                frameRect->set_anchorMax(UnityEngine::Vector2(1.0f, 1.0f));
                frameRect->set_offsetMin(UnityEngine::Vector2(0.0f, 0.0f));
                frameRect->set_offsetMax(UnityEngine::Vector2(0.0f, 0.0f));
                frameRect->set_anchoredPosition(UnityEngine::Vector2(0.0f, 0.0f));
                frameRect->set_sizeDelta(UnityEngine::Vector2(0.0f, 0.0f));
            }
            auto* frameRaw = frameGo->GetComponent<UnityEngine::UI::RawImage*>();
            if (frameRaw) {
                frameRaw->set_texture(gFrameTexture.ptr());
                frameRaw->set_raycastTarget(false);
                frameRaw->set_color(textureTint());
                useNoGlowMaterial(frameRaw);
            }
            frameGo->SetActive(true);
        }
    }

    // Top row: gradient title, then the song name.
    if (gSettings.showTitle) {
        std::string titleText = gradientText("LYRICPRACTICE");
        auto* headerText = BSML::Lite::CreateText(
            BSML::Lite::TransformWrapper(screen->get_transform()), StringW(titleText), TMPro::FontStyles::Bold, 5.4f,
            UnityEngine::Vector2(0.0f, 35.4f), UnityEngine::Vector2(92.0f, 6.2f));
        if (headerText) {
            headerText->set_alignment(TMPro::TextAlignmentOptions::Center);
            headerText->set_enableWordWrapping(false);
            headerText->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, 1.0f)));
            headerText->set_raycastTarget(false);
            gHeaderText = headerText;
        }
    }

    if (gSettings.showSong) {
        std::string songLine = songName.empty() ? "Tap a line for start time" : flattenText(songName);
        if (songLine.size() > 24) songLine = truncateUtf8(songLine, 21) + "...";
        auto* songText = BSML::Lite::CreateText(
            BSML::Lite::TransformWrapper(screen->get_transform()), StringW(noParse(songLine)), TMPro::FontStyles::Normal, 3.7f,
            UnityEngine::Vector2(0.0f, 28.8f), UnityEngine::Vector2(88.0f, 4.8f));
        if (songText) {
            songText->set_alignment(TMPro::TextAlignmentOptions::Left);
            songText->set_enableWordWrapping(false);
            songText->set_color(dim(gSettings.songColor));
            songText->set_raycastTarget(false);
        }
    }

    // Thin neon lines: one under the title, one above the button row.
    if (gLineTexture) {
        addGlowLine(screen->get_transform(), gLineTexture.ptr(), 31.8f, 90.0f);
        addGlowLine(screen->get_transform(), gLineTexture.ptr(), -29.3f, 88.0f);
    }

    // Scroll view fills the area between the song line and the button row.
    auto* content = BSML::Lite::CreateScrollView(BSML::Lite::TransformWrapper(screen->get_transform()));
    if (!content) return;

    auto* externalComponents = content->GetComponent<BSML::ExternalComponents*>();
    if (externalComponents) {
        auto* scrollRect = externalComponents->Get<UnityEngine::RectTransform*>();
        if (scrollRect) {
            scrollRect->set_anchoredPosition(UnityEngine::Vector2(0.0f, 6.2f));
            scrollRect->set_sizeDelta(UnityEngine::Vector2(-14.0f, -51.0f));
        }
    }

    // Keep the scroll content the same width as the viewport. Long lyric lines
    // then wrap inside the list instead of pushing the list wider and hiding
    // the time stamps on the left.
    auto contentParent = content->get_transform()->get_parent();
    if (contentParent) {
        auto contentParentGo = contentParent->get_gameObject();
        auto* fitter = contentParentGo->GetComponent<UnityEngine::UI::ContentSizeFitter*>();
        if (fitter) fitter->set_horizontalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
        auto* parentLayout = contentParentGo->GetComponent<UnityEngine::UI::VerticalLayoutGroup*>();
        if (parentLayout) {
            parentLayout->set_childControlWidth(true);
            parentLayout->set_childForceExpandWidth(true);
        }
    }

    auto* layout = content->GetComponent<UnityEngine::UI::VerticalLayoutGroup*>();
    if (layout) {
        layout->set_childControlWidth(true);
        layout->set_childForceExpandWidth(true);
    }

    gRows.clear();
    gSelectedRow = -1;
    const float lyricFontSize = clampFloat(gSettings.fontSize, 2.4f, 6.5f, 4.2f);
    const float lineSpacing = clampFloat(gSettings.lineSpacing, 0.6f, 2.0f, 1.0f);
    const float rowMinHeight = lyricFontSize * 2.0f * lineSpacing;
    const float rowPad = 1.8f * lineSpacing;
    auto lyricStyle = TMPro::FontStyles::Normal;
    if (gSettings.boldText) lyricStyle = TMPro::FontStyles::Bold;
    auto lyricAlign = TMPro::TextAlignmentOptions::Left;
    if (gSettings.centerText) lyricAlign = TMPro::TextAlignmentOptions::Center;
    if (!gHasLyrics) {
        auto* hint = BSML::Lite::CreateText(
            BSML::Lite::TransformWrapper(content->get_transform()),
            StringW("No lyrics yet.\nPress Download lyrics."), 3.5f,
            UnityEngine::Vector2(0.0f, 0.0f), UnityEngine::Vector2(80.0f, 14.0f));
        if (hint) {
            hint->set_alignment(TMPro::TextAlignmentOptions::Center);
            hint->set_color(dim(kColorMuted));
            hint->set_raycastTarget(false);
        }
    } else {
        gRows.reserve(gLines.size());
        for (const auto& line : gLines) {
            if (line.startTime < 0.0f) {
                // Plain lyrics: show the text, no jump possible.
                std::string plainLabel = noParse(flattenText(line.text));
                if (!gSettings.centerText) plainLabel = "   " + plainLabel;
                auto* text = BSML::Lite::CreateText(
                    BSML::Lite::TransformWrapper(content->get_transform()), StringW(plainLabel), lyricStyle,
                    lyricFontSize, UnityEngine::Vector2(0.0f, 0.0f), UnityEngine::Vector2(82.0f, rowMinHeight));
                if (text) {
                    text->set_alignment(lyricAlign);
                    text->set_color(dim(kColorMuted));
                    text->set_enableWordWrapping(true);
                    // Grow the row for wrapped lines so text never overlaps the next row.
                    float rowHeight = text->GetPreferredValues(78.0f, 1000.0f).y + rowPad;
                    if (!(rowHeight > rowMinHeight)) rowHeight = rowMinHeight;
                    if (rowHeight > 60.0f) rowHeight = 60.0f;
                    auto* rowRect = text->get_transform()->GetComponent<UnityEngine::RectTransform*>();
                    if (rowRect) rowRect->set_sizeDelta(UnityEngine::Vector2(82.0f, rowHeight));
                }
                continue;
            }

            float lyricOffset = clampFloat(gSettings.lyricOffset, -2.0f, 2.0f, 0.0f);
            float lineTime = line.startTime + lyricOffset;
            if (lineTime < 0.0f) lineTime = 0.0f;
            std::string plain = flattenText(line.text);
            int rowIndex = static_cast<int>(gRows.size());
            std::string label = rowLabel(plain, lineTime, false);
            auto* clickable = BSML::Lite::CreateClickableText(
                BSML::Lite::TransformWrapper(content->get_transform()), StringW(label),
                lyricStyle, lyricFontSize,
                UnityEngine::Vector2(0.0f, 0.0f), UnityEngine::Vector2(82.0f, rowMinHeight),
                [rowIndex, lineTime]() {
                    selectRow(rowIndex);
                    float start = lineTime - clampFloat(gSettings.leadIn, 0.0f, 5.0f, 0.0f);
                    if (start < 0.0f) start = 0.0f;
                    seekPracticeMenuTo(start);
                });
            if (clickable) {
                clickable->set_alignment(lyricAlign);
                clickable->set_enableWordWrapping(true);
                clickable->set_color(dim(gSettings.lyricColor));
                clickable->set_defaultColor(dim(gSettings.lyricColor));
                clickable->set_highlightColor(dim(kColorHighlight));
                // Grow the row for wrapped lines so text never overlaps the next row.
                float rowHeight = clickable->GetPreferredValues(78.0f, 1000.0f).y + rowPad;
                if (!(rowHeight > rowMinHeight)) rowHeight = rowMinHeight;
                if (rowHeight > 60.0f) rowHeight = 60.0f;
                auto* rowRect = clickable->get_transform()->GetComponent<UnityEngine::RectTransform*>();
                if (rowRect) rowRect->set_sizeDelta(UnityEngine::Vector2(82.0f, rowHeight));
                gRows.emplace_back();
                auto& row = gRows.back();
                row.widget = clickable;
                row.time = lineTime;
                row.plain = plain;
            }
        }
    }

    if (gSettings.showPreview) {
        // Preview bar label above the waveform.
        auto* mapHeader = BSML::Lite::CreateText(
            BSML::Lite::TransformWrapper(screen->get_transform()), StringW("PREVIEW 0:00"), TMPro::FontStyles::Bold, 3.1f,
            UnityEngine::Vector2(0.0f, -10.4f), UnityEngine::Vector2(88.0f, 3.4f));
        if (mapHeader) {
            mapHeader->set_alignment(TMPro::TextAlignmentOptions::Center);
            mapHeader->set_enableWordWrapping(false);
            mapHeader->set_color(dim(gSettings.accentA));
            mapHeader->set_raycastTarget(false);
            gMapHeaderText = mapHeader;
        }

        // Horizontal waveform bar across the bottom: drag it to select the start time.
        auto* mapTex = UnityEngine::Texture2D::New_ctor(kWaveTexW, kWaveTexH, UnityEngine::TextureFormat::RGBA32, false);
        if (mapTex) {
            mapTex->set_wrapMode(UnityEngine::TextureWrapMode::Clamp);
            mapTex->set_filterMode(UnityEngine::FilterMode::Bilinear);
            gMapTexture = mapTex;
        }
        if (gMapTexture) {
            auto components = ArrayW<System::Type*>(static_cast<il2cpp_array_size_t>(2));
            components[0] = csTypeOf(UnityEngine::RectTransform*);
            components[1] = csTypeOf(UnityEngine::UI::RawImage*);
            auto* barGo = UnityEngine::GameObject::New_ctor(StringW("PreviewBar"), components);
            if (barGo) {
                barGo->set_layer(5);
                barGo->get_transform()->SetParent(screen->get_transform(), false);
                float waveHeight = clampFloat(gSettings.waveHeight, 0.5f, 1.8f, 1.0f);
                auto* barRect = barGo->GetComponent<UnityEngine::RectTransform*>();
                if (barRect) {
                    barRect->set_anchorMin(UnityEngine::Vector2(0.5f, 0.5f));
                    barRect->set_anchorMax(UnityEngine::Vector2(0.5f, 0.5f));
                    barRect->set_pivot(UnityEngine::Vector2(0.5f, 0.5f));
                    barRect->set_anchoredPosition(UnityEngine::Vector2(0.0f, -19.6f));
                    barRect->set_sizeDelta(UnityEngine::Vector2(88.0f, 13.4f * waveHeight));
                    gBarRect = barRect;
                }
                auto* raw = barGo->GetComponent<UnityEngine::UI::RawImage*>();
                if (raw) {
                    raw->set_texture(gMapTexture.ptr());
                    raw->set_raycastTarget(true);
                    raw->set_color(textureTint());
                    useNoGlowMaterial(raw);
                }
                barGo->AddComponent<LyricPractice::PreviewBarGrabber*>();
                barGo->SetActive(true);
                PaperLogger.info("Panel raw images use no-glow material: {}", BSML::Helpers::GetUINoGlowMat() ? "yes" : "no");
            }
        }

        auto* mapHint = BSML::Lite::CreateText(
            BSML::Lite::TransformWrapper(screen->get_transform()), StringW("Loading preview..."), TMPro::FontStyles::Normal, 3.0f,
            UnityEngine::Vector2(0.0f, -19.6f), UnityEngine::Vector2(80.0f, 6.0f));
        if (mapHint) {
            mapHint->set_alignment(TMPro::TextAlignmentOptions::Center);
            mapHint->set_color(dim(kColorMuted));
            mapHint->set_raycastTarget(false);
            gMapHintText = mapHint;
        }
    }

    // Play button: plays or stops the song preview from the current start time.
    auto* playButton = BSML::Lite::CreateUIButton(
        BSML::Lite::TransformWrapper(screen->get_transform()), StringW("Play"),
        UnityEngine::Vector2(-38.1f, -35.3f), UnityEngine::Vector2(12.5f, 7.4f), []() { togglePreviewPlayback(); });
    if (playButton) {
        centerButtonRect(playButton, UnityEngine::Vector2(-38.1f, -35.3f), UnityEngine::Vector2(12.5f, 7.4f));
        BSML::Lite::SetButtonTextSize(playButton, 3.2f);
        auto colors = playButton->get_colors();
        colors.m_NormalColor = dim(UnityEngine::Color(0.42f, 0.22f, 0.80f, 1.0f));
        colors.m_HighlightedColor = dim(UnityEngine::Color(0.68f, 0.48f, 1.0f, 1.0f));
        colors.m_PressedColor = dim(UnityEngine::Color(0.26f, 0.12f, 0.55f, 1.0f));
        colors.m_SelectedColor = colors.m_HighlightedColor;
        colors.m_DisabledColor = UnityEngine::Color(0.35f, 0.38f, 0.42f, 0.6f);
        colors.m_ColorMultiplier = 1.0f;
        colors.m_FadeDuration = 0.1f;
        playButton->set_colors(colors);
        auto* playText = playButton->get_gameObject()->GetComponentInChildren<TMPro::TextMeshProUGUI*>();
        if (playText) {
            playText->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, 1.0f)));
            playText->set_enableWordWrapping(false);
            playText->set_alignment(TMPro::TextAlignmentOptions::Center);
            gPlayButtonLabel = playText;
        }
    } else {
        PaperLogger.warn("Play button was not created");
    }

    // Practice button: starts Practice Mode from the current start time.
    auto* practiceButton = BSML::Lite::CreateUIButton(
        BSML::Lite::TransformWrapper(screen->get_transform()), StringW("Practice"),
        UnityEngine::Vector2(-23.05f, -35.3f), UnityEngine::Vector2(16.0f, 7.4f), []() { startPracticeFromPanel(); });
    if (practiceButton) {
        centerButtonRect(practiceButton, UnityEngine::Vector2(-23.05f, -35.3f), UnityEngine::Vector2(16.0f, 7.4f));
        BSML::Lite::SetButtonTextSize(practiceButton, 3.0f);
        auto colors = practiceButton->get_colors();
        colors.m_NormalColor = dim(UnityEngine::Color(0.05f, 0.55f, 0.25f, 1.0f));
        colors.m_HighlightedColor = dim(UnityEngine::Color(0.20f, 0.90f, 0.45f, 1.0f));
        colors.m_PressedColor = dim(UnityEngine::Color(0.02f, 0.35f, 0.15f, 1.0f));
        colors.m_SelectedColor = colors.m_HighlightedColor;
        colors.m_DisabledColor = UnityEngine::Color(0.35f, 0.38f, 0.42f, 0.6f);
        colors.m_ColorMultiplier = 1.0f;
        colors.m_FadeDuration = 0.1f;
        practiceButton->set_colors(colors);
        auto* practiceText = practiceButton->get_gameObject()->GetComponentInChildren<TMPro::TextMeshProUGUI*>();
        if (practiceText) {
            practiceText->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, 1.0f)));
            practiceText->set_enableWordWrapping(false);
            practiceText->set_alignment(TMPro::TextAlignmentOptions::Center);
        }
    } else {
        PaperLogger.warn("Practice button was not created");
    }

    // Download button at the bottom, next to Practice.
    auto* downloadButton = BSML::Lite::CreateUIButton(
        BSML::Lite::TransformWrapper(screen->get_transform()), StringW("Download lyrics"),
        UnityEngine::Vector2(-1.25f, -35.3f), UnityEngine::Vector2(26.0f, 7.4f), []() { startDownload(); });
    if (downloadButton) {
        centerButtonRect(downloadButton, UnityEngine::Vector2(-1.25f, -35.3f), UnityEngine::Vector2(26.0f, 7.4f));
        BSML::Lite::SetButtonTextSize(downloadButton, 2.7f);
        auto colors = downloadButton->get_colors();
        colors.m_NormalColor = dim(UnityEngine::Color(0.02f, 0.52f, 0.72f, 1.0f));
        colors.m_HighlightedColor = dim(UnityEngine::Color(0.15f, 0.85f, 1.0f, 1.0f));
        colors.m_PressedColor = dim(UnityEngine::Color(0.0f, 0.32f, 0.50f, 1.0f));
        colors.m_SelectedColor = colors.m_HighlightedColor;
        colors.m_DisabledColor = UnityEngine::Color(0.35f, 0.38f, 0.42f, 0.6f);
        colors.m_ColorMultiplier = 1.0f;
        colors.m_FadeDuration = 0.1f;
        downloadButton->set_colors(colors);
        auto* buttonText = downloadButton->get_gameObject()->GetComponentInChildren<TMPro::TextMeshProUGUI*>();
        if (buttonText) {
            buttonText->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, 1.0f)));
            buttonText->set_enableWordWrapping(false);
            buttonText->set_alignment(TMPro::TextAlignmentOptions::Center);
        }
    } else {
        PaperLogger.warn("Download button was not created");
    }

    // Closer / Farther buttons at the bottom: move the panel like a scroll wheel.
    auto addDistanceButton = [&screen](const char* label, float x, float delta) {
        const UnityEngine::Vector2 buttonPos(x, -35.3f);
        const UnityEngine::Vector2 buttonSize(15.5f, 7.4f);
        auto* button = BSML::Lite::CreateUIButton(
            BSML::Lite::TransformWrapper(screen->get_transform()), StringW(label), buttonPos, buttonSize,
            [delta]() { adjustPanelDistance(delta); });
        if (!button) return;
        centerButtonRect(button, buttonPos, buttonSize);
        BSML::Lite::SetButtonTextSize(button, 2.8f);
        auto colors = button->get_colors();
        colors.m_NormalColor = dim(UnityEngine::Color(0.02f, 0.52f, 0.72f, 1.0f));
        colors.m_HighlightedColor = dim(UnityEngine::Color(0.15f, 0.85f, 1.0f, 1.0f));
        colors.m_PressedColor = dim(UnityEngine::Color(0.0f, 0.32f, 0.50f, 1.0f));
        colors.m_SelectedColor = colors.m_HighlightedColor;
        colors.m_DisabledColor = UnityEngine::Color(0.35f, 0.38f, 0.42f, 0.6f);
        colors.m_ColorMultiplier = 1.0f;
        colors.m_FadeDuration = 0.1f;
        button->set_colors(colors);
        auto* text = button->get_gameObject()->GetComponentInChildren<TMPro::TextMeshProUGUI*>();
        if (text) {
            text->set_color(dim(UnityEngine::Color(1.0f, 1.0f, 1.0f, 1.0f)));
            text->set_enableWordWrapping(false);
            text->set_alignment(TMPro::TextAlignmentOptions::Center);
        }
    };
    addDistanceButton("Closer", 20.3f, -0.15f);
    addDistanceButton("Farther", 36.6f, 0.15f);

    // Status line under the song name.
    if (gSettings.showStatus) {
        auto* statusText = BSML::Lite::CreateText(
            BSML::Lite::TransformWrapper(screen->get_transform()), StringW(""), 3.1f,
            UnityEngine::Vector2(0.0f, 22.8f), UnityEngine::Vector2(kScreenWidth - 8.0f, 4.2f));
        if (statusText) {
            statusText->set_alignment(TMPro::TextAlignmentOptions::Center);
            statusText->set_enableWordWrapping(false);
            statusText->set_color(dim(kColorMuted));
            statusText->set_raycastTarget(false);
            gStatusText = statusText;
        }
    }

    // Draw the preview waveform around the current start time.
    gMapCenter = -1000.0f;
    resetWaveform();
    updatePreviewHint();
    float startNow = 0.0f;
    if (controller && controller->____practiceSettings) startNow = controller->____practiceSettings->get_startSongTime();
    setWaveTime(startNow, 0.0f);
    setupMapDetailScreen();

    if (!gHasLyrics && gSettings.autoDownload && !gSongName.empty()) {
        std::string key = gSongFolder + "|" + gSongName;
        if (key != gAutoDownloadKey) {
            gAutoDownloadKey = key;
            startDownload();
        }
    }
}

void practiceMenuDeactivated(GlobalNamespace::PracticeViewController* controller) {
    auto* current = alive(gController);
    if (current && controller && current != controller) {
        PaperLogger.info("Practice menu deactivate ignored (old controller)");
        return;
    }
    gPracticeMenuActive = false;
    hidePracticeMenuLyrics();
}

void hidePracticeMenuLyrics() {
    cancelDownload();
    gDragging = false;
    gDragController = nullptr;
    gBarDragging = false;
    gBarController = nullptr;
    gBarTriggerSeen = false;
    gPanelTriggerSeen = false;
    gBarDragStart = 0.0f;
    if (gPreviewPlaying) {
        auto* controller = alive(gController);
        if (controller) {
            auto player = controller->____songPreviewPlayer;
            if (player) player->FadeOut(0.25f);
        }
    }
    gPreviewPlaying = false;
    gMapHeaderText = nullptr;
    gMapHintText = nullptr;
    gPlayButtonLabel = nullptr;
    gBarRect = nullptr;
    gBarLastTarget = -1000.0f;
    gMapCenter = -1000.0f;
    resetWaveform();
    if (gMapTexture) {
        UnityEngine::Object::Destroy(gMapTexture.ptr());
        gMapTexture = nullptr;
    }
    if (gFrameTexture) {
        UnityEngine::Object::Destroy(gFrameTexture.ptr());
        gFrameTexture = nullptr;
    }
    if (gLineTexture) {
        UnityEngine::Object::Destroy(gLineTexture.ptr());
        gLineTexture = nullptr;
    }
    if (gScreen) {
        auto* screen = alive(gScreen);
        if (screen) {
            auto go = screen->get_gameObject();
            if (go) go->SetActive(false);
        }
    }
    hideMapDetailScreen();
    gPanelVisible = false;
    gHeaderText = nullptr;
    gStatusText = nullptr;
    gRows.clear();
    gSelectedRow = -1;
    gLines.clear();
    gSongName.clear();
    gSongAuthor.clear();
    gSongFolder.clear();
    gController = nullptr;
    gHasLyrics = false;
    gStatus.clear();
}

void pollLyricsDownload() {
    // Song preview waveform: decode audio, animate it, and move the playhead.
    pollPreview();
    if (!gDownloading || !gRequest) return;
    auto* request = gRequest.ptr();
    if (!request) {
        gRequest = nullptr;
        gDownloading = false;
        return;
    }
    bool done = false;
    try {
        done = request->get_isDone();
    } catch (...) {
        done = true;
    }
    if (!done) return;

    bool ok = false;
    std::string body;
    try {
        ok = static_cast<int32_t>(request->get_result()) == 1; // UnityWebRequest.Result.Success
        if (ok) {
            auto* handler = request->get_downloadHandler();
            if (handler) body = std::string(handler->get_text());
        }
    } catch (...) {
        ok = false;
    }
    try {
        request->Dispose();
    } catch (...) {
    }
    gRequest = nullptr;
    gDownloading = false;

    if (!ok) {
        setStatus("Download failed. Check Wi-Fi and try again.");
        return;
    }

    OnlineLyrics online = parseLrclibResponse(body);
    if (!online.found || online.lines.empty()) {
        setStatus("No lyrics found for this song.");
        return;
    }

    std::string message;
    if (online.synced && !gSongFolder.empty()) {
        std::error_code ec;
        std::filesystem::path savePath = std::filesystem::path(gSongFolder) / kDownloadedFileName;
        std::ofstream out(savePath, std::ios::binary | std::ios::trunc);
        if (out) {
            out << online.lrcText;
            out.close();
            message = "Synced lyrics saved as lyrics.lrc.";
            PaperLogger.info("Saved lyrics to {}", savePath.string());
        } else {
            message = "Synced lyrics loaded (could not save them).";
            PaperLogger.warn("Could not write {}", savePath.string());
        }
    } else if (online.synced) {
        message = "Synced lyrics loaded (song folder not found).";
    } else {
        message = "Only plain lyrics found (no timings).";
    }

    rebuildPanel(online.lines, message);
}

} // namespace lyricpractice
