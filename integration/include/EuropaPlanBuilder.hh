/*
 * UPMURPHI_EUROPA Integration Layer
 * EuropaPlanBuilder.hh - Converts a parsed UPMurphi plan into the
 *                         Europa-compatible PlanDatabase representation.
 *
 * Workflow
 * --------
 *  1. The builder receives a ParsedPlan (from PlanParser) and optionally
 *     a PDDLDomain + PDDLProblem (from PDDLDomainParser).
 *
 *  2. For every object in the problem, a Timeline is created in the
 *     PlanDatabase (or a "global" timeline is used if no problem is given).
 *
 *  3. Every PlanAction is converted to a Token whose start/end/duration
 *     intervals are initialised from the UPMurphi timestamps.
 *
 *  4. Sequencing constraints (meets, concurrent) are derived automatically
 *     from the plan ordering, domain action schemas, and PDDL+ semantics.
 *
 *  5. Additional user-defined constraints (ordering, resource windows, etc.)
 *     can be injected before calling PlanDatabase::propagate().
 */

#ifndef INTEGRATION_EUROPA_PLAN_BUILDER_HH
#define INTEGRATION_EUROPA_PLAN_BUILDER_HH

#include "PlanParser.hh"
#include "PDDLDomainParser.hh"
#include "EuropaPlanDatabase.hh"

#include <string>
#include <memory>

namespace UPMEuropa {

/**
 * Options that control how the builder populates the PlanDatabase.
 */
struct BuilderOptions {
    /**
     * Tolerance (seconds) for deciding that two tokens share an endpoint.
     * Used when adding MEETS constraints between consecutive actions that
     * involve the same object.
     */
    double meetsTolerance = 1e-3;

    /**
     * If true, add a TemporalConstraint::STARTS_AT for every action whose
     * start time is known exactly from the UPMurphi output.  This fixes the
     * plan in absolute time; set to false to allow Europa's solver freedom
     * to shift actions.
     */
    bool fixAbsoluteStart = true;

    /**
     * If true, add a TemporalConstraint::ENDS_AT for every action, in
     * addition to STARTS_AT.
     */
    bool fixAbsoluteEnd   = false;

    /**
     * Timeline name to use for actions that cannot be matched to a specific
     * object (e.g. untyped or domain-global actions).
     */
    std::string globalTimelineName = "global";
};

/**
 * Converts a UPMurphi ParsedPlan into an Europa-compatible PlanDatabase.
 *
 * Usage
 * -----
 * @code
 *   auto plan   = PlanParser::parseFile("problem_plan.pddl");
 *   auto domain = PDDLDomainParser::parseDomain("domain.pddl");
 *   auto prob   = PDDLDomainParser::parseProblem("problem.pddl");
 *
 *   EuropaPlanBuilder builder(plan, &domain, &prob);
 *   auto db = builder.build();
 *
 *   if (!db->propagate())
 *       std::cerr << "Temporal inconsistency detected!\n";
 *   std::cout << db->toPDDLPlan();
 * @endcode
 */
class EuropaPlanBuilder {
public:
    /**
     * Construct the builder.
     *
     * @param plan     Mandatory – the plan to import.
     * @param domain   Optional – when provided, action schemas are used for
     *                 richer timeline assignment and duration bounds.
     * @param problem  Optional – when provided, object types drive timeline
     *                 creation.
     * @param opts     Tuning options (see BuilderOptions).
     */
    EuropaPlanBuilder(const ParsedPlan&    plan,
                      const PDDLDomain*    domain  = nullptr,
                      const PDDLProblem*   problem = nullptr,
                      const BuilderOptions& opts   = {});

    /**
     * Build and return the populated PlanDatabase.
     * After this call, db->propagate() can be called to check consistency.
     */
    std::shared_ptr<PlanDatabase> build();

private:
    const ParsedPlan&   plan_;
    const PDDLDomain*   domain_;
    const PDDLProblem*  problem_;
    BuilderOptions      opts_;

    // --- helpers ---
    std::string resolveTimeline(const PlanAction& action) const;
    const ActionSchema* findSchema(const std::string& actionName) const;
    void addSequencingConstraints(PlanDatabase& db) const;
    void addResourceConstraints(PlanDatabase& db) const;
};

} // namespace UPMEuropa

#endif // INTEGRATION_EUROPA_PLAN_BUILDER_HH
