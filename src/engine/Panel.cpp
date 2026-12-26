#include "engine/Panel.h"

#include <windows.h>

#include "ExtendedBookMenuAPI.h"
#include "Settings.h"
#include "engine/Brushes.h"
#include "engine/Input.h"
#include "engine/Model.h"
#include "engine/References.h"
#include "engine/Session.h"

namespace engine::Panel
{
    namespace
    {
        // a brush, drawn small (24 box): the tab's row
        constexpr const char* kIcon = "18,3 21,6 12,15 9,12 18,3|9,12 5,14 4,20 10,19 12,15";

        using Session::Tool;

        const char* ToolName(Tool a_tool)
        {
            switch (a_tool) {
            case Tool::kEraser: return "eraser";
            case Tool::kLine: return "line";
            case Tool::kRect: return "rect";
            case Tool::kEllipse: return "ellipse";
            case Tool::kPicker: return "picker";
            default: return "brush";
            }
        }

        std::optional<Tool> ToolFrom(const std::string& a_name)
        {
            if (a_name == "brush") return Tool::kBrush;
            if (a_name == "eraser") return Tool::kEraser;
            if (a_name == "line") return Tool::kLine;
            if (a_name == "rect") return Tool::kRect;
            if (a_name == "ellipse") return Tool::kEllipse;
            if (a_name == "picker") return Tool::kPicker;
            return std::nullopt;
        }

        void Set(RE::GFxMovie* a_movie, RE::GFxValue& a_obj, const char* a_name, const std::string& a_value)
        {
            RE::GFxValue v;
            a_movie->CreateString(&v, a_value.c_str());
            a_obj.SetMember(a_name, v);
        }
        void Set(RE::GFxValue& a_obj, const char* a_name, double a_value) { a_obj.SetMember(a_name, RE::GFxValue(a_value)); }
        void SetBool(RE::GFxValue& a_obj, const char* a_name, bool a_value) { a_obj.SetMember(a_name, RE::GFxValue(a_value)); }

        std::string Arg(const RE::GFxFunctionHandler::Params& a_params, std::uint32_t a_i)
        {
            if (a_i >= a_params.argCount) {
                return {};
            }
            const auto& v = a_params.args[a_i];
            if (v.IsString()) {
                return v.GetString();
            }
            if (v.IsNumber()) {
                return std::format("{}", v.GetNumber());
            }
            if (v.IsBool()) {
                return v.GetBool() ? "true" : "false";
            }
            return {};
        }

        double Num(const RE::GFxFunctionHandler::Params& a_params, std::uint32_t a_i, double a_default = 0)
        {
            if (a_i >= a_params.argCount) {
                return a_default;
            }
            const auto& v = a_params.args[a_i];
            if (v.IsNumber()) {
                return v.GetNumber();
            }
            if (v.IsBool()) {
                return v.GetBool() ? 1.0 : 0.0;
            }
            if (v.IsString()) {
                return std::atof(v.GetString());
            }
            return a_default;
        }

        bool Bool(const RE::GFxFunctionHandler::Params& a_params, std::uint32_t a_i) { return Num(a_params, a_i) != 0.0 || Arg(a_params, a_i) == "true"; }

        void BuildState(RE::GFxMovie* a_movie, RE::GFxValue& a_state)
        {
            a_movie->CreateObject(&a_state);
            const auto t = Session::Get();
            const auto book = Session::Book();
            const auto& k = Settings::Get();
            SetBool(a_state, "drawing", Session::Active());
            SetBool(a_state, "book", book != 0);
            Set(a_movie, a_state, "tool", ToolName(t.tool));
            Set(a_movie, a_state, "brush", t.brush);
            Set(a_state, "size", t.size);
            Set(a_state, "eraserSize", t.eraserSize);
            Set(a_state, "opacity", t.opacity);
            Set(a_state, "color", t.color);
            Set(a_state, "color2", t.color2);
            Set(a_state, "stab", t.stabilizer);
            SetBool(a_state, "mirror", t.mirror);
            SetBool(a_state, "grid", t.grid);
            SetBool(a_state, "fill", t.fill);
            SetBool(a_state, "canUndo", book && Model::CanUndo(book));
            SetBool(a_state, "canRedo", book && Model::CanRedo(book));
            Set(a_state, "rev", Session::Revision());
            const auto* brush = Brushes::Find(t.brush);
            Set(a_state, "minSize", brush ? brush->minSize : 0.5);
            Set(a_state, "maxSize", brush ? brush->maxSize : 120.0);
            RE::GFxValue brushes;
            Brushes::ToGFx(a_movie, brushes);
            a_state.SetMember("brushes", brushes);
            RE::GFxValue layers;
            a_movie->CreateArray(&layers);
            if (book) {
                for (const auto& l : Model::Layers(book)) {
                    RE::GFxValue o;
                    a_movie->CreateObject(&o);
                    Set(o, "id", l.id);
                    Set(a_movie, o, "name", l.name);
                    SetBool(o, "visible", l.visible);
                    Set(o, "opacity", l.opacity);
                    SetBool(o, "locked", l.locked);
                    layers.PushBack(o);
                }
                Set(a_state, "active", Model::ActiveLayer(book));
                // the reference picture: its name ("" none), opacity, which page of the spread (0 left, 1 right)
                const auto ref = References::For(book);
                Set(a_movie, a_state, "refName", ref ? ref->name : std::string());
                Set(a_state, "refOpacity", ref ? ref->opacity : 0.35);
                Set(a_state, "refSide", ref ? static_cast<double>(ref->page - Session::ShownPage()) : 0.0);
            }
            a_state.SetMember("layers", layers);
            RE::GFxValue keys;
            a_movie->CreateObject(&keys);
            const std::pair<const char*, std::uint32_t> names[] = { { "toggle", k.toggleKey }, { "brush", k.brushKey }, { "eraser", k.eraserKey },
                { "line", k.lineKey }, { "shape", k.shapeKey }, { "picker", k.pickerKey }, { "swap", k.swapKey }, { "mirror", k.mirrorKey },
                { "grid", k.gridKey }, { "fill", k.fillKey }, { "newLayer", k.newLayerKey }, { "smaller", k.smallerKey }, { "bigger", k.biggerKey },
                { "clear", k.clearKey } };
            for (const auto& [name, code] : names) {
                Set(a_movie, keys, name, Input::KeyName(code));
            }
            a_state.SetMember("keys", keys);
        }

        void Command(RE::GFxFunctionHandler::Params& a_params)
        {
            const auto cmd = Arg(a_params, 0);
            if (cmd == "log") {
                logger::info("swf: {}", Arg(a_params, 1));
                return;
            }
            if (cmd == "rev") {
                *a_params.retVal = RE::GFxValue(static_cast<double>(Session::Revision()));
                return;
            }
            if (cmd != "state" && Settings::Get().debug) {
                logger::info("Panel: {}({}{}{})", cmd, Arg(a_params, 1), a_params.argCount > 2 ? ", " : "", Arg(a_params, 2));
            }
            if (cmd == "state") {
                // fall through to the state below
            } else if (cmd == "tool") {
                if (const auto tool = ToolFrom(Arg(a_params, 1))) {
                    Session::SetTool(*tool);
                }
            } else if (cmd == "brush") {
                Session::SetBrush(Arg(a_params, 1));
            } else if (cmd == "size") {
                Session::SetSize(static_cast<float>(Num(a_params, 1, 3)));
            } else if (cmd == "opacity") {
                Session::SetOpacity(static_cast<float>(Num(a_params, 1, 1)));
            } else if (cmd == "color") {
                Session::SetColor(static_cast<std::uint32_t>(Num(a_params, 1)));
            } else if (cmd == "swap") {
                Session::SwapColors();
            } else if (cmd == "stab") {
                Session::SetStabilizer(static_cast<float>(Num(a_params, 1)));
            } else if (cmd == "mirror") {
                Session::SetMirror(Bool(a_params, 1));
            } else if (cmd == "grid") {
                Session::SetGrid(Bool(a_params, 1));
            } else if (cmd == "fill") {
                Session::SetFill(Bool(a_params, 1));
            } else if (cmd == "undo") {
                Session::Undo();
            } else if (cmd == "redo") {
                Session::Redo();
            } else if (cmd == "clear") {
                Session::ClearLayer();
            } else if (cmd == "layerAdd") {
                Session::NewLayer();
            } else if (cmd == "layerDelete") {
                Session::DeleteLayer();
            } else if (cmd == "layerMove") {
                Session::MoveLayer(static_cast<int>(Num(a_params, 1)));
            } else if (cmd == "layerSelect") {
                Session::SelectLayer(static_cast<std::uint32_t>(Num(a_params, 1)));
            } else if (cmd == "layerVisible") {
                Session::SetLayerVisible(static_cast<std::uint32_t>(Num(a_params, 1)), Bool(a_params, 2));
            } else if (cmd == "layerOpacity") {
                Session::SetLayerOpacity(static_cast<std::uint32_t>(Num(a_params, 1)), static_cast<float>(Num(a_params, 2, 1)));
            } else if (cmd == "layerLock") {
                Session::SetLayerLocked(static_cast<std::uint32_t>(Num(a_params, 1)), Bool(a_params, 2));
            } else if (cmd == "refNext") {
                Session::StepReference(1);
            } else if (cmd == "refPrev") {
                Session::StepReference(-1);
            } else if (cmd == "refHere") {
                Session::ReferenceHere();
            } else if (cmd == "refOpacity") {
                Session::SetReferenceOpacity(static_cast<float>(Num(a_params, 1, 0.35)));
            } else if (cmd == "refOff") {
                Session::ReferenceOff();
            } else if (cmd == "reloadBrushes") {
                Session::ReloadBrushes();
            } else if (cmd == "toggle") {
                Session::SetKeyOn(!Session::KeyOn());
            } else {
                logger::warn("Panel: unknown command '{}'", cmd);
            }
            RE::GFxValue state;
            BuildState(a_params.movie, state);
            *a_params.retVal = state;
        }

        class CallHandler final : public RE::GFxFunctionHandler
        {
        public:
            void Call(Params& a_params) override
            {
                if (a_params.argCount < 1 || !a_params.args[0].IsString()) {
                    return;
                }
                Command(a_params);
            }
        };

        CallHandler g_call;

        bool RegisterScaleform(RE::GFxMovieView* a_view, RE::GFxValue* a_root)
        {
            if (!a_view || !a_root) {
                return false;
            }
            RE::GFxValue fn;
            a_view->CreateFunction(&fn, &g_call);
            a_root->SetMember("Call", fn);
            return true;
        }

        void OnTab(bool a_active, void*)
        {
            Session::SetPanelOpen(a_active);
        }
    }

    void Install()
    {
        if (auto* scaleform = SKSE::GetScaleformInterface()) {
            scaleform->Register(RegisterScaleform, "Sketching");
            logger::info("Panel: skse.plugins.Sketching.Call registered");
        }
    }

    void RegisterTab()
    {
        const auto module = GetModuleHandleW(L"ExtendedBookMenu.dll");
        const auto add = module ? reinterpret_cast<EBM_RegisterTab_t>(GetProcAddress(module, "EBM_RegisterTab")) : nullptr;
        if (!add) {
            logger::info("Panel: Extended Book Menu (with tabs for other mods) not found: drawing is turned on with {} and the keys only",
                Input::KeyName(Settings::Get().toggleKey));
            return;
        }
        EBM_TabInfo info{};
        info.size = sizeof(EBM_TabInfo);
        info.id = "sketch";
        info.title = "Sketch";
        info.subtitle = "Draw on the pages";
        info.icon = kIcon;
        info.swf = "Sketching/SketchPanel.swf";
        info.onActive = OnTab;
        info.user = nullptr;
        logger::info("Panel: Extended Book Menu tab {}", add(&info) ? "added" : "REFUSED");
    }
}
