#include "engine/Session.h"

#include "Settings.h"
#include "engine/Brushes.h"
#include "engine/Dbf.h"
#include "engine/Model.h"
#include "engine/Page.h"
#include "engine/References.h"

namespace engine::Session
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        std::atomic<bool>          g_panelOpen{ false };
        std::atomic<bool>          g_keyOn{ false };
        std::atomic<bool>          g_pressing{ false };
        std::atomic<std::uint32_t> g_revision{ 1 };

        std::mutex g_toolLock;
        Tools      g_tools;
        bool       g_toolsReady{ false };
        std::map<std::string, std::pair<float, float>> g_brushMemory;  // brush -> its last size, opacity

        RE::FormID g_book{ 0 };
        float      g_w{ 300 }, g_h{ 475 };  // the text area (page pixels)
        bool       g_wasActive{ false };
        bool       g_guidesShown{ false }, g_guidesGrid{ false }, g_guidesMirror{ false };
        int        g_hoverSlot{ -2 };
        float      g_hoverX{ 0 }, g_hoverY{ 0 }, g_hoverR{ 0 };
        int        g_hoverStyle{ -1 };
        int        g_pointedPage{ -1 };  // the page last under the cursor (a reference goes there)

        // the stroke being drawn
        enum class Mode
        {
            kNone,
            kPath,
            kShape,
            kErase,
        };
        struct Drawing
        {
            Mode               mode{ Mode::kNone };
            int                slot{ -1 };
            int                page{ -1 };
            Model::Stroke      stroke;    // its look (and the points so far)
            Model::Point       smooth;    // where the stabilized line is
            Model::Point       last;      // the last point taken
            Model::Point       raw;       // the cursor
            Model::Point       start;     // shapes, straight lines: the first corner
            Clock::time_point  lastTime;
            bool               shift{ false };
        };
        Drawing g_drawing;

        std::mutex                                      g_listenerLock;
        std::vector<std::pair<SKETCH_API::Listener, void*>> g_listeners;

        struct Hit
        {
            int   slot{ -1 };
            int   page{ -1 };
            float x{ 0 }, y{ 0 };
        };

        std::optional<Hit> PickCursor()
        {
            auto* api = Dbf::Api();
            DBF_API::PagePoint point;
            if (!api || !api->PickPage(-1.0f, -1.0f, &point) || point.slot < 0) {
                return std::nullopt;
            }
            Hit hit;
            hit.slot = point.slot;
            hit.page = api->PageForSlot(point.slot);
            // where the page movie puts that point on the slot (falls back to the text area's fractions)
            if (!Page::ToPage(point.slot, point.fx, point.fy, hit.x, hit.y)) {
                hit.x = point.fx;
                hit.y = point.fy;
            }
            if (hit.page < 0) {
                return std::nullopt;  // a slot that shows no page of the book (an add-on's note)
            }
            g_pointedPage = hit.page;
            return hit;
        }

        bool KeyDown(std::uint32_t a_a, std::uint32_t a_b)
        {
            auto* input = RE::BSInputDeviceManager::GetSingleton();
            auto* keyboard = input ? input->GetKeyboard() : nullptr;
            return keyboard && (keyboard->IsPressed(a_a) || keyboard->IsPressed(a_b));
        }
        bool CtrlDown() { return KeyDown(0x1D, 0x9D); }
        bool AltDown() { return KeyDown(0x38, 0xB8); }

        std::string Token(RE::FormID a_book, int a_page)
        {
            auto token = std::format("{:08X}:{}:{}", a_book, a_page, Model::PageRevision(a_book, a_page));
            if (const auto ref = References::For(a_book); ref && ref->page == a_page) {
                token += std::format(":r{}", References::Revision());  // drawn again when the reference changes
            }
            return token;
        }

        void Bump() { ++g_revision; }

        void EnsureTools()
        {
            if (g_toolsReady) {
                return;
            }
            const auto& b = Brushes::Default();
            g_tools.brush = b.id;
            g_tools.size = b.size;
            g_tools.opacity = b.opacity;
            g_tools.stabilizer = Settings::Get().stabilizer;
            g_tools.eraserSize = Settings::Get().eraserSize;
            g_toolsReady = true;
        }

        const Brushes::Brush& CurrentBrush()
        {
            const auto* b = Brushes::Find(g_tools.brush);
            return b ? *b : Brushes::Default();
        }

        // the look of a new stroke: the tools now
        Model::Stroke Spec()
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            Model::Stroke s;
            s.brush = CurrentBrush().id;
            s.color = g_tools.color;
            s.size = g_tools.size;
            s.opacity = g_tools.opacity;
            s.fill = g_tools.fill;
            s.layer = Model::ActiveLayer(g_book);
            static std::uint32_t seed = static_cast<std::uint32_t>(Clock::now().time_since_epoch().count());
            seed = seed * 1664525u + 1013904223u;
            s.seed = (seed >> 8) | 1u;
            return s;
        }

        float Px(const Model::Point& a, const Model::Point& b)
        {
            const float dx = (a.x - b.x) * g_w, dy = (a.y - b.y) * g_h;
            return std::sqrt(dx * dx + dy * dy);
        }

        // fewer points where they add nothing (Douglas-Peucker, a_tolerance page pixels)
        void Simplify(std::vector<Model::Point>& a_points, float a_tolerance)
        {
            if (a_points.size() < 3) {
                return;
            }
            std::vector<bool> keep(a_points.size(), false);
            keep.front() = keep.back() = true;
            std::vector<std::pair<std::size_t, std::size_t>> stack{ { 0, a_points.size() - 1 } };
            while (!stack.empty()) {
                const auto [a, b] = stack.back();
                stack.pop_back();
                float       worst = 0;
                std::size_t at = 0;
                const auto& A = a_points[a];
                const auto& B = a_points[b];
                for (std::size_t i = a + 1; i < b; ++i) {
                    const auto& P = a_points[i];
                    const float ax = A.x * g_w, ay = A.y * g_h, bx = B.x * g_w, by = B.y * g_h, px = P.x * g_w, py = P.y * g_h;
                    const float dx = bx - ax, dy = by - ay;
                    const float len = dx * dx + dy * dy;
                    float       t = len > 0 ? ((px - ax) * dx + (py - ay) * dy) / len : 0;
                    t = std::clamp(t, 0.0f, 1.0f);
                    const float ex = ax + t * dx - px, ey = ay + t * dy - py;
                    float       d = std::sqrt(ex * ex + ey * ey);
                    d = std::max(d, std::abs(P.w - (A.w + (B.w - A.w) * t)) * 4.0f);  // the width changes count too
                    if (d > worst) {
                        worst = d;
                        at = i;
                    }
                }
                if (worst > a_tolerance && at > 0) {
                    keep[at] = true;
                    stack.push_back({ a, at });
                    stack.push_back({ at, b });
                }
            }
            std::vector<Model::Point> out;
            for (std::size_t i = 0; i < a_points.size(); ++i) {
                if (keep[i]) {
                    out.push_back(a_points[i]);
                }
            }
            a_points = std::move(out);
        }

        Model::Stroke Mirrored(const Model::Stroke& a_stroke)
        {
            auto m = a_stroke;
            for (auto& p : m.points) {
                p.x = 1.0f - p.x;
            }
            return m;
        }

        // Ctrl: lines at steps of 15 degrees, squares, circles
        Model::Point Constrain(const Model::Point& a_start, Model::Point a_end, Mode a_mode, Session::Tool a_tool)
        {
            const float dx = (a_end.x - a_start.x) * g_w, dy = (a_end.y - a_start.y) * g_h;
            if (a_mode == Mode::kShape && (a_tool == Tool::kRect || a_tool == Tool::kEllipse)) {
                const float side = std::max(std::abs(dx), std::abs(dy));
                a_end.x = a_start.x + std::copysign(side, dx) / g_w;
                a_end.y = a_start.y + std::copysign(side, dy) / g_h;
                return a_end;
            }
            const float len = std::sqrt(dx * dx + dy * dy);
            const float step = std::numbers::pi_v<float> / 12.0f;
            const float angle = std::round(std::atan2(dy, dx) / step) * step;
            a_end.x = a_start.x + std::cos(angle) * len / g_w;
            a_end.y = a_start.y + std::sin(angle) * len / g_h;
            return a_end;
        }

        // the pages shown, brought in step with the drawings
        void Sync()
        {
            auto* api = Dbf::Api();
            std::array<std::string, 4> tokens;
            float                      w = 0, h = 0;
            if (!api || !Page::Tokens(w, h, tokens)) {
                return;
            }
            if (w > 1 && h > 1) {
                g_w = w;
                g_h = h;
            }
            for (int slot = 0; slot < 4; ++slot) {
                const int page = api->PageForSlot(slot);
                if (page < 0) {
                    if (!tokens[slot].empty() && tokens[slot] != "-") {
                        Page::Clear(slot);
                    }
                    continue;
                }
                const auto want = Token(g_book, page);
                if (tokens[slot] != want) {
                    Page::Render(slot, g_book, page, want);
                }
            }
        }

        void RenderPage(int a_page)
        {
            auto* api = Dbf::Api();
            if (!api || !Page::Ready()) {
                return;
            }
            for (int slot = 0; slot < 4; ++slot) {
                const int page = api->PageForSlot(slot);
                if (page >= 0 && (a_page < 0 || page == a_page)) {
                    Page::Render(slot, g_book, page, Token(g_book, page));
                }
            }
        }

        void UpdateHover()
        {
            int   slot = -1;
            float x = 0, y = 0, r = 0;
            int   style = 0;
            if (Active() && g_drawing.mode == Mode::kNone) {
                if (const auto hit = PickCursor()) {
                    std::scoped_lock lock(g_toolLock);
                    EnsureTools();
                    slot = hit->slot;
                    x = hit->x;
                    y = hit->y;
                    const bool picker = g_tools.tool == Tool::kPicker || AltDown();
                    style = picker ? 2 : g_tools.tool == Tool::kEraser ? 1 : 0;
                    r = style == 1 ? g_tools.eraserSize * 0.5f : style == 2 ? 3.0f : std::max(1.0f, g_tools.size * 0.5f);
                }
            } else if (g_drawing.mode == Mode::kErase) {
                std::scoped_lock lock(g_toolLock);
                slot = g_drawing.slot;
                x = g_drawing.raw.x;
                y = g_drawing.raw.y;
                r = g_tools.eraserSize * 0.5f;
                style = 1;
            }
            if (slot == g_hoverSlot && std::abs(x - g_hoverX) < 1e-4f && std::abs(y - g_hoverY) < 1e-4f && r == g_hoverR && style == g_hoverStyle) {
                return;
            }
            g_hoverSlot = slot;
            g_hoverX = x;
            g_hoverY = y;
            g_hoverR = r;
            g_hoverStyle = style;
            Page::Hover(slot, x, y, r, style);
        }

        // --- the stroke --------------------------------------------------------------------------
        void Press()
        {
            if (!Active() || !g_book || g_drawing.mode != Mode::kNone) {
                return;
            }
            const auto hit = PickCursor();
            if (!hit) {
                g_pressing = false;
                return;
            }
            Tool tool;
            float eraser;
            {
                std::scoped_lock lock(g_toolLock);
                EnsureTools();
                tool = g_tools.tool;
                eraser = g_tools.eraserSize;
            }
            const Model::Point at{ hit->x, hit->y, 1.0f };
            if (tool == Tool::kPicker || AltDown()) {
                if (const auto color = Model::ColorAt(g_book, hit->page, at, 6.0f, g_w, g_h)) {
                    SetColor(*color);
                    logger::info("Picker: colour {:06X}", *color);
                }
                g_pressing = false;
                return;
            }
            const auto active = Model::ActiveLayer(g_book);
            for (const auto& l : Model::Layers(g_book)) {
                if (l.id == active && (l.locked || !l.visible)) {
                    logger::info("Draw: layer '{}' is {}", l.name, l.locked ? "locked" : "hidden");
                    g_pressing = false;
                    return;
                }
            }
            g_drawing = Drawing{};
            g_drawing.slot = hit->slot;
            g_drawing.page = hit->page;
            g_drawing.raw = g_drawing.smooth = g_drawing.last = g_drawing.start = at;
            g_drawing.lastTime = Clock::now();
            g_drawing.shift = CtrlDown();  // Ctrl: straight (Shift+click is Side Notes')
            if (tool == Tool::kEraser) {
                g_drawing.mode = Mode::kErase;
                Model::BeginChange(g_book, hit->page);
                if (Model::Erase(g_book, hit->page, active, at, at, eraser * 0.5f, g_w, g_h)) {
                    Page::Render(hit->slot, g_book, hit->page, Token(g_book, hit->page));
                }
                return;
            }
            g_drawing.stroke = Spec();
            const bool mirror = Get().mirror;
            if (tool == Tool::kBrush && !g_drawing.shift) {
                g_drawing.mode = Mode::kPath;
                g_drawing.stroke.kind = Model::Kind::kPath;
                g_drawing.stroke.points.push_back(at);
                Page::LiveBegin(hit->slot, g_drawing.stroke, mirror);
                Page::LiveAdd({ at });
            } else {
                g_drawing.mode = Mode::kShape;
                g_drawing.stroke.kind = tool == Tool::kRect ? Model::Kind::kRect : tool == Tool::kEllipse ? Model::Kind::kEllipse : Model::Kind::kLine;
                g_drawing.stroke.points = { at, at };
                Page::LiveShape(hit->slot, g_drawing.stroke, mirror);
            }
        }

        void Drag()
        {
            if (g_drawing.mode == Mode::kNone) {
                return;
            }
            const auto hit = PickCursor();
            if (!hit || hit->slot != g_drawing.slot) {
                return;  // off the page: the stroke waits there
            }
            const Model::Point raw{ hit->x, hit->y, 1.0f };
            g_drawing.raw = raw;
            Tools tools = Get();
            switch (g_drawing.mode) {
            case Mode::kErase:
                if (Px(raw, g_drawing.last) >= 1.0f) {
                    const auto layer = Model::ActiveLayer(g_book);
                    if (Model::Erase(g_book, g_drawing.page, layer, g_drawing.last, raw, tools.eraserSize * 0.5f, g_w, g_h)) {
                        Page::Render(g_drawing.slot, g_book, g_drawing.page, Token(g_book, g_drawing.page));
                    }
                    g_drawing.last = raw;
                }
                break;
            case Mode::kShape:
                {
                    auto end = raw;
                    // Ctrl with the shape tools: 15-degree lines, squares, circles. A straight line drawn
                    // with the brush (Ctrl held) follows the cursor freely, as the line tool does.
                    if (CtrlDown() && !(g_drawing.shift && g_drawing.stroke.kind == Model::Kind::kLine && Get().tool == Tool::kBrush)) {
                        const auto tool = g_drawing.stroke.kind == Model::Kind::kRect ? Tool::kRect : g_drawing.stroke.kind == Model::Kind::kEllipse ? Tool::kEllipse : Tool::kLine;
                        end = Constrain(g_drawing.start, end, Mode::kShape, tool);
                    }
                    g_drawing.stroke.points = { g_drawing.start, end };
                    Page::LiveShape(g_drawing.slot, g_drawing.stroke, tools.mirror);
                }
                break;
            case Mode::kPath:
                {
                    // the stabilizer: the line goes part of the way to the cursor each frame
                    const float k = std::clamp(tools.stabilizer, 0.0f, 0.95f);
                    g_drawing.smooth.x += (raw.x - g_drawing.smooth.x) * (1.0f - k);
                    g_drawing.smooth.y += (raw.y - g_drawing.smooth.y) * (1.0f - k);
                    const float dist = Px(g_drawing.smooth, g_drawing.last);
                    if (dist < 0.6f) {
                        break;
                    }
                    const auto  now = Clock::now();
                    const float dt = std::max(0.001f, std::chrono::duration<float>(now - g_drawing.lastTime).count());
                    const float speed = dist / dt;  // page pixels per second
                    const auto& brush = CurrentBrush();
                    const float w = std::clamp(1.1f - brush.thin * speed / 700.0f, 0.25f, 1.15f);
                    Model::Point p{ g_drawing.smooth.x, g_drawing.smooth.y, w };
                    // the width eases (no jumps from one frame to the next)
                    p.w = g_drawing.last.w + (p.w - g_drawing.last.w) * 0.5f;
                    g_drawing.stroke.points.push_back(p);
                    g_drawing.last = p;
                    g_drawing.lastTime = now;
                    Page::LiveAdd({ p });
                }
                break;
            default:
                break;
            }
        }

        void Release()
        {
            const auto mode = g_drawing.mode;
            if (mode == Mode::kNone) {
                return;
            }
            const int  page = g_drawing.page;
            const int  slot = g_drawing.slot;
            const bool mirror = Get().mirror;
            g_drawing.mode = Mode::kNone;
            if (mode == Mode::kErase) {
                Model::EndChange(g_book);
                Notify(SKETCH_API::Event::kStrokesErased, g_book, page);
                Bump();
                return;
            }
            auto stroke = std::move(g_drawing.stroke);
            if (mode == Mode::kPath) {
                // the line catches up with the cursor (the stabilizer left it behind)
                const auto& raw = g_drawing.raw;
                const float gap = Px(raw, g_drawing.last);
                if (gap > 0.6f) {
                    const int n = std::clamp(static_cast<int>(gap / 2.0f), 1, 12);
                    for (int i = 1; i <= n; ++i) {
                        const float t = static_cast<float>(i) / static_cast<float>(n);
                        stroke.points.push_back({ g_drawing.last.x + (raw.x - g_drawing.last.x) * t, g_drawing.last.y + (raw.y - g_drawing.last.y) * t,
                            g_drawing.last.w });
                    }
                }
                Simplify(stroke.points, 0.25f);
                if (stroke.points.size() == 1) {
                    auto p = stroke.points.front();
                    p.x += 0.2f / g_w;
                    stroke.points.push_back(p);  // a dot
                }
            } else if (stroke.points.size() == 2 && Px(stroke.points[0], stroke.points[1]) < 1.0f) {
                Page::LiveEnd();
                return;  // a shape with no size
            }
            Page::LiveEnd();
            Model::BeginChange(g_book, page);
            const auto id = Model::AddStroke(g_book, page, stroke);
            std::uint32_t mirrorId = 0;
            if (mirror) {
                mirrorId = Model::AddStroke(g_book, page, Mirrored(stroke));
            }
            Model::EndChange(g_book);
            // drawn on the page as it is (no full redraw): the stroke as saved, with its id and layer
            const auto strokes = Model::PageStrokes(g_book, page);
            const auto token = Token(g_book, page);
            for (const auto& s : strokes) {
                if (s.id == id || (mirrorId && s.id == mirrorId)) {
                    Page::Append(slot, s, token);
                }
            }
            if (Settings::Get().debug) {
                logger::info("Draw: stroke {} on page {} ({} points, {} {:.1f}){}", id, page + 1, stroke.points.size(), stroke.brush, stroke.size,
                    mirror ? " and its mirror" : "");
            }
            Notify(SKETCH_API::Event::kStrokeAdded, g_book, page);
            Bump();
        }

        void SetActive(bool a_before)
        {
            const bool now = Active();
            if (now == a_before) {
                return;
            }
            if (!now && g_drawing.mode != Mode::kNone) {
                g_pressing = false;
                Release();
            }
            logger::info("Drawing {}", now ? "on" : "off");
            Notify(now ? SKETCH_API::Event::kDrawingOn : SKETCH_API::Event::kDrawingOff, g_book, -1);
            Bump();
        }
    }

    bool Active() { return (g_panelOpen.load() || g_keyOn.load()) && Dbf::OpenBook() != 0 && !Dbf::IsWriting(); }

    void SetPanelOpen(bool a_open)
    {
        const bool before = Active();
        g_panelOpen = a_open;
        SetActive(before);
    }

    void SetKeyOn(bool a_on)
    {
        const bool before = Active();
        g_keyOn = a_on;
        SetActive(before);
    }

    bool KeyOn() { return g_keyOn.load(); }

    void QueuePress()
    {
        g_pressing = true;
        SKSE::GetTaskInterface()->AddUITask([] { Press(); });
    }

    void QueueRelease()
    {
        if (!g_pressing.exchange(false)) {
            return;
        }
        SKSE::GetTaskInterface()->AddUITask([] {
            Drag();  // where it let go
            Release();
        });
    }

    bool Pressing() { return g_pressing.load(); }

    void Tick(float)
    {
        g_book = Dbf::OpenBook();
        if (!g_book) {
            return;
        }
        if (!Page::Update()) {
            return;
        }
        if (g_pressing.load()) {
            Drag();
        }
        Sync();
        UpdateHover();
        const auto t = Get();
        const bool on = Active();
        if (on != g_wasActive) {
            if (auto* api = Dbf::Api()) {
                api->SetWheelCapture(on);  // the wheel sizes the brush (it turns no pages)
            }
        }
        if (on != g_wasActive || (on && (t.grid != g_guidesGrid || t.mirror != g_guidesMirror)) || on != g_guidesShown) {
            g_wasActive = on;
            g_guidesShown = on;
            g_guidesGrid = t.grid;
            g_guidesMirror = t.mirror;
            Page::Guides(on, t.grid, t.mirror);
        }
    }

    void OnBookOpened(RE::FormID a_book)
    {
        g_book = a_book;
        g_drawing = Drawing{};
        g_hoverSlot = -2;
        g_pointedPage = -1;
        References::Scan();  // pictures added while the game runs are seen
        g_guidesShown = false;
        g_wasActive = false;
        Bump();
    }

    void OnBookClosing()
    {
        g_pressing = false;
        if (g_drawing.mode != Mode::kNone) {
            Release();
        }
    }

    void OnBookClosed()
    {
        const bool before = Active();
        g_pressing = false;
        g_drawing = Drawing{};
        g_keyOn = false;  // the next book starts without drawing (the Sketch tab turns it on again)
        g_panelOpen = false;
        g_book = 0;
        Page::Reset();
        if (before) {
            Notify(SKETCH_API::Event::kDrawingOff, 0, -1);
        }
        Bump();
    }

    // --- tools ------------------------------------------------------------------------------------
    Tools Get()
    {
        std::scoped_lock lock(g_toolLock);
        EnsureTools();
        return g_tools;
    }

    void SetTool(Tool a_tool)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.tool = a_tool;
        }
        Bump();
    }

    void SetBrush(const std::string& a_id)
    {
        const auto* b = Brushes::Find(a_id);
        if (!b) {
            return;
        }
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_brushMemory[g_tools.brush] = { g_tools.size, g_tools.opacity };
            g_tools.brush = b->id;
            if (const auto it = g_brushMemory.find(b->id); it != g_brushMemory.end()) {
                g_tools.size = it->second.first;
                g_tools.opacity = it->second.second;
            } else {
                g_tools.size = b->size;
                g_tools.opacity = b->opacity;
            }
            if (g_tools.tool == Tool::kEraser || g_tools.tool == Tool::kPicker) {
                g_tools.tool = Tool::kBrush;  // a brush picked: drawing with it
            }
        }
        Bump();
    }

    void SetSize(float a_size)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            if (g_tools.tool == Tool::kEraser) {
                g_tools.eraserSize = std::clamp(a_size, 1.0f, 200.0f);
            } else {
                const auto& b = CurrentBrush();
                g_tools.size = std::clamp(a_size, b.minSize, b.maxSize);
            }
        }
        Bump();
    }

    void SetOpacity(float a_opacity)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.opacity = std::clamp(a_opacity, 0.02f, 1.0f);
        }
        Bump();
    }

    void SetColor(std::uint32_t a_color)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.color = a_color & 0xFFFFFF;
            if (g_tools.tool == Tool::kPicker) {
                g_tools.tool = Tool::kBrush;  // picked: back to drawing
            }
        }
        Bump();
    }

    void SwapColors()
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            std::swap(g_tools.color, g_tools.color2);
        }
        Bump();
    }

    void SetStabilizer(float a_value)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.stabilizer = std::clamp(a_value, 0.0f, 0.95f);
        }
        Bump();
    }

    void SetMirror(bool a_on)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.mirror = a_on;
        }
        Bump();
    }

    void SetGrid(bool a_on)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.grid = a_on;
        }
        Bump();
    }

    void SetFill(bool a_on)
    {
        {
            std::scoped_lock lock(g_toolLock);
            EnsureTools();
            g_tools.fill = a_on;
        }
        Bump();
    }

    void Bigger(int a_dir)
    {
        const auto t = Get();
        const float now = t.tool == Tool::kEraser ? t.eraserSize : t.size;
        const float next = a_dir > 0 ? std::max(now + 0.5f, now * 1.2f) : std::min(now - 0.5f, now / 1.2f);
        SetSize(next);
    }

    void MoreOpaque(int a_dir)
    {
        const auto t = Get();
        SetOpacity(std::round((t.opacity + (a_dir > 0 ? 0.1f : -0.1f)) * 10.0f) / 10.0f);
    }

    // --- the book -----------------------------------------------------------------------------------
    RE::FormID Book() { return g_book; }

    int ShownPage()
    {
        auto* api = Dbf::Api();
        return api ? api->GetPage() : -1;
    }

    void Undo()
    {
        if (!g_book || g_drawing.mode != Mode::kNone) {
            return;
        }
        if (const auto page = Model::Undo(g_book)) {
            RenderPage(*page);
            Notify(SKETCH_API::Event::kUndoRedo, g_book, *page);
            logger::info("Undo ({})", *page < 0 ? std::string("layers") : std::format("page {}", *page + 1));
        } else {
            logger::info("Undo: nothing to undo");
        }
        Bump();
    }

    void Redo()
    {
        if (!g_book || g_drawing.mode != Mode::kNone) {
            return;
        }
        if (const auto page = Model::Redo(g_book)) {
            RenderPage(*page);
            Notify(SKETCH_API::Event::kUndoRedo, g_book, *page);
            logger::info("Redo ({})", *page < 0 ? std::string("layers") : std::format("page {}", *page + 1));
        } else {
            logger::info("Redo: nothing to redo");
        }
        Bump();
    }

    void ClearLayer()
    {
        if (!g_book) {
            return;
        }
        int page = -1;
        if (const auto hit = PickCursor()) {
            page = hit->page;
        } else {
            page = ShownPage();
        }
        if (page >= 0 && Model::ClearLayer(g_book, page, Model::ActiveLayer(g_book))) {
            RenderPage(page);
            Notify(SKETCH_API::Event::kStrokesErased, g_book, page);
        }
        Bump();
    }

    void NewLayer()
    {
        if (g_book && Model::AddLayer(g_book, "")) {
            RenderPage(-1);
            Notify(SKETCH_API::Event::kLayersChanged, g_book, -1);
        }
        Bump();
    }

    void DeleteLayer()
    {
        if (g_book && Model::DeleteLayer(g_book, Model::ActiveLayer(g_book))) {
            RenderPage(-1);
            Notify(SKETCH_API::Event::kLayersChanged, g_book, -1);
        }
        Bump();
    }

    void MoveLayer(int a_by)
    {
        if (g_book && Model::MoveLayer(g_book, Model::ActiveLayer(g_book), a_by)) {
            RenderPage(-1);
            Notify(SKETCH_API::Event::kLayersChanged, g_book, -1);
        }
        Bump();
    }

    void SelectLayer(std::uint32_t a_id)
    {
        if (g_book) {
            Model::SetActiveLayer(g_book, a_id);
        }
        Bump();
    }

    void SelectLayerBy(int a_by)
    {
        if (!g_book) {
            return;
        }
        const auto layers = Model::Layers(g_book);
        const auto active = Model::ActiveLayer(g_book);
        const auto it = std::ranges::find(layers, active, &Model::Layer::id);
        if (it == layers.end()) {
            return;
        }
        const auto at = (it - layers.begin()) + a_by;
        if (at >= 0 && at < static_cast<std::ptrdiff_t>(layers.size())) {
            SelectLayer(layers[static_cast<std::size_t>(at)].id);
        }
    }

    void SetLayerVisible(std::uint32_t a_id, bool a_visible)
    {
        if (g_book && Model::SetLayer(g_book, a_id, a_visible, std::nullopt, std::nullopt, nullptr)) {
            RenderPage(-1);
            Notify(SKETCH_API::Event::kLayersChanged, g_book, -1);
        }
        Bump();
    }

    void SetLayerOpacity(std::uint32_t a_id, float a_opacity)
    {
        if (g_book && Model::SetLayer(g_book, a_id, std::nullopt, a_opacity, std::nullopt, nullptr)) {
            RenderPage(-1);
            Notify(SKETCH_API::Event::kLayersChanged, g_book, -1);
        }
        Bump();
    }

    void SetLayerLocked(std::uint32_t a_id, bool a_locked)
    {
        if (g_book && Model::SetLayer(g_book, a_id, std::nullopt, std::nullopt, a_locked, nullptr)) {
            Notify(SKETCH_API::Event::kLayersChanged, g_book, -1);
        }
        Bump();
    }

    void ReloadBrushes()
    {
        Brushes::Load();
        {
            std::scoped_lock lock(g_toolLock);
            if (g_toolsReady && !Brushes::Find(g_tools.brush)) {
                g_tools.brush = Brushes::Default().id;  // the brush in hand is gone
            }
        }
        if (Page::Ready()) {
            Page::SendBrushes();
            RenderPage(-1);  // drawn again with the brushes as they are now
        }
        logger::info("Brushes reloaded: {}", Brushes::All().size());
        Bump();
    }

    // reference pictures (the pages follow by themselves: the reference is part of the page's token)
    int ReferencePage()
    {
        const int shown = ShownPage();
        // the page last pointed at, while it is on the spread; else the left page
        return g_pointedPage >= 0 && shown >= 0 && g_pointedPage >= shown && g_pointedPage <= shown + 1 ? g_pointedPage : shown;
    }

    void StepReference(int a_direction)
    {
        if (!g_book) {
            return;
        }
        const auto before = References::For(g_book);
        // a picture already shown stays on its page while it is on the spread
        const int  shown = ShownPage();
        const bool onSpread = before && shown >= 0 && before->page >= shown && before->page <= shown + 1;
        References::Step(g_book, a_direction, onSpread ? before->page : ReferencePage());
        Bump();
    }

    void ReferenceHere()
    {
        const auto ref = g_book ? References::For(g_book) : std::nullopt;
        const int  shown = ShownPage();
        if (ref && shown >= 0) {
            References::MoveTo(g_book, ref->page == shown ? shown + 1 : shown);  // left <-> right page
            Bump();
        }
    }

    void SetReferenceOpacity(float a_opacity)
    {
        if (g_book) {
            References::SetOpacity(g_book, a_opacity);
            Bump();
        }
    }

    void ReferenceOff()
    {
        if (g_book) {
            References::Off(g_book);
            Bump();
        }
    }

    void Changed() { Bump(); }  // the pages follow by themselves (Sync compares their revisions)

    std::uint32_t Revision() { return g_revision.load(); }

    void AddListener(SKETCH_API::Listener a_listener, void* a_user)
    {
        std::scoped_lock lock(g_listenerLock);
        if (a_listener) {
            g_listeners.emplace_back(a_listener, a_user);
        }
    }

    void RemoveListener(SKETCH_API::Listener a_listener, void* a_user)
    {
        std::scoped_lock lock(g_listenerLock);
        std::erase_if(g_listeners, [&](const auto& l) { return l.first == a_listener && l.second == a_user; });
    }

    void Notify(SKETCH_API::Event a_event, std::uint32_t a_book, std::int32_t a_page)
    {
        std::vector<std::pair<SKETCH_API::Listener, void*>> copy;
        {
            std::scoped_lock lock(g_listenerLock);
            copy = g_listeners;
        }
        for (const auto& [fn, user] : copy) {
            fn(a_event, a_book, a_page, user);
        }
    }
}
