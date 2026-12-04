// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "playlist.h"
#include "common.h"
#include <shlwapi.h>
#include <algorithm>
#include <cwchar>

namespace {

bool HasPictureExtension(const wchar_t* name) {
    const wchar_t* ext = PathFindExtensionW(name);
    static const wchar_t* const kExt[] = { L".jpg", L".jpeg", L".jpe", L".jfif", L".png" };
    for (const wchar_t* e : kExt)
        if (_wcsicmp(ext, e) == 0) return true;
    return false;
}

}  // namespace

bool Playlist::Scan(const std::wstring& folderIn, bool includeSubfolders, std::wstring& error) {
    files_.clear();
    std::wstring folder = folderIn;
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();

    if (folder.empty()) {
        error = L"No picture folder has been set.\nOpen the screen saver settings and choose a folder.";
        return false;
    }
    DWORD attr = GetFileAttributesW(folder.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        error = L"The picture folder does not exist:\n" + folder;
        return false;
    }

    // Iterative scan (no recursion depth issues with deep folder trees).
    constexpr size_t kMaxFiles = 1000000;
    std::vector<std::wstring> pending{folder};
    while (!pending.empty() && files_.size() < kMaxFiles) {
        const std::wstring dir = pending.back();
        pending.pop_back();

        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                    FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) continue;   // e.g. access denied - skip this folder
        do {
            const DWORD a = fd.dwFileAttributes;
            if (a & FILE_ATTRIBUTE_DIRECTORY) {
                if (!includeSubfolders) continue;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                // Skip hidden/system folders (e.g. $RECYCLE.BIN, thumbnails caches) and links
                // (junctions/symlinks), which could lead to loops or duplicate pictures.
                if (a & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
                pending.push_back(dir + L"\\" + fd.cFileName);
                continue;
            }
            if (a & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
            if (!HasPictureExtension(fd.cFileName)) continue;
            files_.push_back(dir + L"\\" + fd.cFileName);
        } while (FindNextFileW(h, &fd) && files_.size() < kMaxFiles);
        FindClose(h);
    }

    if (files_.empty()) {
        error = L"No pictures (JPEG or PNG) were found in:\n" + folder;
        if (includeSubfolders) error += L"\n(including subfolders)";
        return false;
    }

    // Natural sort order like Explorer (IMG_2 before IMG_10).
    std::sort(files_.begin(), files_.end(),
              [](const std::wstring& a, const std::wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    return true;
}

Sequence::Sequence(size_t count, PictureOrder order, uint64_t seed, int streamIndex, int streamCount,
                   size_t startIndex)
    : count_(count ? count : 1),
      order_(order),
      seed_(seed),
      streamIndex_(streamIndex),
      streamCount_(streamCount < 1 ? 1 : streamCount),
      startIndex_(startIndex % (count ? count : 1)) {}

size_t Sequence::Permuted(int64_t cycle, size_t pos) {
    if (cycle != cachedCycle_) {
        perm_.resize(count_);
        for (size_t i = 0; i < count_; ++i) perm_[i] = i;
        Rng rng(HashCombine(seed_, 0x5348554646ull, static_cast<uint64_t>(cycle)));
        for (size_t i = count_ - 1; i > 0; --i) {
            size_t j = static_cast<size_t>(rng.Next() % (i + 1));
            std::swap(perm_[i], perm_[j]);
        }
        cachedCycle_ = cycle;
    }
    return perm_[pos];
}

size_t Sequence::IndexForSlot(int64_t slot) {
    if (slot < 0) slot = 0;
    // Global position across all interleaved streams.
    const int64_t j = slot * streamCount_ + streamIndex_;
    const int64_t n = static_cast<int64_t>(count_);

    switch (order_) {
        case PictureOrder::Sequential:
            return static_cast<size_t>((static_cast<int64_t>(startIndex_) + j) % n);

        case PictureOrder::Random: {
            if (n == 1) return 0;
            // Random, but never the same picture twice in a row on one stream.
            auto raw = [&](int64_t pos) {
                return static_cast<size_t>(Mix64(HashCombine(seed_, 0x52414E44ull, static_cast<uint64_t>(pos))) %
                                           static_cast<uint64_t>(n));
            };
            size_t idx = raw(j);
            if (slot > 0 && idx == raw(j - streamCount_)) idx = (idx + 1) % count_;
            return idx;
        }

        case PictureOrder::Shuffle:
        default:
            return Permuted(j / n, static_cast<size_t>(j % n));
    }
}
