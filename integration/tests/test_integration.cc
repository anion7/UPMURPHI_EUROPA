/*
 * End-to-end integration tests
 * Uses the real UPMurphi example plan files.
 */

#include "UPMEuropaIntegration.hh"
#include "PDDLDomainParser.hh"

#include <iostream>
#include <fstream>
#include <sstream>
#include <cstdlib>

using namespace UPMEuropa;

#define ASSERT_TRUE(cond) \
    do { if (!(cond)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << ": " #cond " is false\n"; \
        return false; } } while(0)

#define ASSERT_EQ(a, b) \
    do { if ((a) != (b)) { \
        std::cerr << "FAIL at " << __FILE__ << ":" << __LINE__ \
                  << "\n  expected: " << (b) << "\n  got: " << (a) << "\n"; \
        return false; } } while(0)

// ---------------------------------------------------------------------------
// Write a temporary file
// ---------------------------------------------------------------------------
static std::string writeTmpFile(const std::string& name, const std::string& content) {
    std::ofstream f(name);
    f << content;
    return name;
}

// ---------------------------------------------------------------------------
// Test: import planetary lander plan (no domain/problem)
// ---------------------------------------------------------------------------
static bool testImportPlanetaryPlan() {
    std::string planContent = R"(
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
    writeTmpFile("/tmp/test_planetary_plan.pddl", planContent);

    IntegrationConfig cfg;
    cfg.printDatabaseSummary = false;
    UPMEuropaIntegration integration(cfg);
    auto result = integration.importAndValidate("/tmp/test_planetary_plan.pddl");

    ASSERT_TRUE(result.success);
    ASSERT_TRUE(result.planFound);
    ASSERT_TRUE(result.temporallyValid);
    ASSERT_EQ(result.numActions, 3);
    ASSERT_TRUE(result.refinedPlan.find("fullprepare") != std::string::npos);
    ASSERT_TRUE(result.refinedPlan.find("observe2")    != std::string::npos);
    ASSERT_TRUE(result.refinedPlan.find("observe1")    != std::string::npos);

    std::cout << "  PASS: testImportPlanetaryPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// Test: import generator plan (parallel actions)
// ---------------------------------------------------------------------------
static bool testImportGeneratorPlan() {
    std::string planContent = R"(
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
    writeTmpFile("/tmp/test_generator_plan.pddl", planContent);

    IntegrationConfig cfg;
    cfg.printDatabaseSummary = false;
    UPMEuropaIntegration integration(cfg);
    auto result = integration.importAndValidate("/tmp/test_generator_plan.pddl");

    ASSERT_TRUE(result.success);
    ASSERT_TRUE(result.temporallyValid);
    ASSERT_EQ(result.numActions, 3);

    std::cout << "  PASS: testImportGeneratorPlan\n";
    return true;
}

// ---------------------------------------------------------------------------
// Test: import with PDDL+ domain and problem
// ---------------------------------------------------------------------------
static bool testImportWithDomainAndProblem() {
    // Minimal PDDL+ domain
    std::string domainContent = R"(
(define (domain testdomain)
  (:requirements :typing :durative-actions)
  (:types equipment)
  (:predicates (ready ?e - equipment) (done ?e - equipment))
  (:durative-action observe
    :parameters (?e - equipment)
    :duration (= ?duration 8.0)
    :condition (at start (ready ?e))
    :effect (at end (done ?e))
  )
  (:durative-action prepare
    :parameters (?e - equipment)
    :duration (= ?duration 3.0)
    :condition (at start (ready ?e))
    :effect (at end (ready ?e))
  )
)
)";
    // Minimal problem
    std::string problemContent = R"(
(define (problem testprob)
  (:domain testdomain)
  (:objects unit1 - equipment)
  (:init (ready unit1) (= demand 0))
  (:goal (done unit1))
)
)";
    std::string planContent = R"(
; --Plan #00001--------------------------
0.000: ( prepare unit1) [3.000]
3.001: ( observe unit1) [8.000]
; --Plan duration: 11.001, weight: 0110----
)";

    writeTmpFile("/tmp/test_domain.pddl",   domainContent);
    writeTmpFile("/tmp/test_problem.pddl",  problemContent);
    writeTmpFile("/tmp/test_plan.pddl",     planContent);

    IntegrationConfig cfg;
    cfg.domainFile           = "/tmp/test_domain.pddl";
    cfg.problemFile          = "/tmp/test_problem.pddl";
    cfg.printDatabaseSummary = false;

    UPMEuropaIntegration integration(cfg);
    auto result = integration.importAndValidate("/tmp/test_plan.pddl");

    ASSERT_TRUE(result.success);
    ASSERT_TRUE(result.temporallyValid);
    ASSERT_EQ(result.numActions, 2);

    // Check that timeline 'unit1' was created
    auto db = integration.getDatabase();
    ASSERT_TRUE(db != nullptr);
    ASSERT_TRUE(db->getTimeline("unit1") != nullptr);

    std::cout << "  PASS: testImportWithDomainAndProblem\n";
    return true;
}

// ---------------------------------------------------------------------------
// Test: PDDL domain parser
// ---------------------------------------------------------------------------
static bool testDomainParser() {
    std::string domainContent = R"(
(define (domain power)
  (:requirements :typing :durative-actions :fluents)
  (:types equipment)
  (:predicates (day) (available ?e - equipment))
  (:functions (soc) (demand) (supply))
  (:durative-action fullPrepare
    :parameters (?e - equipment)
    :duration (= ?duration 3.0)
    :condition (at start (available ?e))
    :effect (at end (available ?e))
  )
  (:durative-action observe1
    :parameters (?e - equipment)
    :duration (= ?duration 7.0)
    :condition (at start (available ?e))
    :effect (at end (available ?e))
  )
)
)";
    writeTmpFile("/tmp/test_power_domain.pddl", domainContent);

    PDDLDomain domain = PDDLDomainParser::parseDomain("/tmp/test_power_domain.pddl");
    ASSERT_EQ(domain.name, "power");
    ASSERT_EQ((int)domain.actions.size(), 2);
    ASSERT_EQ(domain.actions[0].name, "fullprepare");
    ASSERT_TRUE(domain.actions[0].duration.isFixed);

    std::cout << "  PASS: testDomainParser\n";
    return true;
}

// ---------------------------------------------------------------------------
// Test: PDDL problem parser
// ---------------------------------------------------------------------------
static bool testProblemParser() {
    std::string problemContent = R"(
(define (problem planety_prob)
  (:domain planety)
  (:objects unit1 - equipment)
  (:init
    (available unit1)
    (= soc 93)
    (= demand 0)
  )
  (:goal (and (done unit1)))
)
)";
    writeTmpFile("/tmp/test_planety_prob.pddl", problemContent);

    PDDLProblem prob = PDDLDomainParser::parseProblem("/tmp/test_planety_prob.pddl");
    ASSERT_EQ(prob.name, "planety_prob");
    ASSERT_EQ(prob.domainName, "planety");
    ASSERT_EQ((int)prob.objects.size(), 1);
    ASSERT_EQ(prob.objects[0].name, "unit1");
    ASSERT_EQ(prob.objects[0].type, "equipment");
    ASSERT_EQ((int)prob.initFluents.size(), 2);

    std::cout << "  PASS: testProblemParser\n";
    return true;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main() {
    std::cout << "--- Integration Tests ---\n";
    int failed = 0;
    if (!testImportPlanetaryPlan())           { failed++; std::cerr << "FAILED: testImportPlanetaryPlan\n"; }
    if (!testImportGeneratorPlan())           { failed++; std::cerr << "FAILED: testImportGeneratorPlan\n"; }
    if (!testImportWithDomainAndProblem())    { failed++; std::cerr << "FAILED: testImportWithDomainAndProblem\n"; }
    if (!testDomainParser())                  { failed++; std::cerr << "FAILED: testDomainParser\n"; }
    if (!testProblemParser())                 { failed++; std::cerr << "FAILED: testProblemParser\n"; }

    if (failed == 0)
        std::cout << "All Integration tests PASSED.\n";
    else
        std::cerr << failed << " test(s) FAILED.\n";
    return failed;
}
