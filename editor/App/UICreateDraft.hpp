#pragma once

#include <string>

#include <ASGE/Core/ECS/Entity.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Game/UI.hpp>
#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Core/Strings.hpp>

/** @brief Which UI widget the Create UI Element modal builds. */
enum class UIElementType { Button, Label, Checkbox, Slider, Panel, ProgressBar };

/** @brief The Create UI Element modal's draft fields; only the ones a type uses are read. */
struct UICreateDraft
{
    UIElementType m_Type = UIElementType::Button;
    char m_NameBuf[128] = "";
    float m_Pos[2]{ 0.0f, 0.0f };
    float m_Size[2]{ asge::game::ui::consts::kButtonSize.x(), asge::game::ui::consts::kButtonSize.y() };
    bool m_AutoSize = true;       // Label: fit the text instead of m_Size
    bool m_ScreenSpace = true;
    bool m_Enabled = true;        // Button
    char m_TextBuf[256] = "";
    std::string m_FontPath;
    int m_FontPixelHeight = asge::game::ui::consts::kFontPixelHeight;
    int m_Align = static_cast<int>( asge::str::TextAlign::Left );
    int m_VAlign = static_cast<int>( asge::game::components::VerticalAlign::Center );
    float m_TextColor[4]{};
    float m_ButtonColor[4]{};     // also a Checkbox box's and a Slider thumb's
    float m_ButtonHoverColor[4]{};
    float m_ButtonPressedColor[4]{};
    bool m_Checked = false;       // Checkbox
    float m_CheckColor[4]{};      // Checkbox
    float m_Min = 0.0f, m_Max = 1.0f, m_Value = 0.0f; // Slider
    float m_TrackColor[4]{};      // Slider
    int m_FillDirection = 0;      // ProgressBar, from here down
    float m_BarMin = 0.0f, m_BarMax = 1.0f, m_BarStart = 0.0f, m_BarStep = 0.1f;
    float m_BarBackground[4]{}, m_BarFill[4]{}, m_BarBorder[4]{};
    float m_Background[4]{};      // Panel, from here down
    bool m_Border = true;
    float m_BorderColor[4]{};
    float m_Margin[2]{}, m_Padding[2]{}, m_Spacing[2]{};
    int m_Layout = 0;             // components::PanelLayout
    int m_LayoutRows = 3, m_LayoutCols = 3;
    asge::ecs::Entity m_Parent = asge::ecs::Entity::Null(); // Panel parent; Null for none
};

/** @brief Default footprint of a widget type, seeding the Size field. */
asge::math::Float2 DefaultUISize( UIElementType inType ) noexcept;

/** @brief float[4] (0..1) to RGBA_Color (0..255). */
asge::graphics::RGBA_Color ColorFromFloat4( float const inRGBA[4] ) noexcept;

/** @brief The inverse of ColorFromFloat4. */
void FloatFromColor( asge::graphics::RGBA_Color inColor, float outRGBA[4] ) noexcept;
