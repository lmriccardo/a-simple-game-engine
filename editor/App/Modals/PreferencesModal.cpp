#include "App/Modals/Modals.hpp"

#include <imgui.h>

#include <ASGE/Core/Time/Time.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Transform.hpp>

#include "Cpp/CppBuild.hpp"
#include "Cpp/Toolchain.hpp"
#include "Panels/BottomPanel.hpp"
#include "Panels/Inspector.hpp"
#include "Project/ProjectManager.hpp"

void DrawPreferencesModal( EditorState& s )
{
    if (ImGui::BeginPopupModal("Preferences", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::SeparatorText("Appearance");
        ImGui::SliderFloat("UI Scale", &s.m_DraftPrefs.m_UiScale, 0.5f, 3.0f, "%.2f");
        int theme = static_cast<int>(s.m_DraftPrefs.m_Theme);
        if (ImGui::Combo("Theme", &theme, "Dark\0Light\0Classic\0")) s.m_DraftPrefs.m_Theme = static_cast<EditorTheme>(theme);

        ImGui::SeparatorText("Editor");
        ImGui::InputInt("Autosave (seconds)", &s.m_DraftPrefs.m_AutosaveSeconds);
        s.m_DraftPrefs.m_AutosaveSeconds = std::max(5, s.m_DraftPrefs.m_AutosaveSeconds);
        ImGui::Text("Toolchain: %s", s.m_Prefs.m_Toolchain.empty() ? "Default (CMake decides)" : s.m_Prefs.m_Toolchain.c_str());
        ImGui::TextDisabled("Change it from C++ Project > Toolchain.");

        ImGui::SeparatorText("Keybindings");
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_SizingFixedFit))
        {
            for (std::size_t i = 0; i < kEditorActionCount; ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(EditorActionName(static_cast<EditorAction>(i)));
                ImGui::TableNextColumn();
                auto const& binding = s.m_DraftPrefs.m_Keys[i];
                std::string const label = s.m_RebindAction == static_cast<int>(i) ? std::string("Press a key (Esc cancels)...")
                    : binding.m_Key == SDLK_UNKNOWN ? std::string("Unbound") : FormatKeyBinding(binding);
                if (ImGui::Button((label + "###bind").c_str(), ImVec2(220.0f * s.m_Prefs.m_UiScale, 0.0f))) s.m_RebindAction = static_cast<int>(i);
                ImGui::SameLine();
                if (ImGui::SmallButton("Clear")) s.m_DraftPrefs.m_Keys[i] = KeyBinding{};
                for (std::size_t j = 0; j < kEditorActionCount; ++j)
                {
                    if (j != i && binding.m_Key != SDLK_UNKNOWN && s.m_DraftPrefs.m_Keys[j].m_Key == binding.m_Key
                        && s.m_DraftPrefs.m_Keys[j].m_Mods == binding.m_Mods)
                    {
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "same as %s", EditorActionName(static_cast<EditorAction>(j)));
                        break;
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (ImGui::Button("Default Keybindings")) s.m_DraftPrefs.m_Keys = EditorPrefs{}.m_Keys;

        ImGui::SeparatorText("Layout");
        if (ImGui::Button("Reset Layout"))
        {
            // Applied right away, not on Apply: it's an action, not a setting.
            s.m_Prefs.m_Dock = DockLayout{};
            SetBottomPanelLayout(BottomPanelLayout{});
        }

        ImGui::Separator();
        if (ImGui::Button("Apply"))
        {
            s.m_Prefs.m_UiScale = s.m_DraftPrefs.m_UiScale;
            s.m_Prefs.m_Theme = s.m_DraftPrefs.m_Theme;
            s.m_Prefs.m_AutosaveSeconds = s.m_DraftPrefs.m_AutosaveSeconds;
            s.m_Prefs.m_Keys = s.m_DraftPrefs.m_Keys;
            ApplyEditorStyle(s.m_Prefs);
            SaveEditorPrefsNow(s);
            s.m_RebindAction = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        // Esc cancels a pending rebind first, and leaves a text field or open combo to ImGui
        bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape, false) && ImGui::IsWindowFocused()
            && !ImGui::GetIO().WantTextInput;
        if (escaped && s.m_RebindAction >= 0)
        {
            s.m_RebindAction = -1;
            escaped = false;
        }
        if (ImGui::Button("Cancel") || escaped)
        {
            s.m_RebindAction = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
