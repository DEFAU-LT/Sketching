#pragma once

// Reference pictures: a PNG shown faintly on a page, under the drawing, to draw over (a guide: it is
// not part of the drawing and is not saved). The player's own folder (Documents\My Games\Skyrim
// Special Edition\Sketching\References) is read; the game loads pictures from Data only, so each is
// copied to Data/Textures/Sketching/References/. One reference per book, on one of its pages, for as
// long as the game runs. UI thread.
namespace engine::References
{
    struct Shown
    {
        std::string src;  // img://... for the page movie
        std::string name;
        float       opacity{ 0.35f };
        int         page{ -1 };
    };

    void Scan();  // the folder read again (the panel's arrows also do it)
    [[nodiscard]] int Count();
    [[nodiscard]] std::optional<Shown> For(RE::FormID a_book);

    // the next / previous picture (past the last: none), put on a_page
    void Step(RE::FormID a_book, int a_direction, int a_page);
    void SetOpacity(RE::FormID a_book, float a_opacity);
    void MoveTo(RE::FormID a_book, int a_page);
    void Off(RE::FormID a_book);
    [[nodiscard]] std::uint32_t Revision();  // changes whenever what is shown changes
    [[nodiscard]] std::string   Folder();    // the player's folder, for the panel's hint
}
