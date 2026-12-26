#include "engine/Page.h"

#include "engine/Brushes.h"
#include "engine/References.h"

namespace engine::Page
{
    namespace
    {
        constexpr const char* kSwf = "Sketching/SketchPage.swf";  // under Data/Interface
        constexpr const char* kHolder = "_root.sketching";
        constexpr int         kDepth = 9870;

        RE::GFxMovieView* g_injectedInto{ nullptr };
        bool              g_ready{ false };
        float             g_waited{ 0 };
        bool              g_warned{ false };

        RE::GFxMovieView* Movie()
        {
            auto* ui = RE::UI::GetSingleton();
            if (!ui) {
                return nullptr;
            }
            const auto menu = ui->GetMenu<RE::BookMenu>();
            return menu ? menu->GetRuntimeData().book.get() : nullptr;
        }

        bool Call(const char* a_name, RE::GFxValue* a_args = nullptr, std::uint32_t a_count = 0, RE::GFxValue* a_result = nullptr)
        {
            auto* movie = Movie();
            if (!movie || !g_ready) {
                return false;
            }
            RE::GFxValue holder;
            if (!movie->GetVariable(&holder, kHolder) || !holder.IsObject()) {
                g_ready = false;  // gone (the movie was rebuilt): loaded again
                g_injectedInto = nullptr;
                return false;
            }
            RE::GFxValue ignored;
            return holder.Invoke(a_name, a_result ? a_result : &ignored, a_args, a_count);
        }

        void Inject(RE::GFxMovieView* a_movie)
        {
            g_injectedInto = a_movie;
            g_ready = false;
            g_waited = 0;
            RE::GFxValue root;
            if (!a_movie->GetVariable(&root, "_root") || !root.IsObject()) {
                logger::warn("Page: the page movie has no _root");
                return;
            }
            RE::GFxValue args[2];
            args[0].SetString("sketching");
            args[1].SetNumber(kDepth);
            RE::GFxValue holder;
            if (!root.Invoke("createEmptyMovieClip", &holder, args, 2) || !holder.IsObject()) {
                logger::warn("Page: no clip made on the page movie");
                return;
            }
            RE::GFxValue path, result;
            path.SetString(kSwf);
            const bool ok = holder.Invoke("loadMovie", &result, &path, 1);
            logger::info("Page: loading Interface/{} into the page movie ({})", kSwf, ok ? "requested" : "FAILED");
        }

        // the image loader learns a picture (as Dynamic Book Framework's Flash::PreloadImage does):
        // BookMenu::PreloadImagesFromText (AE 51055, SE 50124), for as long as the book is open
        void Preload(const std::string& a_src)
        {
            auto* ui = RE::UI::GetSingleton();
            if (!ui || a_src.empty() || REL::Module::IsVR()) {
                return;
            }
            const auto menu = ui->GetMenu<RE::BookMenu>();
            if (!menu) {
                return;
            }
            static const REL::Relocation<std::uintptr_t> fn{ REL::ID(REL::Module::IsAE() ? 51055u : 50124u) };
            static const bool looksRight = [] {
                const auto* code = reinterpret_cast<const std::uint8_t*>(fn.address());
                const bool  ok = code[0] == 0x45 && code[1] == 0x85 && code[2] == 0xC0;  // test r8d, r8d
                if (!ok) {
                    logger::warn("Page: the game's image preloader was not recognised in this game version: image brushes are off");
                }
                return ok;
            }();
            if (!looksRight) {
                return;
            }
            std::string tag = a_src.find('\'') == std::string::npos ? "<img src='" + a_src + "'>" : "<img src=\"" + a_src + "\">";
            using func_t = void(RE::BookMenu*, char*, std::uint32_t);
            static REL::Relocation<func_t> preload{ fn.address() };
            preload(menu.get(), tag.data(), static_cast<std::uint32_t>(tag.size()));
        }

        void PushStroke(RE::GFxMovie* a_movie, RE::GFxValue& a_out, const Model::Stroke& a_stroke, bool a_points = true)
        {
            a_movie->CreateObject(&a_out);
            RE::GFxValue v;
            a_movie->CreateString(&v, a_stroke.brush.c_str());
            a_out.SetMember("b", v);
            a_out.SetMember("c", RE::GFxValue(static_cast<double>(a_stroke.color)));
            a_out.SetMember("s", RE::GFxValue(static_cast<double>(a_stroke.size)));
            a_out.SetMember("o", RE::GFxValue(static_cast<double>(a_stroke.opacity)));
            a_out.SetMember("k", RE::GFxValue(static_cast<double>(a_stroke.kind)));
            a_out.SetMember("f", RE::GFxValue(a_stroke.fill));
            a_out.SetMember("seed", RE::GFxValue(static_cast<double>(a_stroke.seed)));
            a_out.SetMember("l", RE::GFxValue(static_cast<double>(a_stroke.layer)));
            RE::GFxValue pts;
            a_movie->CreateArray(&pts);
            if (a_points) {
                for (const auto& p : a_stroke.points) {
                    pts.PushBack(RE::GFxValue(static_cast<double>(p.x)));
                    pts.PushBack(RE::GFxValue(static_cast<double>(p.y)));
                    pts.PushBack(RE::GFxValue(static_cast<double>(p.w)));
                }
            }
            a_out.SetMember("p", pts);
        }
    }

    void Reset()
    {
        g_injectedInto = nullptr;
        g_ready = false;
        g_warned = false;
    }

    bool Update()
    {
        auto* movie = Movie();
        if (!movie) {
            return false;
        }
        if (movie != g_injectedInto) {
            Inject(movie);
            return false;
        }
        if (!g_ready) {
            RE::GFxValue ready;
            if (movie->GetVariable(&ready, "_root.sketching.ready") && ready.IsBool() && ready.GetBool()) {
                g_ready = true;
                logger::info("Page: SketchPage.swf is ready");
                SendBrushes();
            } else if ((g_waited += 1.0f / 60.0f) > 5.0f && !g_warned) {
                g_warned = true;
                logger::error("Page: Interface/{} has not started after a few seconds: is it installed (build-swf.cmd)?", kSwf);
            }
        }
        return g_ready;
    }

    bool Ready() { return g_ready; }

    bool Tokens(float& a_w, float& a_h, std::array<std::string, 4>& a_tokens)
    {
        RE::GFxValue result;
        if (!Call("Tokens", nullptr, 0, &result) || !result.IsArray() || result.GetArraySize() < 6) {
            return false;
        }
        RE::GFxValue v;
        result.GetElement(0, &v);
        a_w = v.IsNumber() ? static_cast<float>(v.GetNumber()) : 0.0f;
        result.GetElement(1, &v);
        a_h = v.IsNumber() ? static_cast<float>(v.GetNumber()) : 0.0f;
        for (std::uint32_t i = 0; i < 4; ++i) {
            result.GetElement(2 + i, &v);
            a_tokens[i] = v.IsString() ? v.GetString() : "";
        }
        return true;
    }

    void SendBrushes()
    {
        auto* movie = Movie();
        if (!movie) {
            return;
        }
        for (const auto& b : Brushes::All()) {
            if (b.kind == "image") {
                Preload(Brushes::ImageSrc(b));
            }
        }
        RE::GFxValue list;
        Brushes::ToGFx(movie, list);
        Call("SetBrushes", &list, 1);
    }

    void Render(int a_slot, RE::FormID a_book, int a_page, const std::string& a_token)
    {
        auto* movie = Movie();
        if (!movie) {
            return;
        }
        RE::GFxValue args[4];
        args[0].SetNumber(a_slot);
        movie->CreateArray(&args[1]);
        for (const auto& l : Model::Layers(a_book)) {
            RE::GFxValue o;
            movie->CreateObject(&o);
            o.SetMember("id", RE::GFxValue(static_cast<double>(l.id)));
            o.SetMember("v", RE::GFxValue(l.visible));
            o.SetMember("o", RE::GFxValue(static_cast<double>(l.opacity)));
            args[1].PushBack(o);
        }
        movie->CreateArray(&args[2]);
        const auto strokes = Model::PageStrokes(a_book, a_page);
        for (const auto& s : strokes) {
            RE::GFxValue o;
            PushStroke(movie, o, s);
            args[2].PushBack(o);
        }
        movie->CreateString(&args[3], a_token.c_str());
        // a reference picture on this page: under the drawing
        RE::GFxValue ref;
        if (const auto shown = References::For(a_book); shown && shown->page == a_page) {
            Preload(shown->src);
            movie->CreateObject(&ref);
            RE::GFxValue src;
            movie->CreateString(&src, shown->src.c_str());
            ref.SetMember("src", src);
            ref.SetMember("o", RE::GFxValue(static_cast<double>(shown->opacity)));
        }
        RE::GFxValue all[5] = { args[0], args[1], args[2], args[3], ref };
        Call("Render", all, 5);
    }

    void Append(int a_slot, const Model::Stroke& a_stroke, const std::string& a_token)
    {
        auto* movie = Movie();
        if (!movie) {
            return;
        }
        RE::GFxValue args[3];
        args[0].SetNumber(a_slot);
        PushStroke(movie, args[1], a_stroke);
        movie->CreateString(&args[2], a_token.c_str());
        Call("Append", args, 3);
    }

    void Clear(int a_slot)
    {
        RE::GFxValue arg;
        arg.SetNumber(a_slot);
        Call("ClearSlot", &arg, 1);
    }

    void LiveBegin(int a_slot, const Model::Stroke& a_spec, bool a_mirror)
    {
        auto* movie = Movie();
        if (!movie) {
            return;
        }
        RE::GFxValue args[3];
        args[0].SetNumber(a_slot);
        PushStroke(movie, args[1], a_spec, false);
        args[2].SetBoolean(a_mirror);
        Call("LiveBegin", args, 3);
    }

    void LiveAdd(const std::vector<Model::Point>& a_points)
    {
        auto* movie = Movie();
        if (!movie || a_points.empty()) {
            return;
        }
        RE::GFxValue pts;
        movie->CreateArray(&pts);
        for (const auto& p : a_points) {
            pts.PushBack(RE::GFxValue(static_cast<double>(p.x)));
            pts.PushBack(RE::GFxValue(static_cast<double>(p.y)));
            pts.PushBack(RE::GFxValue(static_cast<double>(p.w)));
        }
        Call("LiveAdd", &pts, 1);
    }

    void LiveShape(int a_slot, const Model::Stroke& a_stroke, bool a_mirror)
    {
        auto* movie = Movie();
        if (!movie) {
            return;
        }
        RE::GFxValue args[3];
        args[0].SetNumber(a_slot);
        PushStroke(movie, args[1], a_stroke);
        args[2].SetBoolean(a_mirror);
        Call("LiveShape", args, 3);
    }

    void LiveEnd() { Call("LiveEnd"); }

    void Hover(int a_slot, float a_x, float a_y, float a_radius, int a_style)
    {
        RE::GFxValue args[5];
        args[0].SetNumber(a_slot);
        args[1].SetNumber(a_x);
        args[2].SetNumber(a_y);
        args[3].SetNumber(a_radius);
        args[4].SetNumber(a_style);
        Call("Hover", args, 5);
    }

    bool ToPage(int a_slot, float a_fx, float a_fy, float& a_x, float& a_y)
    {
        auto* movie = Movie();
        if (!g_ready || !movie) {
            return false;
        }
        // the stage's visible rectangle: what the game shows on the page image
        auto       vr = movie->GetVisibleFrameRect();
        const auto* def = movie->GetMovieDef();
        const float stageW = def ? def->GetWidth() : 0.0f;
        if (stageW > 0.0f && vr.right - vr.left > stageW * 8.0f) {
            vr.left /= 20.0f;  // in twips
            vr.top /= 20.0f;
            vr.right /= 20.0f;
            vr.bottom /= 20.0f;
        }
        RE::GFxValue args[7];
        args[0].SetNumber(a_slot);
        args[1].SetNumber(a_fx);
        args[2].SetNumber(a_fy);
        args[3].SetNumber(vr.left);
        args[4].SetNumber(vr.top);
        args[5].SetNumber(vr.right - vr.left);
        args[6].SetNumber(vr.bottom - vr.top);
        RE::GFxValue result;
        const bool   called = Call("ToPage", args, 7, &result);
        static bool  logged = false;
        if (!logged) {
            logged = true;
            logger::info("Page: visible stage {:.1f},{:.1f} {:.1f}x{:.1f} (movie {:.0f} wide); point mapping {}", vr.left, vr.top, vr.right - vr.left, vr.bottom - vr.top, stageW,
                called && result.IsArray() ? "from the page movie" : "NOT AVAILABLE (old swf?): text-area fractions used");
        }
        if (!called || !result.IsArray() || result.GetArraySize() < 2) {
            return false;
        }
        RE::GFxValue x, y;
        if (!result.GetElement(0, &x) || !result.GetElement(1, &y) || !x.IsNumber() || !y.IsNumber()) {
            return false;
        }
        a_x = static_cast<float>(x.GetNumber());
        a_y = static_cast<float>(y.GetNumber());
        return std::isfinite(a_x) && std::isfinite(a_y);
    }

    void Guides(bool a_on, bool a_grid, bool a_mirror)
    {
        RE::GFxValue args[3];
        args[0].SetBoolean(a_on);
        args[1].SetBoolean(a_grid);
        args[2].SetBoolean(a_mirror);
        Call("Guides", args, 3);
    }
}
