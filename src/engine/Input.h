#pragma once

// The keyboard and the mouse's release while drawing (a press on the book reaches us from the
// framework: Dbf.cpp). Keys act only while drawing is on and nothing is typed.
namespace engine::Input
{
    void Install();  // kDataLoaded
    [[nodiscard]] std::string KeyName(std::uint32_t a_code);  // a key of the settings (QWERTY codes), by its letter
    [[nodiscard]] std::uint32_t Logical(std::uint32_t a_code);  // a pressed key -> the settings' code for what it types
}
