#pragma once

#include <filesystem>

#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>

struct SDL_Window;

/** @brief Asks for a quest set file in a native dialog; DrawQuestEditorPanel opens it when chosen. */
void AskOpenQuestSet( SDL_Window* inWindow ) noexcept;

/**
 * @brief Asks where to create a new quest set; DrawQuestEditorPanel then writes and opens it.
 *
 * An empty set is written, plus a starter `questvocabulary.xml` next to it
 * if there is none yet.
 */
void AskNewQuestSet( SDL_Window* inWindow ) noexcept;

/** @brief Asks for a vocabulary file in a native dialog; the editor loads it when chosen. */
void AskOpenQuestVocabulary( SDL_Window* inWindow ) noexcept;

/**
 * @brief Takes the event list from the game module at inModule, rereading it when the file changes.
 *
 * An empty path goes back to the vocabulary file's events.
 */
void RefreshQuestModule( std::filesystem::path const& inModule ) noexcept;

/** @brief True once a quest set is open. */
[[nodiscard]] bool HasQuestSet() noexcept;

/** @brief The file of the open quest set; empty if none is open. */
[[nodiscard]] std::filesystem::path QuestSetPath() noexcept;

/** @brief Saves the open quest set and all its quests; does nothing if none is open. */
void SaveAllQuests() noexcept;

/**
 * @brief Draws the floating "Quest Editor" window.
 *
 * One window edits a whole quest set: the quest list and flags on the left,
 * the stages of the selected quest in the middle, and the selected quest or
 * stage on the right. Names are picked from the vocabulary file (a
 * `questvocabulary.xml` next to the set, or one chosen by hand) and the
 * Problems list is the engine loader's verdict on each quest. Save All always
 * writes, so a quest with problems can be saved and fixed later. Call it every
 * frame: it also picks up the result of AskOpenQuestSet, and sets ioOpen then.
 */
void DrawQuestEditorPanel(
    bool& ioOpen, SDL_Window* inWindow, asge::filesystem::VirtualFileSystem const& inVfs ) noexcept;
