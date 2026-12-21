// Sketching
// Copyright (C) 2026 DEFAU7LT
// SPDX-License-Identifier: GPL-3.0-or-later
// Source: https://github.com/DEFAU-LT/Sketching
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#include "Settings.h"
#include "Version.h"
#include "engine/Api.h"
#include "engine/Brushes.h"
#include "engine/Dbf.h"
#include "engine/Input.h"
#include "engine/Model.h"
#include "engine/Panel.h"
#include "engine/SettingsMenu.h"

// Sketching: draw on the pages of any book (a Dynamic Book Framework add-on, with a tab in Extended
// Book Menu): brushes, layers, shapes, undo, saved with the game. README.md.
namespace
{
    constexpr std::uint32_t kUniqueID = 'SKBK';
    constexpr std::uint32_t kDrawingsRecord = 'DRAW';

    void OnSave(SKSE::SerializationInterface* a_intfc) { engine::Model::Save(a_intfc, kDrawingsRecord); }

    void OnLoad(SKSE::SerializationInterface* a_intfc)
    {
        std::uint32_t type = 0, version = 0, length = 0;
        while (a_intfc->GetNextRecordInfo(type, version, length)) {
            if (type == kDrawingsRecord) {
                engine::Model::Load(a_intfc, version, length);
            }
        }
    }

    void OnRevert(SKSE::SerializationInterface*) { engine::Model::Revert(); }

    bool g_connected{ false };

    void OnMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        switch (a_msg->type) {
        case SKSE::MessagingInterface::kPostLoad:
            engine::Api::Install();
            engine::SettingsMenu::Register();
            break;
        case SKSE::MessagingInterface::kPostPostLoad:
            g_connected = engine::Dbf::Connect();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            if (!g_connected) {
                logger::error("Not started: Dynamic Book Framework 2.1 (API v10) is missing");
                break;
            }
            engine::Brushes::Load();
            engine::Panel::Install();
            engine::Panel::RegisterTab();
            engine::Input::Install();
            logger::info("Started");
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    SKSE::InitInfo info{};
    info.logLevel = REX::ELogLevel::Info;
    SKSE::Init(a_skse, info);
    logger::info("Sketching {}.{}.{}, runtime {}, built {} {}", Version::MAJOR, Version::MINOR, Version::PATCH, REL::Module::get().version(), __DATE__, __TIME__);
    Settings::Get().Load();
    if (auto* serialization = SKSE::GetSerializationInterface()) {
        serialization->SetUniqueID(kUniqueID);
        serialization->SetSaveCallback(OnSave);
        serialization->SetLoadCallback(OnLoad);
        serialization->SetRevertCallback(OnRevert);
    }
    if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
        logger::critical("Failed to register messaging listener");
        return false;
    }
    return true;
}
