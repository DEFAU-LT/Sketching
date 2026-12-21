#include "engine/Input.h"

#include <windows.h>

#include "ExtendedBookMenuAPI.h"
#include "Settings.h"
#include "engine/Dbf.h"
#include "engine/Session.h"

namespace engine::Input
{
    namespace
    {
        constexpr std::uint32_t kWheelUp = 8;    // the mouse wheel, as buttons
        constexpr std::uint32_t kWheelDown = 9;

        void Task(std::function<void()> a_task) { SKSE::GetTaskInterface()->AddUITask(std::move(a_task)); }

        // The key as the player's keyboard names it: a scan code is a place on the keyboard (Z on AZERTY sits
        // where W is on QWERTY), so the letter or digit it types now is turned back into the QWERTY scan code
        // of that letter - the codes the settings use. Other keys stay as they are.
        std::uint32_t LayoutCode(std::uint32_t a_code)
        {
            static constexpr std::uint8_t kLetters[26] = { 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C };  // A-Z on QWERTY
            DWORD thread = 0;
            if (HWND window = ::GetForegroundWindow()) {
                thread = ::GetWindowThreadProcessId(window, nullptr);
            }
            const UINT vk = ::MapVirtualKeyExW(a_code, 1 /* MAPVK_VSC_TO_VK */, ::GetKeyboardLayout(thread));
            if (vk >= 'A' && vk <= 'Z') {
                return kLetters[vk - 'A'];
            }
            if (vk >= '1' && vk <= '9') {
                return 0x02 + (vk - '1');
            }
            if (vk == '0') {
                return 0x0B;
            }
            return a_code;
        }

        bool OverMenu()
        {
            static const auto over = [] {
                const auto module = GetModuleHandleW(L"ExtendedBookMenu.dll");
                return module ? reinterpret_cast<EBM_IsOverMenu_t>(GetProcAddress(module, "EBM_IsOverMenu")) : nullptr;
            }();
            return over && over();
        }

        bool Typing()
        {
            static const auto typing = [] {
                const auto module = GetModuleHandleW(L"ExtendedBookMenu.dll");
                return module ? reinterpret_cast<EBM_IsTyping_t>(GetProcAddress(module, "EBM_IsTyping")) : nullptr;
            }();
            return Dbf::IsWriting() || (typing && typing());
        }

        bool Down(std::uint32_t a_a, std::uint32_t a_b)
        {
            auto* input = RE::BSInputDeviceManager::GetSingleton();
            auto* keyboard = input ? input->GetKeyboard() : nullptr;
            return keyboard && (keyboard->IsPressed(a_a) || keyboard->IsPressed(a_b));
        }

        // a key while drawing is on; true: ours
        bool Key(std::uint32_t a_code)
        {
            const auto& k = Settings::Get();
            const bool  ctrl = Down(0x1D, 0x9D);
            const bool  shift = Down(0x2A, 0x36);
            using Session::Tool;
            if (ctrl) {
                if (a_code == 0x2C) {  // Z
                    Task(shift ? +[] { Session::Redo(); } : +[] { Session::Undo(); });
                    return true;
                }
                if (a_code == 0x15) {  // Y
                    Task([] { Session::Redo(); });
                    return true;
                }
                return false;
            }
            if (a_code >= 0x02 && a_code <= 0x0B) {  // 1-9, 0: opacity 10-100%
                const float opacity = a_code == 0x0B ? 1.0f : static_cast<float>(a_code - 0x01) / 10.0f;
                Task([opacity] { Session::SetOpacity(opacity); });
                return true;
            }
            if (a_code == k.brushKey) {
                Task([] { Session::SetTool(Tool::kBrush); });
            } else if (a_code == k.eraserKey) {
                Task([] { Session::SetTool(Tool::kEraser); });
            } else if (a_code == k.lineKey) {
                Task([] { Session::SetTool(Tool::kLine); });
            } else if (a_code == k.shapeKey) {
                Task([] { Session::SetTool(Session::Get().tool == Tool::kRect ? Tool::kEllipse : Tool::kRect); });
            } else if (a_code == k.pickerKey) {
                Task([] { Session::SetTool(Tool::kPicker); });
            } else if (a_code == k.swapKey) {
                Task([] { Session::SwapColors(); });
            } else if (a_code == k.mirrorKey) {
                Task([] { Session::SetMirror(!Session::Get().mirror); });
            } else if (a_code == k.gridKey) {
                Task([] { Session::SetGrid(!Session::Get().grid); });
            } else if (a_code == k.fillKey) {
                Task([] { Session::SetFill(!Session::Get().fill); });
            } else if (a_code == k.newLayerKey) {
                Task([] { Session::NewLayer(); });
            } else if (a_code == k.layerDownKey) {
                Task([] { Session::SelectLayerBy(-1); });
            } else if (a_code == k.layerUpKey) {
                Task([] { Session::SelectLayerBy(1); });
            } else if (a_code == k.smallerKey) {
                Task(shift ? +[] { Session::MoreOpaque(-1); } : +[] { Session::Bigger(-1); });
            } else if (a_code == k.biggerKey) {
                Task(shift ? +[] { Session::MoreOpaque(1); } : +[] { Session::Bigger(1); });
            } else if (a_code == k.clearKey) {
                Task([] { Session::ClearLayer(); });
            } else {
                return false;
            }
            return true;
        }

        class Sink final : public RE::BSTEventSink<RE::InputEvent*>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
            {
                if (!a_event || !Dbf::OpenBook()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                for (auto* event = *a_event; event; event = event->next) {
                    const auto* button = event->AsButtonEvent();
                    if (!button) {
                        continue;
                    }
                    const auto raw = button->GetIDCode();
                    const auto code = event->GetDevice() == RE::INPUT_DEVICE::kKeyboard ? LayoutCode(raw) : raw;
                    if (event->GetDevice() == RE::INPUT_DEVICE::kMouse) {
                        if (code == 0 && button->IsUp()) {
                            Session::QueueRelease();
                        } else if ((code == kWheelUp || code == kWheelDown) && button->IsDown() && Session::Active() && !OverMenu()) {
                            // the wheel: the brush's size (the framework keeps it from turning pages)
                            const int dir = code == kWheelUp ? 1 : -1;
                            Task([dir] { Session::Bigger(dir); });
                        }
                        continue;
                    }
                    if (event->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                        continue;
                    }
                    if (Typing()) {
                        if (Settings::Get().debug) {
                            logger::info("Input: key 0x{:X} ignored (typing)", code);
                        }
                        continue;
                    }
                    if (code == Settings::Get().toggleKey) {
                        const bool on = !Session::KeyOn();
                        Task([on] { Session::SetKeyOn(on); });
                        continue;
                    }
                    if (Session::Active()) {
                        const bool taken = Key(code);
                        if (Settings::Get().debug) {
                            logger::info("Input: key 0x{:X}{}", code, taken ? "" : " (not a drawing key)");
                        }
                    } else if (Settings::Get().debug) {
                        logger::info("Input: key 0x{:X} ignored (drawing is off)", code);
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        Sink g_sink;
    }

    void Install()
    {
        if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
            input->AddEventSink<RE::InputEvent*>(&g_sink);
            logger::info("Input: drawing toggles with {}", KeyName(Settings::Get().toggleKey));
        } else {
            logger::error("Input: no input manager");
        }
    }

    std::uint32_t Logical(std::uint32_t a_code) { return LayoutCode(a_code); }

    std::string KeyName(std::uint32_t a_code)
    {
        switch (a_code) {
        case 0x01: return "Esc";
        case 0x0E: return "Backspace";
        case 0x0F: return "Tab";
        case 0x1A: return "[";
        case 0x1B: return "]";
        case 0x1C: return "Enter";
        case 0x33: return ",";
        case 0x34: return ".";
        case 0x39: return "Space";
        case 0xD3: return "Delete";
        default: break;
        }
        static constexpr const char* kRow1 = "1234567890";  // 0x02-0x0B
        static constexpr const char* kRow2 = "QWERTYUIOP";  // 0x10-0x19
        static constexpr const char* kRow3 = "ASDFGHJKL";   // 0x1E-0x26
        static constexpr const char* kRow4 = "ZXCVBNM";     // 0x2C-0x32
        if (a_code >= 0x02 && a_code <= 0x0B) {
            return std::string(1, kRow1[a_code - 0x02]);
        }
        if (a_code >= 0x10 && a_code <= 0x19) {
            return std::string(1, kRow2[a_code - 0x10]);
        }
        if (a_code >= 0x1E && a_code <= 0x26) {
            return std::string(1, kRow3[a_code - 0x1E]);
        }
        if (a_code >= 0x2C && a_code <= 0x32) {
            return std::string(1, kRow4[a_code - 0x2C]);
        }
        if (a_code >= 0x3B && a_code <= 0x44) {
            return std::format("F{}", a_code - 0x3A);
        }
        return std::format("Key {}", a_code);
    }
}
