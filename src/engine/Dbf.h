#pragma once

#include "DynamicBookFrameworkAPI.h"

// Dynamic Book Framework: its API (v10: PickPage, PageForSlot) and our book menu add-on.
namespace engine::Dbf
{
    bool Connect();  // kPostPostLoad; false: missing or older than v10 (Sketching stays off)
    [[nodiscard]] DBF_API::IFramework1* Api();
    [[nodiscard]] RE::FormID            OpenBook();  // 0: none
    [[nodiscard]] bool                  IsWriting();
}
