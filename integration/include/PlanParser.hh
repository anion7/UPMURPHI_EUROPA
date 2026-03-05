/*
 * UPMURPHI_EUROPA Integration Layer
 * PlanParser.hh - Parses UPMurphi PDDL+ plan output
 *
 * UPMurphi generates plans in PDDL+ format:
 *   start_time: (action_name arg1 arg2 ...) [duration]
 *
 * This parser reads such output and produces structured PlanAction objects
 * that can be fed into the Europa plan database.
 */

#ifndef INTEGRATION_PLAN_PARSER_HH
#define INTEGRATION_PLAN_PARSER_HH

#include <string>
#include <vector>
#include <stdexcept>

namespace UPMEuropa {

/**
 * Represents a single timed action as emitted by the UPMurphi planner.
 *
 * Example line: "0.000: ( fullprepare unit1) [3.000]"
 *   start    = 0.0
 *   name     = "fullprepare"
 *   args     = {"unit1"}
 *   duration = 3.0
 */
struct PlanAction {
    double      start;       ///< Absolute start time (seconds)
    double      duration;    ///< Action duration (seconds); 0 for instantaneous
    std::string name;        ///< Action predicate name (lower-cased)
    std::vector<std::string> args; ///< Parameter values

    /// Computed end time
    double end() const { return start + duration; }

    /// Human-readable representation
    std::string toString() const;
};

/**
 * Meta-information about the plan as a whole (from UPMurphi comment lines).
 */
struct PlanMetadata {
    int    planNumber       = 0;
    double discretisation   = 0.0;
    double totalDuration    = 0.0;
    int    totalWeight      = 0;
};

/**
 * Complete parsed plan returned by PlanParser::parse().
 */
struct ParsedPlan {
    PlanMetadata          metadata;
    std::vector<PlanAction> actions;

    bool empty() const { return actions.empty(); }

    /// Actions sorted by start time
    std::vector<PlanAction> sortedByStart() const;
};

/**
 * Parses a UPMurphi plan file (PDDL+ temporal action list format).
 *
 * Supported input:
 *   - Comment lines beginning with ';'
 *   - Action lines: "<float>: ( <name> [<arg> ...]) [<float>]"
 *   - Meta-comment lines produced by UPMurphi (Plan #, Discretisation, duration, weight)
 */
class PlanParser {
public:
    /**
     * Parse a plan from a file path.
     * @throws std::runtime_error if the file cannot be opened.
     */
    static ParsedPlan parseFile(const std::string& filepath);

    /**
     * Parse a plan from an in-memory string.
     */
    static ParsedPlan parseString(const std::string& content);

private:
    static ParsedPlan parseStream(std::istream& stream);
    static bool        parseActionLine(const std::string& line, PlanAction& out);
    static void        parseMetaComment(const std::string& line, PlanMetadata& meta);
};

} // namespace UPMEuropa

#endif // INTEGRATION_PLAN_PARSER_HH
