#include "App/Modals/Modals.hpp"

#include <chrono>
#include <fstream>
#include <future>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>
#include <imgui.h>
#include <ASGE/Core/Filesystem/FileIO.hpp>
#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Core/Time/Time.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Resources/ScreenSpaceCamera.hpp>
#include <ASGE/Game/Scene/SceneId.hpp>
#include <ASGE/Game/Scene/SerializableComponents.hpp>
#include <ASGE/Game/Systems/AnimatorSystem.hpp>
#include <ASGE/Game/Systems/RenderSystem.hpp>
#include <ASGE/Game/Systems/TransformPropagationSystem.hpp>
#include <ASGE/Game/Systems/UISystem.hpp>
#include "App/Window.hpp"
#include "Cpp/BuildOutput.hpp"
#include "Cpp/CppBuild.hpp"
#include "Cpp/CppProject.hpp"
#include "Cpp/Toolchain.hpp"
#include "Designers/AnimGraph/AnimGraphPanel.hpp"
#include "Designers/Quest/QuestEditorPanel.hpp"
#include "Panels/AnimClipSetPanel.hpp"
#include "Panels/AnimPreview.hpp"
#include "Panels/AssetBrowser.hpp"
#include "Panels/AssetInspector.hpp"
#include "Panels/BottomPanel.hpp"
#include "Panels/BuildOutputPanel.hpp"
#include "Panels/ConsolePanel.hpp"
#include "Panels/Inspector.hpp"
#include "Panels/VfsPanel.hpp"
#include "Platform/FileDialog.hpp"
#include "Project/EntityGroups.hpp"
#include "Project/EntityOps.hpp"
#include "Project/PrefabEditor.hpp"
#include "Project/ProjectManager.hpp"
#include "Project/SceneOps.hpp"
#include "Viewport/Picking.hpp"
#include "Viewport/ViewportOverlay.hpp"

namespace fs = std::filesystem;
using asge::game::components::Transform;
using asge::game::components::Path;
using asge::game::components::PathFollow;
using asge::game::components::Collider;
using asge::game::components::Sprite;
using asge::game::components::AudioSource;
using asge::game::components::RenderInfo;
using asge::game::components::AttachChild;
using asge::game::components::DetachChild;
using asge::ecs::components::DestroyEntityGraph;

void DrawUIElementModals( EditorState& s, EntityListResult const& entityListResult )
{
    // Phase 16: Create UI Element -- Type Selection -> Creation, with a
    // Back button on the latter returning to the former. Every OpenPopup
    // call below sits at this same top-level ID-stack depth (never
    // issued from inside another popup's own Begin/EndPopupModal block)
    // -- see the Grid/Game Window modals' own comment above for what
    // silently breaks otherwise; a Back/Cancel-triggered reopen is
    // consumed on the following frame instead; same one-frame lag as
    // hudGroupWidth above, imperceptible here too.
    auto const resetUICreateDraft = [&](UIElementType inType) noexcept
    {
        s.m_UICreate.m_Type = inType;
        s.m_UICreate.m_NameBuf[0] = '\0';
        s.m_UICreate.m_Pos[0] = s.m_UICreate.m_Pos[1] = 0.0f;
        s.m_UICreate.m_Size[0] = DefaultUISize(inType).x();
        s.m_UICreate.m_Size[1] = DefaultUISize(inType).y();
        s.m_UICreate.m_AutoSize = true;
        s.m_UICreate.m_ScreenSpace = true;
        s.m_UICreate.m_Enabled = true;
        s.m_UICreate.m_TextBuf[0] = '\0';
        s.m_UICreate.m_FontPath.clear();
        s.m_UICreate.m_FontPixelHeight = asge::game::ui::consts::kFontPixelHeight;
        s.m_UICreate.m_Align = static_cast<int>(asge::str::TextAlign::Left);
        s.m_UICreate.m_VAlign = static_cast<int>(asge::game::components::VerticalAlign::Center);
        FloatFromColor(asge::game::ui::consts::kDefaultColor, s.m_UICreate.m_TextColor);
        FloatFromColor(asge::game::ui::consts::kStateColor.m_Color, s.m_UICreate.m_ButtonColor);
        FloatFromColor(asge::game::ui::consts::kStateColor.m_HoverColor, s.m_UICreate.m_ButtonHoverColor);
        FloatFromColor(asge::game::ui::consts::kStateColor.m_PressedColor, s.m_UICreate.m_ButtonPressedColor);

        s.m_UICreate.m_Checked = false;
        FloatFromColor(asge::game::ui::consts::kDefaultColor, s.m_UICreate.m_CheckColor);
        s.m_UICreate.m_Min = 0.0f; s.m_UICreate.m_Max = 1.0f; s.m_UICreate.m_Value = 0.0f;
        FloatFromColor(asge::graphics::colors::s_Gray, s.m_UICreate.m_TrackColor);
        s.m_UICreate.m_FillDirection = 0;
        s.m_UICreate.m_BarMin = 0.0f; s.m_UICreate.m_BarMax = 1.0f; s.m_UICreate.m_BarStart = 0.0f; s.m_UICreate.m_BarStep = 0.1f;
        FloatFromColor(asge::graphics::colors::s_DarkGray, s.m_UICreate.m_BarBackground);
        FloatFromColor(asge::graphics::colors::s_Magenta, s.m_UICreate.m_BarFill);
        FloatFromColor(asge::graphics::colors::s_LightGray, s.m_UICreate.m_BarBorder);
        FloatFromColor(asge::graphics::colors::s_ShadowBlack, s.m_UICreate.m_Background);
        s.m_UICreate.m_Border = true;
        FloatFromColor(asge::graphics::colors::s_LightGray, s.m_UICreate.m_BorderColor);
        s.m_UICreate.m_Margin[0] = s.m_UICreate.m_Margin[1] = 0.0f;
        s.m_UICreate.m_Padding[0] = s.m_UICreate.m_Padding[1] = 0.0f;
        s.m_UICreate.m_Spacing[0] = s.m_UICreate.m_Spacing[1] = 0.0f;
        s.m_UICreate.m_Layout = static_cast<int>(asge::game::components::PanelLayout::Absolute);
        s.m_UICreate.m_LayoutRows = s.m_UICreate.m_LayoutCols = 3;
        s.m_UICreate.m_Parent = asge::ecs::Entity::Null();
    };

    bool wantOpenUICreate = false;
    if (entityListResult.m_CreateUIElementClicked) ImGui::OpenPopup("Select UI Element Type");

    // AlwaysAutoResize sizes to the content, not the title bar, which would clip it
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::CalcTextSize("Select UI Element Type").x
        + ImGui::GetStyle().WindowPadding.x * 2.0f + ImGui::GetFrameHeight(), 0.0f), ImVec2(FLT_MAX, FLT_MAX));
    if (ImGui::BeginPopupModal("Select UI Element Type", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (ImGui::Selectable("Button"))
        {
            resetUICreateDraft(UIElementType::Button);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Label"))
        {
            resetUICreateDraft(UIElementType::Label);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Checkbox"))
        {
            resetUICreateDraft(UIElementType::Checkbox);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Slider"))
        {
            resetUICreateDraft(UIElementType::Slider);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Progress Bar"))
        {
            resetUICreateDraft(UIElementType::ProgressBar);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Panel"))
        {
            resetUICreateDraft(UIElementType::Panel);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::Separator();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (wantOpenUICreate) ImGui::OpenPopup("Create UI Element");

    bool wantOpenUIType = false;
    if (ImGui::BeginPopupModal("Create UI Element", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        bool const isButton = s.m_UICreate.m_Type == UIElementType::Button;
        bool const isLabel = s.m_UICreate.m_Type == UIElementType::Label;
        bool const isCheckbox = s.m_UICreate.m_Type == UIElementType::Checkbox;
        bool const isSlider = s.m_UICreate.m_Type == UIElementType::Slider;
        bool const isPanel = s.m_UICreate.m_Type == UIElementType::Panel;
        bool const isProgressBar = s.m_UICreate.m_Type == UIElementType::ProgressBar;
        static char const* const kTypeNames[]{ "Button", "Label", "Checkbox", "Slider", "Panel", "Progress Bar" };
        ImGui::Text("Type: %s", kTypeNames[static_cast<int>(s.m_UICreate.m_Type)]);
        ImGui::InputTextWithHint("Name", "(unnamed)", s.m_UICreate.m_NameBuf, sizeof(s.m_UICreate.m_NameBuf));
        ImGui::DragFloat2("Position", s.m_UICreate.m_Pos);
        ImGui::Checkbox("Screen Space", &s.m_UICreate.m_ScreenSpace);

        if (isLabel)
        {
            ImGui::Checkbox("Auto Size", &s.m_UICreate.m_AutoSize);
            if (!s.m_UICreate.m_AutoSize) ImGui::DragFloat2("Size", s.m_UICreate.m_Size, 1.0f, 1.0f, 4096.0f);
        }
        else
        {
            ImGui::DragFloat2("Size", s.m_UICreate.m_Size, 1.0f, 1.0f, 4096.0f);
        }

        if (isButton || isCheckbox || isSlider)
        {
            ImGui::Checkbox("Enabled", &s.m_UICreate.m_Enabled);
            // Button state colors / Checkbox box colors / Slider thumb colors
            ImGui::ColorEdit4(isSlider ? "Thumb Color" : "Color", s.m_UICreate.m_ButtonColor);
            ImGui::ColorEdit4(isSlider ? "Thumb Hover Color" : "Hover Color", s.m_UICreate.m_ButtonHoverColor);
            ImGui::ColorEdit4(isSlider ? "Thumb Pressed Color" : "Pressed Color", s.m_UICreate.m_ButtonPressedColor);
        }

        if (isCheckbox)
        {
            ImGui::Checkbox("Checked", &s.m_UICreate.m_Checked);
            ImGui::ColorEdit4("Check Color", s.m_UICreate.m_CheckColor);
        }

        if (isSlider)
        {
            ImGui::DragFloat("Min", &s.m_UICreate.m_Min, 0.05f);
            ImGui::DragFloat("Max", &s.m_UICreate.m_Max, 0.05f);
            ImGui::SliderFloat("Value", &s.m_UICreate.m_Value, s.m_UICreate.m_Min, s.m_UICreate.m_Max);
            ImGui::ColorEdit4("Track Color", s.m_UICreate.m_TrackColor);
        }

        if (isProgressBar)
        {
            static char const* const kDirectionNames[]{ "Left to Right", "Right to Left", "Top to Bottom", "Bottom to Top" };
            ImGui::Combo("Fill Direction", &s.m_UICreate.m_FillDirection, kDirectionNames, 4);
            ImGui::DragFloat("Min", &s.m_UICreate.m_BarMin, 0.05f);
            ImGui::DragFloat("Max", &s.m_UICreate.m_BarMax, 0.05f);
            ImGui::SliderFloat("Start", &s.m_UICreate.m_BarStart, s.m_UICreate.m_BarMin, s.m_UICreate.m_BarMax);
            ImGui::DragFloat("Default Step", &s.m_UICreate.m_BarStep, 0.01f);
            ImGui::ColorEdit4("Background", s.m_UICreate.m_BarBackground);
            ImGui::ColorEdit4("Fill", s.m_UICreate.m_BarFill);
            ImGui::ColorEdit4("Border", s.m_UICreate.m_BarBorder);
        }

        if (isPanel)
        {
            ImGui::ColorEdit4("Background", s.m_UICreate.m_Background);
            ImGui::Checkbox("Border", &s.m_UICreate.m_Border);
            if (s.m_UICreate.m_Border) ImGui::ColorEdit4("Border Color", s.m_UICreate.m_BorderColor);
            ImGui::DragFloat2("Margin", s.m_UICreate.m_Margin, 0.5f, 0.0f, 4096.0f);
            ImGui::DragFloat2("Padding", s.m_UICreate.m_Padding, 0.5f, 0.0f, 4096.0f);
            ImGui::DragFloat2("Spacing", s.m_UICreate.m_Spacing, 0.5f, 0.0f, 4096.0f);
            static char const* const kLayoutNames[]{ "Absolute", "Grid", "VStack", "HStack" };
            ImGui::Combo("Layout", &s.m_UICreate.m_Layout, kLayoutNames, 4);
            auto const layout = static_cast<asge::game::components::PanelLayout>(s.m_UICreate.m_Layout);
            if (layout == asge::game::components::PanelLayout::Grid)
            {
                ImGui::DragInt("Rows", &s.m_UICreate.m_LayoutRows, 0.1f, 1, 64);
                ImGui::DragInt("Columns", &s.m_UICreate.m_LayoutCols, 0.1f, 1, 64);
            }
            else if (layout == asge::game::components::PanelLayout::VStack)
            {
                ImGui::DragInt("Rows", &s.m_UICreate.m_LayoutRows, 0.1f, 1, 64);
            }
            else if (layout == asge::game::components::PanelLayout::HStack)
            {
                ImGui::DragInt("Columns", &s.m_UICreate.m_LayoutCols, 0.1f, 1, 64);
            }
        }

        // Phase 17: Panel Parent -- any widget (a Panel included, for
        // nesting) can be created as a child of an existing panel, which
        // then lays it out (systems::UILayoutSystem).
        ImGui::Separator();
        ImGui::TextUnformatted("Panel Parent");
        {
            std::vector<asge::ecs::Entity> panels;
            for (auto [entity, panel] : s.m_SceneManager.GetRegistry().View<asge::game::components::UIPanel>())
            {
                (void)panel;
                panels.push_back(entity);
            }
            std::sort(panels.begin(), panels.end(), [&](asge::ecs::Entity inA, asge::ecs::Entity inB)
            {
                return GetEntityLabel(s.m_SceneManager.GetRegistry(), inA) < GetEntityLabel(s.m_SceneManager.GetRegistry(), inB);
            });

            std::string const currentLabel = s.m_UICreate.m_Parent == asge::ecs::Entity::Null()
                ? std::string("(none)") : GetEntityLabel(s.m_SceneManager.GetRegistry(), s.m_UICreate.m_Parent);
            if (ImGui::BeginCombo("Parent", currentLabel.c_str()))
            {
                if (ImGui::Selectable("(none)", s.m_UICreate.m_Parent == asge::ecs::Entity::Null()))
                {
                    s.m_UICreate.m_Parent = asge::ecs::Entity::Null();
                }
                for (auto panelEntity : panels)
                {
                    ImGui::PushID(static_cast<int>(panelEntity.m_Index));
                    if (ImGui::Selectable(GetEntityLabel(s.m_SceneManager.GetRegistry(), panelEntity).c_str(),
                                          s.m_UICreate.m_Parent == panelEntity))
                    {
                        s.m_UICreate.m_Parent = panelEntity;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            if (panels.empty()) ImGui::TextDisabled("No panels in the scene yet.");
        }

        if (isButton || isLabel)
        {
            ImGui::Separator();
            ImGui::TextUnformatted(isButton ? "Button Text (optional)" : "Text");
            ImGui::InputText("Content", s.m_UICreate.m_TextBuf, sizeof(s.m_UICreate.m_TextBuf));
            // Font is a loadable asset like Texture/Audio/Animation (Phase
            // 16) -- picked from what's known to be loaded, same
            // DrawAssetPathCombo widget Sprite/AudioSource/Animation's own
            // dropdowns use, not a hand-typed path.
            DrawAssetPathCombo("Font Path", s.m_UICreate.m_FontPath, KnownFontPaths(s.m_SceneManager.GetRegistry()));
            ImGui::DragInt("Font Size", &s.m_UICreate.m_FontPixelHeight, 1.0f, 1, 256);
            if (ImGui::IsItemHovered())
            {
                auto const atlasSize = asge::media::Font::GetAtlasSize();
                ImGui::SetTooltip(
                    "Every font bakes into a fixed %dx%d atlas -- too large a size for a "
                    "given font's own glyphs to all fit fails to resolve.", atlasSize.x(), atlasSize.y());
            }
            static char const* const kAlignNames[]{ "None", "Left", "Center", "Right" };
            ImGui::Combo("Align", &s.m_UICreate.m_Align, kAlignNames, 4);
            static char const* const kVAlignNames[]{ "Top", "Center", "Bottom" };
            ImGui::Combo("Vertical Align", &s.m_UICreate.m_VAlign, kVAlignNames, 3);
            ImGui::ColorEdit4("Text Color", s.m_UICreate.m_TextColor);
        }

        ImGui::Separator();
        if (ImGui::Button("Back"))
        {
            wantOpenUIType = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (ImGui::Button("Create"))
        {
            asge::game::ui::TextDesc text;
            text.m_Content = s.m_UICreate.m_TextBuf;
            text.m_FontPath = s.m_UICreate.m_FontPath;
            text.m_FontPixelHeight = s.m_UICreate.m_FontPixelHeight;
            text.m_Align = static_cast<asge::str::TextAlign>(s.m_UICreate.m_Align);
            text.m_VerticalAlign = static_cast<asge::game::components::VerticalAlign>(s.m_UICreate.m_VAlign);
            text.m_Color = ColorFromFloat4(s.m_UICreate.m_TextColor);

            // Phase 16: MUST go through UI.hpp's own Create*, not a
            // hand-rolled AddComponent sequence -- these are the exact
            // functions gameplay code uses to spawn a Button/Label.
            auto& registry = s.m_SceneManager.GetRegistry();
            asge::math::Float2 const position{ s.m_UICreate.m_Pos[0], s.m_UICreate.m_Pos[1] };
            asge::math::Float2 const size{ s.m_UICreate.m_Size[0], s.m_UICreate.m_Size[1] };
            asge::game::components::details::StateColors const stateColors{
                ColorFromFloat4(s.m_UICreate.m_ButtonColor), ColorFromFloat4(s.m_UICreate.m_ButtonHoverColor),
                ColorFromFloat4(s.m_UICreate.m_ButtonPressedColor) };

            asge::Result<asge::ecs::Entity> created = [&]
            {
                using namespace asge::game::ui;
                switch (s.m_UICreate.m_Type)
                {
                case UIElementType::Button:
                    return CreateButton(registry, ButtonDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Enabled = s.m_UICreate.m_Enabled, .m_Position = position,
                        .m_Size = size, .m_Colors = stateColors, .m_ScreenSpace = s.m_UICreate.m_ScreenSpace,
                        .m_Text = text });
                case UIElementType::Label:
                    return CreateLabel(registry, LabelDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Position = position,
                        .m_Size = s.m_UICreate.m_AutoSize ? std::nullopt : std::optional<asge::math::Float2>(size),
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace, .m_Text = text });
                case UIElementType::Checkbox:
                    return CreateCheckbox(registry, CheckboxDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Enabled = s.m_UICreate.m_Enabled, .m_Position = position,
                        .m_Size = size, .m_BoxColors = stateColors,
                        .m_CheckColor = ColorFromFloat4(s.m_UICreate.m_CheckColor), .m_Checked = s.m_UICreate.m_Checked,
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
                case UIElementType::Slider:
                    return CreateSlider(registry, SliderDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Enabled = s.m_UICreate.m_Enabled, .m_Position = position,
                        .m_Size = size, .m_Min = s.m_UICreate.m_Min, .m_Max = s.m_UICreate.m_Max, .m_Value = s.m_UICreate.m_Value,
                        .m_TrackColor = ColorFromFloat4(s.m_UICreate.m_TrackColor), .m_ThumbColor = stateColors,
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
                case UIElementType::ProgressBar:
                    return CreateProgressBar(registry, ProgressBarDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Position = position, .m_Size = size,
                        .m_Direction = static_cast<asge::game::components::FillDirection>(s.m_UICreate.m_FillDirection),
                        .m_Min = s.m_UICreate.m_BarMin, .m_Max = s.m_UICreate.m_BarMax, .m_Start = s.m_UICreate.m_BarStart,
                        .m_DefaultStep = s.m_UICreate.m_BarStep,
                        .m_BackgroundColor = ColorFromFloat4(s.m_UICreate.m_BarBackground),
                        .m_FillColor = ColorFromFloat4(s.m_UICreate.m_BarFill),
                        .m_BorderColor = ColorFromFloat4(s.m_UICreate.m_BarBorder),
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
                case UIElementType::Panel:
                    break;
                }

                using namespace asge::game::components;
                LayoutSpec layout = LayoutAbsolute{};
                switch (static_cast<PanelLayout>(s.m_UICreate.m_Layout))
                {
                case PanelLayout::Absolute: break;
                case PanelLayout::Grid: layout = LayoutGrid{ .m_Rows = s.m_UICreate.m_LayoutRows, .m_Cols = s.m_UICreate.m_LayoutCols }; break;
                case PanelLayout::VStack: layout = LayoutVStack{ .m_Rows = s.m_UICreate.m_LayoutRows }; break;
                case PanelLayout::HStack: layout = LayoutHStack{ .m_Cols = s.m_UICreate.m_LayoutCols }; break;
                }
                return CreatePanel(registry, PanelDesc{
                    .m_Name = s.m_UICreate.m_NameBuf, .m_Position = position, .m_Size = size,
                    .m_Background = ColorFromFloat4(s.m_UICreate.m_Background), .m_Layout = layout,
                    .m_Padding = { s.m_UICreate.m_Padding[0], s.m_UICreate.m_Padding[1] },
                    .m_Margin = { s.m_UICreate.m_Margin[0], s.m_UICreate.m_Margin[1] },
                    .m_Spacing = { s.m_UICreate.m_Spacing[0], s.m_UICreate.m_Spacing[1] },
                    .m_Border = s.m_UICreate.m_Border, .m_BorderColor = ColorFromFloat4(s.m_UICreate.m_BorderColor),
                    .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
            }();

            if (created)
            {
                // Phase 17: Panel Parent -- the chosen panel lays the new
                // widget out from the next frame on (UILayoutSystem).
                if (s.m_UICreate.m_Parent != asge::ecs::Entity::Null())
                {
                    AttachChild(registry, s.m_UICreate.m_Parent, created.Value());
                }

                if (auto const& path = s.m_SceneManager.CurrentScenePath())
                {
                    s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                        created.Value(), asge::game::scene::SceneId{*path});
                }
                s.m_SelectedEntity = created.Value();
                // A freshly-created UILabel/RenderInfo has nothing
                // resolved yet (m_Font/m_Texture stay null) until this
                // runs -- same reasoning as
                // AssetContextAction::CreateEntity/AttachTo above.
                s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
                MarkActiveSceneDirty(s.m_CurrentProject);
                ImGui::CloseCurrentPopup();
            }
            else created.LogError(); // e.g. text content with no font path -- left open so it can be fixed
        }
        ImGui::EndPopup();
    }
    if (wantOpenUIType) ImGui::OpenPopup("Select UI Element Type");
}
