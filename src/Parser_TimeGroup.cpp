// DreamLyricParser - Time grouping implementation
// SPDX-License-Identifier: MIT

#include "DreamLyricParser/Parser_TimeGroup.hpp"

#include <algorithm>
#include <utility>

namespace dream_lyric_parser {

FParserTimeGroup::FParserTimeGroup(FGroupingRule rule)
    : rule_(std::move(rule)) {
    if (rule_.sequence.empty()) {
        rule_.sequence = {FLyricTextRole::Lyric};
    }
}

void FParserTimeGroup::AddLine(const FTimeSpan& timestamp, FLyricLine line) {
    const int64_t key = timestamp.ToTotalMilliseconds();
    auto found = index_lookup_.find(key);
    if (found == index_lookup_.end()) {
        FLyricGroup group;
        group.timestamp = timestamp;
        groups_.emplace_back(std::move(group));
        const std::size_t index = groups_.size() - 1;
        auto insert_result = index_lookup_.emplace(key, index);
        found = insert_result.first;
    }

    FLyricGroup& group = groups_[found->second];
    const FLyricTextRole resolved_role = ResolveRole(group, line);
    if (line.role == FLyricTextRole::None) {
        line.role = resolved_role;
    }
    for (auto& word : line.words) {
        if (word.role == FLyricTextRole::None) {
            word.role = line.role;
        }
    }
    group.AddLine(std::move(line));
}

std::vector<FLyricGroup> FParserTimeGroup::Consume() {
    std::vector<std::pair<int64_t, std::size_t>> ordering;
    ordering.reserve(groups_.size());
    for (const auto& entry : index_lookup_) {
        ordering.emplace_back(entry.first, entry.second);
    }
    std::sort(ordering.begin(), ordering.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.first == rhs.first) {
            return lhs.second < rhs.second;
        }
        return lhs.first < rhs.first;
    });

    std::vector<FLyricGroup> ordered;
    ordered.reserve(groups_.size());
    for (const auto& [_, index] : ordering) {
        ordered.emplace_back(std::move(groups_[index]));
    }

    groups_.clear();
    index_lookup_.clear();

    return ordered;
}

FLyricTextRole FParserTimeGroup::ResolveRole(const FLyricGroup& group, const FLyricLine& line) const {
    if (line.role != FLyricTextRole::None) {
        return line.role;
    }

    const std::size_t index = group.lines.size();
    if (!rule_.sequence.empty() && index < rule_.sequence.size()) {
        return rule_.sequence[index];
    }
    return rule_.fallback;
}

}  // namespace dream_lyric_parser


