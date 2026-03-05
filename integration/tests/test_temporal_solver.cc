/*
 * Tests for EuropaPlanDatabase and TemporalSolver
 */

#include "EuropaPlanDatabase.hh"
#include "EuropaPlanBuilder.hh"
#include "PlanParser.hh"

#include <cassert>
#include <iostream>
#include <cmath>

using namespace UPMEuropa;

#define ASSERT_TRUE(cond) \
    do { if (!(cond)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << ": " #cond " is false\n"; \
        return false; } } while(0)

#define ASSERT_NEAR(a, b, tol) \
    do { if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << "\n  expected ~" << (b) << "\n  got: " << (a) << "\n"; \
        return false; } } while(0)

#define ASSERT_EQ(a, b) \
    do { if ((a) != (b)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << "\n  expected: " << (b) << "\n  got: " << (a) << "\n"; \
        return false; } } while(0)

// ---------------------------------------------------------------------------
// Basic token creation and bounds
// ---------------------------------------------------------------------------
static bool testTokenCreation() {
    PlanDatabase db;
    auto tok = db.createToken("move", "robot1", 5.0, 5.0, 3.0, 3.0);

    ASSERT_EQ(tok->id(), 0);
    ASSERT_EQ(tok->predicate(), "move");
    ASSERT_EQ(tok->owner(), "robot1");
    ASSERT_NEAR(tok->startVar().lb,    5.0, 1e-9);
    ASSERT_NEAR(tok->startVar().ub,    5.0, 1e-9);
    ASSERT_NEAR(tok->durationVar().lb, 3.0, 1e-9);
    ASSERT_NEAR(tok->endVar().lb,      8.0, 1e-9); // 5+3

    std::cout << "  PASS: testTokenCreation\n";
    return true;
}

// ---------------------------------------------------------------------------
// Consistent plan: two sequential actions, MEETS constraint
// ---------------------------------------------------------------------------
static bool testConsistentPlan() {
    PlanDatabase db;
    auto t0 = db.createToken("prepare", "unit1", 0.0, 0.0, 3.0, 3.0);
    auto t1 = db.createToken("observe",  "unit1", 3.0, 3.0, 8.0, 8.0);

    db.addConstraint(TemporalConstraint::startsAt(t0->id(), 0.0));
    db.addConstraint(TemporalConstraint::meets(t0->id(), t1->id()));

    TemporalSolver solver(db);
    bool ok = solver.propagate();
    ASSERT_TRUE(ok);

    ASSERT_NEAR(t0->startVar().lb, 0.0, 1e-9);
    ASSERT_NEAR(t0->endVar().lb,   3.0, 1e-9);
    ASSERT_NEAR(t1->startVar().lb, 3.0, 1e-9);
    ASSERT_NEAR(t1->endVar().lb,  11.0, 1e-9);

    std::cout << "  PASS: testConsistentPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// Inconsistent plan: contradictory constraints
// ---------------------------------------------------------------------------
static bool testInconsistentPlan() {
    PlanDatabase db;
    // Action must start at 5.0 AND also meet an action that ends at 3.0
    auto t0 = db.createToken("action_a", "obj", 0.0, 0.0, 3.0, 3.0);
    auto t1 = db.createToken("action_b", "obj", 0.0, 0.0, 2.0, 2.0);

    // t0 starts at 5.0 → ends at 8.0
    db.addConstraint(TemporalConstraint::startsAt(t0->id(), 5.0));
    // t1 starts at 0.0 → ends at 2.0
    db.addConstraint(TemporalConstraint::startsAt(t1->id(), 0.0));
    // t0 BEFORE t1 (end_t0 ≤ start_t1): 8.0 ≤ 0.0 → impossible
    db.addConstraint(TemporalConstraint::before(t0->id(), t1->id(), 0.0));

    TemporalSolver solver(db);
    bool ok = solver.propagate();
    ASSERT_TRUE(!ok); // should be inconsistent

    std::cout << "  PASS: testInconsistentPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// Concurrent actions (parallel PDDL+ actions)
// ---------------------------------------------------------------------------
static bool testParallelActions() {
    PlanDatabase db;
    // Two actions starting at 0.0 on different objects
    auto t0 = db.createToken("refuel_tank1", "tank1", 0.0, 0.0, 10.0, 10.0);
    auto t1 = db.createToken("refuel_tank2", "tank2", 0.0, 0.0, 10.0, 10.0);
    auto t2 = db.createToken("generate",     "gen",   0.0, 0.0, 70.0, 70.0);

    db.addConstraint(TemporalConstraint::startsAt(t0->id(), 0.0));
    db.addConstraint(TemporalConstraint::startsAt(t1->id(), 0.0));
    db.addConstraint(TemporalConstraint::startsAt(t2->id(), 0.0));
    db.addConstraint(TemporalConstraint::concurrentStart(t0->id(), t1->id()));
    db.addConstraint(TemporalConstraint::concurrentStart(t0->id(), t2->id()));

    TemporalSolver solver(db);
    ASSERT_TRUE(solver.propagate());

    ASSERT_NEAR(t0->endVar().lb, 10.0, 1e-9);
    ASSERT_NEAR(t2->endVar().lb, 70.0, 1e-9);

    std::cout << "  PASS: testParallelActions\n";
    return true;
}

// ---------------------------------------------------------------------------
// Full pipeline: plan string → builder → solver
// ---------------------------------------------------------------------------
static bool testFullPipeline() {
    std::string planText = R"(
; --Plan #00001--------------------------
; -- Discretisation: 0.100----------------
0.000: ( fullprepare unit1) [3.000]
3.001: ( observe2 unit1) [8.000]
11.002: ( observe1 unit1) [7.000]
; --Plan duration: 18.002, weight: 0180----
)";
    ParsedPlan plan = PlanParser::parseString(planText);
    ASSERT_EQ((int)plan.actions.size(), 3);

    BuilderOptions opts;
    opts.fixAbsoluteStart = true;
    EuropaPlanBuilder builder(plan, nullptr, nullptr, opts);
    auto db = builder.build();

    ASSERT_EQ((int)db->allTokens().size(), 3);

    bool ok = db->propagate();
    ASSERT_TRUE(ok);

    // Verify start times were fixed
    auto& toks = db->allTokens();
    ASSERT_NEAR(toks[0]->startVar().lb, 0.0,    1e-9);
    ASSERT_NEAR(toks[1]->startVar().lb, 3.001,  1e-6);
    ASSERT_NEAR(toks[2]->startVar().lb, 11.002, 1e-6);

    // Check PDDL output
    std::string pddl = db->toPDDLPlan();
    ASSERT_TRUE(pddl.find("fullprepare") != std::string::npos);
    ASSERT_TRUE(pddl.find("observe2")    != std::string::npos);
    ASSERT_TRUE(pddl.find("observe1")    != std::string::npos);

    std::cout << "  PASS: testFullPipeline\n";
    return true;
}

// ---------------------------------------------------------------------------
// Timeline creation and population
// ---------------------------------------------------------------------------
static bool testTimelines() {
    PlanDatabase db;
    db.getOrCreateTimeline("unit1", "equipment");
    db.getOrCreateTimeline("unit2", "equipment");

    auto tok1 = db.createToken("action_a", "unit1", 0.0, 0.0, 2.0, 2.0);
    auto tok2 = db.createToken("action_b", "unit1", 3.0, 3.0, 1.0, 1.0);
    (void)tok1; (void)tok2;

    auto tl = db.getTimeline("unit1");
    ASSERT_TRUE(tl != nullptr);
    ASSERT_EQ((int)tl->tokens().size(), 2);
    ASSERT_EQ(tl->type(), "equipment");

    std::cout << "  PASS: testTimelines\n";
    return true;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main() {
    std::cout << "--- TemporalSolver Tests ---\n";
    int failed = 0;
    if (!testTokenCreation())   { failed++; std::cerr << "FAILED: testTokenCreation\n"; }
    if (!testConsistentPlan())  { failed++; std::cerr << "FAILED: testConsistentPlan\n"; }
    if (!testInconsistentPlan()){ failed++; std::cerr << "FAILED: testInconsistentPlan\n"; }
    if (!testParallelActions()) { failed++; std::cerr << "FAILED: testParallelActions\n"; }
    if (!testFullPipeline())    { failed++; std::cerr << "FAILED: testFullPipeline\n"; }
    if (!testTimelines())       { failed++; std::cerr << "FAILED: testTimelines\n"; }

    if (failed == 0)
        std::cout << "All TemporalSolver tests PASSED.\n";
    else
        std::cerr << failed << " test(s) FAILED.\n";
    return failed;
}
