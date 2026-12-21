#pragma once

// The Sketch tab in Extended Book Menu (its panel: Interface/Sketching/SketchPanel.swf) and
// skse.plugins.Sketching.Call, which both our swfs use.
namespace engine::Panel
{
    void Install();      // kDataLoaded: the Scaleform function
    void RegisterTab();  // kDataLoaded: the tab (if Extended Book Menu is there)
}
