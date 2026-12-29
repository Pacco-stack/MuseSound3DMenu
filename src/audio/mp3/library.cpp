// MuseSound3DBox — mp3/library.cpp
// MusicLibrary implementation (std::filesystem scan, sorted).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "library.h"

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <system_error>

namespace glsb {
namespace fs = std::filesystem;

namespace {

bool iequals(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    return true;
}

bool iless(const std::wstring& a, const std::wstring& b) {
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const wchar_t ca = std::towlower(a[i]), cb = std::towlower(b[i]);
        if (ca != cb) return ca < cb;
    }
    return a.size() < b.size();
}

bool is_mp3(const fs::path& p) {
    return p.has_extension() && iequals(p.extension().wstring(), L".mp3");
}

}  // namespace

bool MusicLibrary::rescan(const std::wstring& root) {
    std::error_code ec;
    if (!fs::is_directory(fs::path(root), ec)) return false;

    std::vector<Track> tracks;
    std::vector<Album> albums;
    const std::wstring root_name = fs::path(root).filename().wstring();

    // Albums = subdirectories, sorted. Files in the root go first, as the
    // album named after the root folder (keeps "loose files" playable).
    std::vector<fs::path> subdirs;
    std::vector<fs::path> root_files;
    for (const auto& e : fs::directory_iterator(fs::path(root), ec)) {
        if (ec) break;
        if (e.is_directory(ec) && !ec) {
            const std::wstring name = e.path().filename().wstring();
            if (!name.empty() && name[0] != L'.') subdirs.push_back(e.path());
        } else if (e.is_regular_file(ec) && !ec && is_mp3(e.path())) {
            root_files.push_back(e.path());
        }
    }
    if (ec) return false;
    std::sort(subdirs.begin(), subdirs.end(), [](const fs::path& a, const fs::path& b) {
        return iless(a.filename().wstring(), b.filename().wstring());
    });
    std::sort(root_files.begin(), root_files.end(), [](const fs::path& a, const fs::path& b) {
        return iless(a.filename().wstring(), b.filename().wstring());
    });

    auto add_album = [&](const std::wstring& name, std::vector<fs::path> files) {
        if (files.empty()) return;
        Album album;
        album.name = name;
        for (const auto& f : files) {
            Track t;
            t.path = f.wstring();
            t.album = name;
            t.title = f.stem().wstring();
            album.tracks.push_back(tracks.size());
            tracks.push_back(std::move(t));
        }
        albums.push_back(std::move(album));
    };

    add_album(root_name, std::move(root_files));
    for (const auto& dir : subdirs) {
        std::vector<fs::path> files;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (ec) break;
            if (e.is_regular_file(ec) && !ec && is_mp3(e.path()))
                files.push_back(e.path());
        }
        if (ec) return false;
        std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
            return iless(a.filename().wstring(), b.filename().wstring());
        });
        add_album(dir.filename().wstring(), std::move(files));
    }

    tracks_ = std::move(tracks);
    albums_ = std::move(albums);
    return true;
}

size_t MusicLibrary::album_of_track(size_t i) const {
    for (size_t a = 0; a < albums_.size(); ++a)
        for (size_t t : albums_[a].tracks)
            if (t == i) return a;
    return 0;
}

size_t MusicLibrary::first_track_of_album(size_t album) const {
    if (album >= albums_.size() || albums_[album].tracks.empty()) return 0;
    return albums_[album].tracks.front();
}

size_t MusicLibrary::next_album_first(size_t i) const {
    if (albums_.empty()) return 0;
    const size_t a = (album_of_track(i) + 1) % albums_.size();
    return first_track_of_album(a);
}

size_t MusicLibrary::prev_album_first(size_t i) const {
    if (albums_.empty()) return 0;
    const size_t a = (album_of_track(i) + albums_.size() - 1) % albums_.size();
    return first_track_of_album(a);
}

size_t MusicLibrary::find_by_path(const std::wstring& path) const {
    for (size_t i = 0; i < tracks_.size(); ++i)
        if (iequals(tracks_[i].path, path)) return i;
    return tracks_.size();
}

}  // namespace glsb
