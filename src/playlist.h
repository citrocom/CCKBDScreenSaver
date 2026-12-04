// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Picture list (folder scan) and per-stream picture sequence.
//
// A "stream" is one independent slideshow. In "same picture" and "span" mode
// there is exactly one logical stream (all monitors use stream 0 and the same
// seed, so they show identical sequences). In "different picture" mode every
// monitor has its own stream index and the sequences are interleaved so that
// monitors do not show the same picture at the same time.

#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include "settings.h"

class Playlist {
public:
    // Scans the folder for JPEG and PNG files, optionally including all subfolders
    // (hidden/system folders and folder links such as junctions are skipped).
    // Returns false and sets 'error' if the folder is missing or contains no pictures.
    bool Scan(const std::wstring& folder, bool includeSubfolders, std::wstring& error);

    size_t Count() const { return files_.size(); }
    const std::wstring& Path(size_t i) const { return files_[i]; }

private:
    std::vector<std::wstring> files_;
};

class Sequence {
public:
    Sequence(size_t count, PictureOrder order, uint64_t seed, int streamIndex, int streamCount, size_t startIndex);

    // Picture list index for the given slot (0, 1, 2, ...). Deterministic.
    size_t IndexForSlot(int64_t slot);

private:
    size_t Permuted(int64_t cycle, size_t pos);

    size_t       count_;
    PictureOrder order_;
    uint64_t     seed_;
    int          streamIndex_;
    int          streamCount_;
    size_t       startIndex_;

    int64_t             cachedCycle_ = -1;
    std::vector<size_t> perm_;
};
