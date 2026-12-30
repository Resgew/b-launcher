#include <core/base/fs.hpp>
#include <core/base/zip.hpp>
#include <core/installer/game_installer.hpp>
#include <core/instance/instance_manager.hpp>
#include <core/meta/game_layout.hpp>
#include <core/modpack/modpack.hpp>

#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <string>

namespace blb = b_launcher_base;
namespace inst = blb::instance;
namespace mp = blb::modpack;

namespace {

    int failures = 0;

    void check(bool condition, const char* label) {
        if (!condition) {
            std::fprintf(stderr, "FAIL [%s]\n", label);
            ++failures;
        }
    }

    void checkEq(const std::string& got, const std::string& want, const char* label) {
        if (got != want) {
            std::fprintf(stderr, "FAIL [%s]: got='%s', want='%s'\n", label, got.c_str(), want.c_str());
            ++failures;
        }
    }

    struct TempDir {
        std::filesystem::path path;
        explicit TempDir(const std::string& name) {
            path = std::filesystem::temp_directory_path() / name;
            (void) blb::fs::remove_all(path);
            (void) blb::fs::create_directories(path);
        }
        ~TempDir() {
            (void) blb::fs::remove_all(path);
        }
    };

    void testDisplayHelpers() {
        checkEq(inst::display_note(""), "", "display_note empty");
        checkEq(inst::display_note("   \t\r\n  "), "", "display_note whitespace");
        checkEq(inst::display_note("  生存周目  "), "生存周目", "display_note trim");
        checkEq(inst::display_note("第一行\r\n\n第二行\n第三行"), "第一行 第二行 第三行", "display_note multiline");

        inst::instance value;
        value.id = "1.21.4-Fabric";

        value.settings.notes.clear();
        checkEq(inst::display_name(value), "1.21.4-Fabric", "display_name empty note");
        checkEq(inst::title_with_id(value), "1.21.4-Fabric", "title_with_id empty note");

        value.settings.notes = "   \n  ";
        checkEq(inst::display_name(value), "1.21.4-Fabric", "display_name blank note");
        checkEq(inst::title_with_id(value), "1.21.4-Fabric", "title_with_id blank note");

        value.settings.notes = "1.21.4-Fabric";
        checkEq(inst::display_name(value), "1.21.4-Fabric", "display_name equal note");
        checkEq(inst::title_with_id(value), "1.21.4-Fabric", "title_with_id equal note");

        value.settings.notes = "  建筑服\r\n测试  ";
        checkEq(inst::display_name(value), "建筑服 测试", "display_name custom note");
        checkEq(inst::title_with_id(value), "建筑服 测试 (1.21.4-Fabric)", "title_with_id format");

        check(inst::matches_name(value, ""), "matches_name empty query");
        check(inst::matches_name(value, "fabric"), "matches_name id icase");
        check(inst::matches_name(value, "1.21.4"), "matches_name id prefix");
        check(inst::matches_name(value, "建筑"), "matches_name note utf8");
        check(inst::matches_name(value, "测试"), "matches_name note line 2");
        check(!inst::matches_name(value, "neoforge"), "matches_name miss");
    }

    void testExportOptionSerialization() {
        mp::export_options defaults;
        check(defaults.include_notes, "export_options default include_notes true");

        defaults.include_notes = false;
        auto dumped = mp::serialize_export_options(defaults);
        auto parsed = mp::parse_export_options(dumped);
        check(static_cast<bool>(parsed), "parse_export_options false ok");
        if (parsed) {
            check(!parsed->include_notes, "parse_export_options preserves false");
        }

        auto legacy = mp::parse_export_options(R"({"name":"legacy-pack","version":"1.0.0"})");
        check(static_cast<bool>(legacy), "parse_export_options legacy ok");
        if (legacy) {
            check(legacy->include_notes, "parse_export_options legacy defaults true");
        }
    }

    void testExportImportNotes() {
        TempDir root("blb-test-instance-notes");
        blb::meta::game_layout layout(root.path / ".minecraft");
        const std::string id = "Test-1.21.4";
        auto versionDir = layout.version_dir(id);
        check(static_cast<bool>(blb::fs::create_directories(versionDir)), "create version dir");

        nlohmann::json versionDoc = {
            {"id", id},
            {"type", "release"},
            {"mainClass", "net.minecraft.client.main.Main"},
            {"releaseTime", "2024-12-03T10:12:57+00:00"},
            {"libraries", nlohmann::json::array()},
        };
        check(static_cast<bool>(blb::fs::write_file_atomic(layout.version_json(id), versionDoc.dump(2))),
              "write version json");

        inst::instance_manager manager(layout);
        inst::instance_settings settings;
        settings.notes = "磁盘上的备注";
        check(static_cast<bool>(manager.save_settings(id, settings)), "save instance settings");

        blb::install::game_installer installer(layout, {});

        // 1. include_notes = true (reads from disk)
        auto packDisk = root.path / "disk.mrpack";
        mp::export_options optsDisk;
        optsDisk.name = id;
        optsDisk.include_notes = true;
        auto resDisk = mp::export_modpack(installer, id, versionDir, packDisk, optsDisk);
        check(static_cast<bool>(resDisk), "export disk notes ok");

        auto zipDisk = blb::zip_reader::open(packDisk);
        check(static_cast<bool>(zipDisk), "open disk pack");
        if (zipDisk) {
            check(zipDisk->contains("blb-instance.json"), "disk pack has root blb-instance.json");
            check(!zipDisk->contains("overrides/blb-instance.json"), "disk pack has no overrides blb-instance.json");
            auto idxText = zipDisk->read("modrinth.index.json");
            check(static_cast<bool>(idxText), "read modrinth.index.json");
            if (idxText) {
                auto idx = nlohmann::json::parse(*idxText, nullptr, false);
                check(idx.is_object() && !idx.contains("notes"), "modrinth.index.json has no notes field");
            }
        }
        auto readDisk = mp::read_modpack(packDisk);
        check(static_cast<bool>(readDisk), "read_modpack disk ok");
        if (readDisk) {
            checkEq(readDisk->notes, "磁盘上的备注", "read_modpack restores disk notes");
        }

        // 2. include_notes = true with runtime override
        auto packOverride = root.path / "override.mrpack";
        mp::export_options optsOverride;
        optsOverride.name = id;
        optsOverride.include_notes = true;
        optsOverride.notes = "内存中的最新备注";
        auto resOverride = mp::export_modpack(installer, id, versionDir, packOverride, optsOverride);
        check(static_cast<bool>(resOverride), "export override notes ok");

        auto readOverride = mp::read_modpack(packOverride);
        check(static_cast<bool>(readOverride), "read_modpack override ok");
        if (readOverride) {
            checkEq(readOverride->notes, "内存中的最新备注", "read_modpack restores override notes");
        }

        // 3. include_notes = false
        auto packNoNotes = root.path / "no-notes.mrpack";
        mp::export_options optsNoNotes;
        optsNoNotes.name = id;
        optsNoNotes.include_notes = false;
        optsNoNotes.notes = "不应导出";
        auto resNoNotes = mp::export_modpack(installer, id, versionDir, packNoNotes, optsNoNotes);
        check(static_cast<bool>(resNoNotes), "export without notes ok");

        auto zipNoNotes = blb::zip_reader::open(packNoNotes);
        check(static_cast<bool>(zipNoNotes), "open no-notes pack");
        if (zipNoNotes) {
            check(!zipNoNotes->contains("blb-instance.json"), "no-notes pack omits blb-instance.json");
        }
        auto readNoNotes = mp::read_modpack(packNoNotes);
        check(static_cast<bool>(readNoNotes), "read_modpack no-notes ok");
        if (readNoNotes) {
            checkEq(readNoNotes->notes, "", "read_modpack empty notes when omitted");
        }
    }

}

int main() {
    testDisplayHelpers();
    testExportOptionSerialization();
    testExportImportNotes();
    if (failures == 0) {
        std::printf("All instance_notes tests passed.\n");
        return 0;
    }
    std::fprintf(stderr, "%d test failure(s).\n", failures);
    return 1;
}
