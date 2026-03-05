/*
 * Tests for PlanParser
 * Uses the real UPMurphi plan format from the examples.
 */

#include "PlanParser.hh"
#include <cassert>
#include <iostream>
#include <sstream>
#include <cmath>

using namespace UPMEuropa;

#define ASSERT_EQ(a, b) \
    do { if ((a) != (b)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << "\n  expected: " << (b) << "\n  got: " << (a) << "\n"; \
        return false; } } while(0)

#define ASSERT_NEAR(a, b, tol) \
    do { if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << "\n  expected ~" << (b) << "\n  got: " << (a) << "\n"; \
        return false; } } while(0)

#define ASSERT_TRUE(cond) \
    do { if (!(cond)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << ": " #cond " is false\n"; \
        return false; } } while(0)

// ---------------------------------------------------------------------------
// planetary lander plan (from UPMurphi example)
// ---------------------------------------------------------------------------
static bool testPlanetaryPlan() {
    std::string planText = R"(
; --Plan #00001--------------------------
; -- Discretisation: 0.100----------------
; ---------------------------------------
0.000: ( fullprepare unit1) [3.000]
3.001: ( observe2 unit1) [8.000]
11.002: ( observe1 unit1) [7.000]
; ---------------------------------------
; --Plan duration: 18.002, weight: 0180----
; ---------------------------------------
)";
    ParsedPlan plan = PlanParser::parseString(planText);

    ASSERT_EQ(plan.actions.size(), (size_t)3);
    ASSERT_EQ(plan.metadata.planNumber, 1);
    ASSERT_NEAR(plan.metadata.discretisation, 0.1, 1e-6);
    ASSERT_NEAR(plan.metadata.totalDuration, 18.002, 1e-6);
    ASSERT_EQ(plan.metadata.totalWeight, 180);

    ASSERT_NEAR(plan.actions[0].start, 0.0, 1e-6);
    ASSERT_EQ(plan.actions[0].name, "fullprepare");
    ASSERT_EQ(plan.actions[0].args.size(), (size_t)1);
    ASSERT_EQ(plan.actions[0].args[0], "unit1");
    ASSERT_NEAR(plan.actions[0].duration, 3.0, 1e-6);

    ASSERT_NEAR(plan.actions[1].start, 3.001, 1e-6);
    ASSERT_EQ(plan.actions[1].name, "observe2");
    ASSERT_NEAR(plan.actions[1].duration, 8.0, 1e-6);
    ASSERT_NEAR(plan.actions[1].end(), 3.001 + 8.0, 1e-6);

    ASSERT_NEAR(plan.actions[2].start, 11.002, 1e-6);
    ASSERT_EQ(plan.actions[2].name, "observe1");
    ASSERT_NEAR(plan.actions[2].duration, 7.0, 1e-6);

    std::cout << "  PASS: testPlanetaryPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// generator plan (concurrent actions)
// ---------------------------------------------------------------------------
static bool testGeneratorPlan() {
    std::string planText = R"(
; --Plan #00001--------------------------
; -- Discretisation: 1.000----------------
; ---------------------------------------
0.000: ( refuel gen tank1) [10.000]
0.000: ( refuel gen tank2) [10.000]
0.000: ( generate gen) [70.000]
; ---------------------------------------
; --Plan duration: 70.000, weight: 0070----
; ---------------------------------------
)";
    ParsedPlan plan = PlanParser::parseString(planText);

    ASSERT_EQ(plan.actions.size(), (size_t)3);
    ASSERT_NEAR(plan.actions[0].start, 0.0, 1e-6);
    ASSERT_NEAR(plan.actions[1].start, 0.0, 1e-6);
    ASSERT_NEAR(plan.actions[2].start, 0.0, 1e-6);

    ASSERT_EQ(plan.actions[0].name, "refuel");
    ASSERT_EQ(plan.actions[0].args.size(), (size_t)2);
    ASSERT_EQ(plan.actions[0].args[0], "gen");
    ASSERT_EQ(plan.actions[0].args[1], "tank1");

    ASSERT_EQ(plan.actions[2].name, "generate");
    ASSERT_NEAR(plan.actions[2].duration, 70.0, 1e-6);

    // sortedByStart should preserve relative order for equal start times
    auto sorted = plan.sortedByStart();
    ASSERT_EQ(sorted.size(), (size_t)3);

    std::cout << "  PASS: testGeneratorPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// Empty plan
// ---------------------------------------------------------------------------
static bool testEmptyPlan() {
    ParsedPlan plan = PlanParser::parseString("; --Plan #00001--\n");
    ASSERT_TRUE(plan.empty());
    ASSERT_EQ(plan.metadata.planNumber, 1);
    std::cout << "  PASS: testEmptyPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// toString round-trip
// ---------------------------------------------------------------------------
static bool testToString() {
    PlanAction a;
    a.start = 1.5; a.duration = 3.0; a.name = "move"; a.args = {"robot1", "loc2"};
    std::string s = a.toString();
    ASSERT_TRUE(s.find("1.5") != std::string::npos);
    ASSERT_TRUE(s.find("move") != std::string::npos);
    ASSERT_TRUE(s.find("robot1") != std::string::npos);
    ASSERT_TRUE(s.find("[3") != std::string::npos);
    std::cout << "  PASS: testToString\n";
    return true;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main() {
    std::cout << "--- PlanParser Tests ---\n";
    int failed = 0;
    if (!testPlanetaryPlan())   { failed++; std::cerr << "FAILED: testPlanetaryPlan\n"; }
    if (!testGeneratorPlan())   { failed++; std::cerr << "FAILED: testGeneratorPlan\n"; }
    if (!testEmptyPlan())       { failed++; std::cerr << "FAILED: testEmptyPlan\n"; }
    if (!testToString())        { failed++; std::cerr << "FAILED: testToString\n"; }

    if (failed == 0)
        std::cout << "All PlanParser tests PASSED.\n";
    else
        std::cerr << failed << " test(s) FAILED.\n";
    return failed;
}
