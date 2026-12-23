#include "Panels/AssetInspector.hpp"
#include "Panels/Inspector.hpp"

#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>
#include <ASGE/Core/Formats/TOML/TOML_Parser.hpp>
#include <ASGE/Core/Formats/TOML/TOML_TableView.hpp>
#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Core/Media/Image.hpp>
#include <ASGE/Game/Assets/FrameTable.hpp>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <SDL3/SDL_audio.h>

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace
{
namespace fs = std::filesystem;

/** @brief The sheet-grid part of the "Create Clip" draft -- remembered per texture across reopenings. */
struct ClipGridSettings
{
    int   m_Rows{1};
    int   m_Columns{1};
    float m_MarginX{0.0f};
    float m_MarginY{0.0f};
    float m_Spacing{0.0f};
    int   m_Order{0};            // 0 = row-major, 1 = column-major (GridOrder)
    bool  m_CellSizeMode{false}; // size cells directly; rows/columns follow
    float m_CellW{32.0f};
    float m_CellH{32.0f};
    bool  m_LinkMargins{true};   // Margin X and Y edited together
};

/** @brief A clip queued in the modal, written to disk on "Apply". */
struct PendingClip
{
    std::string                m_Name;
    asge::game::asset::GridSpec m_Spec{}; // grid snapshot, so later grid edits don't move it
};

/** @brief One clip of a template: a frame range, with no sprite attached. */
struct TemplateClip
{
    std::string m_Name;
    int         m_First{0};
    int         m_Count{1};
    bool        m_Reverse{false};
};

/** @brief Grid settings plus clip ranges, reusable on any sprite with the same layout. */
struct ClipTemplate
{
    ClipGridSettings          m_Grid{};
    std::vector<TemplateClip> m_Clips{};
};

/** @brief Draft for the "Create Clip" modal -- reset whenever it's (re)opened, from whichever texture the button was clicked on. */
struct CreateClipDraft
{
    ClipGridSettings         m_Grid{};
    int                      m_First{0};   // current selection, in grid order
    int                      m_Count{1};
    int                      m_Anchor{-1}; // cell a drag/shift-click extends from
    bool                     m_Reverse{false}; // queue new clips played backwards
    std::string              m_Name{};
    std::vector<PendingClip> m_Clips{};
    float                    m_Fps{8.0f};  // preview speed
    float                    m_PreviewTime{0.0f};
    int                      m_HoveredClip{-1}; // list entry under the mouse, highlighted on the sheet
    bool                     m_FocusName{false}; // refocus the name field next frame
    fs::path                 m_TemplateDir{};    // where new templates are written
    std::vector<fs::path>    m_Templates{};      // the project's registered templates
    std::string              m_TemplateName{};   // name typed for "Save template"
    std::string              m_ActiveTemplate{}; // last template loaded or saved, shown in the combo
    std::optional<ClipTemplate> m_LoadTemplate{}; // picked template, applied next frame
    std::optional<ClipTemplate> m_Source{};       // template as saved, kept for "Adapt"
};
CreateClipDraft g_CreateClip;
std::map<std::string, ClipGridSettings> g_RememberedGrids; // by texture virtual path

/** @brief Refreshes outPaths with the project's registered templates that still exist, sorted by name. */
void ListTemplates( std::vector<fs::path>& outPaths )
{
    outPaths.clear();
    for ( auto const& p : KnownClipTemplatePaths() )
    {
        if ( fs::exists( p ) ) outPaths.push_back( p );
    }
    std::sort( outPaths.begin(), outPaths.end(), []( auto const& x, auto const& y ) { return x.stem() < y.stem(); } );
}

/** @brief Writes inTemplate to inDir/inName.toml; clips are stored as "name,first,count,reverse" strings. */
bool SaveTemplate( fs::path const& inDir, std::string const& inName, ClipTemplate const& inTemplate )
{
    std::error_code ec;
    fs::create_directories( inDir, ec );

    auto const& g = inTemplate.m_Grid;
    asge::formats::toml::TOMLBuilder builder;
    auto table = builder.Table( "ClipTemplate" );
    table.Set( "rows", g.m_Rows );
    table.Set( "columns", g.m_Columns );
    table.Set( "margin_x", g.m_MarginX );
    table.Set( "margin_y", g.m_MarginY );
    table.Set( "spacing", g.m_Spacing );
    table.Set( "order", g.m_Order );
    table.Set( "cell_size_mode", g.m_CellSizeMode );
    table.Set( "cell_w", g.m_CellW );
    table.Set( "cell_h", g.m_CellH );
    table.Set( "link_margins", g.m_LinkMargins );

    std::vector<std::string> clips;
    for ( auto const& c : inTemplate.m_Clips )
    {
        clips.push_back( c.m_Name + "," + std::to_string( c.m_First ) + "," + std::to_string( c.m_Count ) + "," + ( c.m_Reverse ? "1" : "0" ) );
    }
    table.SetArray( "clips", clips );

    auto const path = inDir / ( inName + ".toml" );
    auto const result = builder.SaveToFile( path );
    if ( !result )
    {
        result.LogError();
        return false;
    }
    RegisterClipTemplate( path );
    LOG_INFO( "Clip template \"", inName, "\" saved to ", path.string(), " (", inTemplate.m_Clips.size(), " clips)" );
    return true;
}

/** @brief Reads the template file inPath; nullopt (logged) if it is missing or unparsable. */
std::optional<ClipTemplate> LoadTemplate( fs::path const& inPath )
{
    auto parsed = asge::formats::toml::Parse( inPath );
    if ( !parsed )
    {
        parsed.LogError();
        return std::nullopt;
    }

    asge::formats::toml::TOMLTableView root( parsed.Value() );
    auto table = root.Table( "ClipTemplate" );

    ClipTemplate t;
    auto& g = t.m_Grid;
    g.m_Rows = table.Get<int>( "rows", 1 );
    g.m_Columns = table.Get<int>( "columns", 1 );
    g.m_MarginX = table.Get( "margin_x", 0.0f );
    g.m_MarginY = table.Get( "margin_y", 0.0f );
    g.m_Spacing = table.Get( "spacing", 0.0f );
    g.m_Order = table.Get<int>( "order", 0 );
    g.m_CellSizeMode = table.Get( "cell_size_mode", false );
    g.m_CellW = table.Get( "cell_w", 32.0f );
    g.m_CellH = table.Get( "cell_h", 32.0f );
    g.m_LinkMargins = table.Get( "link_margins", true );

    for ( auto const& entry : table.GetArray<std::string>( "clips" ) )
    {
        TemplateClip c;
        std::istringstream in( entry );
        std::string first, count, rev;
        if ( !std::getline( in, c.m_Name, ',' ) || !std::getline( in, first, ',' ) || !std::getline( in, count, ',' ) ) continue;
        std::getline( in, rev, ',' );
        c.m_First = std::atoi( first.c_str() );
        c.m_Count = std::atoi( count.c_str() );
        c.m_Reverse = rev == "1";
        t.m_Clips.push_back( std::move( c ) );
    }
    LOG_INFO( "Clip template \"", inPath.stem().string(), "\" loaded (", t.m_Clips.size(), " clips)" );
    return t;
}

/** @brief Where templates live: <common parent of every mount>/clip_templates, shared by all sprites; next to the texture if nothing is mounted. */
fs::path TemplateDirFor( asge::filesystem::VirtualFileSystem const& inVfs, fs::path const& inTextureReal )
{
    fs::path common;
    bool first = true;
    for ( auto const& mount : inVfs.ListMounts() )
    {
        if ( first )
        {
            common = mount.m_RealDirectory;
            first = false;
            continue;
        }
        fs::path next;
        auto a = common.begin();
        auto b = mount.m_RealDirectory.begin();
        for ( ; a != common.end() && b != mount.m_RealDirectory.end() && *a == *b; ++a, ++b ) next /= *a;
        common = next;
    }
    return ( common.empty() ? inTextureReal.parent_path() : common ) / "clip_templates";
}

/** @brief Builds a template from existing clip files: the first clip's grid, every clip's range, in frame order. */
std::optional<ClipTemplate> TemplateFromClips( asge::filesystem::VirtualFileSystem const& inVfs, std::vector<std::string> const& inClipPaths )
{
    ClipTemplate t;
    bool haveGrid = false;
    for ( auto const& clipPath : inClipPaths )
    {
        auto real = inVfs.Resolve( clipPath );
        if ( !real ) continue;
        auto parsed = asge::formats::toml::Parse( real.Value() );
        if ( !parsed ) continue;

        asge::formats::toml::TOMLTableView root( parsed.Value() );
        auto table = root.Table( "FrameTable" );
        int const count = table.Get<int>( "count", 0 );
        if ( count < 1 ) continue;

        if ( !haveGrid )
        {
            auto& g = t.m_Grid;
            g.m_Columns = std::max( 1, table.Get<int>( "columns", 1 ) );
            int rows = table.Get<int>( "rows", 0 );
            g.m_Rows = rows > 0 ? rows : std::max( 1, ( count + g.m_Columns - 1 ) / g.m_Columns ); // older clips don't store rows
            g.m_MarginX = table.Get( "x", 0.0f );
            g.m_MarginY = table.Get( "y", 0.0f );
            g.m_Spacing = table.Get( "spacing", 0.0f );
            g.m_Order = table.Get( "order", std::string( "row" ) ) == "row" ? 0 : 1;
            haveGrid = true;
        }
        t.m_Clips.push_back( TemplateClip{ ClipNameFromPath( clipPath ), table.Get<int>( "first", 0 ), count, table.Get( "reverse", false ) } );
    }
    if ( !haveGrid ) return std::nullopt;
    std::stable_sort( t.m_Clips.begin(), t.m_Clips.end(), []( auto const& a, auto const& b ) { return a.m_First < b.m_First; } );
    return t;
}

/** @brief Counts the runs of non-empty entries in inOccupied. */
int CountBands( std::vector<char> const& inOccupied ) noexcept
{
    int bands = 0;
    bool inBand = false;
    for ( char c : inOccupied )
    {
        if ( c && !inBand ) ++bands;
        inBand = c != 0;
    }
    return bands;
}

/** @brief Guesses {rows, columns} of a sheet from its alpha channel: one per run of non-transparent pixel rows/columns. */
std::optional<std::pair<int, int>> DetectGrid( fs::path const& inPath ) noexcept
{
    auto image = asge::media::Image::Load( inPath );
    if ( !image ) return std::nullopt;

    auto const dims = image.Value().Dimensions();
    auto const w = static_cast<std::size_t>( dims.x() );
    auto const h = static_cast<std::size_t>( dims.y() );
    auto const* data = image.Value().Data();
    auto const stride = image.Value().Stride();

    std::vector<char> rowUsed( h, 0 );
    std::vector<char> colUsed( w, 0 );
    for ( std::size_t y = 0; y < h; ++y )
    {
        for ( std::size_t x = 0; x < w; ++x )
        {
            if ( data[y * stride + x * 4 + 3] == 0 ) continue;
            rowUsed[y] = 1;
            colUsed[x] = 1;
        }
    }

    int const rows = CountBands( rowUsed );
    int const cols = CountBands( colUsed );
    if ( rows < 1 || cols < 1 ) return std::nullopt;
    return std::pair( rows, cols );
}

/** @brief Grid cell (row, column) of frame index inIndex in inOrder (0 = row-major). */
std::pair<int, int> CellOfIndex( int inIndex, int inRows, int inColumns, int inOrder ) noexcept
{
    int const wrap = inOrder == 0 ? inColumns : inRows;
    int const major = inIndex / wrap;
    int const minor = inIndex % wrap;
    return inOrder == 0 ? std::pair( major, minor ) : std::pair( minor, major );
}

/** @brief Whether inName is a safe, non-empty clip name (it ends up in a file name). */
bool IsValidClipName( std::string const& inName ) noexcept
{
    return !inName.empty() && std::all_of( inName.begin(), inName.end(), []( unsigned char c ) {
        return std::isalnum( c ) || c == '_' || c == '-';
    } );
}

/** @brief The audio preview's own playback state -- which clip's loaded and its stream, independent of any entity's AudioSource. */
struct AudioPreviewState
{
    std::string m_Path;
    std::shared_ptr<asge::audio::AudioStream> m_Stream;
};

/** @brief The animation clip preview's own cycling state -- which clip's showing and where in its frame loop, independent of any entity's Animation. */
struct AnimationPreviewState
{
    std::string m_Path;
    std::size_t m_CurrentFrame = 0;
    float       m_ElapsedTime = 0.0f;
};

// Fixed cadence for the clip preview, independent of any entity's own
// Animation::m_FrameDuration -- this is previewing what frames the clip
// has, not any particular entity's playback speed. Used for any frame the
// clip gives no duration of its own.
constexpr float kAnimationPreviewFrameDuration = 0.15f;

/**
 * @brief Scale that fits an inW x inH preview in the window's free space, keeping the aspect ratio.
 *
 * Scales up too when inUpscale is set. inReserveY keeps that much height free for the controls drawn below the image;
 * the fit height never goes under 128 px, so a short window scrolls instead of shrinking it to nothing.
 */
float PreviewScale( float inW, float inH, float inReserveY, bool inUpscale ) noexcept
{
    ImVec2 const avail = ImGui::GetContentRegionAvail();
    return std::min( { inUpscale ? FLT_MAX : 1.0f, avail.x / std::max( inW, 1.0f ), std::max( avail.y - inReserveY, 128.0f ) / std::max( inH, 1.0f ) } );
}

/** @brief A small transport-control button drawn as a play triangle or pause bars (no icon font in this project) -- returns true the frame it's clicked. */
bool PlayPauseIconButton( char const* inId, bool inPlaying ) noexcept
{
    ImVec2 const size( 20.0f, 20.0f );
    ImGui::InvisibleButton( inId, size );
    bool const clicked = ImGui::IsItemClicked();
    ImU32 const color = ImGui::GetColorU32(
        ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_Text );

    auto* drawList = ImGui::GetWindowDrawList();
    ImVec2 const p0 = ImGui::GetItemRectMin();
    ImVec2 const p1 = ImGui::GetItemRectMax();
    ImVec2 const center( ( p0.x + p1.x ) * 0.5f, ( p0.y + p1.y ) * 0.5f );
    float const r = 6.0f;

    if ( inPlaying )
    {
        float const barW = 4.0f;
        float const gap = 3.0f;
        drawList->AddRectFilled(
            ImVec2( center.x - gap - barW, center.y - r ), ImVec2( center.x - gap, center.y + r ), color );
        drawList->AddRectFilled(
            ImVec2( center.x + gap, center.y - r ), ImVec2( center.x + gap + barW, center.y + r ), color );
    }
    else
    {
        drawList->AddTriangleFilled(
            ImVec2( center.x - r * 0.6f, center.y - r ),
            ImVec2( center.x - r * 0.6f, center.y + r ),
            ImVec2( center.x + r * 0.8f, center.y ),
            color );
    }

    return clicked;
}

/** @brief A rewind-to-start transport-control button (bar + left-pointing triangle) -- returns true the frame it's clicked. */
bool RewindIconButton( char const* inId ) noexcept
{
    ImVec2 const size( 20.0f, 20.0f );
    ImGui::InvisibleButton( inId, size );
    bool const clicked = ImGui::IsItemClicked();
    ImU32 const color = ImGui::GetColorU32(
        ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_Text );

    auto* drawList = ImGui::GetWindowDrawList();
    ImVec2 const p0 = ImGui::GetItemRectMin();
    ImVec2 const p1 = ImGui::GetItemRectMax();
    ImVec2 const center( ( p0.x + p1.x ) * 0.5f, ( p0.y + p1.y ) * 0.5f );
    float const r = 6.0f;

    drawList->AddRectFilled(
        ImVec2( center.x - r * 1.1f, center.y - r ), ImVec2( center.x - r * 0.6f, center.y + r ), color );
    drawList->AddTriangleFilled(
        ImVec2( center.x + r * 0.8f, center.y - r ),
        ImVec2( center.x + r * 0.8f, center.y + r ),
        ImVec2( center.x - r * 0.4f, center.y ),
        color );

    return clicked;
}

std::string FormatSize( std::uintmax_t inBytes ) noexcept
{
    constexpr double kKB = 1024.0;
    constexpr double kMB = kKB * 1024.0;

    std::ostringstream oss;
    if ( inBytes >= static_cast<std::uintmax_t>( kMB ) )
    {
        oss << std::fixed << std::setprecision( 2 ) << ( static_cast<double>( inBytes ) / kMB ) << " MB";
    }
    else if ( inBytes >= static_cast<std::uintmax_t>( kKB ) )
    {
        oss << std::fixed << std::setprecision( 1 ) << ( static_cast<double>( inBytes ) / kKB ) << " KB";
    }
    else
    {
        oss << inBytes << " B";
    }
    return oss.str();
}
}

void DrawAssetInspectorPanel(
    AssetPick& ioSelectedAsset, asge::filesystem::VirtualFileSystem const& inVfs,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer,
    asge::audio::AudioDevice& inAudioDevice, asge::ecs::Registry& inRegistry,
    bool inOpenCreateClip ) noexcept
{
    if ( ioSelectedAsset.m_Kind == AssetPickKind::None ) return;
    AssetPick const& inSelectedAsset = ioSelectedAsset; // read-only from here down

    bool open = true;
    ImGui::SetNextWindowPos( ImVec2( 300.0f, 30.0f ), ImGuiCond_FirstUseEver );
    ImGui::SetNextWindowSize( ImVec2( 420.0f, 520.0f ), ImGuiCond_FirstUseEver );
    ImGui::Begin( "Asset Inspector", &open );

    auto const resolved = inVfs.Resolve( inSelectedAsset.m_VirtualPath );
    if ( !resolved )
    {
        ImGui::TextColored(
            ImVec4( 1.0f, 0.4f, 0.4f, 1.0f ), "Could not resolve \"%s\"", inSelectedAsset.m_VirtualPath.c_str() );
        ImGui::End();
        if ( !open ) ioSelectedAsset = AssetPick{};
        return;
    }

    std::string const absPath = resolved.Value().string();
    ImGui::TextWrapped( "Absolute Path: %s", absPath.c_str() );
    ImGui::Text( "Mountpoint: %s",
        asge::filesystem::VirtualFileSystem::SplitRoot( inSelectedAsset.m_VirtualPath ).m_Root.c_str() );

    std::error_code ec;
    auto const bytes = fs::file_size( resolved.Value(), ec );
    ImGui::Text( "File Size: %s", ec ? "unknown" : FormatSize( bytes ).c_str() );

    // GetTexture is path-cached by AssetManager itself, so calling it every
    // frame just returns the same ITexture* rather than reloading anything.
    asge::video::ITexture* texture = nullptr;
    if ( inSelectedAsset.m_Kind == AssetPickKind::Texture )
    {
        if ( auto r = inAssets.GetTexture( inSelectedAsset.m_VirtualPath, inRenderer ) ) texture = r.Value();
        else r.LogError();
    }

    // Loaded here (not just below, next to the thumbnail) so Dimensions can
    // sit with the rest of the generic info, above the separator -- pixel
    // size is a fact about the asset, not part of the visual preview itself.
    if ( inSelectedAsset.m_Kind == AssetPickKind::Texture )
    {
        if ( texture )
        {
            auto const size = texture->Size();
            ImGui::Text( "Dimensions: %d x %d px", size.x(), size.y() );
        }
        else
        {
            ImGui::Text( "Dimensions: unknown" );
        }
    }
    else if ( inSelectedAsset.m_Kind == AssetPickKind::Font )
    {
        // FindMaxPixelHeight does several bake attempts (binary search) --
        // cached by path, not recomputed every single frame this panel
        // happens to be open.
        static std::string s_CachedPath;
        static std::optional<int> s_CachedMax;
        if ( s_CachedPath != inSelectedAsset.m_VirtualPath )
        {
            s_CachedPath = inSelectedAsset.m_VirtualPath;
            auto maxResult = asge::media::Font::FindMaxPixelHeight( resolved.Value() );
            s_CachedMax = maxResult ? std::optional<int>( maxResult.Value() ) : std::nullopt;
            if ( !maxResult ) maxResult.LogError();
        }
        if ( s_CachedMax ) ImGui::Text( "Max Size: %d px", *s_CachedMax );
        else ImGui::Text( "Max Size: unknown" );
    }

    ImGui::Separator();

    if ( inSelectedAsset.m_Kind == AssetPickKind::Texture )
    {
        if ( texture )
        {
            auto const size = texture->Size();
            float const scale = PreviewScale( static_cast<float>( size.x() ), static_cast<float>( size.y() ), 40.0f, true );
            ImGui::Image(
                texture->NativeHandle(),
                ImVec2( static_cast<float>( size.x() ) * scale, static_cast<float>( size.y() ) * scale ) );

            // Recomputed fresh every frame -- see the header doc comment
            // for why this alone also handles reverting to "Create Clip"
            // once an associated clip is unloaded from the Assets panel.
            std::vector<std::string> associatedClips;
            for ( auto const& animPath : KnownAnimationPaths( inRegistry ) )
            {
                auto ft = inAssets.GetFrameTable( animPath );
                if ( ft && std::string( ft.Value()->Get().m_OriginAsset ) == inSelectedAsset.m_VirtualPath )
                {
                    associatedClips.push_back( animPath );
                }
            }

            // Turn this texture's existing clips into a reusable template.
            if ( !associatedClips.empty() )
            {
                static std::string templateName;
                ImGui::SetNextItemWidth( 150.0f );
                ImGui::InputTextWithHint( "##ClipsTemplateName", "template name", &templateName );
                ImGui::SameLine();
                bool const canSave = IsValidClipName( templateName );
                if ( !canSave ) ImGui::BeginDisabled();
                if ( ImGui::Button( "Save clips as template" ) )
                {
                    if ( auto t = TemplateFromClips( inVfs, associatedClips ) )
                    {
                        SaveTemplate( TemplateDirFor( inVfs, resolved.Value() ), templateName, *t );
                    }
                }
                if ( !canSave ) ImGui::EndDisabled();
                ImGui::Separator();
            }

            // A texture can carry any number of named clips, so one button each.
            for ( auto const& clip : associatedClips )
            {
                ImGui::PushID( clip.c_str() );
                if ( ImGui::Button( ( "Open Clip: " + ClipNameFromPath( clip ) ).c_str() ) )
                {
                    ioSelectedAsset = AssetPick{ AssetPickKind::Animation, clip };
                }
                ImGui::PopID();
            }

            // Phase 14: "Create Clip" itself moved out to the Assets panel's
            // row context menu -- this just reacts to that request, one
            // frame after it's set (ioSelectedAsset already names this
            // texture by the time EditorPanels.cpp gets here, same frame as the
            // click). A texture can have any number of clips, so this always
            // opens the modal.
            if ( inOpenCreateClip )
            {
                g_CreateClip = CreateClipDraft{};
                if ( auto it = g_RememberedGrids.find( inSelectedAsset.m_VirtualPath ); it != g_RememberedGrids.end() )
                {
                    g_CreateClip.m_Grid = it->second;
                }
                else if ( auto detected = DetectGrid( resolved.Value() ) )
                {
                    g_CreateClip.m_Grid.m_Rows = detected->first;
                    g_CreateClip.m_Grid.m_Columns = detected->second;
                }
                g_CreateClip.m_TemplateDir = TemplateDirFor( inVfs, resolved.Value() );
                ListTemplates( g_CreateClip.m_Templates );
                ImGui::OpenPopup( "Create Clip" );
            }
        }
        else
        {
            ImGui::TextDisabled( "(preview unavailable)" );
        }
    }
    else if ( inSelectedAsset.m_Kind == AssetPickKind::Animation )
    {
        // Read straight from the file rather than through
        // AssetManager::GetFrameTable -- that returns the already-expanded
        // per-frame rect list, not the raw x/y/w/h/columns/count fields the
        // requirement (and the "Create Clip" modal below) actually author.
        auto parsedClip = asge::formats::toml::Parse( resolved.Value() );
        if ( !parsedClip )
        {
            ImGui::TextDisabled( "(preview unavailable)" );
        }
        else
        {
            asge::formats::toml::TOMLTableView root( parsedClip.Value() );
            auto table = root.Table( "FrameTable" );
            std::string const origin = table.Get( "m_OriginAsset", std::string{} );
            ImGui::Text( "Origin Asset: %s", origin.empty() ? "(none)" : origin.c_str() );
            ImGui::Text( "x: %.1f", table.Get( "x", 0.0f ) );
            ImGui::Text( "y: %.1f", table.Get( "y", 0.0f ) );
            ImGui::Text( "w: %.1f", table.Get( "w", 0.0f ) );
            ImGui::Text( "h: %.1f", table.Get( "h", 0.0f ) );
            int const columns = table.Get<int>( "columns", 0 );
            int const count = table.Get<int>( "count", 0 );
            int rows = table.Get<int>( "rows", 0 );
            if ( rows == 0 && columns > 0 ) rows = ( count + columns - 1 ) / columns; // older clips don't store rows -- fall back to ceil(count / columns)
            ImGui::Text( "columns: %d", columns );
            ImGui::Text( "rows: %d", rows );
            ImGui::Text( "first: %d", table.Get<int>( "first", 0 ) );
            ImGui::Text( "count: %d", count );
            ImGui::Text( "spacing: %.1f", table.Get( "spacing", 0.0f ) );
            ImGui::Text( "order: %s", table.Get( "order", std::string( "row" ) ).c_str() );
            ImGui::Text( "reverse: %s", table.Get( "reverse", false ) ? "yes" : "no" );

            ImGui::Separator();

            static AnimationPreviewState preview;
            if ( preview.m_Path != inSelectedAsset.m_VirtualPath )
            {
                preview = AnimationPreviewState{};
                preview.m_Path = inSelectedAsset.m_VirtualPath;
            }

            // GetFrameTable (not the raw parse above) for the actual
            // per-frame rects to crop -- cached by AssetManager same as
            // GetTexture/GetAudio, so this is cheap after the first call.
            auto frameTableResult = inAssets.GetFrameTable( inSelectedAsset.m_VirtualPath );
            if ( !frameTableResult || frameTableResult.Value()->Get().m_Frames.empty() )
            {
                ImGui::TextDisabled( "(no frames to preview)" );
            }
            else if ( origin.empty() )
            {
                ImGui::TextDisabled( "(no Origin Asset set -- cannot preview)" );
            }
            else
            {
                auto texResult = inAssets.GetTexture( origin, inRenderer );
                if ( !texResult )
                {
                    ImGui::TextDisabled( "(origin texture unavailable)" );
                }
                else
                {
                    auto* originTexture = texResult.Value();
                    auto const& frames = frameTableResult.Value()->Get().m_Frames;

                    preview.m_ElapsedTime += ImGui::GetIO().DeltaTime;
                    if ( preview.m_CurrentFrame >= frames.size() ) preview.m_CurrentFrame = 0;
                    auto const& previewTable = frameTableResult.Value()->Get();
                    while ( preview.m_ElapsedTime >= previewTable.FrameDuration( preview.m_CurrentFrame, kAnimationPreviewFrameDuration ) )
                    {
                        preview.m_ElapsedTime -= previewTable.FrameDuration( preview.m_CurrentFrame, kAnimationPreviewFrameDuration );
                        preview.m_CurrentFrame = ( preview.m_CurrentFrame + 1 ) % frames.size();
                    }

                    auto const& frame = frames[preview.m_CurrentFrame];
                    auto const texSize = originTexture->Size();
                    ImVec2 const uv0( frame.m_X / static_cast<float>( texSize.x() ), frame.m_Y / static_cast<float>( texSize.y() ) );
                    ImVec2 const uv1(
                        ( frame.m_X + frame.m_Width ) / static_cast<float>( texSize.x() ),
                        ( frame.m_Y + frame.m_Height ) / static_cast<float>( texSize.y() ) );

                    float const scale = PreviewScale( frame.m_Width, frame.m_Height, 0.0f, false );
                    ImGui::Image(
                        originTexture->NativeHandle(),
                        ImVec2( frame.m_Width * scale, frame.m_Height * scale ), uv0, uv1 );
                }
            }
        }
    }
    else if ( inSelectedAsset.m_Kind == AssetPickKind::Audio )
    {
        static AudioPreviewState preview;

        auto clipResult = inAssets.GetAudio( inSelectedAsset.m_VirtualPath );
        if ( !clipResult )
        {
            clipResult.LogError();
            ImGui::TextDisabled( "(preview unavailable)" );
        }
        else
        {
            auto& clip = clipResult.Value()->Get();

            // A different clip than last frame -- drop the old preview
            // stream so switching selections doesn't keep the previous one
            // queued/playing underneath the newly-shown one.
            if ( preview.m_Path != inSelectedAsset.m_VirtualPath )
            {
                if ( preview.m_Stream )
                {
                    if ( auto r = inAudioDevice.DetachStream( *preview.m_Stream ); !r ) r.LogError();
                }
                preview.m_Stream.reset();
                preview.m_Path = inSelectedAsset.m_VirtualPath;
            }

            auto const frameSize = SDL_AUDIO_FRAMESIZE( clip.Spec() );
            double const seconds = ( frameSize > 0 && clip.Spec().freq > 0 )
                ? static_cast<double>( clip.Size() ) / static_cast<double>( frameSize ) / clip.Spec().freq
                : 0.0;
            ImGui::Text( "Duration: %d:%02d", static_cast<int>( seconds ) / 60, static_cast<int>( seconds ) % 60 );
            ImGui::Text( "Size: %.1f KB", static_cast<double>( clip.Size() ) / 1024.0 );

            bool const hasLiveStream = preview.m_Stream && preview.m_Stream->IsValid();
            bool const playing = hasLiveStream && preview.m_Stream->IsDataAvailable()
                && !SDL_AudioStreamDevicePaused( preview.m_Stream->Get() );

            if ( PlayPauseIconButton( "##AudioPreviewPlayPause", playing ) )
            {
                if ( !hasLiveStream )
                {
                    auto streamResult = inAudioDevice.CreateStream( clip );
                    if ( !streamResult ) streamResult.LogError();
                    else
                    {
                        preview.m_Stream = streamResult.Value();
                        preview.m_Stream->PutData( clip );
                    }
                }
                else if ( !preview.m_Stream->IsDataAvailable() )
                {
                    // Ran out on its own -- Play means "again", same as Rewind.
                    preview.m_Stream->ClearData();
                    preview.m_Stream->PutData( clip );
                    SDL_ResumeAudioStreamDevice( preview.m_Stream->Get() );
                }
                else if ( playing )
                {
                    SDL_PauseAudioStreamDevice( preview.m_Stream->Get() );
                }
                else
                {
                    SDL_ResumeAudioStreamDevice( preview.m_Stream->Get() );
                }
            }

            ImGui::SameLine();
            if ( RewindIconButton( "##AudioPreviewRewind" ) && hasLiveStream )
            {
                preview.m_Stream->ClearData();
                preview.m_Stream->PutData( clip );
            }
        }
    }
    else if ( inSelectedAsset.m_Kind == AssetPickKind::Font )
    {
        // A fixed preview size, independent of whatever pixel height any
        // UILabel using this font happens to be resolved at -- this is
        // previewing the font file itself, not any particular entity's own
        // setting (same reasoning as the animation clip preview's own fixed
        // frame duration).
        constexpr int kPreviewPixelHeight = 28;
        auto fontResult = inAssets.GetFont( inSelectedAsset.m_VirtualPath, kPreviewPixelHeight );
        if ( !fontResult )
        {
            fontResult.LogError();
            ImGui::TextDisabled( "(preview unavailable)" );
        }
        else
        {
            auto& font = fontResult.Value()->Get();
            auto texResult = inAssets.GetFontAtlasTexture( font, inRenderer );
            if ( !texResult )
            {
                ImGui::TextDisabled( "(preview unavailable)" );
            }
            else
            {
                auto* atlasTexture = texResult.Value();
                auto const atlasSize = atlasTexture->Size();
                constexpr std::string_view kSampleText = "AaBbCc 0123";

                // Same per-glyph layout SDLRenderer::DrawString uses (pen
                // advances by each glyph's own advance, positioned by its
                // bearing) -- drawn via ImGui::Image-style UVs instead of an
                // IRenderer::DrawXxx call, since this panel has no scene
                // camera/viewport of its own to draw into (same reason the
                // texture/animation previews above use ImGui::Image rather
                // than IRenderer::DrawTexture).
                ImVec2 const origin = ImGui::GetCursorScreenPos();
                auto* drawList = ImGui::GetWindowDrawList();
                float penX = origin.x;
                float const penY = origin.y + static_cast<float>( font.GetAscent() );

                for ( char c : kSampleText )
                {
                    auto glyphResult = font.GetGlyph( static_cast<char32_t>( c ) );
                    if ( !glyphResult ) continue;

                    auto const& glyph = glyphResult.Value();
                    ImVec2 const p0{
                        penX + static_cast<float>( glyph.bearing.x() ), penY + static_cast<float>( glyph.bearing.y() ) };
                    ImVec2 const p1{ p0.x + static_cast<float>( glyph.size.x() ), p0.y + static_cast<float>( glyph.size.y() ) };
                    ImVec2 const uv0{
                        glyph.uv_rect.m_X / static_cast<float>( atlasSize.x() ),
                        glyph.uv_rect.m_Y / static_cast<float>( atlasSize.y() ) };
                    ImVec2 const uv1{
                        ( glyph.uv_rect.m_X + glyph.uv_rect.m_Width ) / static_cast<float>( atlasSize.x() ),
                        ( glyph.uv_rect.m_Y + glyph.uv_rect.m_Height ) / static_cast<float>( atlasSize.y() ) };

                    drawList->AddImage( atlasTexture->NativeHandle(), p0, p1, uv0, uv1 );
                    penX += static_cast<float>( glyph.advance );
                }

                // Reserves the actual layout space the drawn text occupies,
                // so the panel's own scrolling/sizing accounts for it --
                // AddImage above draws straight to the window's draw list,
                // which doesn't advance ImGui's own cursor on its own.
                ImGui::Dummy( ImVec2( penX - origin.x, static_cast<float>( font.GetLineHeight() ) ) );
            }
        }
    }

    {
        auto const vp = ImGui::GetMainViewport()->Size;
        ImGui::SetNextWindowSize( ImVec2( std::min( 0.8f * vp.x, 1100.0f ), std::min( 0.8f * vp.y, 860.0f ) ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSizeConstraints( ImVec2( 640.0f, 420.0f ), ImVec2( FLT_MAX, FLT_MAX ) );
    }
    if ( ImGui::BeginPopupModal( "Create Clip", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        if ( texture )
        {
            using asge::game::asset::GridOrder;
            using asge::game::asset::GridSpec;

            auto& d = g_CreateClip;
            auto& g = d.m_Grid;
            auto const& io = ImGui::GetIO();
            auto const size = texture->Size();
            auto const texW = static_cast<float>( size.x() );
            auto const texH = static_cast<float>( size.y() );

            // Ctrl+Z drops the most recently queued clip (not while typing -- that undoes text).
            if ( ImGui::IsWindowFocused( ImGuiFocusedFlags_RootAndChildWindows ) && !io.WantTextInput && io.KeyCtrl
                 && ImGui::IsKeyPressed( ImGuiKey_Z, false ) && !d.m_Clips.empty() )
            {
                d.m_Clips.pop_back();
            }

            if ( d.m_LoadTemplate )
            {
                g = d.m_LoadTemplate->m_Grid;
                d.m_First = 0;
                d.m_Count = 1;
                d.m_Anchor = -1;
                d.m_Clips.clear();
            }

            // Derived grid values -- recomputed every frame from the settings.
            g.m_MarginX = std::max( 0.0f, g.m_MarginX );
            g.m_MarginY = std::max( 0.0f, g.m_MarginY );
            g.m_Spacing = std::max( 0.0f, g.m_Spacing );
            if ( g.m_CellSizeMode )
            {
                g.m_CellW = std::max( 1.0f, g.m_CellW );
                g.m_CellH = std::max( 1.0f, g.m_CellH );
                g.m_Columns = std::max( 1, static_cast<int>( ( texW - 2.0f * g.m_MarginX + g.m_Spacing ) / ( g.m_CellW + g.m_Spacing ) ) );
                g.m_Rows = std::max( 1, static_cast<int>( ( texH - 2.0f * g.m_MarginY + g.m_Spacing ) / ( g.m_CellH + g.m_Spacing ) ) );
            }
            g.m_Rows = std::max( 1, g.m_Rows );
            g.m_Columns = std::max( 1, g.m_Columns );

            // Margin is applied on every side of the sheet, so in grid mode the
            // cell size is whatever is left once margins and gaps are taken out.
            float const cellW = g.m_CellSizeMode ? g.m_CellW
                : ( texW - 2.0f * g.m_MarginX - g.m_Spacing * static_cast<float>( g.m_Columns - 1 ) ) / static_cast<float>( g.m_Columns );
            float const cellH = g.m_CellSizeMode ? g.m_CellH
                : ( texH - 2.0f * g.m_MarginY - g.m_Spacing * static_cast<float>( g.m_Rows - 1 ) ) / static_cast<float>( g.m_Rows );
            bool const valid = cellW > 0.0f && cellH > 0.0f;

            int const gridCells = g.m_Rows * g.m_Columns;
            bool const rowMajor = g.m_Order == 0;
            int const wrap = rowMajor ? g.m_Columns : g.m_Rows;     // frames per row/column line
            int const lineCount = rowMajor ? g.m_Rows : g.m_Columns;
            d.m_First = std::clamp( d.m_First, 0, gridCells - 1 );
            d.m_Count = std::clamp( d.m_Count, 1, gridCells - d.m_First );

            auto const makeSpec = [&]( int inFirst, int inCount, bool inReverse = false ) {
                return GridSpec{
                    .m_Cell    = { g.m_MarginX, g.m_MarginY, cellW, cellH },
                    .m_Columns = static_cast<std::size_t>( g.m_Columns ),
                    .m_Rows    = static_cast<std::size_t>( g.m_Rows ),
                    .m_First   = static_cast<std::size_t>( inFirst ),
                    .m_Count   = static_cast<std::size_t>( inCount ),
                    .m_Spacing = g.m_Spacing,
                    .m_Order   = rowMajor ? GridOrder::RowMajor : GridOrder::ColumnMajor,
                    .m_Reverse = inReverse,
                };
            };
            if ( d.m_LoadTemplate )
            {
                for ( auto const& c : d.m_LoadTemplate->m_Clips )
                {
                    int const first = std::clamp( c.m_First, 0, gridCells - 1 );
                    d.m_Clips.push_back( PendingClip{ c.m_Name, makeSpec( first, std::clamp( c.m_Count, 1, gridCells - first ), c.m_Reverse ) } );
                }
                d.m_Source = std::move( d.m_LoadTemplate );
                d.m_LoadTemplate.reset();
            }
            GridSpec const spec = makeSpec( d.m_First, d.m_Count, d.m_Reverse );

            std::vector<asge::math::Rect> cells; // every cell, in frame-index order
            if ( valid ) cells = asge::game::asset::MakeGridFrames( makeSpec( 0, gridCells ) );

            // The name ends up in a file name, so keep it to a safe charset.
            std::string const clipSuffixBase = "_clip_";
            auto const clipFileName = [&]( std::string const& inName ) {
                return resolved.Value().stem().string() + clipSuffixBase + inName + ".toml";
            };
            auto const nameOnDisk = [&]( std::string const& inName ) {
                return fs::exists( resolved.Value().parent_path() / clipFileName( inName ) );
            };
            auto const nameInList = [&]( std::string const& inName, int inSkip ) {
                for ( int i = 0; i < static_cast<int>( d.m_Clips.size() ); ++i )
                {
                    if ( i != inSkip && d.m_Clips[static_cast<std::size_t>( i )].m_Name == inName ) return true;
                }
                return false;
            };
            // "" = fine, otherwise what's wrong with inName.
            auto const nameProblem = [&]( std::string const& inName, int inSkip ) -> char const* {
                if ( !IsValidClipName( inName ) ) return "letters, digits, '_' and '-' only";
                if ( nameInList( inName, inSkip ) ) return "already queued";
                if ( nameOnDisk( inName ) ) return "a clip with this name already exists";
                return "";
            };

            auto const setRange = [&]( int inA, int inB ) {
                d.m_First = std::min( inA, inB );
                d.m_Count = std::abs( inA - inB ) + 1;
            };

            // ---- Sheet preview (left) ---------------------------------------
            constexpr float kHeaderW = 26.0f;
            constexpr float kHeaderH = 18.0f;
            float const kControlsW = std::max( 400.0f, 0.3f * ImGui::GetContentRegionAvail().x ); // controls column width
            // The sheet fills whatever the (resizable) window leaves beside the controls and above the footer.
            auto const avail = ImGui::GetContentRegionAvail();
            float const sheetW = avail.x - kControlsW - ImGui::GetStyle().ItemSpacing.x;
            float const panelH = avail.y - ImGui::GetFrameHeightWithSpacing() - 2.0f;
            // Fit the width and scroll vertically, so tall sheets keep large cells.
            float const availW = sheetW - kHeaderW - ImGui::GetStyle().ScrollbarSize;
            float const scale = std::max( 0.05f, availW / texW );
            ImVec2 const imageSize( texW * scale, texH * scale );
            float const sx = imageSize.x / texW;
            float const sy = imageSize.y / texH;

            ImGui::BeginChild( "##ClipSheet", ImVec2( sheetW, panelH ), ImGuiChildFlags_None );
            ImVec2 const origin = ImGui::GetCursorScreenPos();
            ImVec2 const imagePos( origin.x + ( rowMajor ? kHeaderW : 0.0f ), origin.y + ( rowMajor ? 0.0f : kHeaderH ) );
            ImGui::SetCursorScreenPos( imagePos );
            ImGui::Image( texture->NativeHandle(), imageSize );
            ImGui::SetCursorScreenPos( imagePos );
            ImGui::InvisibleButton( "##ClipGrid", imageSize );

            auto const cellAtMouse = [&]() -> int {
                float const px = ( io.MousePos.x - imagePos.x ) / sx;
                float const py = ( io.MousePos.y - imagePos.y ) / sy;
                for ( std::size_t i = 0; i < cells.size(); ++i )
                {
                    auto const& c = cells[i];
                    if ( px >= c.m_X && px < c.m_X + c.m_Width && py >= c.m_Y && py < c.m_Y + c.m_Height )
                    {
                        return static_cast<int>( i );
                    }
                }
                return -1;
            };

            // Click selects a cell, drag extends a range, shift-click extends from the last anchor.
            if ( valid && ImGui::IsItemActivated() )
            {
                if ( int const c = cellAtMouse(); c >= 0 )
                {
                    if ( !( io.KeyShift && d.m_Anchor >= 0 ) ) d.m_Anchor = c;
                    setRange( d.m_Anchor, c );
                }
            }
            else if ( valid && ImGui::IsItemActive() && d.m_Anchor >= 0 )
            {
                if ( int const c = cellAtMouse(); c >= 0 ) setRange( d.m_Anchor, c );
            }

            auto* drawList = ImGui::GetWindowDrawList();
            auto const toScreen = [&]( asge::math::Rect const& f ) {
                ImVec2 const p0( imagePos.x + f.m_X * sx, imagePos.y + f.m_Y * sy );
                return std::pair( p0, ImVec2( p0.x + f.m_Width * sx, p0.y + f.m_Height * sy ) );
            };

            if ( valid )
            {
                constexpr ImU32 kGridColor = IM_COL32( 255, 255, 255, 70 );
                constexpr ImU32 kClipColor = IM_COL32( 255, 220, 0, 255 );

                for ( auto const& f : cells )
                {
                    auto const [p0, p1] = toScreen( f );
                    drawList->AddRect( p0, p1, kGridColor );
                }

                // Already-queued clips: tinted, labelled with their name.
                for ( std::size_t ci = 0; ci < d.m_Clips.size(); ++ci )
                {
                    auto const& clip = d.m_Clips[ci];
                    ImU32 const tint = ImColor::HSV( std::fmod( static_cast<float>( ci ) * 0.17f, 1.0f ), 0.6f, 0.9f, 0.28f );
                    bool const hot = static_cast<int>( ci ) == d.m_HoveredClip;
                    bool first = true;
                    for ( auto const& f : asge::game::asset::MakeGridFrames( clip.m_Spec ) )
                    {
                        auto const [p0, p1] = toScreen( f );
                        drawList->AddRectFilled( p0, p1, tint );
                        if ( hot ) drawList->AddRect( p0, p1, IM_COL32( 255, 255, 255, 255 ), 0.0f, 0, 2.0f );
                        if ( first ) drawList->AddText( ImVec2( p0.x + 2.0f, p0.y + 1.0f ), IM_COL32( 255, 255, 255, 230 ), clip.m_Name.c_str() );
                        first = false;
                    }
                }

                // The exact rects the next clip will contain -- same MakeGridFrames
                // the saved file is loaded through -- numbered in playback order.
                int idx = 0;
                for ( auto const& f : asge::game::asset::MakeGridFrames( spec ) )
                {
                    auto const [p0, p1] = toScreen( f );
                    drawList->AddRect( p0, p1, kClipColor, 0.0f, 0, 2.0f );
                    char label[16];
                    std::snprintf( label, sizeof label, "%d", idx++ );
                    drawList->AddText( ImVec2( p0.x + 2.0f, p0.y + 1.0f ), kClipColor, label );
                }

                // Line headers: click one to select its whole row (or column, in column-major order).
                for ( int line = 0; line < lineCount; ++line )
                {
                    auto const& f = cells[static_cast<std::size_t>( line * wrap )];
                    ImVec2 const p( rowMajor ? origin.x : imagePos.x + f.m_X * sx, rowMajor ? imagePos.y + f.m_Y * sy : origin.y );
                    ImVec2 const sz( rowMajor ? kHeaderW - 2.0f : f.m_Width * sx, rowMajor ? f.m_Height * sy : kHeaderH - 2.0f );
                    ImGui::SetCursorScreenPos( p );
                    ImGui::PushID( line );
                    if ( ImGui::InvisibleButton( "##Line", sz ) )
                    {
                        d.m_First = line * wrap;
                        d.m_Count = wrap;
                        d.m_Anchor = d.m_First;
                    }
                    ImGui::PopID();
                    ImU32 const bg = ImGui::IsItemHovered() ? IM_COL32( 90, 130, 200, 200 ) : IM_COL32( 60, 60, 70, 200 );
                    drawList->AddRectFilled( p, ImVec2( p.x + sz.x, p.y + sz.y ), bg );
                    char label[16];
                    std::snprintf( label, sizeof label, "%d", line );
                    drawList->AddText( ImVec2( p.x + 3.0f, p.y + 1.0f ), IM_COL32( 255, 255, 255, 230 ), label );
                }
            }
            ImGui::EndChild();

            // ---- Controls (right) -------------------------------------------
            ImGui::SameLine();
            ImGui::BeginChild( "##ClipControls", ImVec2( 0.0f, panelH ), ImGuiChildFlags_None );
            ImGui::PushItemWidth( 150.0f );

            if ( d.m_FocusName )
            {
                ImGui::SetKeyboardFocusHere();
                d.m_FocusName = false;
            }
            bool const nameEnter = ImGui::InputTextWithHint(
                "Name", "e.g. walk", &d.m_Name, ImGuiInputTextFlags_EnterReturnsTrue );

            // Templates: grid settings + clip ranges, shared across sprites with the same layout.
            if ( ImGui::BeginCombo( "Template", d.m_ActiveTemplate.empty() ? "Load..." : d.m_ActiveTemplate.c_str() ) )
            {
                for ( auto const& tp : d.m_Templates )
                {
                    std::string const tn = tp.stem().string();
                    ImGui::PushID( tp.string().c_str() );
                    if ( ImGui::Selectable( tn.c_str(), tn == d.m_ActiveTemplate ) )
                    {
                        d.m_ActiveTemplate = tn;
                        d.m_LoadTemplate = LoadTemplate( tp );
                        d.m_TemplateName = tn;
                    }
                    ImGui::PopID();
                }
                if ( d.m_Templates.empty() ) ImGui::TextDisabled( "(none saved yet)" );
                ImGui::EndCombo();
            }
            if ( d.m_Source )
            {
                auto const& sg = d.m_Source->m_Grid;
                bool const same = sg.m_Rows == g.m_Rows && sg.m_Columns == g.m_Columns && sg.m_Order == g.m_Order;
                if ( !valid ) ImGui::BeginDisabled();
                if ( ImGui::Button( "Adapt template to this grid" ) )
                {
                    // Each clip keeps its line and its offset within the line; only the line length changes.
                    int const srcWrap = std::max( 1, sg.m_Order == 0 ? sg.m_Columns : sg.m_Rows );
                    d.m_Clips.clear();
                    int dropped = 0;
                    for ( auto const& c : d.m_Source->m_Clips )
                    {
                        int const major = c.m_First / srcWrap;
                        int const minor = c.m_First % srcWrap;
                        bool const withinLine = minor + c.m_Count <= srcWrap;
                        int const first = major * wrap + minor;
                        if ( minor >= wrap || first >= gridCells ) { ++dropped; continue; }
                        int count = withinLine ? std::min( c.m_Count, wrap - minor ) : c.m_Count;
                        count = std::clamp( count, 1, gridCells - first );
                        d.m_Clips.push_back( PendingClip{ c.m_Name, makeSpec( first, count, c.m_Reverse ) } );
                    }
                    LOG_INFO( "Clip template adapted to a ", g.m_Rows, "x", g.m_Columns, " grid: ", d.m_Clips.size(), " clips kept, ", dropped, " dropped" );
                }
                if ( !valid ) ImGui::EndDisabled();
                if ( ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
                {
                    ImGui::SetTooltip( "Re-fits the template's clips onto the current grid (rows/columns/cell size above), keeping each clip's line and position. Replaces the queued clips." );
                }
                if ( !same ) ImGui::TextDisabled( "Template grid %dx%d, sheet grid %dx%d", sg.m_Rows, sg.m_Columns, g.m_Rows, g.m_Columns );
            }
            ImGui::InputTextWithHint( "##TemplateName", "template name", &d.m_TemplateName );
            ImGui::SameLine();
            bool const canSaveTemplate = IsValidClipName( d.m_TemplateName ) && !d.m_Clips.empty();
            if ( !canSaveTemplate ) ImGui::BeginDisabled();
            if ( ImGui::Button( "Save template" ) )
            {
                ClipTemplate t{ g, {} };
                for ( auto const& c : d.m_Clips )
                {
                    t.m_Clips.push_back( TemplateClip{ c.m_Name, static_cast<int>( c.m_Spec.m_First ), static_cast<int>( c.m_Spec.m_Count ), c.m_Spec.m_Reverse } );
                }
                if ( SaveTemplate( d.m_TemplateDir, d.m_TemplateName, t ) )
                {
                    ListTemplates( d.m_Templates );
                    d.m_ActiveTemplate = d.m_TemplateName;
                }
            }
            if ( !canSaveTemplate ) ImGui::EndDisabled();
            if ( ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
            {
                ImGui::SetTooltip( "Saves the grid and the queued clips (names, ranges, reverse)\nto clip_templates/ so another sprite can reuse them." );
            }

            ImGui::Separator();
            int mode = g.m_CellSizeMode ? 1 : 0;
            ImGui::RadioButton( "Grid", &mode, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "Cell size", &mode, 1 );
            g.m_CellSizeMode = mode == 1;
            ImGui::SameLine();
            if ( ImGui::Button( "Auto-slice" ) )
            {
                if ( auto detected = DetectGrid( resolved.Value() ) )
                {
                    g.m_CellSizeMode = false;
                    g.m_Rows = detected->first;
                    g.m_Columns = detected->second;
                    g.m_MarginX = g.m_MarginY = g.m_Spacing = 0.0f;
                    d.m_First = 0;
                    d.m_Count = 1;
                    d.m_Anchor = -1;
                }
            }
            if ( ImGui::IsItemHovered() )
            {
                ImGui::SetTooltip( "Counts the runs of non-transparent rows/columns\nand splits the sheet evenly into that grid." );
            }

            if ( g.m_CellSizeMode )
            {
                ImGui::InputFloat( "Cell width", &g.m_CellW, 1.0f, 8.0f, "%.1f" );
                ImGui::InputFloat( "Cell height", &g.m_CellH, 1.0f, 8.0f, "%.1f" );
                ImGui::TextDisabled( "%d rows x %d columns", g.m_Rows, g.m_Columns );
            }
            else
            {
                ImGui::InputInt( "Rows", &g.m_Rows );
                ImGui::InputInt( "Columns", &g.m_Columns );
            }
            bool const marginXChanged = ImGui::InputFloat( "Margin X", &g.m_MarginX, 1.0f, 8.0f, "%.1f" );
            bool const marginYChanged = ImGui::InputFloat( "Margin Y", &g.m_MarginY, 1.0f, 8.0f, "%.1f" );
            ImGui::SameLine();
            ImGui::Checkbox( "Link", &g.m_LinkMargins );
            if ( g.m_LinkMargins )
            {
                if ( marginXChanged ) g.m_MarginY = g.m_MarginX;
                else if ( marginYChanged ) g.m_MarginX = g.m_MarginY;
            }
            ImGui::InputFloat( "Spacing", &g.m_Spacing, 1.0f, 8.0f, "%.1f" );
            ImGui::RadioButton( "Row-major", &g.m_Order, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "Column-major", &g.m_Order, 1 );

            ImGui::Text( "Cell size: %.1f x %.1f px", cellW, cellH );
            if ( !valid ) ImGui::TextColored( ImVec4( 1.0f, 0.4f, 0.4f, 1.0f ), "Margins/spacing leave no room for cells" );

            ImGui::Separator();
            ImGui::TextDisabled( "Click / drag cells, shift-click to extend, click a header for a line" );
            if ( ImGui::InputInt( "First frame", &d.m_First ) ) d.m_Anchor = d.m_First;
            ImGui::InputInt( "Frame count", &d.m_Count );
            ImGui::Checkbox( "Reverse", &d.m_Reverse );
            d.m_First = std::clamp( d.m_First, 0, gridCells - 1 );
            d.m_Count = std::clamp( d.m_Count, 1, gridCells - d.m_First );

            // Looping preview of the selected frames.
            if ( valid )
            {
                auto const frames = asge::game::asset::MakeGridFrames( spec );
                if ( !frames.empty() )
                {
                    ImGui::InputFloat( "Preview FPS", &d.m_Fps, 1.0f, 4.0f, "%.0f" );
                    d.m_Fps = std::clamp( d.m_Fps, 1.0f, 60.0f );
                    d.m_PreviewTime += io.DeltaTime;
                    auto const& f = frames[static_cast<std::size_t>( d.m_PreviewTime * d.m_Fps ) % frames.size()];
                    float const fit = 96.0f / std::max( f.m_Width, f.m_Height );
                    ImGui::Image(
                        texture->NativeHandle(), ImVec2( f.m_Width * fit, f.m_Height * fit ),
                        ImVec2( f.m_X / texW, f.m_Y / texH ),
                        ImVec2( ( f.m_X + f.m_Width ) / texW, ( f.m_Y + f.m_Height ) / texH ) );
                }
            }

            ImGui::Separator();
            char const* const currentProblem = d.m_Name.empty() ? "" : nameProblem( d.m_Name, -1 );
            bool const canAdd = valid && !d.m_Name.empty() && *currentProblem == '\0';
            if ( !d.m_Name.empty() && *currentProblem != '\0' )
            {
                ImGui::TextColored( ImVec4( 1.0f, 0.4f, 0.4f, 1.0f ), "Name: %s", currentProblem );
            }

            // Queues the selection under the typed name, then moves to the next range of the same length.
            if ( !canAdd ) ImGui::BeginDisabled();
            bool const addClicked = ImGui::Button( "Add clip" );
            if ( !canAdd ) ImGui::EndDisabled();
            if ( ( addClicked || nameEnter ) && canAdd )
            {
                d.m_Clips.push_back( PendingClip{ d.m_Name, spec } );
                d.m_Name.clear();
                int const next = d.m_First + d.m_Count;
                if ( next < gridCells )
                {
                    d.m_First = next;
                    d.m_Count = std::min( d.m_Count, gridCells - next );
                    d.m_Anchor = next;
                }
                d.m_FocusName = true;
            }

            // One clip per row (or column), named <name or "clip">_<line>.
            ImGui::SameLine();
            bool const prefixOk = d.m_Name.empty() || IsValidClipName( d.m_Name );
            if ( !valid || !prefixOk ) ImGui::BeginDisabled();
            if ( ImGui::Button( rowMajor ? "Split by row" : "Split by column" ) )
            {
                std::string const prefix = d.m_Name.empty() ? "clip" : d.m_Name;
                for ( int line = 0; line < lineCount; ++line )
                {
                    std::string const name = prefix + "_" + std::to_string( line );
                    if ( *nameProblem( name, -1 ) != '\0' ) continue;
                    d.m_Clips.push_back( PendingClip{ name, makeSpec( line * wrap, wrap, d.m_Reverse ) } );
                }
                d.m_Name.clear();
            }
            if ( !valid || !prefixOk ) ImGui::EndDisabled();

            // Queued clips: rename, reorder, remove. Nothing is written until Apply.
            ImGui::Separator();
            ImGui::Text( "Queued clips (%d)", static_cast<int>( d.m_Clips.size() ) );
            d.m_HoveredClip = -1;
            bool listOk = true;
            int removeAt = -1;
            int copyReversedAt = -1;
            int moveFrom = -1;
            int moveBy = 0;
            for ( int i = 0; i < static_cast<int>( d.m_Clips.size() ); ++i )
            {
                auto& clip = d.m_Clips[static_cast<std::size_t>( i )];
                ImGui::PushID( i );
                ImGui::BeginGroup();
                ImGui::SetNextItemWidth( 120.0f );
                ImGui::InputText( "##name", &clip.m_Name );
                ImGui::SameLine();
                if ( ImGui::SmallButton( "^" ) && i > 0 ) { moveFrom = i; moveBy = -1; }
                ImGui::SameLine();
                if ( ImGui::SmallButton( "v" ) && i + 1 < static_cast<int>( d.m_Clips.size() ) ) { moveFrom = i; moveBy = 1; }
                ImGui::SameLine();
                if ( ImGui::SmallButton( "x" ) ) removeAt = i;
                ImGui::SameLine();
                if ( ImGui::SmallButton( "rev" ) ) copyReversedAt = i;
                if ( ImGui::IsItemHovered() ) ImGui::SetTooltip( "Queue a copy of this clip played backwards" );
                ImGui::SameLine();
                int count = static_cast<int>( clip.m_Spec.m_Count );
                ImGui::SetNextItemWidth( 45.0f );
                if ( ImGui::InputInt( "##count", &count, 0, 0 ) )
                {
                    int const maxCount = std::max( 1, gridCells - static_cast<int>( clip.m_Spec.m_First ) );
                    clip.m_Spec.m_Count = static_cast<std::size_t>( std::clamp( count, 1, maxCount ) );
                }
                if ( ImGui::IsItemHovered() ) ImGui::SetTooltip( "Frames in this clip (from its first cell)%s", clip.m_Spec.m_Reverse ? ", reversed" : "" );
                char const* const problem = nameProblem( clip.m_Name, i );
                if ( *problem != '\0' )
                {
                    listOk = false;
                    ImGui::TextColored( ImVec4( 1.0f, 0.4f, 0.4f, 1.0f ), "%s", problem );
                }
                ImGui::EndGroup();
                if ( ImGui::IsItemHovered() ) d.m_HoveredClip = i;
                ImGui::PopID();
            }
            if ( removeAt >= 0 ) d.m_Clips.erase( d.m_Clips.begin() + removeAt );
            if ( copyReversedAt >= 0 )
            {
                PendingClip copy = d.m_Clips[static_cast<std::size_t>( copyReversedAt )];
                copy.m_Name += "_reverse";
                copy.m_Spec.m_Reverse = !copy.m_Spec.m_Reverse;
                d.m_Clips.insert( d.m_Clips.begin() + copyReversedAt + 1, std::move( copy ) );
            }
            if ( moveFrom >= 0 ) std::swap( d.m_Clips[static_cast<std::size_t>( moveFrom )], d.m_Clips[static_cast<std::size_t>( moveFrom + moveBy )] );

            ImGui::PopItemWidth();
            ImGui::EndChild();

            g_RememberedGrids[inSelectedAsset.m_VirtualPath] = g;

            // ---- Footer -----------------------------------------------------
            if ( ImGui::Button( "Cancel" ) ) ImGui::CloseCurrentPopup();
            ImGui::SameLine();

            // Apply writes every queued clip, plus the typed name's selection if one is pending.
            std::vector<PendingClip> toSave = d.m_Clips;
            if ( canAdd ) toSave.push_back( PendingClip{ d.m_Name, spec } );
            bool const canApply = valid && listOk && !toSave.empty() && ( d.m_Name.empty() || canAdd );
            if ( !canApply ) ImGui::BeginDisabled();
            std::string const applyLabel = "Apply (" + std::to_string( toSave.size() ) + ")";
            bool const apply = ImGui::Button( applyLabel.c_str() );
            if ( !canApply ) ImGui::EndDisabled();
            if ( apply )
            {
                // Clip files sit next to the texture, same stem plus
                // "_clip_<name>.toml" -- both as a real path (to write to) and as
                // a virtual path (to register/select), derived the same way.
                fs::path const texVirtualPath( inSelectedAsset.m_VirtualPath );
                std::string const originVirtualPath = inSelectedAsset.m_VirtualPath;
                std::vector<std::string> createdVirtualPaths;

                for ( auto const& clip : toSave )
                {
                    fs::path const clipRealPath = resolved.Value().parent_path() / clipFileName( clip.m_Name );
                    auto const saveResult = asge::game::asset::FrameTable::Save( clipRealPath, clip.m_Spec, originVirtualPath );
                    if ( !saveResult )
                    {
                        saveResult.LogError();
                        continue;
                    }
                    createdVirtualPaths.push_back(
                        ( texVirtualPath.parent_path() / clipFileName( clip.m_Name ) ).generic_string() );
                    LOG_INFO( "Animation clip created at ", clipRealPath.string() );
                }

                if ( !createdVirtualPaths.empty() )
                {
                    ImportAssets( { originVirtualPath }, createdVirtualPaths, {} );
                    ioSelectedAsset = AssetPick{ AssetPickKind::Animation, createdVirtualPaths.back() };
                }
                ImGui::CloseCurrentPopup();
            }
        }
        else
        {
            ImGui::TextDisabled( "(texture unavailable)" );
            if ( ImGui::Button( "Close" ) ) ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::End();
    if ( !open ) ioSelectedAsset = AssetPick{};
}
