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
    // Blocked set: missing/version/conflict/cycle. Iterate to a fixed point
    // so knock-on blocks (dep of a blocked mod) propagate.
    std::map<ModId, bool> blocked;
    std::set<std::pair<ModId, ModId>> warned; // dedupe soft-dependency warnings across passes
    for (auto& [id, _] : by_id) blocked[id] = false;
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
                for (auto& dep : m->deps.depends) {
                    auto it = by_id.find(dep.id);
                    if (it == by_id.end()) {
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
                    if (blocked[dep.id]) {
                        if (dep.optional) {
                            if (warned.insert({id, dep.id}).second) {
                                out.warnings.push_back(
                                    {id, "recommended-missing",
                                     with_reason("recommended mod unavailable: " + dep.id.str(), dep.reason)});
                            }
                            continue;
                        }
                        block("missing", with_reason("dependency blocked: " + dep.id.str(), dep.reason));
                        break;
                    }
                    if (!dep.constraint.satisfied_by(it->second->identity.version)) {
                        // Present but incompatible: blocks even when optional
                        // (NeoForge rule) - running against the wrong version
                        // is worse than not running together.
                        block("version", with_reason("dependency " + dep.id.str() + " version " +
                                                         it->second->identity.version.str() + " does not satisfy " +
                                                         dep.constraint.str(),
                                                     dep.reason));
                        break;
                    }
                }
                if (blocked[id]) continue;
                for (auto& c : m->deps.conflicts) {
                    if (by_id.count(c.id)) {
                        block("conflict", with_reason("conflicts with present mod: " + c.id.str(), c.reason));
                        break;
                    }
                }
            }
        }
    };
    propagate_blocks();
    // Cycle detection over unblocked edges (iterative DFS, id-ordered).
    // Only the members of each cycle are blocked, not their ancestors.
    std::map<ModId, int> color; // 0 unvisited, 1 in-stack, 2 done
    std::vector<ModId> stack;
    std::function<void(const ModId&)> visit = [&](const ModId& id) {
        color[id] = 1;
        stack.push_back(id);
        auto it = by_id.find(id);
        if (it != by_id.end()) {
            std::vector<ModId> deps;
            // Cycles are judged on hard edges only: a soft cycle must not
            // block mods that merely recommend each other.
            for (auto& dep : it->second->deps.depends)
                if (!dep.optional) deps.push_back(dep.id);
            std::sort(deps.begin(), deps.end());
            for (auto& dep : deps) {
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
    // Topological load order (deps first), id-deterministic; blocked last.
    std::map<ModId, bool> emitted;
    std::function<void(const ModId&)> emit = [&](const ModId& id) {
        if (emitted[id]) return;
        emitted[id] = true;
        auto it = by_id.find(id);
        if (it != by_id.end() && !blocked[id]) {
            std::vector<ModId> deps;
            for (auto& dep : it->second->deps.depends) deps.push_back(dep.id);
            std::sort(deps.begin(), deps.end());
            for (auto& dep : deps)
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