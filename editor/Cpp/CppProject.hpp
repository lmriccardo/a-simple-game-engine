#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <ASGE/Core/Errors.hpp>

#include "Project/SceneKind.hpp"

/**
 * @brief One scene of the project: its display name, `.asgescene` path and kind. A screen or overlay
 *        gets a state class, a layer gets a controller class.
 */
struct CppScene
{
    std::string           m_Name;
    std::filesystem::path m_Path;
    SceneKind             m_Kind = SceneKind::Screen; // screen, overlay or layer
    std::vector<std::string> m_Layers; // screens only: names of the layer scenes it shows
};

/** @brief What the generator needs to know about an ASGE project. */
struct CppProjectInput
{
    std::filesystem::path              m_ProjectFile; // <Folder>/<Name>.asgeproject
    std::vector<CppScene>              m_Scenes;      // in project order
    std::vector<std::filesystem::path> m_MountDirs;   // real directories of the VFS mounts
    std::string                        m_QuestSet;    // virtual path of the quest set; empty: no quest code
    std::vector<std::string>           m_CollisionLayers; // slot = bit; empty = unnamed
};

/** @brief The folder a project's C++ project lives in: `<project folder>/code`. */
[[nodiscard]] std::filesystem::path CppProjectDir( std::filesystem::path const& inProjectFile ) noexcept;

/** @brief True once `New C++ Project` has written `code/CMakeLists.txt` for inProjectFile. */
[[nodiscard]] bool IsCppProjectLinked( std::filesystem::path const& inProjectFile ) noexcept;

/** @brief The CMake target (and executable) name of inProjectFile's C++ project: its stem as an identifier. */
[[nodiscard]] std::string CppTargetName( std::filesystem::path const& inProjectFile );

/** @brief inSceneName as a C++ identifier ("Main Menu" -> "MainMenu", "2nd level" -> "Scene2ndLevel"). */
[[nodiscard]] std::string CppStateName( std::string const& inSceneName );

/**
 * @brief Writes a new CMake project into `<project folder>/code`: CMakeLists.txt and main.cpp
 *        (written once, yours to edit), the generated Game/StateId/SceneState files, and one
 *        state class per screen and overlay and one controller class per layer, plus a `.vscode/settings.json` (only if missing) pointing CMake
 *        Tools at code/. inAsgeSourceDir is where ASGE's own CMake tree lives.
 *        Fails if the project has no scenes or `code/CMakeLists.txt` already exists.
 */
asge::BoolResult CreateCppProject(
    CppProjectInput const& inInput, std::filesystem::path const& inAsgeSourceDir ) noexcept;

/**
 * @brief Brings an existing C++ project in line with the ASGE project: rewrites the generated
 *        files (StateId.hpp, SceneState.hpp, CollisionLayers.hpp,
 *        Game.hpp/.cpp, project_files.cmake) and creates a
 *        state or layer file for every scene that lacks one. Never overwrites or deletes one, so
 *        a scene whose kind changed keeps the base class its file was first written with.
 */
asge::BoolResult UpdateCppProject( CppProjectInput const& inInput ) noexcept;

/**
 * @brief Opens inFolder in Visual Studio Code by running `code` from the PATH. Returns false
 *        (nothing happens) if `code` is not installed or the folder path cannot be quoted safely.
 */
bool OpenInVSCode( std::filesystem::path const& inFolder ) noexcept;

/**
 * @brief Deletes the `<project folder>/code` folder, including every state file you wrote, and so
 *        unlinks the C++ project. Touches nothing outside it (scenes, assets and the `.vscode`
 *        folder stay). Fails if the project has no C++ project, or if a file is in use.
 */
asge::BoolResult DeleteCppProject( std::filesystem::path const& inProjectFile ) noexcept;
