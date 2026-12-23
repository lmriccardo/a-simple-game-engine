#include "App/Window.hpp"

#include <cstdint>
#include <string>

#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Core/Media/Image.hpp>

void SetWindowIcon( SDL_Window* inWindow ) noexcept
{
    auto imageResult = asge::media::Image::Load( ASGE_EDITOR_ICON_PATH );
    if ( !imageResult )
    {
        imageResult.LogError();
        return;
    }

    auto const& image = imageResult.Value();
    auto const dims = image.Dimensions();
    auto* surface = SDL_CreateSurfaceFrom(
        dims.x(), dims.y(), SDL_PIXELFORMAT_RGBA32,
        const_cast<std::uint8_t*>( image.Data() ), static_cast<int>( image.Stride() ) );
    if ( surface == nullptr )
    {
        LOG_ERROR( "Failed to build window icon surface: ", SDL_GetError() );
        return;
    }

    SDL_SetWindowIcon( inWindow, surface );
    SDL_DestroySurface( surface );
}

void UpdateWindowTitle( SDL_Window* inWindow, Project const* inProject ) noexcept
{
    std::string const title = inProject
        ? "ASGE Editor - " + inProject->m_FilePath.stem().string()
        : "ASGE Editor";
    SDL_SetWindowTitle( inWindow, title.c_str() );
}
