#pragma once

#include <vector>

#include <ASGE/Core/Errors.hpp>
#include <ASGE/Core/Filesystem/FileData.hpp>
#include <ASGE/Core/Strings.hpp>

namespace asge::game::project
{

/**
 * @brief One virtual-root-to-real-directory binding listed in a `.asgeproject`.
 *
 * Each one becomes a VirtualFileSystem mount when the project is loaded.
 */
struct Mount
{
    str::String      m_Name;          // virtual root, e.g. "assets"
    filesystem::Path m_RealDirectory; // absolute, or resolved against the project file's folder
};

/** @brief The layer scenes one screen shows, from a `[[ScreenLayers]]` entry of a `.asgeproject`. */
struct ScreenLayers
{
    filesystem::Path              m_Screen; // the screen's scene file
    std::vector<filesystem::Path> m_Layers; // the layer scene files it shows, in file order
};

/**
 * @brief The parts of a `.asgeproject` a running game needs.
 *
 * Its mounts, scene list and main scene.
 */
struct ProjectData
{
    filesystem::Path         m_FilePath;     // The `.asgeproject` file this data was read from
    std::vector<Mount>       m_Mounts;       // VFS bindings to mount, in file order
    std::vector<filesystem::Path> m_Scenes;    // in file order
    filesystem::Path         m_MainScene;      // the scene a game starts on; empty when the file names none
    str::String              m_QuestSet;       // virtual path of the quest set; empty when the file names none
    std::vector<ScreenLayers> m_ScreenLayers; // the layers each screen shows; a screen not listed shows none
    std::vector<filesystem::Path> m_OverlayScenes;  // scenes of the Overlay kind (pushed over a screen), in file order
    std::vector<filesystem::Path> m_LayerScenes;    // scenes of the Layer kind (loaded by their owner screen), in file order
    int                      m_TargetWidth = 0;  // game window size from [View]; 0 when the file sets none
    int                      m_TargetHeight = 0; // game window height from [View]; 0 when the file sets none
    int                      m_TargetFps = 0;    // game frame-rate cap from [View]; 0 when the file sets none
};

/**
 * @brief Parses inPath as a `.asgeproject` written by the editor.
 *
 * Relative mount and scene paths are resolved against the file's own folder,
 * so a project folder can be moved as a whole. Touches no engine state.
 */
Result<ProjectData> LoadProjectFile( filesystem::Path const& inPath ) noexcept;

}
