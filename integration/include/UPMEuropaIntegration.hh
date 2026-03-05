/*
 * UPMURPHI_EUROPA Integration Layer
 * UPMEuropaIntegration.hh - Top-level integration interface
 *
 * This class is the main entry point for the UPMurphi + Europa combination.
 * It orchestrates:
 *
 *   Phase 1 – Parse
 *     Read the PDDL+ domain and problem files (via PDDLDomainParser).
 *
 *   Phase 2 – Plan
 *     Invoke UPMurphi (upmc + generated planner binary) to find a PDDL+ plan.
 *     Alternatively, accept an already-generated plan file.
 *
 *   Phase 3 – Import
 *     Parse the plan file (PlanParser) and build the Europa PlanDatabase
 *     (EuropaPlanBuilder) with full temporal constraints.
 *
 *   Phase 4 – Validate / Refine
 *     Run the Europa TemporalSolver to check consistency and tighten variable
 *     bounds.  Report any violations.
 *
 *   Phase 5 – Output
 *     Write the (possibly refined) plan back to a PDDL+ plan file and
 *     optionally print the Europa plan database summary.
 *
 * Integration modes
 * -----------------
 *   IMPORT_ONLY  – phases 1,3,4,5  (plan file provided externally)
 *   FULL         – all five phases  (UPMurphi invoked internally)
 */

#ifndef INTEGRATION_UPM_EUROPA_INTEGRATION_HH
#define INTEGRATION_UPM_EUROPA_INTEGRATION_HH

#include "PlanParser.hh"
#include "PDDLDomainParser.hh"
#include "EuropaPlanDatabase.hh"
#include "EuropaPlanBuilder.hh"

#include <string>
#include <memory>
#include <functional>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

struct IntegrationConfig {
    // --- UPMurphi settings ---
    std::string upmurphiBin    = "upmc";   ///< path/name of upmc binary
    std::string domainFile;                ///< PDDL+ domain
    std::string problemFile;               ///< PDDL+ problem
    std::string planFile;                  ///< output plan; derived if empty

    double  discretisationStep    = 0.1;   ///< -custom step for upmc
    int     mantissaDigits        = 5;
    int     exponentDigits        = 2;
    int     memoryLimitMB         = 1024;
    double  timeLimitSeconds      = 0.0;   ///< 0 = no limit

    // --- Europa / builder settings ---
    BuilderOptions builderOpts;

    // --- Output ---
    std::string outputPlanFile;            ///< where to write the refined plan
    bool        printDatabaseSummary = true;
    bool        printTokenDetails    = false;
};

// ---------------------------------------------------------------------------
// Result
// ---------------------------------------------------------------------------

struct IntegrationResult {
    bool    success          = false;
    bool    planFound        = false;
    bool    temporallyValid  = false;
    double  planDuration     = 0.0;
    int     numActions       = 0;
    std::string inconsistencyExplanation;
    std::string refinedPlan;   ///< PDDL+ text of the (possibly refined) plan
    std::string summary;       ///< human-readable summary
};

// ---------------------------------------------------------------------------
// Main integration class
// ---------------------------------------------------------------------------

class UPMEuropaIntegration {
public:
    /**
     * Construct with a fully populated config.
     */
    explicit UPMEuropaIntegration(const IntegrationConfig& cfg);

    /**
     * Run all configured phases and return the result.
     */
    IntegrationResult run();

    /**
     * Import a pre-existing plan file without invoking UPMurphi.
     * Phases 1, 3, 4, 5 only.
     */
    IntegrationResult importAndValidate(const std::string& planFile);

    /**
     * Register a callback invoked after each solver step during propagation.
     * Useful for progress reporting in long-running scenarios.
     */
    using ProgressCallback = std::function<void(const std::string& message)>;
    void setProgressCallback(ProgressCallback cb) { progressCb_ = std::move(cb); }

    /** Access the plan database after run() or importAndValidate(). */
    std::shared_ptr<PlanDatabase> getDatabase() const { return db_; }

private:
    IntegrationConfig cfg_;
    ProgressCallback  progressCb_;
    std::shared_ptr<PlanDatabase> db_;

    // --- Phases ---
    bool runUPMurphi();
    ParsedPlan loadPlan(const std::string& planFile);
    IntegrationResult buildAndValidate(const ParsedPlan& plan,
                                       const PDDLDomain&  domain,
                                       const PDDLProblem& problem);

    void log(const std::string& msg);
};

} // namespace UPMEuropa

#endif // INTEGRATION_UPM_EUROPA_INTEGRATION_HH
