/*
 * UPMURPHI_EUROPA Integration Layer
 * EuropaPlanDatabase.hh - Self-contained temporal plan database
 *
 * This module provides a simplified but faithful model of the core Europa
 * concepts needed for integrating UPMurphi plans:
 *
 *   Token       – a named, timed interval on a timeline
 *   Timeline    – an ordered sequence of Tokens for one object
 *   PlanDatabase– the root container holding all timelines and constraints
 *   TemporalSolver – checks/propagates Simple Temporal Network constraints
 *
 * When the full Europa library (nasa/europa) is available, these wrappers
 * can be replaced by #including the real Europa headers and using
 * EUROPA::PSEngine / EUROPA::PSToken / EUROPA::PSObject directly.
 *
 * Design follows the Europa public API (PSEngine.hh / PSPlanDatabase.hh) so
 * that the switch is transparent.
 */

#ifndef INTEGRATION_EUROPA_PLAN_DATABASE_HH
#define INTEGRATION_EUROPA_PLAN_DATABASE_HH

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <limits>
#include <stdexcept>
#include <functional>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// Forward declarations
// ---------------------------------------------------------------------------
class Token;
class Timeline;
class PlanDatabase;
class TemporalSolver;

using TokenPtr    = std::shared_ptr<Token>;
using TimelinePtr = std::shared_ptr<Timeline>;

// ---------------------------------------------------------------------------
// Temporal variable – an interval [lb, ub]
// ---------------------------------------------------------------------------

static constexpr double INF  =  std::numeric_limits<double>::infinity();
static constexpr double NINF = -std::numeric_limits<double>::infinity();

/** Tolerance used throughout the STN to absorb IEEE 754 floating-point noise. */
static constexpr double STN_TOL = 1e-9;

struct TimeVar {
    double lb = NINF;
    double ub = INF;

    bool isSingleton() const { return std::abs(ub - lb) <= STN_TOL; }
    /**
     * A domain is consistent if lb ≤ ub + tolerance.
     * The tolerance absorbs the ~1e-15 FP error that arises when two
     * redundant paths through the STN yield slightly different endpoint bounds.
     */
    bool isConsistent() const { return lb <= ub + STN_TOL; }

    void intersect(double lo, double hi) {
        lb = std::max(lb, lo);
        ub = std::min(ub, hi);
        // Snap: if bounds cross by at most STN_TOL, treat them as equal.
        if (lb > ub && lb - ub <= STN_TOL) ub = lb;
    }
};

// ---------------------------------------------------------------------------
// Token – a timed interval representing one plan step
// ---------------------------------------------------------------------------

class Token {
public:
    Token(int id,
          const std::string& predicate,
          const std::string& timelineOwner,
          double startLb, double startUb,
          double durationLb, double durationUb);

    int               id()          const { return id_; }
    const std::string& predicate()  const { return predicate_; }
    const std::string& owner()      const { return owner_; }

    const TimeVar& startVar()    const { return start_; }
    const TimeVar& endVar()      const { return end_; }
    const TimeVar& durationVar() const { return duration_; }

    TimeVar& startVar()    { return start_; }
    TimeVar& endVar()      { return end_; }
    TimeVar& durationVar() { return duration_; }

    /** Parameters as key-value pairs (e.g. "?e" -> "unit1"). */
    const std::map<std::string,std::string>& params() const { return params_; }
    void setParam(const std::string& name, const std::string& value);

    std::string toString() const;

private:
    int         id_;
    std::string predicate_;
    std::string owner_;      ///< timeline (object) this token belongs to
    TimeVar     start_;
    TimeVar     end_;
    TimeVar     duration_;
    std::map<std::string,std::string> params_;

    friend class TemporalSolver;
};

// ---------------------------------------------------------------------------
// Temporal constraint between two token endpoints
// ---------------------------------------------------------------------------

/**
 * Represents an edge in the Simple Temporal Network (STN):
 *    to.endpoint - from.endpoint ∈ [lb, ub]
 *
 * Standard constraint types:
 *   MEETS      : token A ends exactly when token B starts
 *   BEFORE     : token A ends before token B starts
 *   EQUALS     : tokens have identical temporal extent
 *   DURING     : token A is contained within token B
 *   STARTS_AT  : fix an absolute time for a token endpoint
 */
struct TemporalConstraint {
    enum Kind { BEFORE, MEETS, EQUALS, DURING, STARTS_AT, ENDS_AT, CUSTOM };

    Kind   kind;
    int    fromId;       ///< source token id  (-1 = time origin)
    int    toId;         ///< target token id
    double lb;           ///< lower bound of (to.t - from.t)
    double ub;           ///< upper bound

    static TemporalConstraint meets(int a, int b);
    static TemporalConstraint before(int a, int b, double gap = 0.0);
    static TemporalConstraint startsAt(int tokenId, double time);
    static TemporalConstraint endsAt(int tokenId, double time);
    static TemporalConstraint concurrentStart(int a, int b);
};

// ---------------------------------------------------------------------------
// Timeline – ordered tokens for one named object
// ---------------------------------------------------------------------------

class Timeline {
public:
    explicit Timeline(const std::string& name, const std::string& type = "")
        : name_(name), type_(type) {}

    const std::string& name() const { return name_; }
    const std::string& type() const { return type_; }

    void addToken(TokenPtr t);
    const std::vector<TokenPtr>& tokens() const { return tokens_; }

    /** Sort tokens by lower bound of their start variable. */
    void sortByStart();

    std::string toString() const;

private:
    std::string            name_;
    std::string            type_;
    std::vector<TokenPtr>  tokens_;
};

// ---------------------------------------------------------------------------
// PlanDatabase – root container
// ---------------------------------------------------------------------------

class PlanDatabase {
public:
    PlanDatabase();
    ~PlanDatabase() = default;

    // --- Timeline management ---
    TimelinePtr getOrCreateTimeline(const std::string& name, const std::string& type = "");
    TimelinePtr getTimeline(const std::string& name) const;
    const std::map<std::string, TimelinePtr>& timelines() const { return timelines_; }

    // --- Token factory ---
    TokenPtr createToken(const std::string& predicate,
                         const std::string& timelineOwner,
                         double startLb, double startUb,
                         double durationLb, double durationUb);

    const std::vector<TokenPtr>& allTokens() const { return tokens_; }

    // --- Constraint management ---
    void addConstraint(const TemporalConstraint& c);
    const std::vector<TemporalConstraint>& constraints() const { return constraints_; }

    // --- Solver interface ---
    /**
     * Run the Simple Temporal Network solver over all tokens and constraints.
     * @return true if the current plan is temporally consistent.
     */
    bool propagate();

    /** Print a human-readable summary of the plan. */
    std::string toString() const;

    /** Export plan as PDDL+ action list. */
    std::string toPDDLPlan() const;

private:
    int nextId_ = 0;
    std::map<std::string, TimelinePtr> timelines_;
    std::vector<TokenPtr>              tokens_;
    std::vector<TemporalConstraint>    constraints_;
};

// ---------------------------------------------------------------------------
// TemporalSolver – Simple Temporal Network (STN) propagation
// ---------------------------------------------------------------------------

/**
 * Implements Bellman-Ford-style shortest-path propagation on the STN
 * induced by the tokens and TemporalConstraint edges in the database.
 *
 * Uses d_{ij} ∈ [lb_{ij}, ub_{ij}] edge semantics:
 *   lb_{ij} ≤ t_j - t_i ≤ ub_{ij}
 *
 * This is equivalent to running APSP on the constraint graph and checking
 * for negative cycles (inconsistency).
 */
class TemporalSolver {
public:
    explicit TemporalSolver(PlanDatabase& db);

    /**
     * Propagate all constraints.  Updates the [lb,ub] intervals of every
     * token's start/end/duration TimeVar.
     *
     * @return true  if the network is consistent (no negative cycles),
     *         false otherwise.
     */
    bool propagate();

    /** Explain the first inconsistency found (for debugging). */
    std::string getInconsistencyExplanation() const;

private:
    PlanDatabase& db_;
    std::string   explanation_;

    // Internal point-timeline: one timepoint per token endpoint
    // Endpoint indices: token i → start=2i, end=2i+1
    // Plus a "time zero" node (index -1 / stored separately)
    void buildDistanceGraph(
        std::vector<std::vector<std::pair<int,double>>>& succ,
        std::vector<std::vector<std::pair<int,double>>>& pred,
        int& N) const;

    bool bellmanFord(
        const std::vector<std::vector<std::pair<int,double>>>& adj,
        int N,
        std::vector<double>& dist) const;

    static int startIdx(int tokenId) { return tokenId * 2;     }
    static int endIdx  (int tokenId) { return tokenId * 2 + 1; }
};

} // namespace UPMEuropa

#endif // INTEGRATION_EUROPA_PLAN_DATABASE_HH
