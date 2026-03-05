/*
 * UPMURPHI_EUROPA Integration Layer
 * main.cc – Command-line driver
 *
 * Usage (full pipeline):
 *   upm_europa --domain <domain.pddl> --problem <problem.pddl>
 *              [--plan <plan.pddl>]
 *              [--step <dt>] [--mem <MB>] [--tl <seconds>]
 *              [--output <refined_plan.pddl>]
 *              [--upmc <path/to/upmc>]
 *
 * Usage (import-only – plan already exists):
 *   upm_europa --import <plan.pddl>
 *              [--domain <domain.pddl>] [--problem <problem.pddl>]
 *
 * Examples:
 *   # Run full pipeline on the planetary lander example
 *   upm_europa --domain planetary_lander.pddl \
 *              --problem planetary_lander_problem.pddl \
 *              --step 0.1 --mem 512
 *
 *   # Import existing plan and validate with Europa
 *   upm_europa --import planetary_lander_problem_plan.pddl \
 *              --domain planetary_lander.pddl \
 *              --problem planetary_lander_problem.pddl
 */

#include "UPMEuropaIntegration.hh"
#include "PlanParser.hh"
#include "PDDLDomainParser.hh"
#include "EuropaPlanDatabase.hh"

#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <stdexcept>

using namespace UPMEuropa;

// ---------------------------------------------------------------------------
// Argument helpers
// ---------------------------------------------------------------------------

static const std::string& getArg(const std::vector<std::string>& args,
                                  const std::string& flag,
                                  const std::string& defaultVal = "") {
    static std::string tmp;
    for (size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i] == flag) { tmp = args[i + 1]; return tmp; }
    tmp = defaultVal;
    return tmp;
}

static bool hasFlag(const std::vector<std::string>& args, const std::string& flag) {
    return std::find(args.begin(), args.end(), flag) != args.end();
}

static void printUsage(const char* prog) {
    std::cout
        << "UPMurphi + Europa Integration Tool\n"
        << "Usage:\n"
        << "  " << prog << " --domain <d.pddl> --problem <p.pddl> [options]\n"
        << "  " << prog << " --import <plan.pddl> [--domain <d.pddl>] [--problem <p.pddl>]\n"
        << "\nOptions:\n"
        << "  --domain   <file>   PDDL+ domain file\n"
        << "  --problem  <file>   PDDL+ problem file\n"
        << "  --import   <file>   Import an existing UPMurphi plan (skip planning)\n"
        << "  --output   <file>   Output file for the Europa-refined plan\n"
        << "  --upmc     <path>   Path to upmc binary (default: upmc)\n"
        << "  --step     <float>  Discretisation time step (default: 0.1)\n"
        << "  --mem      <int>    Memory limit in MB (default: 1024)\n"
        << "  --tl       <float>  Time limit in seconds (default: none)\n"
        << "  --verbose           Print full plan database details\n"
        << "  --no-fix-time       Allow Europa to shift action start times\n"
        << "  --help              Show this message\n";
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(int argc, char* argv[]) {
    std::vector<std::string> args(argv + 1, argv + argc);

    if (hasFlag(args, "--help") || args.empty()) {
        printUsage(argv[0]);
        return 0;
    }

    const std::string importFile  = getArg(args, "--import");
    const std::string domainFile  = getArg(args, "--domain");
    const std::string problemFile = getArg(args, "--problem");
    const std::string outputFile  = getArg(args, "--output");
    const std::string upmcBin     = getArg(args, "--upmc",  "upmc");
    const std::string stepStr     = getArg(args, "--step",  "0.1");
    const std::string memStr      = getArg(args, "--mem",   "1024");
    const std::string tlStr       = getArg(args, "--tl",    "0");
    bool verbose                  = hasFlag(args, "--verbose");
    bool noFixTime                = hasFlag(args, "--no-fix-time");

    IntegrationConfig cfg;
    cfg.domainFile           = domainFile;
    cfg.problemFile          = problemFile;
    cfg.outputPlanFile       = outputFile;
    cfg.upmurphiBin          = upmcBin;
    cfg.printDatabaseSummary = true;
    cfg.printTokenDetails    = verbose;

    try { cfg.discretisationStep  = std::stod(stepStr); } catch (...) {}
    try { cfg.memoryLimitMB       = std::stoi(memStr);  } catch (...) {}
    try { cfg.timeLimitSeconds    = std::stod(tlStr);   } catch (...) {}

    cfg.builderOpts.fixAbsoluteStart = !noFixTime;
    cfg.builderOpts.fixAbsoluteEnd   = false;

    UPMEuropaIntegration integration(cfg);

    // Progress to stdout
    integration.setProgressCallback([](const std::string& msg) {
        // Already printed inside run() – suppress duplicate here
        (void)msg;
    });

    IntegrationResult result;
    if (!importFile.empty()) {
        // Import-only mode
        result = integration.importAndValidate(importFile);
    } else if (!domainFile.empty() && !problemFile.empty()) {
        // Full pipeline
        result = integration.run();
    } else {
        std::cerr << "Error: must provide --domain + --problem, or --import.\n\n";
        printUsage(argv[0]);
        return 1;
    }

    if (!result.success) {
        std::cerr << "Integration failed: " << result.summary << "\n";
        return 1;
    }

    std::cout << "\n" << result.summary << "\n";
    if (verbose && !result.refinedPlan.empty()) {
        std::cout << "\n--- Refined Plan ---\n" << result.refinedPlan << "\n";
    }

    return result.temporallyValid ? 0 : 2;
}
