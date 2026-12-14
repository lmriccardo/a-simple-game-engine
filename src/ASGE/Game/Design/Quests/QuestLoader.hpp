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

/**
 * @brief What the loaders need besides the file. Both must outlive the load.
 */
struct QuestLoaderContext
{
    QuestEventRegistry const&            m_Registry; // Events, filters and actions to check against
    filesystem::VirtualFileSystem const& m_Vfs;      // Resolves the quest file paths
};

/**
 * @brief Loads and validates one quest file into outQuest.
 *
 * outQuest must be default constructed and its id listed in inQuestSet.
 * Register the events and actions it uses first. On failure outQuest is
 * left partially filled.
 */
[[nodiscard]] BoolResult QuestLoader(
    filesystem::Path const& inPath, QuestLoaderContext const& inCtx,
    QuestSet const& inQuestSet, QuestDef& outQuest );

/**
 * @brief Loads a quest set: its flags and every quest it lists.
 *
 * Fails with the first error found.
 */
[[nodiscard]] Result<QuestSet> QuestSetLoader( 
    str::String const& inPath, QuestLoaderContext& inCtx );

}
