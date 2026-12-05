#pragma once

#include <cstddef>
#include <string_view>

namespace vcp {

// FIX-002 — independent implementation of a documented SilentPatch behavior.
//
// Reference (research only, no code copied):
// CookiePLMonster/SilentPatch, MIT License, CHANGELOG-SA.md (commit
// 74976544adc196fa664831ddc59778e684cf6af0):
// "If the illumination value is absent from the timecycle file (like on the
// default PC timecycle), it will now default to 1.0."
// The project is MIT since 2024-10-25; this module contains no upstream code,
// no game address, no signature and no hook. Nothing here is called by the ASI.
//
// The vanilla timecycle reader leaves the per-hour illumination value
// uninitialized when its column is missing, so lighting depends on leftover
// memory. With this fix, an absent illumination column resolves to a defined
// default of 1.0 instead of garbage.

inline constexpr double kTimecycleIlluminationDefault = 1.0;

// Zero-based index of the illumination column in a timecycle data line
// (the 12th whitespace-separated value).
inline constexpr std::size_t kIlluminationColumn = 11;

// Result of resolving the illumination value for one timecycle data line.
struct TimecycleIllumination {
    double value{0.0};
    // True when the line carried an explicit illumination value; false when
    // the documented default had to be applied.
    bool explicit_value{false};
    // True when the line itself was valid data (non-empty, not a comment).
    bool is_data_line{false};
};

// Resolves the illumination value carried by one timecycle line.
//
// The SA timecycle (TIMECYC.DAT) stores one line per hour with whitespace
// separated columns; the illumination column is the 12th value (index 11).
// Vanilla binaries that do not write that column leave the slot untouched,
// which is the documented defect. This function is a pure model of that
// resolution: it never touches game memory.
//
// Accepted input: one line, with or without trailing '\r' or '\n'.
//  - Blank lines and lines whose first non-blank character is '#' or ';' are
//    comments/blank: is_data_line is false and value is untouched (0.0).
//  - A data line with at least kIlluminationColumn + 1 numeric columns yields
//    that explicit value (explicit_value = true).
//  - A data line with fewer columns yields the default 1.0
//    (explicit_value = false): the documented fix.
//  - A data line where the illumination column exists but is not a finite
//    number also falls back to the default rather than propagating garbage.
TimecycleIllumination resolveIllumination(std::string_view line) noexcept;

// Resolves the illumination for a whole timecycle document by applying
// `resolveIllumination` to each '\n'-separated line. Returns the last data
// line's resolution semantics aggregated: `value`/`explicit_value` come from
// the last data line in the document; if the document contains no data line,
// `has_value` is false and `value` is the default.
struct TimecycleDocumentIllumination {
    double value{0.0};
    bool explicit_value{false};
    bool has_value{false};
    std::size_t data_lines{0};
};

TimecycleDocumentIllumination resolveIlluminationDocument(
    std::string_view document) noexcept;

} // namespace vcp
