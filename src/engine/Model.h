#pragma once

// The drawings: per book, its layers (shared by all its pages) and per page its strokes. Coordinates
// are fractions of the page's text area (0-1 across, 0-1 down; the margins are a little beyond), so a
// drawing fits any page size; sizes are in page pixels (the text area is about 300 x 475).
// All functions lock; call from any thread.
namespace engine::Model
{
    enum class Kind : std::uint8_t
    {
        kPath = 0,     // a free stroke
        kLine = 1,     // two points
        kRect = 2,     // two corners
        kEllipse = 3,  // the corners of its box
    };

    struct Point
    {
        float x{ 0 }, y{ 0 };
        float w{ 1 };  // the width here (1 = the stroke's size): speed, taper
    };

    struct Stroke
    {
        std::uint32_t      id{ 0 };
        double             order{ 0 };  // place in the drawing (higher: on top)
        std::uint32_t      layer{ 0 };  // a layer id
        std::string        brush;       // a brush id (Brushes)
        std::uint32_t      color{ 0x1E1712 };
        float              size{ 4 };
        float              opacity{ 1 };
        Kind               kind{ Kind::kPath };
        bool               fill{ false };  // shapes: filled
        std::uint32_t      seed{ 1 };      // the brush's randomness (the same every time it is drawn)
        std::vector<Point> points;
    };

    struct Layer
    {
        std::uint32_t id{ 0 };
        std::string   name;
        bool          visible{ true };
        float         opacity{ 1 };
        bool          locked{ false };
    };

    // a change, kept for undo: strokes taken away and put in (and the layers before / after)
    struct Entry
    {
        int    page{ 0 };
        Stroke stroke;
    };
    struct Change
    {
        int                               page{ -1 };  // the page it is on (-1: several)
        std::vector<Entry>                removed;
        std::vector<Entry>                added;
        std::optional<std::vector<Layer>> layersBefore;
        std::optional<std::vector<Layer>> layersAfter;
    };

    // --- books ---------------------------------------------------------------------------------------
    [[nodiscard]] std::vector<Layer> Layers(RE::FormID a_book);  // made with one layer the first time
    [[nodiscard]] std::uint32_t      ActiveLayer(RE::FormID a_book);
    void                             SetActiveLayer(RE::FormID a_book, std::uint32_t a_layer);
    [[nodiscard]] std::vector<Stroke> PageStrokes(RE::FormID a_book, int a_page);  // in drawing order
    [[nodiscard]] std::uint32_t       PageRevision(RE::FormID a_book, int a_page);  // changes with every edit
    [[nodiscard]] bool                HasDrawings(RE::FormID a_book);

    // --- edits (undoable) ------------------------------------------------------------------------
    std::uint32_t AddStroke(RE::FormID a_book, int a_page, Stroke a_stroke);  // its id
    // the eraser: a_radius around the segment a_from - a_to (page pixels; a_w x a_h: the page) on
    // a_layer: the strokes it crosses are cut there. Part of the change opened by BeginChange.
    bool Erase(RE::FormID a_book, int a_page, std::uint32_t a_layer, Point a_from, Point a_to, float a_radius, float a_w, float a_h);
    bool ClearLayer(RE::FormID a_book, int a_page, std::uint32_t a_layer);
    // a group of edits undone as one (an eraser drag)
    void BeginChange(RE::FormID a_book, int a_page);
    void EndChange(RE::FormID a_book);

    std::uint32_t AddLayer(RE::FormID a_book, const std::string& a_name);  // over the active one; 0: too many
    bool          DeleteLayer(RE::FormID a_book, std::uint32_t a_layer);  // and its strokes on every page
    bool          MoveLayer(RE::FormID a_book, std::uint32_t a_layer, int a_by);  // +1 up (over), -1 down
    // not undone (as in paint programs): seen, opacity, locked, name
    bool SetLayer(RE::FormID a_book, std::uint32_t a_layer, std::optional<bool> a_visible, std::optional<float> a_opacity, std::optional<bool> a_locked,
        const std::string* a_name);

    // the pages a change touched (-1: every page, a layer change) - to redraw them
    std::optional<int> Undo(RE::FormID a_book);
    std::optional<int> Redo(RE::FormID a_book);
    [[nodiscard]] bool CanUndo(RE::FormID a_book);
    [[nodiscard]] bool CanRedo(RE::FormID a_book);

    // the colour of the stroke nearest a point (within a_radius page pixels), on the visible layers
    std::optional<std::uint32_t> ColorAt(RE::FormID a_book, int a_page, Point a_at, float a_radius, float a_w, float a_h);

    // a stroke as the points it is drawn along (shapes become their outline)
    [[nodiscard]] std::vector<Point> Outline(const Stroke& a_stroke, float a_w, float a_h);

    // --- the save (Storage) ------------------------------------------------------------------------
    void Save(SKSE::SerializationInterface* a_intfc, std::uint32_t a_type);
    void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length);
    void Revert();
    // a book's drawing as bytes, to put on another book ("": none). Import: in place of the book's own ("": taken
    // away), its undo steps forgotten; false: not a drawing, nothing changed
    [[nodiscard]] std::string Export(RE::FormID a_book);
    bool                      Import(RE::FormID a_book, std::string_view a_data);
    // for the API: every book with drawings
    [[nodiscard]] std::vector<RE::FormID> Books();
}
