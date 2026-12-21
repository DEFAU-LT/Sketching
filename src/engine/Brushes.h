#pragma once

// Brushes: Data/SKSE/Plugins/Sketching/Brushes/*.ini, one brush per [section] (its id). Read at the
// start; the swfs get them as data and draw with them (see the shipped files for every setting).
namespace engine::Brushes
{
    struct Brush
    {
        std::string id;
        std::string name;
        std::string kind{ "pen" };  // pen | pencil | charcoal | marker | stamp | image
        std::string icon;           // the panel's icon: polylines in a 24 box ("x,y x,y|...")
        float       size{ 4 }, minSize{ 0.5f }, maxSize{ 120 };
        float       opacity{ 1 };
        float       thin{ 0 };        // faster = thinner (0 - 1)
        float       taperStart{ 0 };  // the ends get thin (0 - 1: how far in, in sizes x 4)
        float       taperEnd{ 0 };
        float       jitter{ 0 };      // pencil / charcoal: the line wanders (page pixels)
        int         strands{ 1 };     // pencil / charcoal: lines side by side
        float       grain{ 0 };       // how much the strands' ink varies (0 - 1)
        float       spacing{ 1 };     // stamps: apart, in sizes
        float       scatter{ 0 };     // stamps: off the line, in sizes
        float       sizeJitter{ 0 };  // stamps: 0 - 1
        float       angleJitter{ 0 }; // stamps: degrees
        float       alphaJitter{ 0 }; // stamps: 0 - 1
        bool        follow{ false };  // stamps: turned along the stroke
        bool        outline{ false }; // stamps: the shape drawn as lines (else filled)
        std::string shape;            // stamps: M x y L x y Q cx cy x y Z, in a box -0.5 .. 0.5 (y down)
        std::string image;            // image stamps: a picture under Data (Textures/Sketching/Brushes/x.png)
        std::string blend{ "normal" };// normal | multiply
    };

    void Load();
    [[nodiscard]] const std::vector<Brush>& All();
    [[nodiscard]] const Brush*              Find(const std::string& a_id);  // nullptr: none
    [[nodiscard]] const Brush&              Default();                      // the first
    // an image brush's picture as the game's image loader knows it: img://textures\sketching\...png
    [[nodiscard]] std::string ImageSrc(const Brush& a_brush);
    // the list for a swf: [{ id, name, kind, icon, size, ... }] (the field names as above)
    void ToGFx(RE::GFxMovie* a_movie, RE::GFxValue& a_list);
}
