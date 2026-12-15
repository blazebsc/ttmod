#include "ttmod/version.hpp"

namespace ttmod {

Result<Version> Version::parse(std::string_view s) {
    auto fail = [&](const std::string& msg) {
        return Result<Version>::fail(Error{"parse-version", std::string(s), errcat::kSyntax, msg});
    };
    if (s.size() > kMaxVersionLen) return fail("version too long");
    Version v;
    v.raw_ = std::string(s);
    std::string_view core = s;
    // Prerelease is ignored for gating (documented), but must still be
    // well-formed so garbage cannot masquerade as a version.
    size_t dash = s.find('-');
    if (dash != std::string_view::npos) {
        core = s.substr(0, dash);
        std::string_view pre = s.substr(dash + 1);
        if (pre.empty() || pre.size() > kMaxPrereleaseLen) return fail("bad prerelease");
        for (char c : pre) {
            bool ok =
                (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-';
            if (!ok) return fail("bad prerelease");
        }
        v.pre_ = std::string(pre);
    }
    if (core.empty()) {
        // Only the empty string is the zero version 0.0.0: manifests may omit
        // "version" entirely and that must compare, not fail. Anything with a
        // dash and no core ("-1.0", "--") is malformed.
        if (dash != std::string_view::npos) return fail("empty core");
        v.count_ = 0;
        return Result<Version>::ok(std::move(v));
    }
    uint8_t n = 0;
    size_t i = 0;
    while (true) {
        if (n >= kMaxVersionParts) return fail("too many parts");
        size_t j = core.find('.', i);
        std::string_view part = core.substr(i, j == std::string_view::npos ? j : j - i);
        if (part.empty()) return fail("empty part");
        if (part.size() > 9) return fail("part too long");
        uint64_t val = 0;
        for (char c : part) {
            if (c < '0' || c > '9') return fail("non-numeric part");
            val = val * 10 + (uint64_t)(c - '0');
        }
        if (val > kMaxVersionPart) return fail("part overflow");
        v.parts_[n++] = val;
        if (j == std::string_view::npos) break;
        i = j + 1;
    }
    v.count_ = n;
    return Result<Version>::ok(std::move(v));
}

int Version::compare(const Version& o) const {
    size_t n = count_ > o.count_ ? count_ : o.count_;
    for (size_t k = 0; k < n; ++k) {
        uint64_t a = k < count_ ? parts_[k] : 0;
        uint64_t b = k < o.count_ ? o.parts_[k] : 0;
        if (a != b) return a < b ? -1 : 1;
    }
    // Same core: release > prerelease; prereleases compare
    // componentwise ('.'-separated, numeric parts numerically and
    // below alphanumeric ones, shorter < longer on a shared prefix).
    if (pre_.empty() && o.pre_.empty()) return 0;
    if (pre_.empty()) return 1;
    if (o.pre_.empty()) return -1;
    size_t ia = 0, ib = 0;
    auto next_part = [](const std::string& s, size_t& i, std::string_view& part) {
        if (i > s.size()) return false;
        size_t j = s.find('.', i);
        part = std::string_view(s).substr(i, j == std::string::npos ? j : j - i);
        i = (j == std::string::npos) ? s.size() + 1 : j + 1;
        return true;
    };
    auto is_num = [](std::string_view p) {
        if (p.empty()) return false;
        for (char c : p)
            if (c < '0' || c > '9') return false;
        return true;
    };
    while (true) {
        std::string_view pa, pb;
        bool ha = next_part(pre_, ia, pa);
        bool hb = next_part(o.pre_, ib, pb);
        if (!ha && !hb) return 0;
        if (!ha) return -1;
        if (!hb) return 1;
        bool na = is_num(pa), nb = is_num(pb);
        if (na && nb) {
            uint64_t va = 0, vb = 0;
            for (char c : pa) va = va * 10 + (uint64_t)(c - '0');
            for (char c : pb) vb = vb * 10 + (uint64_t)(c - '0');
            if (va != vb) return va < vb ? -1 : 1;
        } else if (na != nb) {
            return na ? -1 : 1;
        } else if (pa != pb) {
            return pa < pb ? -1 : 1;
        }
    }
}

Result<VersionConstraint> VersionConstraint::parse(std::string_view spec) {
    VersionConstraint c;
    c.raw_ = std::string(spec);
    if (spec.empty()) return Result<VersionConstraint>::ok(std::move(c)); // matches anything
    auto fail = [&](const std::string& msg) {
        return Result<VersionConstraint>::fail(Error{"parse-version-constraint", c.raw_, errcat::kSyntax, msg});
    };
    // Space-separated AND of clauses; each clause is [op]version.
    size_t i = 0;
    while (i < spec.size()) {
        while (i < spec.size() && (spec[i] == ' ' || spec[i] == '\t')) ++i;
        if (i >= spec.size()) break;
        size_t j = spec.find_first_of(" \t", i);
        std::string_view clause = spec.substr(i, j == std::string_view::npos ? j : j - i);
        i = (j == std::string_view::npos) ? spec.size() : j;
        Clause cl{Op::Ge, Version{}};
        bool has_operator = true;
        if (clause.starts_with(">=")) {
            cl.op = Op::Ge;
            clause.remove_prefix(2);
        } else if (clause.starts_with("<=")) {
            cl.op = Op::Le;
            clause.remove_prefix(2);
        } else if (clause.starts_with("!=")) {
            cl.op = Op::Ne;
            clause.remove_prefix(2);
        } else if (clause.starts_with("=")) {
            cl.op = Op::Eq;
            clause.remove_prefix(1);
        } else if (clause.starts_with(">")) {
            cl.op = Op::Gt;
            clause.remove_prefix(1);
        } else if (clause.starts_with("<")) {
            cl.op = Op::Lt;
            clause.remove_prefix(1);
        } else {
            has_operator = false;
        }
        if (has_operator && clause.empty()) return fail("missing version after operator");
        auto base = Version::parse(clause);
        if (!base.ok())
            return Result<VersionConstraint>::fail(
                Error{"parse-version-constraint", c.raw_, base.error().category, base.error().message});
        cl.base = base.value();
        c.clauses_.push_back(std::move(cl));
    }
    if (c.clauses_.empty()) return fail("empty constraint");
    return Result<VersionConstraint>::ok(std::move(c));
}

bool VersionConstraint::satisfied_by(const Version& v) const {
    for (auto& cl : clauses_) {
        int cmp = v.compare(cl.base);
        bool ok = false;
        switch (cl.op) {
        case Op::Ge:
            ok = cmp >= 0;
            break;
        case Op::Le:
            ok = cmp <= 0;
            break;
        case Op::Eq:
            ok = cmp == 0;
            break;
        case Op::Gt:
            ok = cmp > 0;
            break;
        case Op::Lt:
            ok = cmp < 0;
            break;
        case Op::Ne:
            ok = cmp != 0;
            break;
        }
        if (!ok) return false;
    }
    return true;
}

} // namespace ttmod