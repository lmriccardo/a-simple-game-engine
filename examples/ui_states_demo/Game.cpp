#include "Game.hpp"

#include <ASGE/Game/UI.hpp>

namespace
{
using asge::game::components::Interactable;
using asge::game::components::SliceBorders;
using asge::game::components::Sprite;
using asge::game::components::UIState;
using asge::game::components::UIStateAppearance;
using asge::game::components::UIStateLook;
using asge::game::resources::UIHitList;
using asge::game::ui::ButtonDesc;
using asge::game::ui::CheckboxDesc;
using asge::game::ui::CreateButton;
using asge::game::ui::CreateCheckbox;
using asge::game::ui::CreateProgressBar;
using asge::game::ui::CreateSlider;
using asge::game::ui::ProgressBarDesc;
using asge::game::ui::SliderDesc;
using asge::game::ui::CreateLabel;
using asge::game::ui::LabelDesc;
using asge::game::ui::TextDesc;
using asge::graphics::RGBA_Color;

constexpr char const* kFontPath = "fonts/PTSans-Regular.ttf";

constexpr float kButtonX = 224.0f, kButtonW = 192.0f, kButtonH = 64.0f;
constexpr float kTextureButtonY = 90.0f, kSheetButtonY = 200.0f;

constexpr float kCheckboxX = 470.0f, kCheckboxY = 100.0f, kCheckboxSize = 32.0f;

constexpr float kSliderY = 190.0f, kSliderW = 144.0f, kSliderH = 24.0f;
constexpr float kProgressY = 260.0f, kProgressW = 144.0f, kProgressH = 20.0f;
constexpr float kProgressPerSecond = 0.25f;           // of the 0..1 range: full in 4 seconds
constexpr float kBarSliceMargin = 3.0f;               // border thickness of the bar art

constexpr float kFrameW = 96.0f, kFrameH = 32.0f;     // one button frame, in the art
constexpr float kSliceMargin = 4.0f;                  // border thickness of the art
constexpr float kPressedTextShift = 2.0f;             // pressed caption sits lower

constexpr RGBA_Color kTextNormal{ 235, 238, 250, 255 };
constexpr RGBA_Color kTextHover{ 255, 226, 120, 255 };
constexpr RGBA_Color kTextDisabled{ 150, 150, 156, 255 };

constexpr std::size_t Index( UIState inState ) { return static_cast<std::size_t>( inState ); }

/** @brief The look every state shares: caption color and the pressed shift. */
UIStateLook TextLook( RGBA_Color inColor, float inShiftY = 0.0f )
{
    UIStateLook look;
    look.m_TextColor = inColor;
    look.m_TextOffset = { 0.0f, inShiftY };
    return look;
}

/** @brief Crop of frame inRow of button_sheet.png. */
asge::math::Rect Frame( int inRow )
{
    return { 0.0f, kFrameH * static_cast<float>( inRow ), kFrameW, kFrameH };
}
}

UIStatesDemoState::UIStatesDemoState( asge::ecs::Registry& inRegistry )
: m_Registry(inRegistry)
{
    SpawnEntities();
}

void UIStatesDemoState::SpawnEntities()
{
    m_Registry.SetResource( UIHitList{} ); // opts the registry into hit-testing

    auto const caption = [&]( char const* inText, float inY )
    {
        auto label = CreateLabel( m_Registry, LabelDesc{
            .m_Position = { 224.0f, inY },
            .m_Text = TextDesc{ .m_Content = inText, .m_FontPath = kFontPath, .m_Color = asge::graphics::colors::s_White },
        } );
        if ( !label ) label.LogError();
    };
    caption( "One texture file per state", kTextureButtonY - 28.0f );
    caption( "One sheet, a crop per state", kSheetButtonY - 28.0f );
    caption( "SPACE: disable / enable", 320.0f );

    auto checkboxLabel = CreateLabel( m_Registry, LabelDesc{
        .m_Position = { kCheckboxX - 8.0f, kCheckboxY - 28.0f },
        .m_Text = TextDesc{ .m_Content = "Checked = another sprite", .m_FontPath = kFontPath, .m_Color = asge::graphics::colors::s_White },
    } );
    if ( !checkboxLabel ) checkboxLabel.LogError();

    // A checkbox: the sprite is its box, and its checked looks carry the check mark
    auto checkbox = CreateCheckbox( m_Registry, CheckboxDesc{
        .m_Name = "SpriteCheckbox",
        .m_Position = { kCheckboxX, kCheckboxY },
        .m_Size = { kCheckboxSize, kCheckboxSize },
        .m_OnToggled = []( bool inChecked ){ LOG_INFO( "Checkbox: {}", inChecked ? "checked" : "unchecked" ); },
    } );
    if ( !checkbox ) { checkbox.LogError(); return; }
    m_Checkbox = checkbox.Value();

    m_Registry.AddComponent<Sprite>( m_Checkbox, Sprite{ .m_VirtualPath = "buttons/checkbox_off.png" } );

    UIStateAppearance checkboxStates;
    auto const withTexture = []( char const* inPath ) { UIStateLook look; look.m_VirtualPath = inPath; return look; };
    checkboxStates.m_Looks[Index( UIState::Hover )] = withTexture( "buttons/checkbox_off_hover.png" );
    checkboxStates.m_CheckedLooks[Index( UIState::Normal )] = withTexture( "buttons/checkbox_on.png" );
    checkboxStates.m_CheckedLooks[Index( UIState::Hover )] = withTexture( "buttons/checkbox_on_hover.png" );
    m_Registry.AddComponent<UIStateAppearance>( m_Checkbox, std::move( checkboxStates ) );

    // Top button: each state points at its own texture through m_VirtualPath
    // A slider: the sprite is its track; the filled part and the thumb draw over it
    caption( "Slider (sprite track)", kSliderY - 28.0f );
    auto slider = CreateSlider( m_Registry, SliderDesc{
        .m_Name = "SpriteSlider",
        .m_Position = { kCheckboxX - 8.0f, kSliderY },
        .m_Size = { kSliderW, kSliderH },
        .m_Value = 0.4f,
        .m_OnValueChanged = []( float inValue ){ LOG_INFO( "Slider: {:.2f}", inValue ); },
    } );
    if ( !slider ) slider.LogError();
    else
    {
        m_Slider = slider.Value();
        m_Registry.AddComponent<Sprite>( m_Slider, Sprite{
        .m_VirtualPath = "buttons/slider_track.png",
        .m_Slice = SliceBorders{ kBarSliceMargin, kBarSliceMargin, kBarSliceMargin, kBarSliceMargin } } );
    }

    // A progress bar: the sprite is its background; the fill and border draw over it
    caption( "Progress (sprite background)", kProgressY - 28.0f );
    auto progress = CreateProgressBar( m_Registry, ProgressBarDesc{
        .m_Name = "SpriteProgressBar",
        .m_Position = { kCheckboxX - 8.0f, kProgressY },
        .m_Size = { kProgressW, kProgressH },
    } );
    if ( !progress ) progress.LogError();
    else
    {
        m_ProgressBar = progress.Value();
        m_Registry.AddComponent<Sprite>( m_ProgressBar, Sprite{
            .m_VirtualPath = "buttons/progress_bg.png",
            .m_Slice = SliceBorders{ kBarSliceMargin, kBarSliceMargin, kBarSliceMargin, kBarSliceMargin } } );
    }

    auto textured = CreateButton( m_Registry, ButtonDesc{
        .m_Name = "TextureButton",
        .m_Position = { kButtonX, kTextureButtonY },
        .m_Size = { kButtonW, kButtonH },
        .m_Text = TextDesc{ .m_Content = "Textures", .m_FontPath = kFontPath, .m_Align = asge::str::TextAlign::Center, .m_Color = kTextNormal },
        .m_OnClick = []{ LOG_INFO( "Texture button clicked!" ); },
    } );
    if ( !textured ) { textured.LogError(); return; }
    m_TextureButton = textured.Value();

    m_Registry.AddComponent<Sprite>( m_TextureButton, Sprite{
        .m_VirtualPath = "buttons/button_normal.png",
        .m_Slice = SliceBorders{ kSliceMargin, kSliceMargin, kSliceMargin, kSliceMargin } } );

    UIStateAppearance texturedStates;
    texturedStates.m_Looks[Index( UIState::Hover )] = TextLook( kTextHover );
    texturedStates.m_Looks[Index( UIState::Hover )]->m_VirtualPath = "buttons/button_hover.png";
    texturedStates.m_Looks[Index( UIState::Pressed )] = TextLook( kTextHover, kPressedTextShift );
    texturedStates.m_Looks[Index( UIState::Pressed )]->m_VirtualPath = "buttons/button_pressed.png";
    texturedStates.m_Looks[Index( UIState::Disabled )] = TextLook( kTextDisabled );
    texturedStates.m_Looks[Index( UIState::Disabled )]->m_VirtualPath = "buttons/button_disabled.png";
    m_Registry.AddComponent<UIStateAppearance>( m_TextureButton, std::move( texturedStates ) );

    // Bottom button: one texture, the state only moves the crop within it
    auto sheeted = CreateButton( m_Registry, ButtonDesc{
        .m_Name = "SheetButton",
        .m_Position = { kButtonX, kSheetButtonY },
        .m_Size = { kButtonW, kButtonH },
        .m_Text = TextDesc{ .m_Content = "Spritesheet", .m_FontPath = kFontPath, .m_Align = asge::str::TextAlign::Center, .m_Color = kTextNormal },
        .m_OnClick = []{ LOG_INFO( "Sheet button clicked!" ); },
    } );
    if ( !sheeted ) { sheeted.LogError(); return; }
    m_SheetButton = sheeted.Value();

    m_Registry.AddComponent<Sprite>( m_SheetButton, Sprite{
        .m_SourceRect = Frame( 0 ),
        .m_VirtualPath = "buttons/button_sheet.png",
        .m_Slice = SliceBorders{ kSliceMargin, kSliceMargin, kSliceMargin, kSliceMargin } } );

    UIStateAppearance sheetStates;
    sheetStates.m_Looks[Index( UIState::Hover )] = TextLook( kTextHover );
    sheetStates.m_Looks[Index( UIState::Hover )]->m_SourceRect = Frame( 1 );
    sheetStates.m_Looks[Index( UIState::Pressed )] = TextLook( kTextHover, kPressedTextShift );
    sheetStates.m_Looks[Index( UIState::Pressed )]->m_SourceRect = Frame( 2 );
    sheetStates.m_Looks[Index( UIState::Disabled )] = TextLook( kTextDisabled );
    sheetStates.m_Looks[Index( UIState::Disabled )]->m_SourceRect = Frame( 3 );
    m_Registry.AddComponent<UIStateAppearance>( m_SheetButton, std::move( sheetStates ) );
}

std::optional<asge::game::state::Transition<int>>
UIStatesDemoState::Update( float inDeltaTime, asge::input::InputState const& inInput )
{
    // Fill the bar over time, then start over
    if ( auto bar = m_Registry.GetComponent<asge::game::components::UIProgressBar>( m_ProgressBar ) )
    {
        auto& b = bar.Value().get();
        if ( b.m_IsAtMax ) { b.m_CurrValue = b.m_Start; b.m_IsAtMax = false; }
        asge::game::components::Step( b, kProgressPerSecond * inDeltaTime );
    }

    if ( inInput.IsKeyPressed( asge::input::Keycode::SPACE ) )
    {
        m_Enabled = !m_Enabled;
        for ( auto button : { m_TextureButton, m_SheetButton, m_Checkbox, m_Slider } )
        {
            if ( auto i = m_Registry.GetComponent<Interactable>( button ) ) i.Value().get().m_Enabled = m_Enabled;
        }
    }

    return std::nullopt;
}

void UIStatesDemoState::Render( [[maybe_unused]] asge::video::IRenderer& inRenderer )
{
}

void UIStatesDemoState::OnSystemEvent( [[maybe_unused]] asge::sysevent::SystemEvent const& inSysEvent )
{
}

UIStatesDemoGame::UIStatesDemoGame( asge::video::IRenderer& inRenderer, asge::audio::AudioDevice& inAudioDev )
: Game(inRenderer, inAudioDev)
{
    // Same directory under two virtual prefixes: button textures and the font
    if ( auto mount = m_Vfs.Mount( "buttons", ASGE_UI_STATES_DEMO_ASSET_DIR ); !mount ) mount.LogError();
    if ( auto mount = m_Vfs.Mount( "fonts", ASGE_UI_STATES_DEMO_ASSET_DIR ); !mount ) mount.LogError();

    SetInitialState( 0 );
}

std::unique_ptr<UIStatesDemoGame::StateType> UIStatesDemoGame::CreateState( [[maybe_unused]] int inId )
{
    return std::make_unique<UIStatesDemoState>( m_SceneManager.GetRegistry() );
}
