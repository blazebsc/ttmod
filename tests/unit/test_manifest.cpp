#include "ttmod/manifest.hpp"
#include "ttmod/modgraph.hpp"
#include "ttmod/modid.hpp"
#include "ttmod/version.hpp"
#include <cassert>
#include <cstdio>
#include <utility>

// Test helper: every id here is a literal we control, so parse must succeed.
static ttmod::ModId mid(const char* s) {
    auto r = ttmod::ModId::parse(s);
    assert(r.ok());
    return r.value();
}

static ttmod::VersionConstraint con(const char* s) {
    auto r = ttmod::VersionConstraint::parse(s);
    assert(r.ok());
    return std::move(r).value();
}

static std::string manifest_with_games(const std::vector<std::string>& games) {
    std::string text = "{\"id\":\"g\",\"api\":1,\"games\":[";
    for (size_t i = 0; i < games.size(); ++i) {
        if (i) text += ",";
        text += "\"" + games[i] + "\"";
    }
    return text + "]}";
}

static void expect_manifest_error(const std::string& text, const char* category, const std::string& message_part) {
    auto r = ttmod::parse_manifest(text);
    assert(!r.ok());
    assert(r.error().category == category);
    assert(r.error().message.find(message_part) != std::string::npos);
}

int main() {
    auto good = ttmod::parse_manifest("{ \"id\": \"hello.mcsm\", \"version\": \"1.0.0\", \"api\": 1, "
                                      "\"games\": [\"minecraft-story-mode:s1\"], \"extra\": {\"a\":1} }")
                    .value();
    assert(good.identity.id == mid("hello.mcsm") && good.identity.version.str() == "1.0.0");
    assert(good.compat.api == 1 && good.compat.games.size() == 1 && good.compat.games[0] == "minecraft-story-mode:s1");
    assert(good.overrides.priority == 100 && good.enabled && good.overrides.files.empty()); // defaults

    auto multi = ttmod::parse_manifest("{\"id\":\"x\",\"api\":2,\"games\":[\"a\",\"b\"]}").value();
    assert(multi.compat.games.size() == 2 && multi.identity.version.str().empty());

    auto res = ttmod::parse_manifest("{\"id\":\"r.mod\",\"api\":1,\"priority\":200,\"enabled\":false,"
                                     "\"files\":{\"archives/x.lua\":\"files/archives/x.lua\",\"a/b\":\"c/d\"}}")
                   .value();
    assert(res.overrides.priority == 200 && !res.enabled && res.overrides.files.size() == 2);
    assert(res.overrides.files[0].first == "archives/x.lua" && res.overrides.files[0].second == "files/archives/x.lua");

    auto normalized = ttmod::parse_manifest("{\"id\":\"paths\",\"api\":1,\"plugin\":\"./plugins/x.dll\","
                                            "\"files\":{\"a/x.lua\":\"files\\\\sub\\\\..\\\\x.lua\"}}")
                          .value();
    assert(normalized.overrides.files[0].first == "a/x.lua" && normalized.overrides.files[0].second == "files/x.lua");
    assert(normalized.plugin.path == "plugins/x.dll");

    assert(!ttmod::parse_manifest("").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"x\"}").ok());               // missing api
    assert(!ttmod::parse_manifest("{\"api\":1}").ok());                  // missing id
    assert(!ttmod::parse_manifest("{\"id\":1,\"api\":1}").ok());         // id not string
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":\"1\"}").ok()); // api not int
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"priority\":\"hi\"}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"enabled\":\"yes\"}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"files\":[]}").ok()); // files not object
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"files\":{\"a\":1}}").ok());

    auto valid_games =
        ttmod::parse_manifest(manifest_with_games({"a", "minecraft-story-mode:s1", "x:s123", "x:s10"})).value();
    assert(valid_games.compat.games.size() == 4);
    assert(valid_games.compat.games[0] == "a" && valid_games.compat.games[1] == "minecraft-story-mode:s1" &&
           valid_games.compat.games[2] == "x:s123" && valid_games.compat.games[3] == "x:s10");
    for (const char* bad : {"", "Minecraft", "a:s", "a:sx", "a:s1234", "a b", ":s1", "a:s0", "a:s01", "a:s001"}) {
        auto failed = ttmod::parse_manifest(manifest_with_games({bad}));
        assert(!failed.ok() && failed.error().category == ttmod::errcat::kType);
        assert(failed.error().message == std::string("bad games: ") + bad);
    }
    const std::string long_game(65, 'a');
    auto long_game_result = ttmod::parse_manifest(manifest_with_games({long_game}));
    assert(!long_game_result.ok() && long_game_result.error().category == ttmod::errcat::kType);
    assert(long_game_result.error().message == "bad games: " + long_game);
    expect_manifest_error(manifest_with_games({"a", "a"}), ttmod::errcat::kDuplicate, "a");

    {
        ttmod::ModCompatibility compat;
        compat.api = 0;
        assert(!compat.supports_api(3));
        compat.api = 1;
        assert(compat.supports_api(3));
        compat.api = 3;
        assert(compat.supports_api(3));
        compat.api = 4;
        assert(!compat.supports_api(3));

        compat.games = {"g:s1", "bare"};
        assert(compat.supports_game("g", 1));
        assert(compat.supports_game("bare", 2));
        assert(!compat.supports_game("g", 2));
        ttmod::ModCompatibility no_games;
        assert(!no_games.supports_game("g", 1));

        compat.arch = ttmod::Architecture::Any;
        assert(compat.supports_arch(ttmod::Architecture::X86));
        assert(compat.supports_arch(ttmod::Architecture::X64));
        compat.arch = ttmod::Architecture::X64;
        assert(!compat.supports_arch(ttmod::Architecture::X86));
        assert(compat.supports_arch(ttmod::Architecture::X64));
    }

    auto plug = ttmod::parse_manifest(
                    "{\"id\":\"p\",\"api\":1,\"plugin\":\"plugins/p.dll\",\"arch\":\"x86\",\"package_format\":1}")
                    .value();
    assert(plug.plugin.path == "plugins/p.dll" && plug.compat.arch == ttmod::Architecture::X86 &&
           plug.package_format == 1);
    auto plugdef = ttmod::parse_manifest("{\"id\":\"p\",\"api\":1}").value();
    assert(plugdef.plugin.path.empty() && plugdef.compat.arch == ttmod::Architecture::Any &&
           plugdef.package_format == 1);

    auto dep = ttmod::parse_manifest(
                   "{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"base\",\"version\":\"2.0\"},{\"id\":\"opt\"}],"
                   "\"conflicts\":[\"rival\"]}")
                   .value();
    assert(dep.deps.depends.size() == 2 && dep.deps.conflicts.size() == 1);
    assert(dep.deps.depends[0].id == mid("base") && dep.deps.depends[0].constraint.str() == "2.0");
    assert(dep.deps.depends[1].id == mid("opt") && dep.deps.depends[1].constraint.empty());
    assert(dep.deps.conflicts[0].id == mid("rival"));

    // Soft deps + reasons + presentation metadata (Fabric/NeoForge parity).
    auto soft =
        ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"license\":\"MIT\",\"authors\":[\"Ada\",\"Bo\"],"
                              "\"homepage\":\"https://example.invalid/m\","
                              "\"depends\":[{\"id\":\"buddy\",\"optional\":true,\"reason\":\"better together\"}],"
                              "\"conflicts\":[{\"id\":\"rival\",\"reason\":\"both rewrite the menu\"}]}")
            .value();
    assert(soft.deps.depends.size() == 1 && soft.deps.depends[0].optional);
    assert(soft.deps.depends[0].reason == "better together");
    assert(soft.deps.conflicts.size() == 1 && soft.deps.conflicts[0].id == mid("rival") &&
           soft.deps.conflicts[0].reason == "both rewrite the menu");
    assert(soft.presentation.license == "MIT" && soft.presentation.homepage == "https://example.invalid/m");
    assert(soft.presentation.authors.size() == 2 && soft.presentation.authors[0] == "Ada");
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"x\",\"optional\":\"yes\"}]}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"depends\":[{\"version\":\"1\"}]}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"conflicts\":\"x\"}").ok());
    // Dependency and conflict ids go through the same canonical validator.
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"../evil\"}]}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"conflicts\":[\"..\\\\evil\"]}").ok());
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"m\"}]}", ttmod::errcat::kType, "m");
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"conflicts\":[\"m\"]}", ttmod::errcat::kType, "m");
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"base\"},{\"id\":\"base\"}]}",
                          ttmod::errcat::kDuplicate, "base");
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"conflicts\":[\"base\",\"base\"]}", ttmod::errcat::kDuplicate,
                          "base");
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"base\"}],\"conflicts\":[\"base\"]}",
                          ttmod::errcat::kType, "base");
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"runtimes\":[\"lua\",\"lua\"]}", ttmod::errcat::kDuplicate, "lua");
    expect_manifest_error("{\"id\":\"m\",\"api\":1,\"permissions\":[\"game.read\",\"game.read\"]}",
                          ttmod::errcat::kDuplicate, "game.read");

    // Version + VersionConstraint are parsed, never constructed raw.
    {
        auto v = [](const char* s) { return ttmod::Version::parse(s).value(); };
        auto c = [](const char* s) { return ttmod::VersionConstraint::parse(s).value(); };
        assert(v("1.0.0").compare(v("1.0.0")) == 0);
        assert(v("1.2").compare(v("1.2.0")) == 0);
        assert(v("2.0").compare(v("1.9.9")) > 0);
        assert(v("1.9").compare(v("1.10")) < 0);
        assert(v("1.0.0-beta").compare(v("1.0.0")) < 0); // prerelease below release
        assert(v("").compare(v("0.0.1")) < 0);
        assert(c("").satisfied_by(v("9.9")));
        assert(c("2.0").satisfied_by(v("2.1.0")));
        assert(!c("3.0").satisfied_by(v("2.1.0")));
        assert(c("=2.1.0").satisfied_by(v("2.1.0")));
        assert(!c("=2.1.0").satisfied_by(v("2.1.1")));
        assert(c("<3.0").satisfied_by(v("2.9.9")));
        assert(c(">2.0").satisfied_by(v("2.0.1")));
    }

    // Malformed and overflowing versions fail the manifest (bounded policy).
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"version\":\"1.x\"}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"version\":\"9999999999\"}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"version\":\"1.0.0.0.0\"}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"x\",\"api\":1,\"version\":1}").ok());
    // A malformed dependency constraint also fails the manifest.
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"b\",\"version\":\">=x.y\"}]}").ok());
    assert(!ttmod::parse_manifest("{\"id\":\"m\",\"api\":1,\"depends\":[{\"id\":\"b\",\"version\":\">=\"}]}").ok());

    // Dependency graph over a present set (replaces per-mod string checks).
    auto mk = [](const char* id, const char* ver) {
        ttmod::ModManifest m;
        m.identity.id = mid(id);
        m.identity.version = ttmod::Version::parse(ver).value();
        return m;
    };
    {
        ttmod::ModManifest base = mk("base", "2.1.0"), addon = mk("addon", "1.0"), opt = mk("opt", "1.0"),
                           rival = mk("rival", "1.0");
        addon.deps.depends = {{mid("base"), con("2.0")}, {mid("opt"), con("")}};
        auto r = ttmod::resolve_dependencies({base, addon, opt, rival});
        assert(r.blocked(mid("addon")) == false);
        assert(r.load_order.front() == mid("base")); // deps first
    }
    {
        // missing dependency blocks the dependent only
        ttmod::ModManifest a = mk("a", "1.0");
        a.deps.depends = {{mid("ghost"), con("")}};
        auto r = ttmod::resolve_dependencies({a, mk("b", "1.0")});
        assert(r.blocked(mid("a")) && !r.blocked(mid("b")));
        bool found = false;
        for (auto& p : r.problems)
            if (p.mod == mid("a") && p.category == "missing") found = true;
        assert(found);
    }
    {
        // soft dependency: missing = warning, mod still loads (with reason)
        ttmod::ModManifest a = mk("a", "1.0");
        a.deps.depends = {{mid("buddy"), con(""), true, "better together"}};
        auto r = ttmod::resolve_dependencies({a});
        assert(!r.blocked(mid("a")));
        assert(r.warnings.size() == 1 && r.warnings[0].mod == mid("a"));
        assert(r.warnings[0].message.find("buddy") != std::string::npos);
        assert(r.warnings[0].message.find("better together") != std::string::npos);
        // present + satisfied: no warning, loads after the dep
        auto r2 = ttmod::resolve_dependencies({a, mk("buddy", "1.0")});
        assert(!r2.blocked(mid("a")) && r2.warnings.empty());
        assert(r2.load_order.front() == mid("buddy"));
        // present but wrong version: blocked even though optional
        a.deps.depends[0].constraint = con(">=2.0");
        auto r4 = ttmod::resolve_dependencies({a, mk("buddy", "0.1")});
        assert(r4.blocked(mid("a")));
        // soft cycle does not block (hard edges only judge cycles)
        ttmod::ModManifest x = mk("x", "1.0"), y = mk("y", "1.0");
        x.deps.depends = {{mid("y"), con(""), true, ""}};
        y.deps.depends = {{mid("x"), con(""), true, ""}};
        auto r5 = ttmod::resolve_dependencies({x, y});
        assert(!r5.blocked(mid("x")) && !r5.blocked(mid("y")));
        // hard missing dep carries its reason into the block message
        ttmod::ModManifest h = mk("h", "1.0");
        h.deps.depends = {{mid("ghost"), con(""), false, "needed for saves"}};
        auto r6 = ttmod::resolve_dependencies({h});
        assert(r6.blocked(mid("h")));
        assert(r6.problems.size() == 1 && r6.problems[0].message.find("needed for saves") != std::string::npos);
    }
    {
        auto ver = [](const char* s) { return ttmod::Version::parse(s).value(); };
        // provides[]: alias satisfies a dependency at the provided version
        ttmod::ModManifest lib = mk("real-lib", "1.0");
        lib.deps.provides = {{mid("libx"), ver("2.3")}};
        ttmod::ModManifest user = mk("user", "1.0");
        user.deps.depends = {{mid("libx"), con(">=2.0 <3.0")}};
        auto rp = ttmod::resolve_dependencies({lib, user});
        assert(!rp.blocked(mid("user")) && !rp.blocked(mid("real-lib")));
        assert(rp.load_order.front() == mid("real-lib"));
        // ranged conflict: only blocks inside the range
        ttmod::ModManifest c = mk("c", "1.0");
        c.deps.conflicts = {{mid("real-lib"), con("<2.0"), "old lib breaks saves"}};
        auto rc1 = ttmod::resolve_dependencies({lib, c});
        assert(rc1.blocked(mid("c"))); // real-lib 1.0 is <2.0
        bool creason = false;
        for (auto& p : rc1.problems)
            if (p.mod == mid("c") && p.message.find("old lib breaks saves") != std::string::npos) creason = true;
        assert(creason);
        lib.identity.version = ver("2.5");
        auto rc2 = ttmod::resolve_dependencies({lib, c});
        assert(!rc2.blocked(mid("c")));
        // ordering without dependency: load_after honored, missing target ignored
        ttmod::ModManifest o1 = mk("o1", "1.0"), o2 = mk("o2", "1.0");
        o1.deps.load_after = {mid("o2")};
        o1.deps.load_after.push_back(mid("ghost"));
        auto ro = ttmod::resolve_dependencies({o1, o2});
        assert(!ro.blocked(mid("o1")));
        assert(ro.load_order.front() == mid("o2"));
        // content_for: missing host blocks with reason; present host loads after it
        ttmod::ModManifest pack = mk("pack", "1.0");
        pack.deps.content_for = mid("host");
        auto rk1 = ttmod::resolve_dependencies({pack});
        assert(rk1.blocked(mid("pack")));
        bool hostreason = false;
        for (auto& p : rk1.problems)
            if (p.mod == mid("pack") && p.message.find("content host") != std::string::npos) hostreason = true;
        assert(hostreason);
        auto rk2 = ttmod::resolve_dependencies({pack, mk("host", "1.0")});
        assert(!rk2.blocked(mid("pack")));
        assert(rk2.load_order.front() == mid("host"));
        // duplicate provides claims reject all claimants
        ttmod::ModManifest p1 = mk("p1", "1.0"), p2 = mk("p2", "1.0");
        p1.deps.provides = {{mid("libx"), ver("1.0")}};
        p2.deps.provides = {{mid("libx"), ver("1.0")}};
        auto rd = ttmod::resolve_dependencies({p1, p2});
        assert(rd.blocked(mid("p1")) && rd.blocked(mid("p2")));
    }
    {
        // version mismatch + conflict + cycle + duplicate
        ttmod::ModManifest a = mk("a", "2.1.0"), b = mk("b", "2.1.0"), c = mk("c", "1.0");
        b.deps.depends = {{mid("a"), con("<2.0")}};
        auto r1 = ttmod::resolve_dependencies({a, b});
        assert(r1.blocked(mid("b")));
        bool ver = false;
        for (auto& p : r1.problems)
            if (p.mod == mid("b") && p.category == "version") {
                ver = true;
                assert(p.message.find("does not satisfy <2.0") != std::string::npos);
            }
        assert(ver);
        c.deps.conflicts = {ttmod::ConflictEntry{mid("a"), con(""), ""}};
        auto r2 = ttmod::resolve_dependencies({a, c});
        assert(r2.blocked(mid("c")));
        ttmod::ModManifest x = mk("x", "1.0"), y = mk("y", "1.0");
        x.deps.depends = {{mid("y"), con("")}};
        y.deps.depends = {{mid("x"), con("")}};
        auto r3 = ttmod::resolve_dependencies({x, y});
        assert(r3.blocked(mid("x")) && r3.blocked(mid("y")));
        auto r4 = ttmod::resolve_dependencies({mk("d", "1.0"), mk("d", "2.0")});
        assert(r4.blocked(mid("d")));
        // Duplicate policy (review 2026-10-16): ALL instances rejected -
        // id-keyed problems block every source of the id, and the message
        // says so. One entry per id in load order (blocked tail).
        bool dupmsg = false;
        for (auto& p : r4.problems)
            if (p.mod == mid("d") && p.category == "duplicate") {
                dupmsg = p.message.find("all instances rejected") != std::string::npos;
            }
        assert(dupmsg);
        // duplicates appear exactly once in load order
        int dcount = 0;
        for (auto& id : r4.load_order)
            if (id == mid("d")) ++dcount;
        assert(dcount == 1);
    }
    {
        // CYCLE DEPENDENT PROPAGATION (review 2026-10-16, the bug): A<->B
        // cycle, C depends on A. The old code blocked only cycle members -
        // C's dependency check ran BEFORE the cycle was found, so C stayed
        // unblocked and reached the runtime. C must now be blocked too.
        ttmod::ModManifest a = mk("a", "1.0"), b = mk("b", "1.0"), c = mk("c", "1.0");
        a.deps.depends = {{mid("b"), con("")}};
        b.deps.depends = {{mid("a"), con("")}};
        c.deps.depends = {{mid("a"), con("")}};
        auto r = ttmod::resolve_dependencies({a, b, c});
        assert(r.blocked(mid("a")) && r.blocked(mid("b")));
        assert(r.blocked(mid("c"))); // THE regression: dependent of a cycle member
        bool dep_blocked = false;
        for (auto& p : r.problems)
            if (p.mod == mid("c") && p.category == "missing") dep_blocked = true;
        assert(dep_blocked);
        // (load_order also carries blocked mods, appended last by contract;
        // ModPlan filters them out. blocked(c) is the regression proof.)
    }
    {
        // Longer chain off a cycle: A<->B, C->A, D->C, E->D. All blocked.
        ttmod::ModManifest a = mk("a", "1.0"), b = mk("b", "1.0"), c = mk("c", "1.0"), d = mk("d", "1.0"),
                           e = mk("e", "1.0");
        a.deps.depends = {{mid("b"), con("")}};
        b.deps.depends = {{mid("a"), con("")}};
        c.deps.depends = {{mid("a"), con("")}};
        d.deps.depends = {{mid("c"), con("")}};
        e.deps.depends = {{mid("d"), con("")}};
        auto r = ttmod::resolve_dependencies({a, b, c, d, e});
        assert(r.blocked(mid("a")) && r.blocked(mid("b")) && r.blocked(mid("c")) && r.blocked(mid("d")) &&
               r.blocked(mid("e")));
        // No unblocked survivor: every load_order entry is one of the blocked.
        for (auto& id : r.load_order) assert(r.blocked(id));
    }
    {
        // Multiple independent cycles: A<->B, X<->Y, C depends on X, Z clean.
        // Both cycles blocked, C blocked, Z survives alone in load order.
        ttmod::ModManifest a = mk("a", "1.0"), b = mk("b", "1.0"), x = mk("x", "1.0"), y = mk("y", "1.0"),
                           c = mk("c", "1.0"), z = mk("z", "1.0");
        a.deps.depends = {{mid("b"), con("")}};
        b.deps.depends = {{mid("a"), con("")}};
        x.deps.depends = {{mid("y"), con("")}};
        y.deps.depends = {{mid("x"), con("")}};
        c.deps.depends = {{mid("x"), con("")}};
        auto r = ttmod::resolve_dependencies({a, b, x, y, c, z});
        assert(r.blocked(mid("a")) && r.blocked(mid("b")));
        assert(r.blocked(mid("x")) && r.blocked(mid("y")));
        assert(r.blocked(mid("c")));
        assert(!r.blocked(mid("z")));
        // z is the only survivor; blocked mods follow in the tail (contract).
        assert(!r.load_order.empty() && r.load_order[0] == mid("z"));
        for (size_t i = 1; i < r.load_order.size(); ++i) assert(r.blocked(r.load_order[i]));
    }
    std::puts("manifest: all asserts passed");
    return 0;
}
