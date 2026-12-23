#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace lyricpractice {

// The song that was played last. Used for the "recently played" review.
struct RecentSong {
    std::string levelID;
    std::string songName;
    std::string songAuthor;
    std::string lyricsPath; // empty when the song has no lyrics file
    float songDuration = 0.0f;
    std::uint64_t playedAt = 0; // unix time, seconds
};

std::string serializeRecentSong(const RecentSong& song);
std::optional<RecentSong> parseRecentSong(std::string_view data);

} // namespace lyricpractice
