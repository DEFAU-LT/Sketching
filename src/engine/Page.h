#pragma once

#include "engine/Model.h"

// The page movie (the Book Menu's book.swf, whose clips are drawn onto the book's pages): our
// Interface/Sketching/SketchPage.swf is loaded into it, and draws there what we send. UI thread.
namespace engine::Page
{
    void Reset();                    // the book closed: loaded again next time
    bool Update();                   // every frame: loads the swf; true once it is ready
    [[nodiscard]] bool Ready();

    // the page's text area in the page movie's pixels (the drawing's units), and what each slot shows
    // now ("" a slot cleared or not drawn: the book rebuilt its pages)
    bool Tokens(float& a_w, float& a_h, std::array<std::string, 4>& a_tokens);

    void SendBrushes();
    void Render(int a_slot, RE::FormID a_book, int a_page, const std::string& a_token);  // the whole page
    void Append(int a_slot, const Model::Stroke& a_stroke, const std::string& a_token);  // one more stroke
    void Clear(int a_slot);  // nothing (a slot showing no page of ours)

    // the stroke being drawn (live): its look, then its new points; a shape: all of it each time
    void LiveBegin(int a_slot, const Model::Stroke& a_spec, bool a_mirror);
    void LiveAdd(const std::vector<Model::Point>& a_points);
    void LiveShape(int a_slot, const Model::Stroke& a_stroke, bool a_mirror);
    void LiveEnd();

    // the brush's ring under the cursor (a_slot -1: hidden); a_style 0 brush, 1 eraser, 2 picker
    void Hover(int a_slot, float a_x, float a_y, float a_radius, int a_style);

    // a point of the page image (the framework's PagePoint.fx/fy) in the drawing's units on that slot,
    // as the page movie itself places it (its visible stage, the slot's clip); false: not ready
    bool ToPage(int a_slot, float a_fx, float a_fy, float& a_x, float& a_y);
    void Guides(bool a_on, bool a_grid, bool a_mirror);  // drawing is on: the grid, the mirror line
}
