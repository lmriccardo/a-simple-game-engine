#pragma once

#include <array>

#include <ASGE/Core/Filesystem/FileData.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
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
inline constexpr asge::str::StringView k_FlagSetNode     = "Flags";
inline constexpr asge::str::StringView k_FlagNode        = "Flag";
inline constexpr asge::str::StringView k_QuestSetNode    = "QuestSet";

inline constexpr asge::str::StringView k_AttributeId       = "id";
inline constexpr asge::str::StringView k_AttributeTitle    = "title";
inline constexpr asge::str::StringView k_AttributeType     = "type";
inline constexpr asge::str::StringView k_AttributeCount    = "count";
inline constexpr asge::str::StringView k_AttributeOptional = "optional";
inline constexpr asge::str::StringView k_AttributeNext     = "next";
inline constexpr asge::str::StringView k_AttributeFinal    = "final";
inline constexpr asge::str::StringView k_AttributeInitial  = "initial";

inline constexpr std::array<asge::str::StringView, 1> k_KnownQuestChildren = { k_StageNode };
inline constexpr std::array<asge::str::StringView, 2> k_KnownQuestSetChildren = { k_QuestRootNode, k_FlagSetNode };

// Objective attributes that are not filters
inline constexpr std::array<asge::str::StringView, 4> k_ObjectiveReserved = {
    k_AttributeId, k_AttributeType, k_AttributeCount, k_AttributeOptional
};

/**
 * @brief Loads and validates the quest XML file at inPath.
 *
 * The root must be <Quest id title> with only <Stage> children. Exactly one
 * stage is initial and at least one is final; a final stage has no next,
 * no objectives and is not initial, any other stage has a next and a
 * required objective, and following next never loops. Objective ids are
 * unique across the quest, and events and filter fields are checked against
 * inRegistry, so register every quest event before loading.
 */
[[nodiscard]] Result<QuestDef> Loader( filesystem::Path const& inPath, QuestEventRegistry const& inRegistry );

struct QuestLoaderContext
{
    QuestEventRegistry const&            m_Registry; // Events and filters quests are checked against
    filesystem::VirtualFileSystem const& m_Vfs;      // Resolves the virtual paths of the quest files
};

/**
 * @brief Loads a <QuestSet> file: its flags and every quest it lists.
 *
 * The root holds at most one <Flags> of <Flag name> and any number of
 * <Quest name path> entries. Each path is resolved through the VFS and
 * loaded with Loader. Flag and quest names must be unique and every flag
 * starts false. Fails with the first error found.
 */
[[nodiscard]] Result<QuestSet> QuestSetLoader( str::String const& inPath, QuestLoaderContext& inCtx );

}
