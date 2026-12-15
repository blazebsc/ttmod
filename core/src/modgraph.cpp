#include "ttmod/modgraph.hpp"
#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace ttmod {

bool DepResolution::blocked(const ModId& id) const {
    for (auto& p : problems)
        if (p.mod == id) return true;
    return false;
}

DepResolution resolve_dependencies(const std::vector<ModManifest>& mods) {
    DepResolution out;
    // Index by id (input is id-sorted from discovery; first wins).
    std::map<ModId, const ModManifest*> by_id;
    for (auto& m : mods) {
        const ModId& id = m.identity.id;
        if (by_id.count(id)) {
            // Policy (review 2026-10-16): REJECT ALL instances of a
            // duplicate id. The problem is recorded against the id, and
            // blocked() is id-keyed, so every instance is blocked - a
            // "kept winner" would be unpredictable across sources and the
            // old "kept first" message lied about the actual effect.
            out.problems.push_back({id, "duplicate", "duplicate ID (all instances rejected)"});
            continue;
        }
        by_id[id] = &m;
    }

    // provides[] aliases: alias id -> (provider id, provided version).
    // A real mod with the alias id wins (warning on the provider);
    // two mods claiming one alias reject ALL claimants (duplicate policy).
    std::map<ModId, std::pair<ModId, Version>> aliases;
    {
        std::map<ModId, std::vector<ModId>> claims;
        for (auto& [id, m] : by_id)
            for (auto& p : m->deps.provides) claims[p.id].push_back(id);
        for (auto& [alias, providers] : claims) {
            std::sort(providers.begin(), providers.end());
            providers.erase(std::unique(providers.begin(), providers.end()), providers.end());
            if (providers.size() > 1) {
                for (auto& pid : providers)
                    out.problems.push_back({pid, "duplicate",
                                            "duplicate provides: " + alias.str() + " (all instances rejected)"});
                continue;
            }
            const ModId& provider = providers.front();
            if (by_id.count(alias) && alias != provider) {
                out.warnings.push_back({provider, "provides-shadowed",
                                        "provides " + alias.str() + " shadowed by real mod"});
                continue;
            }
            for (auto& p : by_id[provider]->deps.provides)
                if (p.id == alias) aliases[alias] = {provider, p.version};
        }
    }

    // Resolve a dependency target id to (real provider id, effective
    // version). Real ids win over aliases.
    struct Target {
        ModId id;       // real provider id (blocked checks key on this)
        Version version; // effective version for constraint checks
    };
    auto resolve_target = [&](const ModId& want) -> std::optional<Target> {
        if (auto it = by_id.find(want); it != by_id.end())
            return Target{want, it->second->identity.version};
        if (auto it = aliases.find(want); it != aliases.end())
            return Target{it->second.first, it->second.second};
        return std::nullopt;
    };

    // Effective dependencies per mod: manifest depends + the synthetic
    // hard edge from content_for (SMAPI host binding), unless the mod
    // already depends on its host explicitly.
    std::map<ModId, std::vector<DepEntry>> eff_deps;
    for (auto& [id, m] : by_id) {
        eff_deps[id] = m->deps.depends;
        if (m->deps.content_for) {
            const ModId& host = *m->deps.content_for;
            bool present = false;
            for (auto& d : eff_deps[id])
                if (d.id == host) present = true;
            if (!present)
                eff_deps[id].push_back(DepEntry{host, VersionConstraint{}, false, "content host"});
        }
    }

    // Predecessors for ordering/cycles: hard effective deps + ordering
    // edges, resolved to real provider ids present in the set.
    auto predecessors = [&](const ModId& id, bool hard_only) {
        std::vector<ModId> out_ids;
        auto add = [&](const ModId& want) {
            if (auto t = resolve_target(want); t && t->id != id) out_ids.push_back(t->id);
        };
        for (auto& d : eff_deps[id]) {
            if (hard_only && d.optional) continue;
            add(d.id);
        }
        const ModManifest* m = by_id[id];
        for (auto& t : m->deps.load_after) add(t);
        // load_before is declared on the OTHER mod: X in (t.load_before)
        // means X loads before t, so X is a predecessor of t.
        for (auto& [oid, om] : by_id)
            for (auto& t : om->deps.load_before)
                if (auto rt = resolve_target(t); rt && rt->id == id) out_ids.push_back(oid);
        std::sort(out_ids.begin(), out_ids.end());
        out_ids.erase(std::unique(out_ids.begin(), out_ids.end()), out_ids.end());
        return out_ids;
    };

    // Blocked set: missing/version/conflict/cycle. Iterate to a fixed point
    // so knock-on blocks (dep of a blocked mod) propagate.
    std::map<ModId, bool> blocked;
    std::set<std::pair<ModId, ModId>> warned; // dedupe soft-dependency warnings across passes
    for (auto& [id, _] : by_id) blocked[id] = false;
    // Problems recorded before propagation (duplicate provides) block now.
    for (auto& p : out.problems)
        if (by_id.count(p.mod)) blocked[p.mod] = true;
    auto with_reason = [](const std::string& msg, const std::string& reason) {
        return reason.empty() ? msg : msg + " (" + reason + ")";
    };
    auto propagate_blocks = [&]() {
        bool changed = true;
        while (changed) {
            changed = false;
            for (auto& [id, m] : by_id) {
                if (blocked[id]) continue;
                auto block = [&](const std::string& cat, const std::string& msg) {
                    blocked[id] = true;
                    out.problems.push_back({id, cat, msg});
                    changed = true;
                };
                for (auto& dep : eff_deps[id]) {
                    auto tgt = resolve_target(dep.id);
                    if (!tgt) {
                        if (dep.optional) {
                            if (warned.insert({id, dep.id}).second) {
                                out.warnings.push_back(
                                    {id, "recommended-missing",
                                     with_reason("recommended mod missing: " + dep.id.str(), dep.reason)});
                            }
                            continue;
                        }
                        block("missing", with_reason("missing dependency: " + dep.id.str(), dep.reason));
                        break;
                    }
                    if (blocked[tgt->id]) {
                        if (dep.optional) {
                            if (warned.insert({id, dep.id}).second) {
                                out.warnings.push_back({id, "recommended-missing",
                                                        with_reason("recommended mod unavailable: " + dep.id.str(), dep.reason)});
                            }
                            continue;
                        }
                        block("missing", with_reason("dependency blocked: " + dep.id.str(), dep.reason));
                        break;
                    }
                    if (!dep.constraint.satisfied_by(tgt->version)) {
                        // Present but incompatible: blocks even when optional
                        // (NeoForge rule) - running against the wrong version
                        // is worse than not running together.
                        block("version", with_reason("dependency " + dep.id.str() + " version " +
                                                         tgt->version.str() +
                                                         " does not satisfy " + dep.constraint.str(),
                                                     dep.reason));
                        break;
                    }
                }
                if (blocked[id]) continue;
                for (auto& c : m->deps.conflicts) {
                    if (auto tgt = resolve_target(c.id);
                        tgt && c.constraint.satisfied_by(tgt->version)) {
                        block("conflict", with_reason("conflicts with present mod: " + c.id.str(), c.reason));
                        break;
                    }
                }
            }
        }
    };
    propagate_blocks();
    // Cycle detection over unblocked hard+ordering edges (iterative DFS,
    // id-ordered). Only the members of each cycle are blocked, not their
    // ancestors. Soft deps never judge cycles.
    std::map<ModId, int> color; // 0 unvisited, 1 in-stack, 2 done
    std::vector<ModId> stack;
    std::function<void(const ModId&)> visit = [&](const ModId& id) {
        color[id] = 1;
        stack.push_back(id);
        for (auto& dep : predecessors(id, true)) {
            if (!by_id.count(dep) || blocked[dep]) continue;
            if (color[dep] == 1) {
                bool in_cycle = false;
                for (auto& mem : stack) {
                    if (mem == dep) in_cycle = true;
                    if (in_cycle && !blocked[mem]) {
                        blocked[mem] = true;
                        out.problems.push_back({mem, "cycle", "dependency cycle"});
                    }
                }
            } else if (color[dep] == 0) {
                visit(dep);
            }
        }
        stack.pop_back();
        color[id] = 2;
    };
    for (auto& [id, _] : by_id)
        if (color[id] == 0 && !blocked[id]) visit(id);
    // Cycle members are blocked now - re-propagate so their DEPENDENTS are
    // blocked too. Without this, C depending on a cycle member stayed
    // unblocked (its dep check ran before the cycle was found) and reached
    // the runtime. Blocking only removes nodes from the graph, so it cannot
    // create new cycles: one more pass to the fixed point is sufficient.
    propagate_blocks();
    // Topological load order (predecessors first, soft+ordering edges
    // included), id-deterministic; blocked last.
    std::map<ModId, bool> emitted;
    std::function<void(const ModId&)> emit = [&](const ModId& id) {
        if (emitted[id]) return;
        emitted[id] = true;
        if (by_id.count(id) && !blocked[id]) {
            for (auto& dep : predecessors(id, false))
                if (by_id.count(dep) && !blocked[dep]) emit(dep);
        }
        out.load_order.push_back(id);
    };
    for (auto& [id, _] : by_id)
        if (!blocked[id]) emit(id);
    for (auto& [id, _] : by_id)
        if (blocked[id] && !emitted[id]) emit(id);
    return out;
}

} // namespace ttmod
