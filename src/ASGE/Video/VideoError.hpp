#pragma once

#include <ASGE/Core/Errors.hpp>

namespace asge::errors
{

// ---------------------------------------------------------------------------------------------
// VIDEO SYSTEM ERRORS
// ---------------------------------------------------------------------------------------------

enum class VideoError : std::uint8_t
{
    SubsystemInitFailed = 1,
    WindowCreationFailed,
    RendererCreationFailed,
    GetWindowSizeFailed
};

/**
 * @brief Human-readable message for a VideoError value.
 *
 * Looked up by the error category REGISTER_ASGE_ERROR creates.
 */
BEGIN_ASGE_TOSTRING(VideoError)
    ASGE_TOSTRING_CASE(SubsystemInitFailed, "failed to initialize the video subsystem")
    ASGE_TOSTRING_CASE(WindowCreationFailed, "failed to create the window")
    ASGE_TOSTRING_CASE(RendererCreationFailed, "failed to create the renderer")
    ASGE_TOSTRING_CASE(GetWindowSizeFailed, "failed to query the window size")
END_ASGE_TOSTRING

}

REGISTER_ASGE_ERROR(asge::errors::VideoError, "asge.video")
