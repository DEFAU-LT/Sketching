#pragma once

// Sketching.ini (Data/SKSE/Plugins). Rewritten with all keys on every start, so new settings appear
// with their defaults; also changed from the SKSE Menu Framework page (engine/SettingsMenu).
struct Settings
{
    static Settings& Get()
    {
        static Settings instance;
        return instance;
    }

    void Load();
    void Save() const;
    void ResetToDefaults() { *this = Settings{}; }  // the in-game settings page

    bool  debug = false;
    float stabilizer = 0.35f;   // 0 none - 0.95 strong: the line follows the cursor slower (smoother)
    int   undoSteps = 100;      // per book, for the session
    float eraserSize = 16.0f;   // its own size (the brush keeps its own)

    // keys (DirectX scan codes); they act while drawing is on (the Sketch tab, or the toggle key)
    std::uint32_t toggleKey = 0x25;  // K: drawing on / off (without Extended Book Menu, or any time)
    std::uint32_t brushKey = 0x30;   // B
    std::uint32_t eraserKey = 0x12;  // E
    std::uint32_t lineKey = 0x26;    // L
    std::uint32_t shapeKey = 0x16;   // U: rectangle, again: ellipse
    std::uint32_t pickerKey = 0x17;  // I: take a colour from the page
    std::uint32_t swapKey = 0x2D;    // X: the two colours swap
    std::uint32_t mirrorKey = 0x32;  // M: mirror (left / right)
    std::uint32_t gridKey = 0x22;    // G: grid
    std::uint32_t fillKey = 0x21;    // F: shapes filled or not
    std::uint32_t newLayerKey = 0x31;   // N
    std::uint32_t layerDownKey = 0x33;  // , : the layer under
    std::uint32_t layerUpKey = 0x34;    // . : the layer over
    std::uint32_t smallerKey = 0x1A;    // [ (Shift: less opacity)
    std::uint32_t biggerKey = 0x1B;     // ] (Shift: more opacity)
    std::uint32_t clearKey = 0xD3;      // Delete: clear the layer on this page (undo brings it back)
};
