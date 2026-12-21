#include "engine/Dbf.h"

#include "engine/Session.h"

namespace engine::Dbf
{
    namespace
    {
        DBF_API::IFramework1* g_api{ nullptr };

        class Addon final : public DBF_API::IBookAddon
        {
        public:
            void OnBookClosing() override { Session::OnBookClosing(); }
            void OnBookClosed() override { Session::OnBookClosed(); }
            void OnMenuGone() override { Session::OnBookClosed(); }
            void OnFrame(float a_seconds) override { Session::Tick(a_seconds); }
            // INPUT THREAD: a press on the book (not on an add-on's interface). Drawing: the left button is ours
            bool OnMouse(bool a_right, bool) override
            {
                if (a_right || !Session::Active()) {
                    return false;
                }
                Session::QueuePress();
                return true;
            }
        };

        Addon g_addon;

        void OnEvent(DBF_API::Event a_event, std::uint32_t a_book, void*)
        {
            if (a_event == DBF_API::Event::kBookOpened) {
                SKSE::GetTaskInterface()->AddUITask([a_book] { Session::OnBookOpened(a_book); });
            }
        }
    }

    bool Connect()
    {
        DBF_API::Request request;
        request.version = 10;
        SKSE::GetMessagingInterface()->Dispatch(DBF_API::kRequestMessage, &request, sizeof(request), DBF_API::kPluginName);
        if (!request.api || request.api->Version() < 10) {
            logger::error("Dynamic Book Framework: not found, or older than API v10 (2.1 with PickPage). Sketching stays off.");
            return false;
        }
        g_api = request.api;
        logger::info("Dynamic Book Framework: API v{}", g_api->Version());
        g_api->AddListener(OnEvent, nullptr);
        if (!g_api->RegisterAddon(&g_addon)) {
            logger::error("Dynamic Book Framework: our book menu add-on was refused");
        }
        return true;
    }

    DBF_API::IFramework1* Api() { return g_api; }
    RE::FormID            OpenBook() { return g_api ? g_api->GetOpenBook() : 0; }
    bool                  IsWriting() { return g_api && g_api->IsWriting(); }
}
