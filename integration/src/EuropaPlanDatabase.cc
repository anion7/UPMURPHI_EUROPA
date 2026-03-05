/*
 * UPMURPHI_EUROPA Integration Layer
 * EuropaPlanDatabase.cc - Implementation
 *
 * Implements the Europa-compatible plan database:
 *   Token, Timeline, PlanDatabase, TemporalSolver
 *
 * The TemporalSolver is based on the Simple Temporal Network (STN) model:
 *   - Every token contributes two timepoints: start and end
 *   - "duration" constraints link them: end - start ∈ [dLb, dUb]
 *   - Additional TemporalConstraints add directed distance-graph edges
 *   - Bellman-Ford shortest-path detects negative cycles (inconsistency)
 *     and tightens bounds (interval propagation)
 */

#include "EuropaPlanDatabase.hh"

#include <sstream>
#include <algorithm>
#include <iomanip>
#include <cassert>
#include <iostream>
#include <numeric>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// Token
// ---------------------------------------------------------------------------

Token::Token(int id,
             const std::string& predicate,
             const std::string& owner,
             double startLb, double startUb,
             double durationLb, double durationUb)
    : id_(id), predicate_(predicate), owner_(owner)
{
    start_.lb    = startLb;    start_.ub    = startUb;
    duration_.lb = durationLb; duration_.ub = durationUb;
    // Derive initial end bounds from start + duration
    end_.lb = (startLb == NINF || durationLb == NINF) ? NINF : startLb + durationLb;
    end_.ub = (startUb ==  INF || durationUb ==  INF) ?  INF : startUb + durationUb;
}

void Token::setParam(const std::string& name, const std::string& value) {
    params_[name] = value;
}

std::string Token::toString() const {
    std::ostringstream oss;
    auto fmtBound = [](double v) -> std::string {
        if (v == INF)  return "+inf";
        if (v == NINF) return "-inf";
        std::ostringstream s; s << std::fixed << std::setprecision(3) << v;
        return s.str();
    };
    oss << "[T" << id_ << "] " << predicate_ << " @" << owner_;
    oss << "  start=[" << fmtBound(start_.lb) << "," << fmtBound(start_.ub) << "]";
    oss << "  dur=[" << fmtBound(duration_.lb) << "," << fmtBound(duration_.ub) << "]";
    oss << "  end=[" << fmtBound(end_.lb) << "," << fmtBound(end_.ub) << "]";
    if (!params_.empty()) {
        oss << "  params:{";
        for (auto& kv : params_) oss << kv.first << "=" << kv.second << " ";
        oss << "}";
    }
    return oss.str();
}

// ---------------------------------------------------------------------------
// TemporalConstraint factory methods
// ---------------------------------------------------------------------------

TemporalConstraint TemporalConstraint::meets(int a, int b) {
    return {MEETS, a, b, 0.0, 0.0};
}

TemporalConstraint TemporalConstraint::before(int a, int b, double gap) {
    return {BEFORE, a, b, gap, INF};
}

TemporalConstraint TemporalConstraint::startsAt(int tokenId, double time) {
    return {STARTS_AT, -1, tokenId, time, time};
}

TemporalConstraint TemporalConstraint::endsAt(int tokenId, double time) {
    return {ENDS_AT, -1, tokenId, time, time};
}

TemporalConstraint TemporalConstraint::concurrentStart(int a, int b) {
    return {CUSTOM, a, b, 0.0, 0.0};
}

// ---------------------------------------------------------------------------
// Timeline
// ---------------------------------------------------------------------------

void Timeline::addToken(TokenPtr t) {
    tokens_.push_back(t);
}

void Timeline::sortByStart() {
    std::sort(tokens_.begin(), tokens_.end(),
              [](const TokenPtr& a, const TokenPtr& b) {
                  return a->startVar().lb < b->startVar().lb;
              });
}

std::string Timeline::toString() const {
    std::ostringstream oss;
    oss << "Timeline[" << name_;
    if (!type_.empty()) oss << ":" << type_;
    oss << "] (" << tokens_.size() << " tokens)\n";
    for (auto& t : tokens_) oss << "  " << t->toString() << "\n";
    return oss.str();
}

// ---------------------------------------------------------------------------
// PlanDatabase
// ---------------------------------------------------------------------------

PlanDatabase::PlanDatabase() {}

TimelinePtr PlanDatabase::getOrCreateTimeline(const std::string& name,
                                               const std::string& type) {
    auto it = timelines_.find(name);
    if (it != timelines_.end()) return it->second;
    auto tl = std::make_shared<Timeline>(name, type);
    timelines_[name] = tl;
    return tl;
}

TimelinePtr PlanDatabase::getTimeline(const std::string& name) const {
    auto it = timelines_.find(name);
    if (it == timelines_.end()) return nullptr;
    return it->second;
}

TokenPtr PlanDatabase::createToken(const std::string& predicate,
                                    const std::string& owner,
                                    double startLb, double startUb,
                                    double durationLb, double durationUb) {
    auto tok = std::make_shared<Token>(nextId_++, predicate, owner,
                                        startLb, startUb,
                                        durationLb, durationUb);
    tokens_.push_back(tok);
    auto tl = getOrCreateTimeline(owner);
    tl->addToken(tok);
    return tok;
}

void PlanDatabase::addConstraint(const TemporalConstraint& c) {
    constraints_.push_back(c);
}

bool PlanDatabase::propagate() {
    TemporalSolver solver(*this);
    return solver.propagate();
}

std::string PlanDatabase::toString() const {
    std::ostringstream oss;
    oss << "=== Europa PlanDatabase ===\n";
    oss << "Timelines: " << timelines_.size() << "\n";
    oss << "Tokens:    " << tokens_.size()    << "\n";
    oss << "Constraints: " << constraints_.size() << "\n\n";
    for (auto& kv : timelines_)
        oss << kv.second->toString();
    return oss.str();
}

std::string PlanDatabase::toPDDLPlan() const {
    // Collect all tokens, sort by start LB, emit PDDL+ plan lines
    std::vector<const Token*> sorted;
    for (auto& t : tokens_) sorted.push_back(t.get());
    std::sort(sorted.begin(), sorted.end(),
              [](const Token* a, const Token* b) {
                  double sa = a->startVar().isSingleton() ? a->startVar().lb
                              : (a->startVar().lb + a->startVar().ub) / 2.0;
                  double sb = b->startVar().isSingleton() ? b->startVar().lb
                              : (b->startVar().lb + b->startVar().ub) / 2.0;
                  return sa < sb;
              });

    std::ostringstream oss;
    oss << "; --Europa-Refined Plan--\n";
    double planEnd = 0.0;
    for (auto* t : sorted) {
        double s = t->startVar().isSingleton()
                   ? t->startVar().lb
                   : (t->startVar().lb + t->startVar().ub) / 2.0;
        double d = t->durationVar().isSingleton()
                   ? t->durationVar().lb
                   : (t->durationVar().lb + t->durationVar().ub) / 2.0;
        if (d < 0) d = 0;
        planEnd = std::max(planEnd, s + d);
        oss << std::fixed << std::setprecision(3) << s << ": ("
            << t->predicate();
        for (auto& kv : t->params()) oss << " " << kv.second;
        oss << ") [" << d << "]\n";
    }
    oss << "; --Plan duration: " << planEnd << "--\n";
    return oss.str();
}

// ---------------------------------------------------------------------------
// TemporalSolver
// ---------------------------------------------------------------------------

TemporalSolver::TemporalSolver(PlanDatabase& db) : db_(db) {}

/*
 * Distance-graph encoding (STN)
 * --------------------------------
 * Node layout:
 *   node 0           = time origin (t=0)
 *   node 2*id + 1    = start of token id
 *   node 2*id + 2    = end   of token id
 *
 * Edges:
 *   For each token: end - start ∈ [dLb, dUb]
 *     → edge start→end with weight dUb    (end ≤ start + dUb)
 *     → edge end→start with weight -dLb   (start ≤ end - dLb)
 *   For fixed start (STARTS_AT):
 *     → edge origin→start with weight t   (start ≤ t)
 *     → edge start→origin with weight -t  (origin ≤ start - t → t ≤ start)
 *   For MEETS (end_a == start_b):
 *     → edge end_a→start_b with weight 0
 *     → edge start_b→end_a with weight 0
 *   For BEFORE (end_a + gap ≤ start_b):
 *     → edge end_a→start_b with weight -gap  (inverted: start_b - end_a ≥ gap)
 *     Actually for BEFORE: start_b - end_a ≥ gap
 *       → edge end_a→start_b with weight INF  (no upper bound needed)
 *       → edge start_b→end_a with weight -gap
 *
 * We run Bellman-Ford from the origin node.  A negative-weight cycle means
 * the STN is inconsistent.  After propagation, we tighten each token's
 * time variable bounds.
 */

void TemporalSolver::buildDistanceGraph(
    std::vector<std::vector<std::pair<int,double>>>& succ,
    std::vector<std::vector<std::pair<int,double>>>& pred,
    int& N) const
{
    // N = 1 (origin) + 2 * numTokens
    int nTokens = (int)db_.allTokens().size();
    N = 1 + 2 * nTokens;
    succ.assign(N, {});
    pred.assign(N, {});

    auto addEdge = [&](int u, int v, double w) {
        succ[u].push_back({v, w});
        pred[v].push_back({u, w});
    };

    const int origin = 0;

    // Duration constraints for each token
    for (auto& tok : db_.allTokens()) {
        int si = startIdx(tok->id()) + 1; // +1 for origin offset
        int ei = endIdx  (tok->id()) + 1;
        double dLb = tok->durationVar().lb;
        double dUb = tok->durationVar().ub;
        // end - start ≤ dUb  →  succ[si]→[ei, dUb]
        if (dUb < INF)  addEdge(si, ei,  dUb);
        // start - end ≤ -dLb →  succ[ei]→[si, -dLb]
        if (dLb > NINF) addEdge(ei, si, -dLb);

        // Bounds relative to origin for start
        double sLb = tok->startVar().lb;
        double sUb = tok->startVar().ub;
        if (sUb < INF)  addEdge(origin, si,  sUb);   // si - origin ≤ sUb
        if (sLb > NINF) addEdge(si, origin, -sLb);   // origin - si ≤ -sLb

        // Bounds for end
        double eLb = tok->endVar().lb;
        double eUb = tok->endVar().ub;
        if (eUb < INF)  addEdge(origin, ei,  eUb);
        if (eLb > NINF) addEdge(ei, origin, -eLb);
    }

    // Additional constraints
    for (auto& c : db_.constraints()) {
        auto getStart = [&](int id) { return startIdx(id) + 1; };
        auto getEnd   = [&](int id) { return endIdx  (id) + 1; };

        switch (c.kind) {
        case TemporalConstraint::STARTS_AT:
            // token start == c.lb
            if (c.lb < INF)  addEdge(origin, getStart(c.toId),  c.lb);
            if (c.lb > NINF) addEdge(getStart(c.toId), origin, -c.lb);
            break;

        case TemporalConstraint::ENDS_AT:
            if (c.lb < INF)  addEdge(origin, getEnd(c.toId),  c.lb);
            if (c.lb > NINF) addEdge(getEnd(c.toId), origin, -c.lb);
            break;

        case TemporalConstraint::MEETS:
            // end_from == start_to
            addEdge(getEnd(c.fromId),   getStart(c.toId),   0.0);
            addEdge(getStart(c.toId),   getEnd(c.fromId),   0.0);
            break;

        case TemporalConstraint::BEFORE:
            // start_to - end_from ≥ c.lb  →  end_from - start_to ≤ -c.lb
            if (c.lb > NINF) addEdge(getStart(c.toId), getEnd(c.fromId), -c.lb);
            if (c.ub < INF)  addEdge(getEnd(c.fromId), getStart(c.toId),  c.ub);
            break;

        case TemporalConstraint::EQUALS:
            // start_a == start_b  AND  end_a == end_b
            addEdge(getStart(c.fromId), getStart(c.toId),   0.0);
            addEdge(getStart(c.toId),   getStart(c.fromId), 0.0);
            addEdge(getEnd(c.fromId),   getEnd(c.toId),     0.0);
            addEdge(getEnd(c.toId),     getEnd(c.fromId),   0.0);
            break;

        case TemporalConstraint::CUSTOM:
            // Treat lb/ub as distance bounds between start nodes
            if (c.ub < INF)  addEdge(getStart(c.fromId), getStart(c.toId),  c.ub);
            if (c.lb > NINF) addEdge(getStart(c.toId), getStart(c.fromId), -c.lb);
            break;

        default: break;
        }
    }
}

bool TemporalSolver::bellmanFord(
    const std::vector<std::vector<std::pair<int,double>>>& adj,
    int N,
    std::vector<double>& dist) const
{
    dist.assign(N, INF);
    dist[0] = 0.0;

    for (int iter = 0; iter < N - 1; ++iter) {
        bool updated = false;
        for (int u = 0; u < N; ++u) {
            if (dist[u] == INF) continue;
            for (auto& [v, w] : adj[u]) {
                if (dist[u] + w < dist[v]) {
                    dist[v] = dist[u] + w;
                    updated = true;
                }
            }
        }
        if (!updated) break;
    }

    // Check for negative cycles
    for (int u = 0; u < N; ++u) {
        if (dist[u] == INF) continue;
        for (auto& [v, w] : adj[u]) {
            if (dist[u] + w < dist[v] - 1e-9) return false; // negative cycle
        }
    }
    return true;
}

bool TemporalSolver::propagate() {
    explanation_.clear();

    std::vector<std::vector<std::pair<int,double>>> succ, pred;
    int N = 0;
    buildDistanceGraph(succ, pred, N);

    // Forward Bellman-Ford from origin (gives upper bounds: d[v] = max t_v)
    std::vector<double> distFwd;
    if (!bellmanFord(succ, N, distFwd)) {
        explanation_ = "Negative cycle detected in forward STN – plan is temporally inconsistent.";
        return false;
    }

    // Backward Bellman-Ford from origin on reversed graph (gives lower bounds)
    std::vector<double> distBwd;
    if (!bellmanFord(pred, N, distBwd)) {
        explanation_ = "Negative cycle detected in backward STN – plan is temporally inconsistent.";
        return false;
    }

    // Update token variable bounds
    for (auto& tok : db_.allTokens()) {
        int si = startIdx(tok->id()) + 1;
        int ei = endIdx  (tok->id()) + 1;

        double sUb = (distFwd[si] < INF)  ?  distFwd[si] :  INF;
        double sLb = (distBwd[si] < INF)  ? -distBwd[si] : NINF;
        double eUb = (distFwd[ei] < INF)  ?  distFwd[ei] :  INF;
        double eLb = (distBwd[ei] < INF)  ? -distBwd[ei] : NINF;

        tok->startVar().intersect(sLb, sUb);
        tok->endVar().intersect  (eLb, eUb);

        // Recompute duration bounds
        double dLb = tok->endVar().lb - tok->startVar().ub;
        double dUb = tok->endVar().ub - tok->startVar().lb;
        tok->durationVar().intersect(dLb, dUb);

        if (!tok->startVar().isConsistent() ||
            !tok->endVar().isConsistent()   ||
            !tok->durationVar().isConsistent()) {
            explanation_ = "Token " + tok->toString() +
                           " has empty domain after propagation.";
            return false;
        }
    }

    return true;
}

std::string TemporalSolver::getInconsistencyExplanation() const {
    return explanation_;
}

} // namespace UPMEuropa
