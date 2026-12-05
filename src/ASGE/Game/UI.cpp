#include "UI.hpp"

#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/UI/Common.hpp>
#include <ASGE/Game/Components/UI/UIButton.hpp>
#include <ASGE/Game/Components/UI/UICheckbox.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Game/Components/UI/UISlider.hpp>
#include <ASGE/Game/Components/UI/UIPanel.hpp>
#include <ASGE/Game/Components/UI/UIProgressBar.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>

namespace
{

using namespace asge;
using namespace asge::game;
using namespace asge::game::ui;

/**
 * @brief Creates the entity every UI widget starts from.
 *
 * Adds a Name (if inName is not empty), a dirty Transform at inPosition, a
 * RenderInfo and a UIRect of inSize. The entity is destroyed again if any
 * component fails to attach.
 */
Result<ecs::Entity> CreateUIEntity(
    ecs::Registry& inReg, str::String const& inName, math::Float2 inPosition,
    math::Float2 inSize, bool inScreenSpace) 
{
    auto entityR = inReg.CreateEntity();
    if ( !entityR ) return Result<ecs::Entity>::Err( entityR.Error() );
    ecs::Entity const e = entityR.Value();

    // Callback function to call when there is a failure while adding components
    // to the previously created entity for that UI Widget.
    auto const fail = [&]( auto const& inError )
    {
        auto _ = inReg.DestroyEntity( e );
        return Result<ecs::Entity>::Err( inError );
    };

    if ( !inName.empty() )
    {
        if ( auto r = inReg.AddComponent<components::Name>(e, components::Name{ inName }); !r )
        {
            return fail( r.Error() );
        }
    }

    if ( auto r = inReg.AddComponent<components::Transform>( e, components::Transform{
        .m_LocalCoordinates = inPosition, .m_Dirty = true} ); !r ) 
    {
        return fail( r.Error() );
    }

    if ( auto r = inReg.AddComponent<components::RenderInfo>( e, components::RenderInfo{
             .m_ScreenSpace = inScreenSpace } ); !r )
    {
        return fail( r.Error() );
    }

    if ( auto r = inReg.AddComponent<components::UIRect>( e, components::UIRect{ .m_Size = inSize } ); !r )
    {
        return fail( r.Error() );
    }

    return Result<ecs::Entity>::Ok( e );
}

/**
 * @brief Adds a UILabel to inE from inText.
 *
 * Does nothing when the text is empty and fails with TextWithNoFont when there
 * is text but no font path.
 */
Result<ecs::Entity> AddText( ecs::Registry& inReg, ecs::Entity inE, TextDesc const& inText, bool inAutoSize )
{
    if ( inText.m_Content.empty() ) return Result<ecs::Entity>::Ok( inE );

    if ( inText.m_FontPath.empty() )
        return Result<ecs::Entity>::Err( make_error_code( errors::UIWidgetError::TextWithNoFont ) );

    if ( auto r = inReg.AddComponent<components::UILabel>( inE, components::UILabel{
             .m_FontPath = inText.m_FontPath, .m_Text = inText.m_Content, .m_Align = inText.m_Align,
             .m_VerticalAlign = inText.m_VerticalAlign, .m_Color = inText.m_Color,
             .m_FontPixelHeight = inText.m_FontPixelHeight, .m_AutoSize = inAutoSize,
             .m_WordWrap = inText.m_WordWrap } ); !r )
    {
        return Result<ecs::Entity>::Err( r.Error() );
    }

    return Result<ecs::Entity>::Ok( inE );
}

}

asge::Result<asge::ecs::Entity> 
asge::game::ui::CreateLabel( ecs::Registry& inReg, LabelDesc const& inDesc )
{
    auto entityR = CreateUIEntity( inReg, inDesc.m_Name, inDesc.m_Position,
                                   inDesc.m_Size.value_or( math::Float2{} ), 
                                   inDesc.m_ScreenSpace );

    if ( !entityR ) return entityR;

    ecs::Entity const e = entityR.Value();
    if ( auto r = AddText( inReg, e, inDesc.m_Text, !inDesc.m_Size.has_value() ); !r )
    {
        auto _ = inReg.DestroyEntity( e );
        return r;
    }

    return entityR;
}

asge::Result<asge::ecs::Entity> 
asge::game::ui::CreateButton( ecs::Registry& inReg, ButtonDesc const& inDesc )
{
    auto entityR = CreateUIEntity( inReg, inDesc.m_Name, inDesc.m_Position, inDesc.m_Size, inDesc.m_ScreenSpace );
    if ( !entityR ) return entityR;
    ecs::Entity const e = entityR.Value();

    auto const fail = [&]( auto const& inError ) {
        auto _ = inReg.DestroyEntity( e );
        return Result<ecs::Entity>::Err( inError );
    };

    if ( auto r = inReg.AddComponent<components::Interactable>( e, components::Interactable{
             .m_Enabled = inDesc.m_Enabled } ); !r )
    {
        return fail( r.Error() );
    }

    components::UIButton button{ .m_Colors = inDesc.m_Colors };
    if ( inDesc.m_OnClick ) button.m_OnClick.Connect( inDesc.m_OnClick );
    if ( auto r = inReg.AddComponent<components::UIButton>( e, std::move( button ) ); !r )
        return fail( r.Error() );

    // Button text fills the button's UIRect and is cropped to it: never auto-size
    if ( auto r = AddText( inReg, e, inDesc.m_Text, false ); !r )
        return fail( r.Error() );

    return entityR;
}

asge::Result<asge::ecs::Entity>
asge::game::ui::CreateCheckbox( ecs::Registry& inReg, CheckboxDesc const& inDesc )
{
    auto entityR = CreateUIEntity( inReg, inDesc.m_Name, inDesc.m_Position, inDesc.m_Size, inDesc.m_ScreenSpace );
    if ( !entityR ) return entityR;
    ecs::Entity const e = entityR.Value();

    auto const fail = [&]( auto const& inError ) {
        auto _ = inReg.DestroyEntity( e );
        return Result<ecs::Entity>::Err( inError );
    };

    if ( auto r = inReg.AddComponent<components::Interactable>( e, components::Interactable{
             .m_Enabled = inDesc.m_Enabled } ); !r )
    {
        return fail( r.Error() );
    }

    components::UICheckbox checkbox{
        .m_BoxColors = inDesc.m_BoxColors, .m_CheckColor = inDesc.m_CheckColor, .m_Checked = inDesc.m_Checked
    };
    if ( inDesc.m_OnToggled ) checkbox.m_OnToggled.Connect( inDesc.m_OnToggled );
    if ( auto r = inReg.AddComponent<components::UICheckbox>( e, std::move( checkbox ) ); !r )
        return fail( r.Error() );

    return entityR;
}

asge::Result<asge::ecs::Entity>
asge::game::ui::CreateSlider( ecs::Registry& inReg, SliderDesc const& inDesc )
{
    auto entityR = CreateUIEntity( inReg, inDesc.m_Name, inDesc.m_Position, inDesc.m_Size, inDesc.m_ScreenSpace );
    if ( !entityR ) return entityR;
    ecs::Entity const e = entityR.Value();

    auto const fail = [&]( auto const& inError ) {
        auto _ = inReg.DestroyEntity( e );
        return Result<ecs::Entity>::Err( inError );
    };

    if ( auto r = inReg.AddComponent<components::Interactable>( e, components::Interactable{
             .m_Enabled = inDesc.m_Enabled } ); !r )
    {
        return fail( r.Error() );
    }

    components::UISlider slider{
        .m_Min = inDesc.m_Min, .m_Max = inDesc.m_Max, .m_Value = inDesc.m_Value,
        .m_TrackColor = inDesc.m_TrackColor, .m_ThumbColor = inDesc.m_ThumbColor
    };
    if ( inDesc.m_OnValueChanged ) slider.m_OnValueChanged.Connect( inDesc.m_OnValueChanged );
    if ( auto r = inReg.AddComponent<components::UISlider>( e, std::move( slider ) ); !r )
        return fail( r.Error() );

    return entityR;
}

asge::Result<asge::ecs::Entity>
asge::game::ui::CreatePanel( ecs::Registry& inReg, PanelDesc const& inDesc )
{
    auto entityR = CreateUIEntity( inReg, inDesc.m_Name, inDesc.m_Position, inDesc.m_Size, inDesc.m_ScreenSpace );
    if ( !entityR ) return entityR;
    ecs::Entity const e = entityR.Value();

    auto const fail = [&]( auto const& inError ) {
        auto _ = inReg.DestroyEntity( e );
        return Result<ecs::Entity>::Err( inError );
    };

    if ( auto r = inReg.GetComponent<components::RenderInfo>( e ); r )
        r.Value().get().m_Layer = inDesc.m_Layer;
    else
        return fail( r.Error() );

    if ( auto r = inReg.AddComponent<components::UIPanel>( e, components::UIPanel{
             .m_Background = inDesc.m_Background, .m_Layout = inDesc.m_Layout,
             .m_Padding = components::Insets{ inDesc.m_Padding.x(), inDesc.m_Padding.y() },
             .m_Margin = components::Insets{ inDesc.m_Margin.x(), inDesc.m_Margin.y() }, .m_Spacing = inDesc.m_Spacing,
             .m_Border = inDesc.m_Border, .m_BorderColor = inDesc.m_BorderColor } ); !r )
    {
        return fail( r.Error() );
    }

    return entityR;
}

asge::Result<asge::ecs::Entity>
asge::game::ui::CreateProgressBar( ecs::Registry& inReg, ProgressBarDesc const& inDesc )
{
    auto entityR = CreateUIEntity( inReg, inDesc.m_Name, inDesc.m_Position, inDesc.m_Size, inDesc.m_ScreenSpace );
    if ( !entityR ) return entityR;
    ecs::Entity const e = entityR.Value();

    components::UIProgressBar bar{
        .m_Direction = inDesc.m_Direction, .m_Min = inDesc.m_Min, .m_Max = inDesc.m_Max,
        .m_Start = inDesc.m_Start, .m_DefaultStep = inDesc.m_DefaultStep,
        .m_BackgroundColor = inDesc.m_BackgroundColor, .m_FillColor = inDesc.m_FillColor,
        .m_BorderColor = inDesc.m_BorderColor, .m_CurrValue = inDesc.m_Start
    };
    if ( inDesc.m_OnValueChange ) bar.m_OnValueChange.Connect( inDesc.m_OnValueChange );
    if ( inDesc.m_OnMaxReached ) bar.m_OnMaxReached.Connect( inDesc.m_OnMaxReached );

    if ( auto r = inReg.AddComponent<components::UIProgressBar>( e, std::move( bar ) ); !r )
    {
        auto _ = inReg.DestroyEntity( e );
        return Result<ecs::Entity>::Err( r.Error() );
    }

    return entityR;
}

asge::Result<asge::ecs::Entity>
asge::game::ui::CreateDebugOverlay( ecs::Registry& inReg, DebugOverlayDesc const& inDesc )
{
    auto entityR = CreateLabel( inReg, LabelDesc{
        .m_Name = inDesc.m_Name, .m_Position = inDesc.m_Position,
        .m_Text = { .m_Content = "FPS min -- / avg -- / max -- | Entities: --", .m_FontPath = inDesc.m_FontPath,
                    .m_Align = str::TextAlign::Left, .m_VerticalAlign = components::VerticalAlign::Top,
                    .m_Color = inDesc.m_Color } } );
    if ( !entityR ) return entityR;

    if ( auto r = inReg.AddComponent<components::UIDebugOverlay>( entityR.Value(), 
             components::UIDebugOverlay{ .m_RefreshInterval = inDesc.m_RefreshInterval } ); !r )
    {
        auto _ = inReg.DestroyEntity( entityR.Value() );
        return Result<ecs::Entity>::Err( r.Error() );
    }

    return entityR;
}
