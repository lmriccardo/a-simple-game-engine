#pragma once

#include <random>
#include <ASGE/Core/Graphics/Color.hpp>

namespace asge_g = asge::graphics;

class BackgroundComponent
{
private:
    using color_type = asge_g::RGBA_Color;
    color_type m_Color;
public:
    BackgroundComponent( color_type const& initColor )
        : m_Color( initColor )
    {}
    
    color_type const& GetColor() const noexcept;
    static color_type GetRandomColor() noexcept;
    void SetColor( color_type const& inColor );
};