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

struct QuestLoaderContext
{
    QuestEventRegistry const&            m_Registry;
    filesystem::VirtualFileSystem const& m_Vfs;
};

/**
 * @brief Loads and validates the quest XML file at inPath into outQuest.
 *
 * outQuest must be default constructed, typically the slot QuestSetLoader
 * reserved for the quest. The root must be <Quest id title> with only <Stage>
 * children, and its id must be listed in inQuestSet. Exactly one stage is
 * initial and at least one is final; a final stage has no next, no
 * objectives and is not initial, any other stage has a next and a required
 * objective, and following next never loops. Objective ids are unique across
 * the quest, and events and filter fields are checked against the registry
 * of inCtx, so register every quest event before loading. On failure
 * outQuest is left partially filled.
 */
[[nodiscard]] BoolResult QuestLoader(
    filesystem::Path const& inPath, QuestLoaderContext const& inCtx,
    QuestSet const& inQuestSet, QuestDef& outQuest );

[[nodiscard]] Result<QuestSet> QuestSetLoader( 
    str::String const& inPath, QuestLoaderContext& inCtx );

}
