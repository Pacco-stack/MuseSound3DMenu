// MuseSound3DBox — mp3/library.h
// Music library: scans MuseSound3D-Musicas/ once (rescan on demand).
// Subdirectories = albums, sorted alphabetically; files inside a folder
// sorted alphabetically. Files directly in the root form the album named
// after the root folder. Only .mp3, one level of subdirectories.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace glsb {

// The music folder lives next to the DLL (plugins/MuseSound3D-Musicas/).
// Fixed name on purpose: the whole point of the v0.3.0 engine is that no
// GraveLivre name remains anywhere.
inline constexpr const wchar_t* kMusicFolderName = L"MuseSound3D-Musicas";

struct Track {
    std::wstring path;   // full path
    std::wstring album;  // folder name
    std::wstring title;  // file name without extension
};

struct Album {
    std::wstring name;
    std::vector<size_t> tracks;  // indices into MusicLibrary::tracks_
};

class MusicLibrary {
public:
    // (Re)scans `root`. Returns false if the folder is missing/unreadable
    // (the library is then empty — the player stays silent, it never
    // crashes). Keeps the previous list on failure.
    bool rescan(const std::wstring& root);
    bool empty() const { return tracks_.empty(); }
    size_t track_count() const { return tracks_.size(); }
    size_t album_count() const { return albums_.size(); }
    const Track* track(size_t i) const {
        return i < tracks_.size() ? &tracks_[i] : nullptr;
    }
    const Album* album(size_t i) const {
        return i < albums_.size() ? &albums_[i] : nullptr;
    }
    // Flat order navigation (wraps at the ends; the player loops the library).
    size_t next_track(size_t i) const {
        return tracks_.empty() ? 0 : (i + 1) % tracks_.size();
    }
    size_t prev_track(size_t i) const {
        return tracks_.empty() ? 0 : (i + tracks_.size() - 1) % tracks_.size();
    }
    size_t album_of_track(size_t i) const;
    size_t first_track_of_album(size_t album) const;
    size_t next_album_first(size_t i) const;  // 1st track of next album (wraps)
    size_t prev_album_first(size_t i) const;  // 1st track of previous album
    // Index of the track with this path, or track_count() if absent.
    size_t find_by_path(const std::wstring& path) const;

private:
    std::vector<Track> tracks_;
    std::vector<Album> albums_;
};

}  // namespace glsb
