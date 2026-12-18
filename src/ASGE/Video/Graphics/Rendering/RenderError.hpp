#pragma once

#include <ASGE/Core/Errors.hpp>

namespace asge::errors
{

// ---------------------------------------------------------------------------------------------
// RENDER SYSTEM ERRORS
// ---------------------------------------------------------------------------------------------

enum class RenderError : std::uint8_t
{
    CreateRendererFailed = 1,
    TextureCreationFailed,
    TextureUpdateFailed,
    TextureSetColorModFailed,
    TextureGetColorModFailed,
    SetDrawColorFailed,
    RenderClearFailed,
    RenderPresentFailed,
    RenderRectFailed,
    RenderLineFailed,
    RenderCircleFailed,
    RenderTextureFailed,
    TextureSetBlendModeFailed,
    TextureGetBlendModeFailed,
    SetRenderTargetFailed,
};

/**
 * @brief Human-readable message for a RenderError value.
 *
 * Looked up by the error category REGISTER_ASGE_ERROR creates.
 */
BEGIN_ASGE_TOSTRING(RenderError)
    ASGE_TOSTRING_CASE(CreateRendererFailed, "failed to create the renderer")
    ASGE_TOSTRING_CASE(SetDrawColorFailed, "failed to set the render draw color")
    ASGE_TOSTRING_CASE(RenderClearFailed, "failed to clear the renderer")
    ASGE_TOSTRING_CASE(RenderPresentFailed, "failed to present the renderer")
    ASGE_TOSTRING_CASE(RenderRectFailed, "failed to render the rect")
    ASGE_TOSTRING_CASE(RenderLineFailed, "failed to render the line")
    ASGE_TOSTRING_CASE(RenderCircleFailed, "failed to render the circle")
    ASGE_TOSTRING_CASE(TextureCreationFailed, "failed to create the texture")
    ASGE_TOSTRING_CASE(TextureUpdateFailed, "failed to update the texture")
    ASGE_TOSTRING_CASE(RenderTextureFailed, "failed to render a texture")
    ASGE_TOSTRING_CASE(TextureSetColorModFailed, "unable to set texture color modulation")
    ASGE_TOSTRING_CASE(TextureGetColorModFailed, "unable to get texture color modulation")
    ASGE_TOSTRING_CASE(TextureSetBlendModeFailed, "unable to set texture blend mode")
    ASGE_TOSTRING_CASE(TextureGetBlendModeFailed, "unable to get texture blend mode")
    ASGE_TOSTRING_CASE(SetRenderTargetFailed, "failed to set the render target")
END_ASGE_TOSTRING

}

REGISTER_ASGE_ERROR(asge::errors::RenderError, "asge.render")
