#pragma once

#include <string>
#include <vector>

#include "lyrics.hpp"

namespace GlobalNamespace {
class PracticeViewController;
}
namespace UnityEngine {
class GameObject;
}

namespace lyricpractice {

struct SessionInfo {
    std::string levelID;
    std::string songName;
    std::string songAuthor;
    float songDuration = 0.0f;
    std::string lyricsPath;
    bool practice = false;
    bool hasLyrics = false;
};

// Starts a gameplay session record (used for "recently played").
void beginSession(const SessionInfo& info);

// True while a session is active (between beginSession and endSession).
bool sessionActive();

// Returns the info of the active session.
const SessionInfo& currentSession();

// Clears the session record.
void endSession();

// Loads the mod settings from disk (enabled, panel scale, saved panel pose).
void loadSettings();

// Callback for the LyricPractice tab in the Gameplay Setup menu (the modifiers
// and Total Multiplier menu where ReeSabers also puts its settings).
void gameplaySetupDidActivate(UnityEngine::GameObject* tab, bool firstActivation);

// Shows the lyrics list in the Practice Mode setup screen: a moveable floating
// panel with a "Download lyrics" button and a scrollable list of clickable lines.
void showPracticeMenuLyrics(const std::string& songName, const std::string& songAuthor,
                            const std::vector<LyricLine>& lines, bool hasLyrics,
                            const std::string& songFolder,
                            GlobalNamespace::PracticeViewController* controller);

// Removes the Practice Mode lyrics panel and cancels a running download.
void hidePracticeMenuLyrics();

// Hides the panel when the practice menu closes. Ignores stale controllers.
void practiceMenuDeactivated(GlobalNamespace::PracticeViewController* controller);

// Called every frame by the panel's Update. Checks if the download finished.
void pollLyricsDownload();

// Moves the practice start time to the given song time (seconds).
void seekPracticeMenuTo(float seconds);

// Called by the watcher when the practice menu comes back after a song.
using PracticeMenuOpener = void (*)(GlobalNamespace::PracticeViewController* controller);
void setPracticeMenuOpener(PracticeMenuOpener opener);

// The panel shows only while the practice menu is active.
void setPracticeMenuActive(bool active);

// Remembers the practice menu controller for the watcher, even when the level is
// not ready yet.
void setPracticeMenuController(GlobalNamespace::PracticeViewController* controller);

// Creates the always-on watcher object that re-shows the panel when needed.
void initPracticeWatcher();

} // namespace lyricpractice
