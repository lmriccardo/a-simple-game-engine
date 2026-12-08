#pragma once

#include <array>

#include <ASGE/Core/Filesystem/FileData.hpp>
#include <ASGE/Core/Errors.hpp>
#include <ASGE/Core/Formats/XML/XML.hpp>

#include "QuestData.hpp"
#include "QuestEventRegistry.hpp"

namespace asge::game::quest
{

inline constexpr asge::str::StringView k_QuestRootNode   = "Quest";
inline constexpr asge::str::StringView k_StageNode       = "Stage";
inline constexpr asge::str::StringView k_ObjectiveNode   = "Objective";
inline constexpr asge::str::StringView k_DescriptionNode = "Description";

inline constexpr asge::str::StringView k_AttributeId       = "id";
inline constexpr asge::str::StringView k_AttributeTitle    = "title";
inline constexpr asge::str::StringView k_AttributeType     = "type";
inline constexpr asge::str::StringView k_AttributeCount    = "count";
inline constexpr asge::str::StringView k_AttributeOptional = "optional";
inline constexpr asge::str::StringView k_AttributeNext     = "next";
inline constexpr asge::str::StringView k_AttributeFinal    = "final";

inline constexpr std::array<asge::str::StringView, 1> k_KnownQuestChildren = { k_StageNode };

// Objective attributes that are not filters
inline constexpr std::array<asge::str::StringView, 4> k_ObjectiveReserved = {
    k_AttributeId, k_AttributeType, k_AttributeCount, k_AttributeOptional
};

/**
 * @brief Loads and validates the quest XML file at inPath.
 *
 * The root must be <Quest id title> with only <Stage> children. Stage next
 * ids are resolved to indices, objective ids must be unique across the
 * quest, at least one stage must be final, and the
 * first stage is marked initial. Events and filter fields are checked
 * against inRegistry, so register every quest event before loading.
 */
[[nodiscard]] Result<QuestDef> Loader( filesystem::Path const& inPath, QuestEventRegistry const& inRegistry );

}
