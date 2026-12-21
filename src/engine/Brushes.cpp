#include "engine/Brushes.h"

#include "SimpleIni.h"

namespace engine::Brushes
{
    namespace
    {
        std::vector<Brush> g_brushes;

        Brush Builtin()
        {
            Brush b;
            b.id = "quill";
            b.name = "Quill";
            b.kind = "pen";
            b.size = 3;
            b.thin = 0.6f;
            b.taperStart = 0.5f;
            b.taperEnd = 0.8f;
            b.icon = "4,20 8,20 19,9 15,5 4,16 4,20|14,6 18,10";
            return b;
        }

        float F(CSimpleIniA& a_ini, const char* a_section, const char* a_key, float a_default)
        {
            return static_cast<float>(a_ini.GetDoubleValue(a_section, a_key, a_default));
        }

        std::string S(CSimpleIniA& a_ini, const char* a_section, const char* a_key, const std::string& a_default)
        {
            const char* v = a_ini.GetValue(a_section, a_key, nullptr);
            return v ? std::string(v) : a_default;
        }

        // An image brush in the player's own folder names its picture there (Image=tree.png). The game loads
        // pictures from Data only, so it is copied to Data/Textures/Sketching/Brushes/User/ (written by the
        // game itself, so Mod Organizer shows it at once) and the brush points there.
        bool BringPicture(Brush& a_brush, const std::filesystem::path& a_folder)
        {
            namespace fs = std::filesystem;
            const fs::path source = a_folder / fs::path(a_brush.image);
            std::error_code ec;
            if (!fs::is_regular_file(source, ec)) {
                return true;  // a path under Data (as the shipped brushes): used as it is
            }
            const fs::path rel = fs::path("Textures") / "Sketching" / "Brushes" / "User" / source.filename();
            const fs::path target = fs::path("Data") / rel;
            fs::create_directories(target.parent_path(), ec);
            const bool same = fs::exists(target, ec) && fs::file_size(target, ec) == fs::file_size(source, ec) &&
                              fs::last_write_time(target, ec) >= fs::last_write_time(source, ec);
            if (!same && !fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec)) {
                logger::warn("Brushes: [{}]: its picture {} could not be copied to Data/{} ({})", a_brush.id, source.string(), rel.generic_string(), ec.message());
                return false;
            }
            a_brush.image = rel.generic_string();
            logger::info("Brushes: [{}]: picture {} {} Data/{}", a_brush.id, source.filename().string(), same ? "already in" : "copied to", rel.generic_string());
            return true;
        }

        void Read(const std::filesystem::path& a_file, const std::filesystem::path& a_mine)
        {
            CSimpleIniA ini;
            ini.SetUnicode();
            if (ini.LoadFile(a_file.string().c_str()) < 0) {
                logger::warn("Brushes: {} could not be read", a_file.filename().string());
                return;
            }
            CSimpleIniA::TNamesDepend sections;
            ini.GetAllSections(sections);
            sections.sort(CSimpleIniA::Entry::LoadOrder());
            for (const auto& section : sections) {
                const char* id = section.pItem;
                Brush       b;
                b.id = id;
                b.name = S(ini, id, "Name", id);
                b.kind = S(ini, id, "Kind", "pen");
                b.icon = S(ini, id, "Icon", "");
                b.size = std::clamp(F(ini, id, "Size", b.size), 0.3f, 200.0f);
                b.minSize = std::clamp(F(ini, id, "MinSize", b.minSize), 0.3f, 200.0f);
                b.maxSize = std::clamp(F(ini, id, "MaxSize", b.maxSize), b.minSize, 300.0f);
                b.opacity = std::clamp(F(ini, id, "Opacity", b.opacity), 0.02f, 1.0f);
                b.thin = std::clamp(F(ini, id, "Thin", b.thin), 0.0f, 1.0f);
                b.taperStart = std::clamp(F(ini, id, "TaperStart", b.taperStart), 0.0f, 1.0f);
                b.taperEnd = std::clamp(F(ini, id, "TaperEnd", b.taperEnd), 0.0f, 1.0f);
                b.jitter = std::clamp(F(ini, id, "Jitter", b.jitter), 0.0f, 20.0f);
                b.strands = std::clamp(static_cast<int>(ini.GetLongValue(id, "Strands", b.strands)), 1, 12);
                b.grain = std::clamp(F(ini, id, "Grain", b.grain), 0.0f, 1.0f);
                b.spacing = std::clamp(F(ini, id, "Spacing", b.spacing), 0.05f, 20.0f);
                b.scatter = std::clamp(F(ini, id, "Scatter", b.scatter), 0.0f, 20.0f);
                b.sizeJitter = std::clamp(F(ini, id, "SizeJitter", b.sizeJitter), 0.0f, 1.0f);
                b.angleJitter = std::clamp(F(ini, id, "AngleJitter", b.angleJitter), 0.0f, 360.0f);
                b.alphaJitter = std::clamp(F(ini, id, "AlphaJitter", b.alphaJitter), 0.0f, 1.0f);
                b.follow = ini.GetBoolValue(id, "Follow", b.follow);
                b.outline = ini.GetBoolValue(id, "Outline", b.outline);
                b.shape = S(ini, id, "Shape", "");
                b.image = S(ini, id, "Image", "");
                b.blend = S(ini, id, "Blend", "normal");
                static const std::set<std::string> kinds{ "pen", "pencil", "charcoal", "marker", "stamp", "image" };
                if (!kinds.contains(b.kind)) {
                    logger::warn("Brushes: {} [{}]: Kind={} is not one of pen, pencil, charcoal, marker, stamp, image: pen used", a_file.filename().string(), id, b.kind);
                    b.kind = "pen";
                }
                if (b.kind == "stamp" && b.shape.empty()) {
                    logger::warn("Brushes: {} [{}]: a stamp needs a Shape: a dot used", a_file.filename().string(), id);
                    b.shape = "M 0 -0.5 Q 0.5 -0.5 0.5 0 Q 0.5 0.5 0 0.5 Q -0.5 0.5 -0.5 0 Q -0.5 -0.5 0 -0.5 Z";
                }
                if (b.kind == "image" && b.image.empty()) {
                    logger::warn("Brushes: {} [{}]: an image brush needs an Image: skipped", a_file.filename().string(), id);
                    continue;
                }
                if (b.kind == "image" && !a_mine.empty() && a_file.parent_path() == a_mine && !BringPicture(b, a_mine)) {
                    continue;
                }
                if (std::ranges::any_of(g_brushes, [&](const Brush& o) { return o.id == b.id; })) {
                    logger::warn("Brushes: [{}] is there twice: the one in {} skipped", id, a_file.filename().string());
                    continue;
                }
                g_brushes.push_back(std::move(b));
            }
        }

        void Set(RE::GFxMovie* a_movie, RE::GFxValue& a_obj, const char* a_name, const std::string& a_value)
        {
            RE::GFxValue v;
            a_movie->CreateString(&v, a_value.c_str());
            a_obj.SetMember(a_name, v);
        }

        void Set(RE::GFxValue& a_obj, const char* a_name, double a_value) { a_obj.SetMember(a_name, RE::GFxValue(a_value)); }
    }

    void Load()
    {
        g_brushes.clear();
        const std::filesystem::path folder = "Data/SKSE/Plugins/Sketching/Brushes";
        // the player's own folder, outside the game's Data (Documents\My Games\Skyrim Special Edition /
        // Sketching/Brushes): new files there are seen at once, also under Mod Organizer
        std::filesystem::path mine;
        if (const auto logs = SKSE::log::log_directory()) {
            mine = logs->parent_path() / "Sketching" / "Brushes";
            std::error_code made;
            std::filesystem::create_directories(mine, made);
        }
        std::vector<std::filesystem::path> files;
        for (const auto& dir : { folder, mine }) {
            std::vector<std::filesystem::path> here;
            std::error_code                    ec;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (entry.is_regular_file() && entry.path().extension() == ".ini") {
                    here.push_back(entry.path());
                }
            }
            std::ranges::sort(here, {}, [](const auto& p) { return p.filename(); });  // 00_Pens.ini, 10_Nature.ini...: the panel's order
            files.insert(files.end(), here.begin(), here.end());
        }
        for (const auto& file : files) {
            Read(file, mine);
        }
        // a PNG dropped in the player's folder is a brush by itself (no ini, no converter): a picture
        // brush named after the file, unless an ini there already uses it
        if (!mine.empty()) {
            std::vector<std::filesystem::path> pictures;
            std::error_code                    ec;
            for (const auto& entry : std::filesystem::directory_iterator(mine, ec)) {
                auto ext = entry.path().extension().string();
                std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (entry.is_regular_file() && ext == ".png") {
                    pictures.push_back(entry.path());
                }
            }
            std::ranges::sort(pictures);
            for (const auto& picture : pictures) {
                const auto file = picture.filename().string();
                const bool used = std::ranges::any_of(g_brushes, [&](const Brush& b) {
                    return std::filesystem::path(b.image).filename().string() == file;
                });
                if (used) {
                    continue;
                }
                Brush b;
                b.id = "pic_" + picture.stem().string();
                b.name = picture.stem().string();
                b.kind = "image";
                b.icon = "4,5 20,5 20,19 4,19 4,5|4,16 9,11 13,15 16,12 20,16";
                b.image = file;
                b.size = 24;
                b.spacing = 0.8f;
                b.scatter = 0.25f;
                b.sizeJitter = 0.3f;
                b.alphaJitter = 0.1f;
                if (std::ranges::any_of(g_brushes, [&](const Brush& o) { return o.id == b.id; }) || !BringPicture(b, mine)) {
                    continue;
                }
                logger::info("Brushes: {} is a brush by itself ([{}]; an ini block with Image={} sets its spacing, scatter...)", file, b.id, file);
                g_brushes.push_back(std::move(b));
            }
        }
        if (g_brushes.empty()) {
            logger::warn("Brushes: none found in {} or {} - only the built-in quill", folder.string(), mine.string());
            g_brushes.push_back(Builtin());
        }
        logger::info("Brushes: {} from {} file(s) (Data and {})", g_brushes.size(), files.size(), mine.string());
        for (const auto& b : g_brushes) {
            logger::info("  {} '{}' ({}, size {:g})", b.id, b.name, b.kind, b.size);
        }
    }

    const std::vector<Brush>& All() { return g_brushes; }

    const Brush* Find(const std::string& a_id)
    {
        const auto it = std::ranges::find(g_brushes, a_id, &Brush::id);
        return it == g_brushes.end() ? nullptr : &*it;
    }

    const Brush& Default()
    {
        static const Brush builtin = Builtin();
        return g_brushes.empty() ? builtin : g_brushes.front();
    }

    std::string ImageSrc(const Brush& a_brush)
    {
        if (a_brush.image.empty()) {
            return {};
        }
        auto path = a_brush.image;
        std::ranges::replace(path, '/', '\\');
        std::ranges::transform(path, path.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (path.starts_with("data\\")) {
            path.erase(0, 5);
        }
        return "img://" + path;  // the loader keys PNGs by the lower-cased path under Data, with '\'
    }

    void ToGFx(RE::GFxMovie* a_movie, RE::GFxValue& a_list)
    {
        a_movie->CreateArray(&a_list);
        for (const auto& b : g_brushes) {
            RE::GFxValue o;
            a_movie->CreateObject(&o);
            Set(a_movie, o, "id", b.id);
            Set(a_movie, o, "name", b.name);
            Set(a_movie, o, "kind", b.kind);
            Set(a_movie, o, "icon", b.icon);
            Set(a_movie, o, "shape", b.shape);
            Set(a_movie, o, "image", b.image);
            Set(a_movie, o, "src", ImageSrc(b));
            Set(a_movie, o, "blend", b.blend);
            Set(o, "size", b.size);
            Set(o, "minSize", b.minSize);
            Set(o, "maxSize", b.maxSize);
            Set(o, "opacity", b.opacity);
            Set(o, "thin", b.thin);
            Set(o, "taperStart", b.taperStart);
            Set(o, "taperEnd", b.taperEnd);
            Set(o, "jitter", b.jitter);
            Set(o, "strands", b.strands);
            Set(o, "grain", b.grain);
            Set(o, "spacing", b.spacing);
            Set(o, "scatter", b.scatter);
            Set(o, "sizeJitter", b.sizeJitter);
            Set(o, "angleJitter", b.angleJitter);
            Set(o, "alphaJitter", b.alphaJitter);
            o.SetMember("follow", RE::GFxValue(b.follow));
            o.SetMember("outline", RE::GFxValue(b.outline));
            a_list.PushBack(o);
        }
    }
}
