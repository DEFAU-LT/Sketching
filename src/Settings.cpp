#include "Settings.h"

#include "SimpleIni.h"

namespace
{
    constexpr auto kPath = "Data/SKSE/Plugins/Sketching.ini";

    std::uint32_t Key(CSimpleIniA& a_ini, const char* a_name, std::uint32_t a_default)
    {
        const long v = a_ini.GetLongValue("Keys", a_name, static_cast<long>(a_default));
        return v > 0 && v < 0x100 ? static_cast<std::uint32_t>(v) : a_default;
    }
}

void Settings::Load()
{
    CSimpleIniA ini;
    ini.SetUnicode();
    ini.LoadFile(kPath);
    debug = ini.GetBoolValue("General", "bDebug", debug);
    stabilizer = std::clamp(static_cast<float>(ini.GetDoubleValue("General", "fStabilizer", stabilizer)), 0.0f, 0.95f);
    undoSteps = std::clamp(static_cast<int>(ini.GetLongValue("General", "iUndoSteps", undoSteps)), 1, 1000);
    eraserSize = std::clamp(static_cast<float>(ini.GetDoubleValue("General", "fEraserSize", eraserSize)), 1.0f, 200.0f);
    toggleKey = Key(ini, "iToggleKey", toggleKey);
    brushKey = Key(ini, "iBrushKey", brushKey);
    eraserKey = Key(ini, "iEraserKey", eraserKey);
    lineKey = Key(ini, "iLineKey", lineKey);
    shapeKey = Key(ini, "iShapeKey", shapeKey);
    pickerKey = Key(ini, "iPickerKey", pickerKey);
    swapKey = Key(ini, "iSwapKey", swapKey);
    mirrorKey = Key(ini, "iMirrorKey", mirrorKey);
    gridKey = Key(ini, "iGridKey", gridKey);
    fillKey = Key(ini, "iFillKey", fillKey);
    newLayerKey = Key(ini, "iNewLayerKey", newLayerKey);
    layerDownKey = Key(ini, "iLayerDownKey", layerDownKey);
    layerUpKey = Key(ini, "iLayerUpKey", layerUpKey);
    smallerKey = Key(ini, "iSmallerKey", smallerKey);
    biggerKey = Key(ini, "iBiggerKey", biggerKey);
    clearKey = Key(ini, "iClearKey", clearKey);
    Save();
    logger::info("Settings: stabilizer {:.2f}, {} undo steps, debug {}", stabilizer, undoSteps, debug);
}

void Settings::Save() const
{
    CSimpleIniA ini;
    ini.SetUnicode();
    ini.SetBoolValue("General", "bDebug", debug, "; detailed logging in My Games\\Skyrim Special Edition\\SKSE\\Sketching.log");
    ini.SetDoubleValue("General", "fStabilizer", stabilizer, "; the line follows the cursor with a delay that smooths it: 0 none - 0.95 strong (also in the panel)");
    ini.SetLongValue("General", "iUndoSteps", undoSteps, "; undo steps kept per book (for the session)");
    ini.SetDoubleValue("General", "fEraserSize", eraserSize, "; the eraser's starting size (page pixels)");
    ini.SetLongValue("Keys", "iToggleKey", static_cast<long>(toggleKey),
        "; DirectX scan codes (https://www.creationkit.com/index.php?title=Input_Script#DXScanCodes). They work while drawing is on.\n; Letters and digits follow your keyboard: on AZERTY, Z (Ctrl+Z) is the key marked Z. Give them as on QWERTY (Z = 44).\n; drawing on / off (the Sketch tab of Extended Book Menu turns it on by itself): K");
    ini.SetLongValue("Keys", "iBrushKey", static_cast<long>(brushKey), "; brush: B");
    ini.SetLongValue("Keys", "iEraserKey", static_cast<long>(eraserKey), "; eraser: E");
    ini.SetLongValue("Keys", "iLineKey", static_cast<long>(lineKey), "; straight line: L (or hold Ctrl with the brush)");
    ini.SetLongValue("Keys", "iShapeKey", static_cast<long>(shapeKey), "; rectangle, again ellipse: U (Ctrl: square / circle)");
    ini.SetLongValue("Keys", "iPickerKey", static_cast<long>(pickerKey), "; colour picker: I (or hold Alt)");
    ini.SetLongValue("Keys", "iSwapKey", static_cast<long>(swapKey), "; swap the two colours: X");
    ini.SetLongValue("Keys", "iMirrorKey", static_cast<long>(mirrorKey), "; mirror drawing: M");
    ini.SetLongValue("Keys", "iGridKey", static_cast<long>(gridKey), "; grid: G");
    ini.SetLongValue("Keys", "iFillKey", static_cast<long>(fillKey), "; shapes filled: F");
    ini.SetLongValue("Keys", "iNewLayerKey", static_cast<long>(newLayerKey), "; new layer: N");
    ini.SetLongValue("Keys", "iLayerDownKey", static_cast<long>(layerDownKey), "; the layer under: ,");
    ini.SetLongValue("Keys", "iLayerUpKey", static_cast<long>(layerUpKey), "; the layer over: .");
    ini.SetLongValue("Keys", "iSmallerKey", static_cast<long>(smallerKey), "; smaller (Shift: less opacity): [");
    ini.SetLongValue("Keys", "iBiggerKey", static_cast<long>(biggerKey), "; bigger (Shift: more opacity): ]");
    ini.SetLongValue("Keys", "iClearKey", static_cast<long>(clearKey), "; clear the layer on this page (Ctrl+Z brings it back): Delete");
    ini.SaveFile(kPath);
}
