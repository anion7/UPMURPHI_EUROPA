/*
 * UPMURPHI_EUROPA Integration Layer
 * UPMEuropaIntegration.cc - Implementation
 */

#include "UPMEuropaIntegration.hh"

#include <iostream>
#include <sstream>
#include <cstdlib>
#include <stdexcept>
#include <fstream>
#include <filesystem>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

UPMEuropaIntegration::UPMEuropaIntegration(const IntegrationConfig& cfg)
    : cfg_(cfg)
{
    // Derive plan file name if not specified
    if (cfg_.planFile.empty() && !cfg_.problemFile.empty()) {
        // UPMurphi generates: <problem-basename>_plan.pddl
        std::string base = cfg_.problemFile;
        // Strip path and extension
        auto slash = base.rfind('/');
        if (slash != std::string::npos) base = base.substr(slash + 1);
        auto dot = base.rfind('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        cfg_.planFile = base + "_plan.pddl";
    }
    if (cfg_.outputPlanFile.empty())
        cfg_.outputPlanFile = cfg_.planFile + ".refined.pddl";
}

// ---------------------------------------------------------------------------
// log helper
// ---------------------------------------------------------------------------

void UPMEuropaIntegration::log(const std::string& msg) {
    std::cout << "[UPMEuropa] " << msg << "\n";
    if (progressCb_) progressCb_(msg);
}

// ---------------------------------------------------------------------------
// run – full pipeline
// ---------------------------------------------------------------------------

IntegrationResult UPMEuropaIntegration::run() {
    IntegrationResult result;

    // --- Phase 1: Parse domain / problem ---
    PDDLDomain  domain;
    PDDLProblem problem;

    if (!cfg_.domainFile.empty()) {
        log("Parsing domain: " + cfg_.domainFile);
        try {
            domain = PDDLDomainParser::parseDomain(cfg_.domainFile);
            log("  Domain '" + domain.name + "': " +
                std::to_string(domain.actions.size()) + " actions, " +
                std::to_string(domain.processes.size()) + " processes, " +
                std::to_string(domain.events.size()) + " events.");
        } catch (std::exception& e) {
            result.summary = "Domain parse error: " + std::string(e.what());
            return result;
        }
    }

    if (!cfg_.problemFile.empty()) {
        log("Parsing problem: " + cfg_.problemFile);
        try {
            problem = PDDLDomainParser::parseProblem(cfg_.problemFile);
            log("  Problem '" + problem.name + "': " +
                std::to_string(problem.objects.size()) + " objects.");
        } catch (std::exception& e) {
            result.summary = "Problem parse error: " + std::string(e.what());
            return result;
        }
    }

    // --- Phase 2: Run UPMurphi ---
    if (!cfg_.domainFile.empty() && !cfg_.problemFile.empty()) {
        log("Invoking UPMurphi planner ...");
        if (!runUPMurphi()) {
            result.summary = "UPMurphi invocation failed.";
            return result;
        }
        result.planFound = true;
    }

    // --- Phases 3-5: Import, validate, output ---
    try {
        ParsedPlan plan = loadPlan(cfg_.planFile);
        log("Plan loaded: " + std::to_string(plan.actions.size()) +
            " actions, duration=" + std::to_string(plan.metadata.totalDuration));
        return buildAndValidate(plan, domain, problem);
    } catch (std::exception& e) {
        result.summary = "Plan import error: " + std::string(e.what());
        return result;
    }
}

// ---------------------------------------------------------------------------
// importAndValidate – phases 1, 3, 4, 5 only
// ---------------------------------------------------------------------------

IntegrationResult UPMEuropaIntegration::importAndValidate(const std::string& planFile) {
    PDDLDomain  domain;
    PDDLProblem problem;

    if (!cfg_.domainFile.empty()) {
        try { domain  = PDDLDomainParser::parseDomain(cfg_.domainFile);  } catch (...) {}
    }
    if (!cfg_.problemFile.empty()) {
        try { problem = PDDLDomainParser::parseProblem(cfg_.problemFile); } catch (...) {}
    }

    try {
        ParsedPlan plan = loadPlan(planFile);
        log("Plan loaded: " + std::to_string(plan.actions.size()) + " actions");
        return buildAndValidate(plan, domain, problem);
    } catch (std::exception& e) {
        IntegrationResult r;
        r.summary = "Error: " + std::string(e.what());
        return r;
    }
}

// ---------------------------------------------------------------------------
// runUPMurphi – Phase 2
// ---------------------------------------------------------------------------

bool UPMEuropaIntegration::runUPMurphi() {
    // Build the upmc command:
    //   upmc <domain> <problem> --custom <step> <mantissa> <exponent>
    std::ostringstream cmd;
    cmd << cfg_.upmurphiBin
        << " \"" << cfg_.domainFile  << "\""
        << " \"" << cfg_.problemFile << "\""
        << " --custom "
        << cfg_.discretisationStep << " "
        << cfg_.mantissaDigits     << " "
        << cfg_.exponentDigits;

    log("Command: " + cmd.str());
    int ret = std::system(cmd.str().c_str());
    if (ret != 0) {
        log("upmc compiler returned non-zero: " + std::to_string(ret));
        return false;
    }

    // Run the generated planner binary
    // UPMurphi names it <problem-basename>_planner
    std::string binName;
    {
        std::string base = cfg_.problemFile;
        auto slash = base.rfind('/');
        if (slash != std::string::npos) base = base.substr(slash + 1);
        auto dot = base.rfind('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        binName = "./" + base + "_planner";
    }

    std::ostringstream planCmd;
    planCmd << binName << " -m " << cfg_.memoryLimitMB;
    if (cfg_.timeLimitSeconds > 0)
        planCmd << " -tl " << cfg_.timeLimitSeconds;

    log("Running planner: " + planCmd.str());
    ret = std::system(planCmd.str().c_str());
    return (ret == 0);
}

// ---------------------------------------------------------------------------
// loadPlan
// ---------------------------------------------------------------------------

ParsedPlan UPMEuropaIntegration::loadPlan(const std::string& planFile) {
    log("Loading plan from: " + planFile);
    return PlanParser::parseFile(planFile);
}

// ---------------------------------------------------------------------------
// buildAndValidate – Phases 3, 4, 5
// ---------------------------------------------------------------------------

IntegrationResult UPMEuropaIntegration::buildAndValidate(
    const ParsedPlan& plan,
    const PDDLDomain& domain,
    const PDDLProblem& problem)
{
    IntegrationResult result;
    result.numActions    = (int)plan.actions.size();
    result.planDuration  = plan.metadata.totalDuration;
    result.planFound     = true;

    // --- Phase 3: Build Europa plan database ---
    log("Building Europa plan database ...");
    EuropaPlanBuilder builder(plan,
                               domain.name.empty() ? nullptr : &domain,
                               problem.name.empty() ? nullptr : &problem,
                               cfg_.builderOpts);
    db_ = builder.build();

    if (cfg_.printDatabaseSummary) {
        if (cfg_.printTokenDetails)
            log(db_->toString());
        else {
            std::ostringstream oss;
            oss << "PlanDatabase: " << db_->timelines().size() << " timelines, "
                << db_->allTokens().size() << " tokens, "
                << db_->constraints().size() << " constraints.";
            log(oss.str());
        }
    }

    // --- Phase 4: Temporal propagation (Europa solver) ---
    log("Running Europa TemporalSolver ...");
    TemporalSolver solver(*db_);
    bool consistent = solver.propagate();

    result.temporallyValid = consistent;
    if (!consistent) {
        result.inconsistencyExplanation = solver.getInconsistencyExplanation();
        log("INCONSISTENCY: " + result.inconsistencyExplanation);
    } else {
        log("Plan is temporally consistent.");
    }

    // --- Phase 5: Output ---
    result.refinedPlan = db_->toPDDLPlan();

    if (!cfg_.outputPlanFile.empty()) {
        std::ofstream out(cfg_.outputPlanFile);
        if (out.is_open()) {
            out << result.refinedPlan;
            log("Refined plan written to: " + cfg_.outputPlanFile);
        }
    }

    // Build summary
    std::ostringstream summary;
    summary << "=== UPMurphi + Europa Integration Summary ===\n";
    summary << "Actions       : " << result.numActions      << "\n";
    summary << "Plan duration : " << result.planDuration    << " s\n";
    summary << "Temporal valid: " << (result.temporallyValid ? "YES" : "NO") << "\n";
    if (!result.inconsistencyExplanation.empty())
        summary << "Reason        : " << result.inconsistencyExplanation << "\n";
    summary << "Output plan   : " << cfg_.outputPlanFile  << "\n";
    result.summary = summary.str();
    result.success = true;

    log(result.summary);
    return result;
}

} // namespace UPMEuropa
