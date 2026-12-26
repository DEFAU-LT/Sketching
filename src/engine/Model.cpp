#include "engine/Model.h"

#include <cmath>
#include <cstring>

#include "Settings.h"

namespace engine::Model
{
    namespace
    {
        constexpr std::size_t kMaxLayers = 8;
        constexpr std::string_view kDrawingMark = "SKD1";  // Export / Import
        constexpr std::uint32_t kMaxPoints = 4000;  // per stroke (a stroke this long is ended and a new one begun)

        struct Book
        {
            std::vector<Layer>                       layers;  // bottom to top
            std::uint32_t                            active{ 0 };
            std::uint32_t                            nextId{ 1 };
            double                                   nextOrder{ 0 };
            std::map<int, std::vector<Stroke>>       pages;
            std::map<int, std::uint32_t>             revision;
            std::uint32_t                            layerRevision{ 0 };
            std::deque<Change>                       undo, redo;
            std::optional<Change>                    open;  // a group being made (BeginChange)
        };

        std::mutex                           g_lock;
        std::unordered_map<RE::FormID, Book> g_books;

        Book& Get(RE::FormID a_book)
        {
            auto& book = g_books[a_book];
            if (book.layers.empty()) {
                Layer layer;
                layer.id = book.nextId++;
                layer.name = "Layer 1";
                book.layers.push_back(layer);
                book.active = layer.id;
            }
            return book;
        }

        Book* Find(RE::FormID a_book)
        {
            const auto it = g_books.find(a_book);
            return it == g_books.end() ? nullptr : &it->second;
        }

        void Touch(Book& a_book, int a_page) { ++a_book.revision[a_page]; }

        void Insert(std::vector<Stroke>& a_strokes, Stroke a_stroke)
        {
            const auto at = std::ranges::upper_bound(a_strokes, a_stroke.order, {}, &Stroke::order);
            a_strokes.insert(at, std::move(a_stroke));
        }

        bool RemoveId(std::vector<Stroke>& a_strokes, std::uint32_t a_id)
        {
            const auto it = std::ranges::find(a_strokes, a_id, &Stroke::id);
            if (it == a_strokes.end()) {
                return false;
            }
            a_strokes.erase(it);
            return true;
        }

        // puts a change in (a_forward) or takes it back
        void Apply(Book& a_book, const Change& a_change, bool a_forward)
        {
            const auto& out = a_forward ? a_change.removed : a_change.added;
            const auto& in = a_forward ? a_change.added : a_change.removed;
            for (const auto& e : out) {
                RemoveId(a_book.pages[e.page], e.stroke.id);
                Touch(a_book, e.page);
            }
            for (const auto& e : in) {
                Insert(a_book.pages[e.page], e.stroke);
                Touch(a_book, e.page);
            }
            const auto& layers = a_forward ? a_change.layersAfter : a_change.layersBefore;
            if (layers) {
                a_book.layers = *layers;
                ++a_book.layerRevision;
                if (std::ranges::find(a_book.layers, a_book.active, &Layer::id) == a_book.layers.end() && !a_book.layers.empty()) {
                    a_book.active = a_book.layers.back().id;
                }
            }
        }

        void Record(Book& a_book, Change a_change)
        {
            a_book.redo.clear();
            a_book.undo.push_back(std::move(a_change));
            while (a_book.undo.size() > static_cast<std::size_t>(Settings::Get().undoSteps)) {
                a_book.undo.pop_front();
            }
        }

        // a stroke taken away / put in, as part of the open group (or a change of its own)
        void Removed(Book& a_book, int a_page, const Stroke& a_stroke, Change& a_change)
        {
            // made in this same group: it simply was never there
            const auto it = std::ranges::find_if(a_change.added, [&](const Entry& e) { return e.stroke.id == a_stroke.id; });
            if (it != a_change.added.end()) {
                a_change.added.erase(it);
            } else {
                a_change.removed.push_back({ a_page, a_stroke });
            }
            (void)a_book;
        }

        float Dist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

        // distance (squared) from p to the segment a-b
        float SegDist2(float px, float py, float ax, float ay, float bx, float by)
        {
            const float dx = bx - ax, dy = by - ay;
            const float len = dx * dx + dy * dy;
            float       t = len > 0 ? ((px - ax) * dx + (py - ay) * dy) / len : 0.0f;
            t = std::clamp(t, 0.0f, 1.0f);
            return Dist2(px, py, ax + t * dx, ay + t * dy);
        }

        // more points where they are far apart (a_step page pixels), so a cut lands where the eraser was
        std::vector<Point> Densify(const std::vector<Point>& a_points, float a_step, float a_w, float a_h)
        {
            std::vector<Point> out;
            for (std::size_t i = 0; i < a_points.size(); ++i) {
                if (i > 0) {
                    const auto& a = a_points[i - 1];
                    const auto& b = a_points[i];
                    const float len = std::sqrt(Dist2(a.x * a_w, a.y * a_h, b.x * a_w, b.y * a_h));
                    const int   n = static_cast<int>(len / a_step);
                    for (int k = 1; k < n; ++k) {
                        const float t = static_cast<float>(k) / static_cast<float>(n);
                        out.push_back({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t });
                    }
                }
                out.push_back(a_points[i]);
            }
            return out;
        }

        // --- the save ---------------------------------------------------------------------------
        template <class T>
        bool Write(SKSE::SerializationInterface* a_intfc, const T& a_value)
        {
            return a_intfc->WriteRecordData(&a_value, sizeof(T));
        }

        bool WriteString(SKSE::SerializationInterface* a_intfc, const std::string& a_s)
        {
            const auto n = static_cast<std::uint32_t>(a_s.size());
            return Write(a_intfc, n) && (n == 0 || a_intfc->WriteRecordData(a_s.data(), n));
        }

        template <class T>
        bool Read(SKSE::SerializationInterface* a_intfc, T& a_value)
        {
            return a_intfc->ReadRecordData(&a_value, sizeof(T)) == sizeof(T);
        }

        bool ReadString(SKSE::SerializationInterface* a_intfc, std::string& a_s)
        {
            std::uint32_t n = 0;
            if (!Read(a_intfc, n) || n > 4096) {
                return false;
            }
            a_s.resize(n);
            return n == 0 || a_intfc->ReadRecordData(a_s.data(), n) == n;
        }
    }

    // --- books -------------------------------------------------------------------------------------
    std::vector<Layer> Layers(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        return Get(a_book).layers;
    }

    std::uint32_t ActiveLayer(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        return Get(a_book).active;
    }

    void SetActiveLayer(RE::FormID a_book, std::uint32_t a_layer)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        if (std::ranges::find(book.layers, a_layer, &Layer::id) != book.layers.end()) {
            book.active = a_layer;
        }
    }

    std::vector<Stroke> PageStrokes(RE::FormID a_book, int a_page)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book) {
            return {};
        }
        const auto it = book->pages.find(a_page);
        return it == book->pages.end() ? std::vector<Stroke>{} : it->second;
    }

    std::uint32_t PageRevision(RE::FormID a_book, int a_page)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book) {
            return 0;
        }
        const auto it = book->revision.find(a_page);
        return (it == book->revision.end() ? 0u : it->second) * 7919u + book->layerRevision;
    }

    bool HasDrawings(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        return book && std::ranges::any_of(book->pages, [](const auto& p) { return !p.second.empty(); });
    }

    // --- edits ---------------------------------------------------------------------------------------
    std::uint32_t AddStroke(RE::FormID a_book, int a_page, Stroke a_stroke)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        if (a_stroke.points.empty() || a_page < 0) {
            return 0;
        }
        if (a_stroke.points.size() > kMaxPoints) {
            a_stroke.points.resize(kMaxPoints);
        }
        if (std::ranges::find(book.layers, a_stroke.layer, &Layer::id) == book.layers.end()) {
            a_stroke.layer = book.active;
        }
        a_stroke.id = book.nextId++;
        a_stroke.order = ++book.nextOrder;
        Insert(book.pages[a_page], a_stroke);
        Touch(book, a_page);
        if (book.open) {
            book.open->added.push_back({ a_page, a_stroke });
        } else {
            Change change;
            change.page = a_page;
            change.added.push_back({ a_page, a_stroke });
            Record(book, std::move(change));
        }
        return a_stroke.id;
    }

    void BeginChange(RE::FormID a_book, int a_page)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        book.open = Change{};
        book.open->page = a_page;
    }

    void EndChange(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book || !book->open) {
            return;
        }
        auto change = std::move(*book->open);
        book->open.reset();
        if (!change.added.empty() || !change.removed.empty()) {
            Record(*book, std::move(change));
        }
    }

    bool Erase(RE::FormID a_book, int a_page, std::uint32_t a_layer, Point a_from, Point a_to, float a_radius, float a_w, float a_h)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book || a_w <= 0 || a_h <= 0) {
            return false;
        }
        auto& strokes = book->pages[a_page];
        Change  single;
        Change& change = book->open ? *book->open : single;
        const float ax = a_from.x * a_w, ay = a_from.y * a_h, bx = a_to.x * a_w, by = a_to.y * a_h;
        bool        changed = false;
        std::vector<Stroke> pieces;
        for (std::size_t i = 0; i < strokes.size();) {
            auto& s = strokes[i];
            if (s.layer != a_layer) {
                ++i;
                continue;
            }
            const float reach = a_radius + s.size * 0.5f;
            // a quick look: any point nearby?
            auto points = Outline(s, a_w, a_h);
            bool nearby = false;
            for (const auto& p : points) {
                if (SegDist2(p.x * a_w, p.y * a_h, ax, ay, bx, by) <= reach * reach * 4.0f) {
                    nearby = true;
                    break;
                }
            }
            if (!nearby) {
                ++i;
                continue;
            }
            points = Densify(points, std::max(1.0f, a_radius * 0.5f), a_w, a_h);
            std::vector<std::vector<Point>> runs(1);
            bool                            cut = false;
            for (const auto& p : points) {
                if (SegDist2(p.x * a_w, p.y * a_h, ax, ay, bx, by) <= reach * reach) {
                    cut = true;
                    if (!runs.back().empty()) {
                        runs.emplace_back();
                    }
                } else {
                    runs.back().push_back(p);
                }
            }
            if (!cut) {
                ++i;
                continue;
            }
            changed = true;
            const Stroke original = s;
            strokes.erase(strokes.begin() + static_cast<std::ptrdiff_t>(i));
            Removed(*book, a_page, original, change);
            double step = 0;
            for (auto& run : runs) {
                if (run.size() < 2) {
                    continue;  // a crumb
                }
                Stroke piece = original;
                piece.id = book->nextId++;
                piece.order = original.order + (step += 1e-6);
                piece.kind = Kind::kPath;
                piece.fill = false;
                piece.points = std::move(run);
                change.added.push_back({ a_page, piece });
                pieces.push_back(std::move(piece));
            }
        }
        for (auto& piece : pieces) {
            Insert(strokes, std::move(piece));
        }
        if (changed) {
            Touch(*book, a_page);
            if (!book->open) {
                single.page = a_page;
                Record(*book, std::move(single));
            }
        }
        return changed;
    }

    bool ClearLayer(RE::FormID a_book, int a_page, std::uint32_t a_layer)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book) {
            return false;
        }
        auto&  strokes = book->pages[a_page];
        Change change;
        change.page = a_page;
        std::erase_if(strokes, [&](const Stroke& s) {
            if (s.layer != a_layer) {
                return false;
            }
            change.removed.push_back({ a_page, s });
            return true;
        });
        if (change.removed.empty()) {
            return false;
        }
        Touch(*book, a_page);
        Record(*book, std::move(change));
        return true;
    }

    std::uint32_t AddLayer(RE::FormID a_book, const std::string& a_name)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        if (book.layers.size() >= kMaxLayers) {
            return 0;
        }
        Change change;
        change.layersBefore = book.layers;
        Layer layer;
        layer.id = book.nextId++;
        layer.name = a_name.empty() ? std::format("Layer {}", book.layers.size() + 1) : a_name;
        const auto at = std::ranges::find(book.layers, book.active, &Layer::id);
        book.layers.insert(at == book.layers.end() ? book.layers.end() : at + 1, layer);
        book.active = layer.id;
        ++book.layerRevision;
        change.layersAfter = book.layers;
        Record(book, std::move(change));
        return layer.id;
    }

    bool DeleteLayer(RE::FormID a_book, std::uint32_t a_layer)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        const auto it = std::ranges::find(book.layers, a_layer, &Layer::id);
        if (it == book.layers.end() || book.layers.size() <= 1) {
            return false;  // the last one stays (clear it instead)
        }
        Change change;
        change.layersBefore = book.layers;
        for (auto& [page, strokes] : book.pages) {
            const auto before = strokes.size();
            std::erase_if(strokes, [&](const Stroke& s) {
                if (s.layer != a_layer) {
                    return false;
                }
                change.removed.push_back({ page, s });
                return true;
            });
            if (strokes.size() != before) {
                Touch(book, page);
            }
        }
        const auto index = it - book.layers.begin();
        book.layers.erase(it);
        book.active = book.layers[static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, index - 1))].id;
        ++book.layerRevision;
        change.layersAfter = book.layers;
        Record(book, std::move(change));
        return true;
    }

    bool MoveLayer(RE::FormID a_book, std::uint32_t a_layer, int a_by)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        const auto it = std::ranges::find(book.layers, a_layer, &Layer::id);
        if (it == book.layers.end()) {
            return false;
        }
        const auto from = it - book.layers.begin();
        const auto to = from + a_by;
        if (to < 0 || to >= static_cast<std::ptrdiff_t>(book.layers.size())) {
            return false;
        }
        Change change;
        change.layersBefore = book.layers;
        std::swap(book.layers[static_cast<std::size_t>(from)], book.layers[static_cast<std::size_t>(to)]);
        ++book.layerRevision;
        change.layersAfter = book.layers;
        Record(book, std::move(change));
        return true;
    }

    bool SetLayer(RE::FormID a_book, std::uint32_t a_layer, std::optional<bool> a_visible, std::optional<float> a_opacity, std::optional<bool> a_locked,
        const std::string* a_name)
    {
        std::scoped_lock lock(g_lock);
        auto& book = Get(a_book);
        const auto it = std::ranges::find(book.layers, a_layer, &Layer::id);
        if (it == book.layers.end()) {
            return false;
        }
        if (a_visible) {
            it->visible = *a_visible;
        }
        if (a_opacity) {
            it->opacity = std::clamp(*a_opacity, 0.0f, 1.0f);
        }
        if (a_locked) {
            it->locked = *a_locked;
        }
        if (a_name && !a_name->empty()) {
            it->name = a_name->substr(0, 40);
        }
        ++book.layerRevision;
        return true;
    }

    std::optional<int> Undo(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book || book->undo.empty()) {
            return std::nullopt;
        }
        auto change = std::move(book->undo.back());
        book->undo.pop_back();
        Apply(*book, change, false);
        const int page = change.layersBefore ? -1 : change.page;
        book->redo.push_back(std::move(change));
        return page;
    }

    std::optional<int> Redo(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book || book->redo.empty()) {
            return std::nullopt;
        }
        auto change = std::move(book->redo.back());
        book->redo.pop_back();
        Apply(*book, change, true);
        const int page = change.layersAfter ? -1 : change.page;
        book->undo.push_back(std::move(change));
        return page;
    }

    bool CanUndo(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        return book && !book->undo.empty();
    }

    bool CanRedo(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        return book && !book->redo.empty();
    }

    std::optional<std::uint32_t> ColorAt(RE::FormID a_book, int a_page, Point a_at, float a_radius, float a_w, float a_h)
    {
        std::scoped_lock lock(g_lock);
        auto* book = Find(a_book);
        if (!book) {
            return std::nullopt;
        }
        const auto it = book->pages.find(a_page);
        if (it == book->pages.end()) {
            return std::nullopt;
        }
        // top first: the layers' order, then the strokes'
        for (auto layer = book->layers.rbegin(); layer != book->layers.rend(); ++layer) {
            if (!layer->visible) {
                continue;
            }
            for (auto s = it->second.rbegin(); s != it->second.rend(); ++s) {
                if (s->layer != layer->id) {
                    continue;
                }
                const auto  points = Outline(*s, a_w, a_h);
                const float reach = a_radius + s->size * 0.5f;
                for (std::size_t i = 0; i < points.size(); ++i) {
                    const auto& a = points[i];
                    const auto& b = points[i + 1 < points.size() ? i + 1 : i];
                    if (SegDist2(a_at.x * a_w, a_at.y * a_h, a.x * a_w, a.y * a_h, b.x * a_w, b.y * a_h) <= reach * reach) {
                        return s->color;
                    }
                }
            }
        }
        return std::nullopt;
    }

    std::vector<Point> Outline(const Stroke& a_stroke, float a_w, float a_h)
    {
        const auto& p = a_stroke.points;
        if (a_stroke.kind == Kind::kPath || p.size() < 2) {
            return p;
        }
        const Point a = p.front(), b = p.back();
        std::vector<Point> out;
        switch (a_stroke.kind) {
        case Kind::kLine:
            out = { a, b };
            break;
        case Kind::kRect:
            out = { { a.x, a.y, 1 }, { b.x, a.y, 1 }, { b.x, b.y, 1 }, { a.x, b.y, 1 }, { a.x, a.y, 1 } };
            break;
        case Kind::kEllipse:
            {
                const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2, rx = std::abs(b.x - a.x) / 2, ry = std::abs(b.y - a.y) / 2;
                constexpr int n = 64;
                for (int i = 0; i <= n; ++i) {
                    const float t = static_cast<float>(i) / n * 2.0f * std::numbers::pi_v<float>;
                    out.push_back({ cx + rx * std::cos(t), cy + ry * std::sin(t), 1 });
                }
            }
            break;
        default:
            out = p;
            break;
        }
        (void)a_w;
        (void)a_h;
        return out;
    }

    // --- the save --------------------------------------------------------------------------------------
    // version 1: books { formID, active, nextId, nextOrder, layers { id, name, visible, opacity, locked },
    //            pages { index, strokes { id, order, layer, brush, color, size, opacity, kind, fill, seed, points { x, y, w } } } }
    void Save(SKSE::SerializationInterface* a_intfc, std::uint32_t a_type)
    {
        std::scoped_lock lock(g_lock);
        std::uint32_t books = 0;
        for (const auto& [id, book] : g_books) {
            if (std::ranges::any_of(book.pages, [](const auto& p) { return !p.second.empty(); })) {
                ++books;
            }
        }
        if (!a_intfc->OpenRecord(a_type, 1)) {
            logger::error("Save: could not open the record");
            return;
        }
        Write(a_intfc, books);
        std::size_t strokesSaved = 0;
        for (const auto& [id, book] : g_books) {
            if (!std::ranges::any_of(book.pages, [](const auto& p) { return !p.second.empty(); })) {
                continue;
            }
            Write(a_intfc, id);
            Write(a_intfc, book.active);
            Write(a_intfc, book.nextId);
            Write(a_intfc, book.nextOrder);
            Write(a_intfc, static_cast<std::uint32_t>(book.layers.size()));
            for (const auto& l : book.layers) {
                Write(a_intfc, l.id);
                WriteString(a_intfc, l.name);
                Write(a_intfc, static_cast<std::uint8_t>(l.visible));
                Write(a_intfc, l.opacity);
                Write(a_intfc, static_cast<std::uint8_t>(l.locked));
            }
            std::uint32_t pages = 0;
            for (const auto& [index, strokes] : book.pages) {
                pages += strokes.empty() ? 0 : 1;
            }
            Write(a_intfc, pages);
            for (const auto& [index, strokes] : book.pages) {
                if (strokes.empty()) {
                    continue;
                }
                Write(a_intfc, static_cast<std::int32_t>(index));
                Write(a_intfc, static_cast<std::uint32_t>(strokes.size()));
                for (const auto& s : strokes) {
                    Write(a_intfc, s.id);
                    Write(a_intfc, s.order);
                    Write(a_intfc, s.layer);
                    WriteString(a_intfc, s.brush);
                    Write(a_intfc, s.color);
                    Write(a_intfc, s.size);
                    Write(a_intfc, s.opacity);
                    Write(a_intfc, static_cast<std::uint8_t>(s.kind));
                    Write(a_intfc, static_cast<std::uint8_t>(s.fill));
                    Write(a_intfc, s.seed);
                    Write(a_intfc, static_cast<std::uint32_t>(s.points.size()));
                    if (!s.points.empty()) {
                        a_intfc->WriteRecordData(s.points.data(), static_cast<std::uint32_t>(s.points.size() * sizeof(Point)));
                    }
                    ++strokesSaved;
                }
            }
        }
        logger::info("Save: {} book(s) with drawings, {} strokes", books, strokesSaved);
    }

    void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t)
    {
        std::scoped_lock lock(g_lock);
        g_books.clear();
        if (a_version != 1) {
            logger::warn("Load: drawings saved by a newer Sketching (record version {}): not read", a_version);
            return;
        }
        std::uint32_t books = 0;
        if (!Read(a_intfc, books)) {
            return;
        }
        std::size_t strokesRead = 0, dropped = 0;
        for (std::uint32_t b = 0; b < books; ++b) {
            RE::FormID saved = 0;
            Book       book;
            std::uint32_t layers = 0;
            if (!Read(a_intfc, saved) || !Read(a_intfc, book.active) || !Read(a_intfc, book.nextId) || !Read(a_intfc, book.nextOrder) || !Read(a_intfc, layers) ||
                layers > 64) {
                logger::error("Load: the drawings are damaged (book {})", b);
                return;
            }
            for (std::uint32_t l = 0; l < layers; ++l) {
                Layer         layer;
                std::uint8_t  visible = 1, locked = 0;
                if (!Read(a_intfc, layer.id) || !ReadString(a_intfc, layer.name) || !Read(a_intfc, visible) || !Read(a_intfc, layer.opacity) ||
                    !Read(a_intfc, locked)) {
                    logger::error("Load: the drawings are damaged (a layer)");
                    return;
                }
                layer.visible = visible != 0;
                layer.locked = locked != 0;
                book.layers.push_back(std::move(layer));
            }
            std::uint32_t pages = 0;
            if (!Read(a_intfc, pages)) {
                return;
            }
            for (std::uint32_t p = 0; p < pages; ++p) {
                std::int32_t  index = 0;
                std::uint32_t count = 0;
                if (!Read(a_intfc, index) || !Read(a_intfc, count)) {
                    logger::error("Load: the drawings are damaged (a page)");
                    return;
                }
                auto& strokes = book.pages[index];
                strokes.reserve(count);
                for (std::uint32_t i = 0; i < count; ++i) {
                    Stroke        s;
                    std::uint8_t  kind = 0, fill = 0;
                    std::uint32_t n = 0;
                    if (!Read(a_intfc, s.id) || !Read(a_intfc, s.order) || !Read(a_intfc, s.layer) || !ReadString(a_intfc, s.brush) || !Read(a_intfc, s.color) ||
                        !Read(a_intfc, s.size) || !Read(a_intfc, s.opacity) || !Read(a_intfc, kind) || !Read(a_intfc, fill) || !Read(a_intfc, s.seed) ||
                        !Read(a_intfc, n) || n > kMaxPoints) {
                        logger::error("Load: the drawings are damaged (a stroke)");
                        return;
                    }
                    s.kind = static_cast<Kind>(kind);
                    s.fill = fill != 0;
                    s.points.resize(n);
                    if (n > 0 && a_intfc->ReadRecordData(s.points.data(), static_cast<std::uint32_t>(n * sizeof(Point))) != n * sizeof(Point)) {
                        logger::error("Load: the drawings are damaged (points)");
                        return;
                    }
                    strokes.push_back(std::move(s));
                    ++strokesRead;
                }
                std::ranges::sort(strokes, {}, &Stroke::order);
            }
            RE::FormID now = 0;
            if (!a_intfc->ResolveFormID(saved, now)) {
                ++dropped;  // its plugin is gone
                continue;
            }
            g_books[now] = std::move(book);
        }
        logger::info("Load: {} book(s) with drawings, {} strokes{}", g_books.size(), strokesRead,
            dropped ? std::format(" ({} book(s) dropped: their plugin is gone)", dropped) : std::string());
    }

    void Revert()
    {
        std::scoped_lock lock(g_lock);
        g_books.clear();
    }

    // --- a drawing as bytes ---------------------------------------------------------------------------
    // "SKD1", then as a book in the save (version 1), without its formID
    std::string Export(RE::FormID a_book)
    {
        std::scoped_lock lock(g_lock);
        const auto* book = Find(a_book);
        if (!book || !std::ranges::any_of(book->pages, [](const auto& p) { return !p.second.empty(); })) {
            return {};
        }
        std::string out(kDrawingMark);
        const auto  put = [&out](const auto& a_value) { out.append(reinterpret_cast<const char*>(&a_value), sizeof(a_value)); };
        const auto  putString = [&](const std::string& a_s) {
            put(static_cast<std::uint32_t>(a_s.size()));
            out += a_s;
        };
        put(book->active);
        put(book->nextId);
        put(book->nextOrder);
        put(static_cast<std::uint32_t>(book->layers.size()));
        for (const auto& l : book->layers) {
            put(l.id);
            putString(l.name);
            put(static_cast<std::uint8_t>(l.visible));
            put(l.opacity);
            put(static_cast<std::uint8_t>(l.locked));
        }
        put(static_cast<std::uint32_t>(std::ranges::count_if(book->pages, [](const auto& p) { return !p.second.empty(); })));
        for (const auto& [index, strokes] : book->pages) {
            if (strokes.empty()) {
                continue;
            }
            put(static_cast<std::int32_t>(index));
            put(static_cast<std::uint32_t>(strokes.size()));
            for (const auto& s : strokes) {
                put(s.id);
                put(s.order);
                put(s.layer);
                putString(s.brush);
                put(s.color);
                put(s.size);
                put(s.opacity);
                put(static_cast<std::uint8_t>(s.kind));
                put(static_cast<std::uint8_t>(s.fill));
                put(s.seed);
                put(static_cast<std::uint32_t>(s.points.size()));
                out.append(reinterpret_cast<const char*>(s.points.data()), s.points.size() * sizeof(Point));
            }
        }
        return out;
    }

    bool Import(RE::FormID a_book, std::string_view a_data)
    {
        Book fresh;
        if (!a_data.empty()) {
            if (!a_data.starts_with(kDrawingMark)) {
                return false;
            }
            a_data.remove_prefix(kDrawingMark.size());
            const auto get = [&a_data](auto& a_value) {
                if (a_data.size() < sizeof(a_value)) {
                    return false;
                }
                std::memcpy(&a_value, a_data.data(), sizeof(a_value));
                a_data.remove_prefix(sizeof(a_value));
                return true;
            };
            const auto getString = [&](std::string& a_s) {
                std::uint32_t n = 0;
                if (!get(n) || n > 4096 || n > a_data.size()) {
                    return false;
                }
                a_s.assign(a_data.substr(0, n));
                a_data.remove_prefix(n);
                return true;
            };
            std::uint32_t layers = 0, pages = 0, last = 0;
            if (!get(fresh.active) || !get(fresh.nextId) || !get(fresh.nextOrder) || !get(layers) || layers == 0 || layers > 64) {
                return false;
            }
            for (std::uint32_t i = 0; i < layers; ++i) {
                Layer        l;
                std::uint8_t visible = 1, locked = 0;
                if (!get(l.id) || !getString(l.name) || !get(visible) || !get(l.opacity) || !get(locked)) {
                    return false;
                }
                l.visible = visible != 0;
                l.locked = locked != 0;
                last = std::max(last, l.id);
                fresh.layers.push_back(std::move(l));
            }
            if (!get(pages)) {
                return false;
            }
            for (std::uint32_t p = 0; p < pages; ++p) {
                std::int32_t  index = 0;
                std::uint32_t count = 0;
                if (!get(index) || index < 0 || !get(count)) {
                    return false;
                }
                auto& strokes = fresh.pages[index];
                for (std::uint32_t i = 0; i < count; ++i) {
                    Stroke        s;
                    std::uint8_t  kind = 0, fill = 0;
                    std::uint32_t n = 0;
                    if (!get(s.id) || !get(s.order) || !get(s.layer) || !getString(s.brush) || !get(s.color) || !get(s.size) || !get(s.opacity) || !get(kind) ||
                        kind > 3 || !get(fill) || !get(s.seed) || !get(n) || n > kMaxPoints || n * sizeof(Point) > a_data.size()) {
                        return false;
                    }
                    s.kind = static_cast<Kind>(kind);
                    s.fill = fill != 0;
                    s.points.resize(n);
                    if (n > 0) {
                        std::memcpy(s.points.data(), a_data.data(), n * sizeof(Point));
                        a_data.remove_prefix(n * sizeof(Point));
                    }
                    if (!std::isfinite(s.size) || !std::isfinite(s.opacity) || !std::isfinite(s.order) ||
                        std::ranges::any_of(s.points, [](const Point& a) { return !std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.w); })) {
                        return false;
                    }
                    last = std::max(last, s.id);
                    fresh.nextOrder = std::max(fresh.nextOrder, s.order);
                    strokes.push_back(std::move(s));
                }
                std::ranges::sort(strokes, {}, &Stroke::order);
            }
            fresh.nextId = std::max(fresh.nextId, last + 1);
            if (std::ranges::find(fresh.layers, fresh.active, &Layer::id) == fresh.layers.end()) {
                fresh.active = fresh.layers.back().id;
            }
        }
        std::scoped_lock lock(g_lock);
        if (const auto* old = Find(a_book)) {
            fresh.revision = old->revision;  // the open book sees every page changed
            fresh.layerRevision = old->layerRevision + 1;
        } else if (a_data.empty() && fresh.layers.empty()) {
            return true;  // no drawing, and none to put
        } else {
            fresh.layerRevision = 1;
        }
        g_books[a_book] = std::move(fresh);
        return true;
    }

    std::vector<RE::FormID> Books()
    {
        std::scoped_lock lock(g_lock);
        std::vector<RE::FormID> out;
        for (const auto& [id, book] : g_books) {
            out.push_back(id);
        }
        return out;
    }
}
