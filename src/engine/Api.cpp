#include "engine/Api.h"

#include <cstring>

#include "SketchingAPI.h"
#include "engine/Brushes.h"
#include "engine/Model.h"
#include "engine/Session.h"

namespace engine::Api
{
    namespace
    {
        void Copy(const std::string& a_from, char* a_to, std::size_t a_size)
        {
            if (!a_to || a_size == 0) {
                return;
            }
            const auto n = std::min(a_from.size(), a_size - 1);
            std::copy_n(a_from.data(), n, a_to);
            a_to[n] = '\0';
        }

        class Sketching final : public SKETCH_API::ISketching1
        {
        public:
            std::uint32_t Version() const override { return SKETCH_API::kVersion; }

            std::uint32_t AddStroke(std::uint32_t a_book, std::int32_t a_page, const SKETCH_API::StrokeDesc* a_stroke) override
            {
                if (!a_book || a_page < 0 || !a_stroke || !a_stroke->points || a_stroke->pointCount == 0) {
                    return 0;
                }
                const auto* brush = a_stroke->brush ? Brushes::Find(a_stroke->brush) : nullptr;
                const auto& b = brush ? *brush : Brushes::Default();
                Model::Stroke s;
                s.brush = b.id;
                s.color = a_stroke->color & 0xFFFFFF;
                s.size = a_stroke->size > 0 ? a_stroke->size : b.size;
                s.opacity = a_stroke->opacity > 0 ? std::min(a_stroke->opacity, 1.0f) : b.opacity;
                s.kind = static_cast<Model::Kind>(std::min<std::uint8_t>(static_cast<std::uint8_t>(a_stroke->shape), 3));
                s.fill = a_stroke->fill;
                s.layer = a_stroke->layer ? a_stroke->layer : Model::ActiveLayer(a_book);
                s.seed = a_stroke->seed ? a_stroke->seed : 0x9E3779B9u ^ a_stroke->pointCount;
                for (std::uint32_t i = 0; i < a_stroke->pointCount; ++i) {
                    s.points.push_back({ a_stroke->points[i * 3], a_stroke->points[i * 3 + 1], a_stroke->points[i * 3 + 2] });
                }
                const auto id = Model::AddStroke(a_book, a_page, std::move(s));
                SKSE::GetTaskInterface()->AddUITask([] { Session::Changed(); });
                return id;
            }

            std::uint32_t GetStrokeCount(std::uint32_t a_book, std::int32_t a_page) const override
            {
                return static_cast<std::uint32_t>(Model::PageStrokes(a_book, a_page).size());
            }

            std::uint32_t GetStroke(std::uint32_t a_book, std::int32_t a_page, std::uint32_t a_index, SKETCH_API::StrokeDesc* a_out, char* a_brush,
                std::size_t a_brushSize, float* a_points, std::uint32_t a_maxPoints) const override
            {
                const auto strokes = Model::PageStrokes(a_book, a_page);
                if (a_index >= strokes.size()) {
                    return 0;
                }
                const auto& s = strokes[a_index];
                if (a_out) {
                    a_out->brush = nullptr;
                    a_out->color = s.color;
                    a_out->size = s.size;
                    a_out->opacity = s.opacity;
                    a_out->shape = static_cast<SKETCH_API::Shape>(s.kind);
                    a_out->fill = s.fill;
                    a_out->layer = s.layer;
                    a_out->seed = s.seed;
                    a_out->points = nullptr;
                    a_out->pointCount = static_cast<std::uint32_t>(s.points.size());
                }
                Copy(s.brush, a_brush, a_brushSize);
                for (std::uint32_t i = 0; a_points && i < a_maxPoints && i < s.points.size(); ++i) {
                    a_points[i * 3] = s.points[i].x;
                    a_points[i * 3 + 1] = s.points[i].y;
                    a_points[i * 3 + 2] = s.points[i].w;
                }
                return static_cast<std::uint32_t>(s.points.size());
            }

            bool ClearPage(std::uint32_t a_book, std::int32_t a_page, std::uint32_t a_layer) override
            {
                const bool ok = Model::ClearLayer(a_book, a_page, a_layer ? a_layer : Model::ActiveLayer(a_book));
                SKSE::GetTaskInterface()->AddUITask([] { Session::Changed(); });
                return ok;
            }

            bool HasDrawings(std::uint32_t a_book) const override { return Model::HasDrawings(a_book); }

            std::uint32_t GetLayers(std::uint32_t a_book, SKETCH_API::LayerDesc* a_out, std::uint32_t a_max) const override
            {
                const auto layers = Model::Layers(a_book);
                for (std::uint32_t i = 0; a_out && i < a_max && i < layers.size(); ++i) {
                    a_out[i].id = layers[i].id;
                    Copy(layers[i].name, a_out[i].name, sizeof(a_out[i].name));
                    a_out[i].visible = layers[i].visible;
                    a_out[i].opacity = layers[i].opacity;
                    a_out[i].locked = layers[i].locked;
                }
                return static_cast<std::uint32_t>(layers.size());
            }

            std::uint32_t AddLayer(std::uint32_t a_book, const char* a_name) override
            {
                const auto id = Model::AddLayer(a_book, a_name ? a_name : "");
                SKSE::GetTaskInterface()->AddUITask([] { Session::Changed(); });
                return id;
            }

            std::uint32_t GetBrushCount() const override { return static_cast<std::uint32_t>(Brushes::All().size()); }

            bool GetBrush(std::uint32_t a_index, char* a_id, std::size_t a_idSize, char* a_name, std::size_t a_nameSize) const override
            {
                const auto& all = Brushes::All();
                if (a_index >= all.size()) {
                    return false;
                }
                Copy(all[a_index].id, a_id, a_idSize);
                Copy(all[a_index].name, a_name, a_nameSize);
                return true;
            }

            bool SetTool(const char* a_brush, float a_size, float a_opacity, std::int64_t a_color) override
            {
                std::string brush = a_brush ? a_brush : "";
                if (!brush.empty() && !Brushes::Find(brush)) {
                    return false;
                }
                SKSE::GetTaskInterface()->AddUITask([brush, a_size, a_opacity, a_color] {
                    if (!brush.empty()) {
                        Session::SetBrush(brush);
                    }
                    if (a_size > 0) {
                        Session::SetSize(a_size);
                    }
                    if (a_opacity > 0) {
                        Session::SetOpacity(a_opacity);
                    }
                    if (a_color >= 0) {
                        Session::SetColor(static_cast<std::uint32_t>(a_color));
                    }
                });
                return true;
            }

            bool IsDrawing() const override { return Session::Active(); }

            void SetDrawing(bool a_on) override
            {
                SKSE::GetTaskInterface()->AddUITask([a_on] { Session::SetKeyOn(a_on); });
            }

            void AddListener(SKETCH_API::Listener a_listener, void* a_user) override { Session::AddListener(a_listener, a_user); }
            void RemoveListener(SKETCH_API::Listener a_listener, void* a_user) override { Session::RemoveListener(a_listener, a_user); }

            std::size_t GetDrawingData(std::uint32_t a_book, void* a_out, std::size_t a_size) const override
            {
                const auto data = Model::Export(a_book);
                if (a_out) {
                    std::memcpy(a_out, data.data(), std::min(a_size, data.size()));
                }
                return data.size();
            }

            bool SetDrawingData(std::uint32_t a_book, const void* a_data, std::size_t a_size) override
            {
                if (!a_book || (!a_data && a_size > 0)) {
                    return false;
                }
                const bool ok = Model::Import(a_book, std::string_view(static_cast<const char*>(a_data), a_size));
                if (ok) {
                    SKSE::GetTaskInterface()->AddUITask([] { Session::Changed(); });
                } else {
                    logger::warn("API: the drawing for {:08X} ({} bytes) could not be read", a_book, a_size);
                }
                return ok;
            }
        };

        Sketching g_api;

        void OnMessage(SKSE::MessagingInterface::Message* a_msg)
        {
            if (!a_msg || a_msg->type != SKETCH_API::kRequestMessage || a_msg->dataLen < sizeof(SKETCH_API::Request) || !a_msg->data) {
                return;
            }
            auto& request = *static_cast<SKETCH_API::Request*>(a_msg->data);
            if (request.version == 0 || request.version > SKETCH_API::kVersion) {
                logger::warn("API: {} asked for version {}, this is version {}", a_msg->sender ? a_msg->sender : "?", request.version, SKETCH_API::kVersion);
                return;
            }
            request.api = &g_api;
            logger::info("API: handed to {}", a_msg->sender ? a_msg->sender : "?");
        }
    }

    void Install()
    {
        if (!SKSE::GetMessagingInterface()->RegisterListener(nullptr, OnMessage)) {
            logger::warn("API: could not listen for requests");
        }
    }
}
