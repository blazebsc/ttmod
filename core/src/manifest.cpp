// Manifest parsing in two layers (Step 4):
//   text -> JSON -> RawManifest   (syntax + JSON types only)
//   RawManifest -> ModManifest    (semantics: ids, paths, versions, ...)
// The split matters because the two fail differently: a syntax failure is
// about the bytes, a semantic failure is about the mod being wrong. Keeping
// them apart also means RawManifest can be inspected (CLI diagnostics,
// fuzzing) without any semantic policy applied.
#include "ttmod/manifest.hpp"
#include "ttmod/json.hpp"
#include "ttmod/validate.hpp"
#include "ttmod/version.hpp"

#include <algorithm>
#include <climits>

namespace ttmod {
namespace {

// Field notes accumulate instead of returning early: a broken manifest
// should report every problem at once, not just the first.
struct Notes {
    std::vector<std::string> v;
    bool add(std::string s) {
        v.push_back(std::move(s));
        return false;
    }
};

const char* const kKnownFields[] = {
    "id",      "version",        "name",    "description", "plugin",   "arch",        "api",     "priority",
    "enabled", "package_format", "games",   "conflicts",   "runtimes", "permissions", "depends", "files",
    "config",  "entrypoints",    "license", "authors",     "homepage", "icon",
    "provides", "load_after",    "load_before", "content_for", "update_url"};

bool known_field(const std::string& k) {
    for (auto* f : kKnownFields)
        if (k == f) return true;
    return false;
}

bool valid_game_entry(std::string_view game) {
    if (game.empty() || game.size() > 64) return false;

    const auto colon = game.find(':');
    const std::string_view name = game.substr(0, colon);
    if (name.empty()) return false;
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;

    if (colon == std::string_view::npos) return true;
    const std::string_view season = game.substr(colon + 1);
    if (season.size() < 2 || season.size() > 4 || season.front() != 's' || season[1] < '1' || season[1] > '9')
        return false;
    for (char c : season.substr(2))
        if (c < '0' || c > '9') return false;
    return true;
}

} // namespace

bool ModCompatibility::supports_api(int host_api) const noexcept {
    return api >= 1 && api <= host_api;
}

bool ModCompatibility::supports_game(std::string_view game, int season) const {
    const std::string bare(game);
    const std::string versioned = bare + ":s" + std::to_string(season);
    for (const auto& supported : games)
        if (supported == bare || supported == versioned) return true;
    return false;
}

bool ModCompatibility::supports_arch(Architecture host) const noexcept {
    return arch == Architecture::Any || arch == host;
}

Result<RawManifest> read_raw_manifest(const std::string& text) {
    auto fail = [&](const std::string& e, const char* cat) {
        return Result<RawManifest>::fail(Error{"read-manifest", "", cat, e});
    };
    if (text.size() > 1024 * 1024) return fail("manifest too large", errcat::kLimit);
    auto parsed = parse_json_value(text);
    if (!parsed.ok())
        return Result<RawManifest>::fail(Error{"read-manifest", "", parsed.error().category, parsed.error().message});
    const json& j = parsed.value();
    if (!j.is_object()) return fail("not an object", errcat::kType);

    RawManifest raw;
    Notes notes;
    // Optional string: wrong type is a note, absent stays absent.
    auto opt_str = [&](const char* key, std::optional<std::string>& dst) {
        auto it = j.find(key);
        if (it == j.end()) return;
        if (!it->is_string()) {
            notes.add(std::string(key) + ": bad type");
            return;
        }
        dst = it->get<std::string>();
    };
    auto opt_int = [&](const char* key, std::optional<int>& dst) {
        auto it = j.find(key);
        if (it == j.end()) return;
        if (!(it->is_number_integer() || it->is_number_unsigned())) {
            notes.add(std::string(key) + ": bad type");
            return;
        }
        long long v = it->get<long long>(); // throws on overflow -> note
        if (v < INT_MIN || v > INT_MAX) {
            notes.add(std::string(key) + ": out of range");
            return;
        }
        dst = (int)v;
    };
    auto opt_bool = [&](const char* key, std::optional<bool>& dst) {
        auto it = j.find(key);
        if (it == j.end()) return;
        if (!it->is_boolean()) {
            notes.add(std::string(key) + ": bad type");
            return;
        }
        dst = it->get<bool>();
    };
    auto opt_str_array = [&](const char* key, std::optional<std::vector<std::string>>& dst) {
        auto it = j.find(key);
        if (it == j.end()) return;
        if (!it->is_array()) {
            notes.add(std::string(key) + ": bad type");
            return;
        }
        std::vector<std::string> out;
        for (auto& e : *it) {
            if (!e.is_string()) {
                notes.add(std::string(key) + ": bad element type");
                return;
            }
            out.push_back(e.get<std::string>());
        }
        dst = std::move(out);
    };

    opt_str("id", raw.id);
    opt_str("version", raw.version);
    opt_str("name", raw.name);
    opt_str("description", raw.description);
    opt_str("plugin", raw.plugin);
    opt_str("arch", raw.arch);
    opt_int("api", raw.api);
    opt_int("priority", raw.priority);
    opt_int("package_format", raw.package_format);
    opt_bool("enabled", raw.enabled);
    opt_str("license", raw.license);
    opt_str("homepage", raw.homepage);
    opt_str("icon", raw.icon);
    opt_str("update_url", raw.update_url);
    opt_str("content_for", raw.content_for);
    opt_str_array("load_after", raw.load_after);
    opt_str_array("load_before", raw.load_before);
    if (auto it = j.find("provides"); it != j.end()) {
        if (!it->is_array()) {
            notes.add("provides: bad type");
        } else {
            std::vector<RawManifest::RawProvides> out;
            for (auto& e : *it) {
                RawManifest::RawProvides p;
                if (e.is_string()) {
                    p.id = e.get<std::string>();
                } else if (e.is_object()) {
                    auto idit = e.find("id");
                    if (idit == e.end() || !idit->is_string()) { notes.add("provides: missing id"); continue; }
                    p.id = idit->get<std::string>();
                    if (auto vit = e.find("version"); vit != e.end()) {
                        if (!vit->is_string()) { notes.add("provides: bad version type"); continue; }
                        p.version = vit->get<std::string>();
                    }
                } else {
                    notes.add("provides: bad entry type");
                    continue;
                }
                out.push_back(std::move(p));
            }
            raw.provides = std::move(out);
        }
    }
    opt_str_array("authors", raw.authors);
    opt_str_array("games", raw.games);
    if (auto it = j.find("conflicts"); it != j.end()) {
        if (!it->is_array()) {
            notes.add("conflicts: bad type");
        } else {
            std::vector<RawManifest::RawConflict> out;
            for (auto& e : *it) {
                RawManifest::RawConflict c;
                if (e.is_string()) {
                    c.id = e.get<std::string>();
                } else if (e.is_object()) {
                    auto idit = e.find("id");
                    if (idit == e.end() || !idit->is_string()) {
                        notes.add("conflicts: missing id");
                        continue;
                    }
                    c.id = idit->get<std::string>();
                    if (auto vit = e.find("version"); vit != e.end()) {
                        if (!vit->is_string()) { notes.add("conflicts: bad version type"); continue; }
                        c.version = vit->get<std::string>();
                    }
                    if (auto rit = e.find("reason"); rit != e.end() && rit->is_string())
                        c.reason = rit->get<std::string>();
                } else {
                    notes.add("conflicts: bad entry type");
                    continue;
                }
                out.push_back(std::move(c));
            }
            raw.conflicts = std::move(out);
        }
    }
    opt_str_array("runtimes", raw.runtimes);
    opt_str_array("permissions", raw.permissions);

    if (auto it = j.find("depends"); it != j.end()) {
        if (!it->is_array()) {
            notes.add("depends: bad type");
        } else {
            std::vector<RawManifest::RawDep> deps;
            for (auto& e : *it) {
                if (!e.is_object()) {
                    notes.add("depends: bad entry type");
                    continue;
                }
                RawManifest::RawDep d;
                auto idit = e.find("id");
                if (idit == e.end() || !idit->is_string()) {
                    notes.add("depends: missing id");
                    continue;
                }
                d.id = idit->get<std::string>();
                if (auto vit = e.find("version"); vit != e.end()) {
                    if (!vit->is_string()) {
                        notes.add("depends: bad version type");
                        continue;
                    }
                    d.version = vit->get<std::string>();
                }
                if (auto oit = e.find("optional"); oit != e.end()) {
                    if (!oit->is_boolean()) {
                        notes.add("depends: bad optional type");
                        continue;
                    }
                    d.optional = oit->get<bool>();
                }
                if (auto rit = e.find("reason"); rit != e.end()) {
                    if (!rit->is_string()) {
                        notes.add("depends: bad reason type");
                        continue;
                    }
                    d.reason = rit->get<std::string>();
                }
                deps.push_back(std::move(d));
            }
            raw.depends = std::move(deps);
        }
    }

    if (auto it = j.find("files"); it != j.end()) {
        if (!it->is_object()) {
            notes.add("files: bad type");
        } else {
            std::vector<std::pair<std::string, std::string>> files;
            for (auto& [from, to] : it->items()) {
                if (!to.is_string()) {
                    notes.add("files[" + from + "]: bad value type");
                    continue;
                }
                files.emplace_back(from, to.get<std::string>());
            }
            raw.files = std::move(files);
        }
    }

    // Config keeps its JSON text: the schema layer owns its validation and
    // must not be run twice.
    if (auto it = j.find("config"); it != j.end()) {
        if (!it->is_array()) {
            notes.add("config: bad type");
        } else {
            raw.config_json = it->dump();
        }
    }

    // Entrypoints keep their JSON text like config: the validation is a
    // separate layer's job and must not run twice.
    if (auto it = j.find("entrypoints"); it != j.end()) {
        if (!it->is_object()) {
            notes.add("entrypoints: bad type");
        } else {
            raw.entrypoints_json = it->dump();
        }
    }

    // Unknown keys are recorded and ignored (additive forward compatibility).
    for (auto& [k, _] : j.items())
        if (!known_field(k)) raw.unknown_fields.push_back(k);

    if (!notes.v.empty())
        return Result<RawManifest>::fail(Error{
            "read-manifest", "", errcat::kType,
            notes.v.size() == 1 ? notes.v[0] : std::to_string(notes.v.size()) + " field problems: " + notes.v.front()});
    return Result<RawManifest>::ok(std::move(raw));
}

Result<ModManifest> validate_manifest(const RawManifest& raw) {
    ModManifest m;
    auto fail = [&](const std::string& e, const std::string& cat = "manifest") {
        return Result<ModManifest>::fail(Error{"validate-manifest", m.identity.id.str(), cat, e});
    };

    // Required: id + api.
    if (!raw.id) return fail("missing id", errcat::kMissing);
    auto mid = ModId::parse(*raw.id);
    if (!mid.ok()) return fail("bad id", errcat::kType);
    m.identity.id = mid.value();

    if (raw.version) {
        auto ver = Version::parse(*raw.version);
        if (!ver.ok()) return fail(std::string("bad version: ") + ver.error().message, errcat::kSyntax);
        m.identity.version = std::move(ver).value();
    }

    if (!raw.api) return fail("missing api", errcat::kMissing);
    if (*raw.api <= 0) return fail("api must be positive", errcat::kRange);
    m.compat.api = *raw.api;

    if (raw.priority) m.overrides.priority = *raw.priority;
    if (raw.enabled) m.enabled = *raw.enabled;

    if (raw.package_format) {
        // A newer writer must not be silently read by an older reader.
        if (*raw.package_format > kPackageFormat) return fail("unsupported package_format", errcat::kRange);
        if (*raw.package_format < 1) return fail("bad package_format", errcat::kRange);
        m.package_format = *raw.package_format;
    }

    if (raw.arch) {
        m.compat.arch = parse_architecture(*raw.arch);
        if (m.compat.arch == Architecture::Unknown) return fail("bad arch", errcat::kType);
    }

    if (raw.name) m.presentation.name = *raw.name;
    if (raw.description) m.presentation.description = *raw.description;
    if (raw.update_url) m.presentation.update_url = *raw.update_url;
    if (raw.license) m.presentation.license = *raw.license;
    if (raw.authors) m.presentation.authors = *raw.authors;
    if (raw.homepage) m.presentation.homepage = *raw.homepage;
    if (raw.icon) m.presentation.icon = *raw.icon;
    if (raw.plugin) {
        // Plugin paths cross into the filesystem: the one canonical validator.
        if (!raw.plugin->empty()) {
            auto p = validate_mod_relative_path(*raw.plugin);
            if (!p.ok()) return fail(std::string("bad plugin: ") + p.error().message, p.error().category);
            m.plugin.path = std::move(p).value();
        }
    }

    if (raw.games) {
        for (const auto& game : *raw.games) {
            if (!valid_game_entry(game)) return fail("bad games: " + game, errcat::kType);
            if (std::find(m.compat.games.begin(), m.compat.games.end(), game) != m.compat.games.end())
                return fail("duplicate games: " + game, errcat::kDuplicate);
            m.compat.games.push_back(game);
        }
    }

    if (raw.conflicts) {
        for (auto& c : *raw.conflicts) {
            auto cid = ModId::parse(c.id);
            if (!cid.ok()) return fail("bad conflicts: " + c.id, errcat::kType);
            ModId id = std::move(cid).value();
            if (id == m.identity.id) return fail("conflicts with self: " + id.str(), errcat::kType);
            if (std::find_if(m.deps.conflicts.begin(), m.deps.conflicts.end(),
                             [&](const ConflictEntry& e) { return e.id == id; }) != m.deps.conflicts.end())
                return fail("duplicate conflicts: " + id.str(), errcat::kDuplicate);
            auto cvc = VersionConstraint::parse(c.version);
            if (!cvc.ok()) return fail("bad conflicts version: " + cvc.error().message, errcat::kSyntax);
            m.deps.conflicts.push_back(ConflictEntry{std::move(id), std::move(cvc).value(), c.reason});
        }
    }

    if (raw.runtimes) {
        for (auto& r : *raw.runtimes) {
            auto rt = parse_runtime(r);
            // Unknown runtime names are rejected: a typo would otherwise
            // silently produce a mod that declares no runtime at all.
            if (!rt) return fail("bad runtimes: " + r, errcat::kType);
            if (std::find(m.runtime.runtimes.begin(), m.runtime.runtimes.end(), *rt) != m.runtime.runtimes.end())
                return fail("duplicate runtimes: " + r, errcat::kDuplicate);
            m.runtime.runtimes.push_back(*rt);
        }
    }

    if (raw.permissions) {
        for (auto& p : *raw.permissions) {
            auto pp = parse_permission(p);
            // Permissions are a security boundary, not a hint.
            if (!pp) return fail("bad permissions: " + p, errcat::kType);
            if (std::find(m.runtime.permissions.begin(), m.runtime.permissions.end(), *pp) !=
                m.runtime.permissions.end())
                return fail("duplicate permissions: " + p, errcat::kDuplicate);
            m.runtime.permissions.push_back(*pp);
        }
    }

    if (raw.depends) {
        for (auto& d : *raw.depends) {
            auto dep = ModId::parse(d.id);
            if (!dep.ok()) return fail("bad depends: " + d.id, errcat::kType);
            ModId id = std::move(dep).value();
            if (id == m.identity.id) return fail("depends on self: " + id.str(), errcat::kType);
            if (std::find_if(m.deps.depends.begin(), m.deps.depends.end(),
                             [&](const DepEntry& e) { return e.id == id; }) != m.deps.depends.end())
                return fail("duplicate depends: " + id.str(), errcat::kDuplicate);
            if (std::find_if(m.deps.conflicts.begin(), m.deps.conflicts.end(),
                             [&](const ConflictEntry& e) { return e.id == id; }) != m.deps.conflicts.end())
                return fail("depends and conflicts: " + id.str(), errcat::kType);
            auto vc = VersionConstraint::parse(d.version);
            if (!vc.ok()) return fail("bad depends version: " + vc.error().message, errcat::kSyntax);
            m.deps.depends.push_back(DepEntry{std::move(id), std::move(vc).value(), d.optional, d.reason});
        }
    }

    if (raw.provides) {
        for (auto& p : *raw.provides) {
            auto pid = ModId::parse(p.id);
            if (!pid.ok()) return fail("bad provides: " + p.id, errcat::kType);
            ModId id = std::move(pid).value();
            if (id == m.identity.id) return fail("provides own id: " + id.str(), errcat::kType);
            if (std::find_if(m.deps.provides.begin(), m.deps.provides.end(),
                             [&](const ProvidesEntry& e) { return e.id == id; }) != m.deps.provides.end())
                return fail("duplicate provides: " + id.str(), errcat::kDuplicate);
            if (std::find_if(m.deps.depends.begin(), m.deps.depends.end(),
                             [&](const DepEntry& e) { return e.id == id; }) != m.deps.depends.end())
                return fail("provides and depends: " + id.str(), errcat::kType);
            if (std::find_if(m.deps.conflicts.begin(), m.deps.conflicts.end(),
                             [&](const ConflictEntry& e) { return e.id == id; }) != m.deps.conflicts.end())
                return fail("provides and conflicts: " + id.str(), errcat::kType);
            auto ver = Version::parse(p.version);
            if (!ver.ok()) return fail("bad provides version: " + ver.error().message, errcat::kSyntax);
            m.deps.provides.push_back(ProvidesEntry{std::move(id), std::move(ver).value()});
        }
    }

    auto build_order_list = [&](const std::optional<std::vector<std::string>>& raw_list, const char* what,
                                std::vector<ModId>& dst) -> std::optional<Error> {
        if (!raw_list) return std::nullopt;
        for (auto& s : *raw_list) {
            auto parsed_id = ModId::parse(s);
            if (!parsed_id.ok()) return fail(std::string("bad ") + what + ": " + s, errcat::kType).error();
            ModId id = std::move(parsed_id).value();
            if (id == m.identity.id) return fail(std::string(what) + " self: " + id.str(), errcat::kType).error();
            if (std::find(dst.begin(), dst.end(), id) != dst.end())
                return fail(std::string("duplicate ") + what + ": " + id.str(), errcat::kDuplicate).error();
            dst.push_back(std::move(id));
        }
        return std::nullopt;
    };
    if (auto e = build_order_list(raw.load_after, "load_after", m.deps.load_after)) return Result<ModManifest>::fail(*e);
    if (auto e = build_order_list(raw.load_before, "load_before", m.deps.load_before)) return Result<ModManifest>::fail(*e);

    if (raw.content_for) {
        auto hid = ModId::parse(*raw.content_for);
        if (!hid.ok()) return fail("bad content_for: " + *raw.content_for, errcat::kType);
        ModId id = std::move(hid).value();
        if (id == m.identity.id) return fail("content_for self: " + id.str(), errcat::kType);
        m.deps.content_for = std::move(id);
    }

    if (raw.files) {
        for (auto& [from, to] : *raw.files) {
            // Both sides cross into filesystem paths. The replacement must be
            // a safe mod-relative subpath; the game key has its own rule
            // (root-relative or drive-absolute, no traversal/ADS/aliases -
            // the resolver then only checks absolute keys stay under root).
            auto gk = validate_game_path(from);
            if (!gk.ok()) return fail("bad files source [" + from + "]: " + gk.error().message, gk.error().category);
            auto rp = validate_mod_relative_path(to);
            if (!rp.ok()) return fail("bad files[" + from + "]: " + rp.error().message, rp.error().category);
            m.overrides.files.emplace_back(std::move(gk).value(), std::move(rp).value());
        }
    }

    if (raw.entrypoints_json) {
        auto parsed = parse_json_value(*raw.entrypoints_json);
        if (!parsed.ok()) return fail("bad entrypoints", parsed.error().category);
        const json& ep = parsed.value();
        std::vector<Runtime> declared;
        for (auto& [key, val] : ep.items()) {
            // The native entry point lives in "plugin". Two sources of truth
            // for one DLL is a silent no-op mod, so this is a hard error with
            // a message that says where to put it instead.
            if (key == "native")
                return fail("native entrypoint is declared via \"plugin\", not \"entrypoints\"", errcat::kType);
            auto rt = parse_runtime(key);
            // A runtime name decides what code runs; a typo must not silently
            // produce a mod that declares nothing.
            if (!rt || *rt == Runtime::Native) return fail("unknown entrypoint runtime: " + key, errcat::kType);
            if (!val.is_string()) return fail("entrypoint " + key + " must be a string", errcat::kType);
            auto path = validate_mod_relative_path(val.get<std::string>());
            if (!path.ok()) return fail("bad entrypoint " + key + ": " + path.error().message, path.error().category);
            switch (*rt) {
            case Runtime::Lua:
                m.entrypoints.lua = path.value();
                break;
            case Runtime::Luau:
                m.entrypoints.luau = path.value();
                break;
            case Runtime::TelltaleLua:
                m.entrypoints.telltale_lua = path.value();
                break;
            default:
                break;
            }
            declared.push_back(*rt);
        }
        // Every declared script runtime has exactly one entry point, and vice
        // versa. Both halves matter: a runtime with no entry point is a mod
        // that silently does nothing.
        //
        // This only runs when the "entrypoints" key is present at all. A
        // manifest that declares runtimes but predates entrypoints is accepted
        // as legacy: there was no script VM to run it until now, and refusing
        // would break every shipped mod for no gain. Once a mod opts into
        // entrypoints, the two fields must agree exactly.
        for (auto rt : m.runtime.runtimes) {
            if (rt == Runtime::Native) continue;
            bool found = false;
            for (auto d : declared)
                if (d == rt) found = true;
            if (!found)
                return fail(std::string("runtime ") + to_string(rt) + " is declared but has no entrypoint",
                            errcat::kMissing);
        }
        for (auto d : declared) {
            bool in_runtimes = false;
            for (auto rt : m.runtime.runtimes)
                if (rt == d) in_runtimes = true;
            if (!in_runtimes)
                return fail(std::string("entrypoint for ") + to_string(d) + " but the runtime is not declared",
                            errcat::kMissing);
        }
    }

    if (raw.config_json) {
        auto schema = parse_config_schema(*raw.config_json);
        if (!schema.ok()) return fail(std::string("bad config: ") + schema.error().message, errcat::kType);
        m.presentation.config = schema.value();
    }

    return Result<ModManifest>::ok(std::move(m));
}

const std::string* Entrypoints::find(Runtime r) const noexcept {
    switch (r) {
    case Runtime::Lua:
        return lua.empty() ? nullptr : &lua;
    case Runtime::Luau:
        return luau.empty() ? nullptr : &luau;
    case Runtime::TelltaleLua:
        return telltale_lua.empty() ? nullptr : &telltale_lua;
    default:
        return nullptr;
    }
}

Result<ModManifest> parse_manifest(const std::string& text) {
    auto raw = read_raw_manifest(text);
    if (!raw.ok()) {
        // Keep the operation name callers already log against.
        return Result<ModManifest>::fail(Error{"parse-manifest", "", raw.error().category, raw.error().message});
    }
    return validate_manifest(raw.value());
}

} // namespace ttmod