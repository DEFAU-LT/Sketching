#include "engine/References.h"

namespace engine::References
{
    namespace
    {
        namespace fs = std::filesystem;

        struct Picture
        {
            std::string name;  // the file name without .png
            std::string src;
        };
        std::vector<Picture> g_pictures;

        struct State
        {
            int   index{ -1 };
            float opacity{ 0.35f };
            int   page{ -1 };
        };
        std::map<RE::FormID, State> g_books;
        std::uint32_t               g_revision{ 1 };

        fs::path Mine()
        {
            if (const auto logs = SKSE::log::log_directory()) {
                return logs->parent_path() / "Sketching" / "References";
            }
            return {};
        }

        std::string Lower(std::string a_text)
        {
            std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return a_text;
        }

        // img://textures\sketching\references\name.png: the loader keys PNGs by the lower-cased path under Data
        std::string Src(const fs::path& a_rel)
        {
            auto path = Lower(a_rel.generic_string());
            std::ranges::replace(path, '/', '\\');
            return "img://" + path;
        }
    }

    void Scan()
    {
        const fs::path rel = fs::path("Textures") / "Sketching" / "References";
        const fs::path data = fs::path("Data") / rel;
        const fs::path mine = Mine();
        std::error_code ec;
        if (!mine.empty()) {
            fs::create_directories(mine, ec);
        }
        // the player's pictures, copied into Data (only when new or changed)
        if (!mine.empty()) {
            for (const auto& entry : fs::directory_iterator(mine, ec)) {
                if (!entry.is_regular_file() || Lower(entry.path().extension().string()) != ".png") {
                    continue;
                }
                const fs::path target = data / entry.path().filename();
                std::error_code e2;
                fs::create_directories(data, e2);
                const bool same = fs::exists(target, e2) && fs::file_size(target, e2) == entry.file_size(e2) &&
                                  fs::last_write_time(target, e2) >= entry.last_write_time(e2);
                if (!same && !fs::copy_file(entry.path(), target, fs::copy_options::overwrite_existing, e2)) {
                    logger::warn("References: {} could not be copied to Data/{} ({})", entry.path().filename().string(), rel.generic_string(), e2.message());
                }
            }
        }
        std::vector<Picture> found;
        for (const auto& entry : fs::directory_iterator(data, ec)) {
            if (entry.is_regular_file() && Lower(entry.path().extension().string()) == ".png") {
                found.push_back({ entry.path().stem().string(), Src(rel / entry.path().filename()) });
            }
        }
        std::ranges::sort(found, {}, [](const Picture& p) { return Lower(p.name); });
        if (found.size() != g_pictures.size()) {
            logger::info("References: {} picture(s) (put PNGs in {})", found.size(), mine.string());
        }
        g_pictures = std::move(found);
        for (auto& [book, state] : g_books) {
            if (state.index >= static_cast<int>(g_pictures.size())) {
                state.index = -1;
            }
        }
        ++g_revision;
    }

    int Count() { return static_cast<int>(g_pictures.size()); }

    std::optional<Shown> For(RE::FormID a_book)
    {
        const auto it = g_books.find(a_book);
        if (it == g_books.end() || it->second.index < 0 || it->second.index >= Count()) {
            return std::nullopt;
        }
        const auto& p = g_pictures[it->second.index];
        return Shown{ p.src, p.name, it->second.opacity, it->second.page };
    }

    void Step(RE::FormID a_book, int a_direction, int a_page)
    {
        Scan();
        auto&     s = g_books[a_book];
        const int n = Count();
        if (n == 0) {
            s.index = -1;
            logger::info("References: no pictures: put PNGs in {}", Mine().string());
            return;
        }
        // none, 0, 1 ... n-1, none
        int i = s.index + (a_direction < 0 ? -1 : 1);
        if (i < -1) {
            i = n - 1;
        } else if (i >= n) {
            i = -1;
        }
        s.index = i;
        if (a_page >= 0) {
            s.page = a_page;
        }
        ++g_revision;
        if (i >= 0) {
            logger::info("References: '{}' on page {} ({:.0f}%)", g_pictures[i].name, s.page, s.opacity * 100.0f);
        }
    }

    void SetOpacity(RE::FormID a_book, float a_opacity)
    {
        g_books[a_book].opacity = std::clamp(a_opacity, 0.05f, 1.0f);
        ++g_revision;
    }

    void MoveTo(RE::FormID a_book, int a_page)
    {
        if (a_page >= 0) {
            g_books[a_book].page = a_page;
            ++g_revision;
        }
    }

    void Off(RE::FormID a_book)
    {
        g_books[a_book].index = -1;
        ++g_revision;
    }

    std::uint32_t Revision() { return g_revision; }

    std::string Folder() { return Mine().string(); }
}
