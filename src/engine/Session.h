#pragma once

#include "SketchingAPI.h"

// The open book while drawing: whether drawing is on, the tools, the stroke being drawn, and the
// pages kept in step with the drawings. UI thread unless marked.
namespace engine::Session
{
    enum class Tool
    {
        kBrush,
        kEraser,
        kLine,
        kRect,
        kEllipse,
        kPicker,
    };

    struct Tools
    {
        Tool          tool{ Tool::kBrush };
        std::string   brush;
        float         size{ 3 };
        float         opacity{ 1 };
        float         eraserSize{ 16 };
        std::uint32_t color{ 0x1E1712 };
        std::uint32_t color2{ 0xF4EEDC };
        float         stabilizer{ 0.35f };
        bool          mirror{ false };
        bool          grid{ false };
        bool          fill{ false };
    };

    [[nodiscard]] bool Active();  // ANY THREAD: drawing is on (the left button draws)
    void               SetPanelOpen(bool a_open);  // Extended Book Menu's Sketch tab
    void               SetKeyOn(bool a_on);        // the toggle key / the API
    [[nodiscard]] bool KeyOn();

    // ANY THREAD: the mouse (a press on the book comes from the framework; release from our input)
    void QueuePress();
    void QueueRelease();
    [[nodiscard]] bool Pressing();

    void Tick(float a_seconds);
    void OnBookOpened(RE::FormID a_book);
    void OnBookClosing();
    void OnBookClosed();

    // tools
    [[nodiscard]] Tools Get();
    void SetTool(Tool a_tool);
    void SetBrush(const std::string& a_id);
    void SetSize(float a_size);
    void SetOpacity(float a_opacity);
    void SetColor(std::uint32_t a_color);
    void SwapColors();
    void SetStabilizer(float a_value);
    void SetMirror(bool a_on);
    void SetGrid(bool a_on);
    void SetFill(bool a_on);
    void Bigger(int a_dir);          // size up / down
    void MoreOpaque(int a_dir);      // opacity up / down (10%)

    // the open book
    [[nodiscard]] RE::FormID Book();
    [[nodiscard]] int        ShownPage();  // the left page of the spread (-1: none)
    void Undo();
    void Redo();
    void ClearLayer();               // the active layer on the page under the cursor (else the left page)
    void NewLayer();
    void DeleteLayer();
    void MoveLayer(int a_by);
    void SelectLayer(std::uint32_t a_id);
    void SelectLayerBy(int a_by);    // the one under / over the active one
    void SetLayerVisible(std::uint32_t a_id, bool a_visible);
    void SetLayerOpacity(std::uint32_t a_id, float a_opacity);
    void SetLayerLocked(std::uint32_t a_id, bool a_locked);

    // a reference picture on the spread (References): the next / previous one (past the last: none), on
    // the page last pointed at; Here: to the other page of the spread; its opacity; off
    void StepReference(int a_direction);
    void ReferenceHere();
    void SetReferenceOpacity(float a_opacity);
    void ReferenceOff();

    // the brush files read again (a brush made or changed while the game runs); the pages redrawn with them
    void ReloadBrushes();

    // something changed (a stroke from the API, ...): the pages and the panel are brought up to date
    void Changed();
    [[nodiscard]] std::uint32_t Revision();  // ANY THREAD: changes whenever the panel should look again

    // API listeners
    void AddListener(SKETCH_API::Listener a_listener, void* a_user);
    void RemoveListener(SKETCH_API::Listener a_listener, void* a_user);
    void Notify(SKETCH_API::Event a_event, std::uint32_t a_book, std::int32_t a_page);
}
