/*
 * UPMURPHI_EUROPA Integration Layer
 * EuropaPlanBuilder.cc - Implementation
 */

#include "EuropaPlanBuilder.hh"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <map>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

EuropaPlanBuilder::EuropaPlanBuilder(const ParsedPlan&    plan,
                                     const PDDLDomain*    domain,
                                     const PDDLProblem*   problem,
                                     const BuilderOptions& opts)
    : plan_(plan), domain_(domain), problem_(problem), opts_(opts)
{}

// ---------------------------------------------------------------------------
// Build
// ---------------------------------------------------------------------------

std::shared_ptr<PlanDatabase> EuropaPlanBuilder::build() {
    auto db = std::make_shared<PlanDatabase>();

    // --- 1. Create timelines for each typed object ---
    if (problem_) {
        for (auto& obj : problem_->objects)
            db->getOrCreateTimeline(obj.name, obj.type);
    }
    // Always create the global timeline
    db->getOrCreateTimeline(opts_.globalTimelineName);

    // --- 2. Create tokens for each plan action ---
    for (auto& action : plan_.actions) {
        std::string tl  = resolveTimeline(action);
        double dLb      = action.duration;
        double dUb      = action.duration;

        // If we have the domain schema, derive tighter/looser duration bounds
        const ActionSchema* schema = findSchema(action.name);
        if (schema && schema->duration.isFixed) {
            // Use the schema fixed duration as the canonical bound
            dLb = dUb = schema->duration.fixedValue;
        }

        double sLb = action.start;
        double sUb = action.start;  // plan gives exact start time

        TokenPtr tok = db->createToken(action.name, tl,
                                        sLb, sUb, dLb, dUb);

        // Attach object name as a parameter
        for (size_t i = 0; i < action.args.size(); ++i) {
            std::string paramName = "?p" + std::to_string(i);
            if (schema && i < schema->parameters.size())
                paramName = schema->parameters[i].name;
            tok->setParam(paramName, action.args[i]);
        }

        // --- 3. Add absolute time constraints ---
        if (opts_.fixAbsoluteStart)
            db->addConstraint(TemporalConstraint::startsAt(tok->id(), action.start));
        if (opts_.fixAbsoluteEnd)
            db->addConstraint(TemporalConstraint::endsAt(tok->id(), action.end()));
    }

    // --- 4. Add sequencing / resource constraints ---
    addSequencingConstraints(*db);
    addResourceConstraints(*db);

    return db;
}

// ---------------------------------------------------------------------------
// resolveTimeline
// ---------------------------------------------------------------------------
/*
 * Decides which timeline a PlanAction belongs to.
 *
 * Strategy:
 *  1. If the action has arguments and the first argument matches a known
 *     object name in the problem, use that object's timeline.
 *  2. If the domain action schema has parameters, match by type.
 *  3. Fall back to the global timeline.
 */
std::string EuropaPlanBuilder::resolveTimeline(const PlanAction& action) const {
    if (!problem_) return opts_.globalTimelineName;

    // Check if any arg is a known object
    for (auto& arg : action.args) {
        for (auto& obj : problem_->objects) {
            if (obj.name == arg) return obj.name;
        }
    }

    return opts_.globalTimelineName;
}

// ---------------------------------------------------------------------------
// findSchema
// ---------------------------------------------------------------------------

const ActionSchema* EuropaPlanBuilder::findSchema(const std::string& actionName) const {
    if (!domain_) return nullptr;
    for (auto& s : domain_->actions) {
        // Case-insensitive comparison
        std::string sn = s.name;
        std::transform(sn.begin(), sn.end(), sn.begin(), ::tolower);
        std::string an = actionName;
        std::transform(an.begin(), an.end(), an.begin(), ::tolower);
        if (sn == an) return &s;
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// addSequencingConstraints
// ---------------------------------------------------------------------------
/*
 * For tokens on the same timeline that are ordered by start time,
 * add BEFORE constraints (token_i ends before token_j starts if they
 * are not explicitly concurrent).
 *
 * For tokens sharing the same start time (parallel actions in PDDL+),
 * add CONCURRENT_START constraints.
 */
void EuropaPlanBuilder::addSequencingConstraints(PlanDatabase& db) const {
    // When absolute start times are fixed, all ordering information is already
    // captured by the STARTS_AT constraints.  Adding MEETS/BEFORE on top would
    // introduce contradictions for plans where UPMurphi leaves a discretisation
    // gap between consecutive actions (e.g. end=3.000, next start=3.001).
    // We still add concurrent-start markers for actions that share a start time.
    if (opts_.fixAbsoluteStart) {
        for (auto& kv : db.timelines()) {
            TimelinePtr tl = kv.second;
            tl->sortByStart();
            const auto& toks = tl->tokens();
            for (size_t i = 0; i + 1 < toks.size(); ++i) {
                auto& a = toks[i];
                auto& b = toks[i + 1];
                if (std::abs(a->startVar().lb - b->startVar().lb) <= opts_.meetsTolerance)
                    db.addConstraint(TemporalConstraint::concurrentStart(a->id(), b->id()));
            }
        }
        return;
    }

    // When start times are NOT fixed, derive ordering from plan order.
    for (auto& kv : db.timelines()) {
        TimelinePtr tl = kv.second;
        tl->sortByStart();
        const auto& toks = tl->tokens();
        if (toks.size() < 2) continue;

        for (size_t i = 0; i + 1 < toks.size(); ++i) {
            auto& a = toks[i];
            auto& b = toks[i + 1];

            double endA   = a->endVar().lb;
            double startB = b->startVar().lb;
            double gap    = startB - endA;

            // True MEETS: actions directly chained (gap ≤ 1e-6)
            if (std::abs(gap) <= 1e-6) {
                db.addConstraint(TemporalConstraint::meets(a->id(), b->id()));
            } else if (gap > 0) {
                // BEFORE with the exact gap
                db.addConstraint(TemporalConstraint::before(a->id(), b->id(), gap));
            }
            // Concurrent start
            if (std::abs(a->startVar().lb - b->startVar().lb) <= opts_.meetsTolerance)
                db.addConstraint(TemporalConstraint::concurrentStart(a->id(), b->id()));
        }
    }
}

// ---------------------------------------------------------------------------
// addResourceConstraints
// ---------------------------------------------------------------------------
/*
 * Adds lightweight resource-overlap constraints derived from the PDDL+ domain:
 *
 * For each pair of actions on the same object (single-use resource), if
 * they overlap in time, add a BEFORE constraint to enforce serialisation.
 *
 * This mirrors Europa's notion of "SingletonObject" (one token active at a
 * time on a given timeline).
 */
void EuropaPlanBuilder::addResourceConstraints(PlanDatabase& db) const {
    // For each timeline (= one object), tokens must not overlap
    for (auto& kv : db.timelines()) {
        if (kv.first == opts_.globalTimelineName) continue;
        const auto& toks = kv.second->tokens();
        for (size_t i = 0; i < toks.size(); ++i) {
            for (size_t j = i + 1; j < toks.size(); ++j) {
                auto& a = toks[i];
                auto& b = toks[j];
                double sA = a->startVar().lb, eA = a->endVar().lb;
                double sB = b->startVar().lb, eB = b->endVar().lb;
                // Check overlap
                bool overlap = (sA < eB - opts_.meetsTolerance) &&
                               (sB < eA - opts_.meetsTolerance);
                if (overlap) {
                    // Force a→b or b→a depending on which starts first
                    if (sA <= sB)
                        db.addConstraint(TemporalConstraint::before(a->id(), b->id()));
                    else
                        db.addConstraint(TemporalConstraint::before(b->id(), a->id()));
                }
            }
        }
    }
}

} // namespace UPMEuropa
