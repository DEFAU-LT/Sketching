#include "engine/SettingsMenu.h"

#include "Settings.h"
#include "engine/Input.h"

// SKSEMenuFramework.h includes <windows.h>: keep it in this file only, after the game headers.
#ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#    define NOMINMAX
#endif
#include <cfloat>  // FLT_MAX / FLT_MIN, used by the header

#include "../../external/SKSEMenuFramework/SKSEMenuFramework.h"

namespace engine::SettingsMenu
{
    namespace
    {
        namespace ImGui = ImGuiMCP;

        constexpr float kWidth = 320.0f;

        std::atomic<std::uint32_t*>           g_capturing{ nullptr };  // the key waiting for a press
        SKSEMenuFramework::Model::InputEvent* g_inputHook = nullptr;

        void Changed() { Settings::Get().Save(); }

        bool __stdcall OnInput(RE::InputEvent* a_event)
        {
            auto* target = g_capturing.load();
            if (!target || !a_event || a_event->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
                return false;
            }
            const auto* button = a_event->AsButtonEvent();
            if (!button || !button->IsDown()) {
                return true;  // swallow the rest while waiting for a key
            }
            const auto code = button->GetIDCode();
            g_capturing = nullptr;
            if (code != 0x01) {  // Esc cancels
                *target = Input::Logical(code);  // the letter the key types, as the settings keep it
                Changed();
                logger::info("Settings menu: a key is now {} (0x{:X})", Input::KeyName(*target), *target);
            }
            return true;
        }

        void Tooltip(const char* a_text)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", a_text);
            }
        }

        void KeyButton(const char* a_label, std::uint32_t& a_key, const char* a_tip = nullptr)
        {
            ImGui::Text("%s", a_label);
            ImGui::SameLine(260.0f);
            const bool        waiting = g_capturing.load() == &a_key;
            const std::string text = waiting ? std::string("Press a key... (Esc cancels)") : Input::KeyName(a_key);
            ImGui::PushID(a_label);
            if (ImGui::Button(text.c_str(), ImGui::ImVec2(200.0f, 0.0f))) {
                g_capturing = &a_key;
            }
            ImGui::PopID();
            if (a_tip) {
                Tooltip(a_tip);
            }
        }

        void __stdcall RenderSettings()
        {
            auto& s = Settings::Get();

            ImGui::SeparatorText("Drawing");
            ImGui::TextDisabled("Brushes, colours and layers are in the Sketch tab of Extended Book Menu (H in an open book).");
            ImGui::SetNextItemWidth(kWidth);
            if (ImGui::SliderFloat("Stabilizer", &s.stabilizer, 0.0f, 0.95f, "%.2f")) {
                Changed();
            }
            Tooltip("Smooths your lines: the line follows the cursor a little behind it. 0 = off.\n"
                    "Where drawing starts after loading the game; the Sketch tab changes it while you draw.");
            ImGui::SetNextItemWidth(kWidth);
            if (ImGui::SliderFloat("Eraser size", &s.eraserSize, 1.0f, 200.0f, "%.0f")) {
                Changed();
            }
            Tooltip("The eraser's size after loading the game (the wheel changes it while you erase).");
            ImGui::SetNextItemWidth(kWidth);
            if (ImGui::SliderInt("Undo steps", &s.undoSteps, 1, 1000)) {
                Changed();
            }
            Tooltip("How many steps Ctrl+Z can go back, per book, until you quit the game.");

            ImGui::SeparatorText("Troubleshooting");
            if (ImGui::Checkbox("Extra logging", &s.debug)) {
                Changed();
            }
            Tooltip("More detail in Sketching.log, for bug reports.");

            ImGui::Spacing();
            if (ImGui::Button("Reset to defaults")) {
                s.ResetToDefaults();
                Changed();
            }
            Tooltip("Settings and keys.");
            ImGui::TextDisabled("Changes apply at once and are saved to Sketching.ini.");
        }

        void __stdcall RenderKeys()
        {
            auto& s = Settings::Get();

            ImGui::TextWrapped("These keys work in an open book while drawing is on. Letters follow your keyboard layout: "
                               "on AZERTY, the key marked Z is Z.");

            ImGui::SeparatorText("Drawing");
            KeyButton("Drawing on / off", s.toggleKey, "Not needed with Extended Book Menu: the Sketch tab turns drawing on.");

            ImGui::SeparatorText("Tools");
            KeyButton("Brush", s.brushKey);
            KeyButton("Eraser", s.eraserKey);
            KeyButton("Straight line", s.lineKey, "Or hold Ctrl with the brush. Ctrl snaps to 15 degrees.");
            KeyButton("Rectangle, again: ellipse", s.shapeKey, "Hold Ctrl for a square or a circle.");
            KeyButton("Filled shapes", s.fillKey);
            KeyButton("Colour picker", s.pickerKey, "Or hold Alt.");
            KeyButton("Swap colours", s.swapKey);
            KeyButton("Smaller (Shift: less opacity)", s.smallerKey, "The mouse wheel changes the size too.");
            KeyButton("Bigger (Shift: more opacity)", s.biggerKey);

            ImGui::SeparatorText("Page");
            KeyButton("Mirror", s.mirrorKey);
            KeyButton("Grid", s.gridKey);
            KeyButton("Clear the layer on this page", s.clearKey, "Ctrl+Z brings it back.");

            ImGui::SeparatorText("Layers");
            KeyButton("New layer", s.newLayerKey);
            KeyButton("Layer below", s.layerDownKey);
            KeyButton("Layer above", s.layerUpKey);

            ImGui::SeparatorText("Fixed");
            ImGui::TextDisabled("Ctrl+Z undo, Ctrl+Y or Ctrl+Shift+Z redo, 1 - 9 and 0 opacity 10 - 100 %%.");
        }
    }

    void Register()
    {
        if (!SKSEMenuFramework::IsInstalled()) {
            logger::info("SKSE Menu Framework not installed: no in-game settings page (the ini still works)");
            return;
        }
        SKSEMenuFramework::SetSection("Sketching");
        SKSEMenuFramework::AddSectionItem("Settings", RenderSettings);
        SKSEMenuFramework::AddSectionItem("Keys", RenderKeys);
        g_inputHook = SKSEMenuFramework::AddInputEvent(OnInput);
        logger::info("In-game settings added to SKSE Menu Framework");
    }
}
