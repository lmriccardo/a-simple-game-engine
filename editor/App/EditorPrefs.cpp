#include "App/EditorPrefs.hpp"

#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>
#include <ASGE/Core/Logger/Logger.hpp>

#include <imgui.h>

#include <algorithm>
#include <cctype>

namespace
{
constexpr std::size_t kMaxRecentProjects = 10;
constexpr char const* kThemeNames[] = { "Dark", "Light", "Classic" };

// Case-insensitive ASCII compare, for modifier names typed by hand.
bool EqualsNoCase( std::string_view inA, std::string_view inB ) noexcept
{
    return std::ranges::equal( inA, inB, []( char a, char b ) {
        return std::tolower( static_cast<unsigned char>( a ) ) == std::tolower( static_cast<unsigned char>( b ) );
    } );
}
}

char const* EditorActionName( EditorAction inAction ) noexcept
{
    switch ( inAction )
    {
        case EditorAction::SaveScene:     return "SaveScene";
        case EditorAction::SaveProject:   return "SaveProject";
        case EditorAction::Compile:       return "Compile";
        case EditorAction::Run:           return "Run";
        case EditorAction::CompileAndRun: return "CompileAndRun";
        case EditorAction::NewScene: return "NewScene";
        case EditorAction::NewProject: return "NewProject";
        case EditorAction::OpenProject: return "OpenProject";
        case EditorAction::OpenScene: return "OpenScene";
        case EditorAction::SaveProjectAs: return "SaveProjectAs";
        case EditorAction::Preferences: return "Preferences";
        case EditorAction::CreateEntity: return "CreateEntity";
        case EditorAction::NewChild: return "NewChild";
        case EditorAction::CreateUIElement: return "CreateUIElement";
        case EditorAction::CreatePath: return "CreatePath";
        case EditorAction::CreateGroup: return "CreateGroup";
        case EditorAction::DeleteEntity: return "DeleteEntity";
        case EditorAction::DuplicateEntity: return "DuplicateEntity";
        case EditorAction::DetachEntity: return "DetachEntity";
        case EditorAction::SaveAsPrefab: return "SaveAsPrefab";
        case EditorAction::CollapseAll: return "CollapseAll";
        case EditorAction::Deselect: return "Deselect";
        case EditorAction::ResetView: return "ResetView";
        case EditorAction::ZoomIn: return "ZoomIn";
        case EditorAction::ZoomOut: return "ZoomOut";
        case EditorAction::FrameSelected: return "FrameSelected";
        case EditorAction::ToggleBuildOutput: return "ToggleBuildOutput";
        case EditorAction::ToggleBottomPanel: return "ToggleBottomPanel";
        case EditorAction::NewQuestSet: return "NewQuestSet";
        case EditorAction::OpenQuestSet: return "OpenQuestSet";
        case EditorAction::OpenQuestEditor: return "OpenQuestEditor";
        default:                          return "?";
    }
}

SDL_Keymod NormalizeKeyMods( SDL_Keymod inMods ) noexcept
{
    SDL_Keymod mods = SDL_KMOD_NONE;
    if ( inMods & SDL_KMOD_CTRL ) mods |= SDL_KMOD_CTRL;
    if ( inMods & SDL_KMOD_SHIFT ) mods |= SDL_KMOD_SHIFT;
    if ( inMods & SDL_KMOD_ALT ) mods |= SDL_KMOD_ALT;
    return mods;
}

bool MatchesKeyBinding( KeyBinding const& inBinding, SDL_KeyboardEvent const& inEvent ) noexcept
{
    return inBinding.m_Key != SDLK_UNKNOWN && !inEvent.repeat && inEvent.key == inBinding.m_Key
        && NormalizeKeyMods( inEvent.mod ) == inBinding.m_Mods;
}

std::string FormatKeyBinding( KeyBinding const& inBinding ) noexcept
{
    if ( inBinding.m_Key == SDLK_UNKNOWN ) return {};
    std::string text;
    if ( inBinding.m_Mods & SDL_KMOD_CTRL ) text += "Ctrl+";
    if ( inBinding.m_Mods & SDL_KMOD_SHIFT ) text += "Shift+";
    if ( inBinding.m_Mods & SDL_KMOD_ALT ) text += "Alt+";
    return text + SDL_GetKeyName( inBinding.m_Key );
}

bool ParseKeyBinding( std::string const& inText, KeyBinding& outBinding ) noexcept
{
    if ( inText.empty() )
    {
        outBinding = KeyBinding{};
        return true;
    }

    // Split on '+', except a trailing "+" is the key itself ("Ctrl++").
    KeyBinding parsed;
    std::size_t start = 0;
    while ( true )
    {
        std::size_t const plus = inText.find( '+', start );
        bool const last = plus == std::string::npos || plus + 1 == inText.size();
        std::string const token = last ? inText.substr( start ) : inText.substr( start, plus - start );
        if ( last )
        {
            parsed.m_Key = SDL_GetKeyFromName( token.c_str() );
            break;
        }
        if ( EqualsNoCase( token, "Ctrl" ) ) parsed.m_Mods |= SDL_KMOD_CTRL;
        else if ( EqualsNoCase( token, "Shift" ) ) parsed.m_Mods |= SDL_KMOD_SHIFT;
        else if ( EqualsNoCase( token, "Alt" ) ) parsed.m_Mods |= SDL_KMOD_ALT;
        else return false;
        start = plus + 1;
    }

    if ( parsed.m_Key == SDLK_UNKNOWN ) return false;
    outBinding = parsed;
    return true;
}

void PushRecentProject( EditorPrefs& ioPrefs, std::filesystem::path const& inPath ) noexcept
{
    auto& recent = ioPrefs.m_RecentProjects;
    std::erase( recent, inPath );
    recent.insert( recent.begin(), inPath );
    if ( recent.size() > kMaxRecentProjects ) recent.resize( kMaxRecentProjects );
}

void ApplyEditorStyle( EditorPrefs const& inPrefs ) noexcept
{
    ImGuiStyle style;
    switch ( inPrefs.m_Theme )
    {
        case EditorTheme::Light:   ImGui::StyleColorsLight( &style ); break;
        case EditorTheme::Classic: ImGui::StyleColorsClassic( &style ); break;
        default:                   ImGui::StyleColorsDark( &style ); break;
    }
    style.ScaleAllSizes( inPrefs.m_UiScale );
    style.FontScaleMain = inPrefs.m_UiScale;
    ImGui::GetStyle() = style;
}

void LoadEditorPrefs( std::filesystem::path const& inPath, EditorPrefs& ioPrefs ) noexcept
{
    std::error_code ec;
    if ( !std::filesystem::exists( inPath, ec ) ) return;

    auto parseResult = asge::formats::toml::Parse( inPath );
    if ( !parseResult )
    {
        LOG_WARNING( "Could not parse ", inPath.string(), ", using default preferences" );
        parseResult.LogError();
        return;
    }
    asge::formats::toml::TOMLTableView const doc( parseResult.Value() );
    EditorPrefs const defaults;

    if ( auto const t = doc.GetTable( "Window" ) )
    {
        auto const& w = t.Value();
        ioPrefs.m_WindowWidth = std::max( 320, w.Get( "Width", ioPrefs.m_WindowWidth ) );
        ioPrefs.m_WindowHeight = std::max( 240, w.Get( "Height", ioPrefs.m_WindowHeight ) );
        ioPrefs.m_WindowX = w.Get( "X", ioPrefs.m_WindowX );
        ioPrefs.m_WindowY = w.Get( "Y", ioPrefs.m_WindowY );
        ioPrefs.m_WindowMaximized = w.Get( "Maximized", ioPrefs.m_WindowMaximized );
    }

    // Lower bounds only: BeginDocked/DrawBottomPanel clamp the upper ones against the live window size.
    if ( auto const t = doc.GetTable( "Layout" ) )
    {
        auto const& l = t.Value();
        ioPrefs.m_Bottom.m_Height = std::max( 80.0f, l.Get( "BottomHeight", ioPrefs.m_Bottom.m_Height ) );
        ioPrefs.m_Bottom.m_Minimized = l.Get( "BottomMinimized", ioPrefs.m_Bottom.m_Minimized );
        ioPrefs.m_Bottom.m_MountsWidth = std::max( 120.0f, l.Get( "MountsWidth", ioPrefs.m_Bottom.m_MountsWidth ) );
        ioPrefs.m_Bottom.m_AssetsWidth = std::max( 120.0f, l.Get( "AssetsWidth", ioPrefs.m_Bottom.m_AssetsWidth ) );
        ioPrefs.m_Dock.m_LeftWidth = std::max( 1.0f, l.Get( "LeftPanelWidth", ioPrefs.m_Dock.m_LeftWidth ) );
        ioPrefs.m_Dock.m_RightWidth = std::max( 1.0f, l.Get( "RightPanelWidth", ioPrefs.m_Dock.m_RightWidth ) );
    }

    if ( auto const t = doc.GetTable( "Preferences" ) )
    {
        auto const& p = t.Value();
        ioPrefs.m_UiScale = std::clamp( p.Get( "UiScale", ioPrefs.m_UiScale ), 0.5f, 3.0f );
        ioPrefs.m_AutosaveSeconds = std::max( 5, p.Get( "AutosaveSeconds", ioPrefs.m_AutosaveSeconds ) );
        ioPrefs.m_Toolchain = p.Get<std::string>( "Toolchain", ioPrefs.m_Toolchain );
        auto const theme = p.Get<std::string>( "Theme", kThemeNames[static_cast<int>( ioPrefs.m_Theme )] );
        ioPrefs.m_Theme = defaults.m_Theme;
        for ( int i = 0; i < 3; ++i )
        {
            if ( theme == kThemeNames[i] ) ioPrefs.m_Theme = static_cast<EditorTheme>( i );
        }
    }

    if ( auto const t = doc.GetTable( "Keybindings" ) )
    {
        for ( std::size_t i = 0; i < kEditorActionCount; ++i )
        {
            char const* name = EditorActionName( static_cast<EditorAction>( i ) );
            auto const text = t.Value().Get<std::string>( name, FormatKeyBinding( ioPrefs.m_Keys[i] ) );
            if ( !ParseKeyBinding( text, ioPrefs.m_Keys[i] ) )
            {
                LOG_WARNING( "Unknown key binding \"", text, "\" for ", name, " in ", inPath.string(), ", keeping ",
                             FormatKeyBinding( ioPrefs.m_Keys[i] ) );
            }
        }
    }

    if ( auto const t = doc.GetTable( "Recent" ) )
    {
        ioPrefs.m_RecentProjects.clear();
        for ( auto const& path : t.Value().GetArray<std::string>( "Projects" ) )
        {
            if ( !path.empty() && ioPrefs.m_RecentProjects.size() < kMaxRecentProjects )
                ioPrefs.m_RecentProjects.emplace_back( path );
        }
    }
}

void SaveEditorPrefs( EditorPrefs const& inPrefs, std::filesystem::path const& inPath ) noexcept
{
    asge::formats::toml::TOMLBuilder builder;

    auto window = builder.Table( "Window" );
    window.Set( "Width", inPrefs.m_WindowWidth );
    window.Set( "Height", inPrefs.m_WindowHeight );
    window.Set( "X", inPrefs.m_WindowX );
    window.Set( "Y", inPrefs.m_WindowY );
    window.Set( "Maximized", inPrefs.m_WindowMaximized );

    auto layout = builder.Table( "Layout" );
    layout.Set( "BottomHeight", inPrefs.m_Bottom.m_Height );
    layout.Set( "BottomMinimized", inPrefs.m_Bottom.m_Minimized );
    layout.Set( "MountsWidth", inPrefs.m_Bottom.m_MountsWidth );
    layout.Set( "AssetsWidth", inPrefs.m_Bottom.m_AssetsWidth );
    layout.Set( "LeftPanelWidth", inPrefs.m_Dock.m_LeftWidth );
    layout.Set( "RightPanelWidth", inPrefs.m_Dock.m_RightWidth );

    auto prefs = builder.Table( "Preferences" );
    prefs.Set( "UiScale", inPrefs.m_UiScale );
    prefs.Set( "Theme", std::string( kThemeNames[static_cast<int>( inPrefs.m_Theme )] ) );
    prefs.Set( "AutosaveSeconds", inPrefs.m_AutosaveSeconds );
    prefs.Set( "Toolchain", inPrefs.m_Toolchain );

    auto keys = builder.Table( "Keybindings" );
    for ( std::size_t i = 0; i < kEditorActionCount; ++i )
    {
        keys.Set( EditorActionName( static_cast<EditorAction>( i ) ), FormatKeyBinding( inPrefs.m_Keys[i] ) );
    }

    std::vector<std::string> recent;
    for ( auto const& path : inPrefs.m_RecentProjects ) recent.push_back( path.string() );
    builder.Table( "Recent" ).SetArray( "Projects", recent );

    if ( auto const result = builder.SaveToFile( inPath ); !result ) result.LogError();
}
