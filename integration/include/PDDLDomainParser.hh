/*
 * UPMURPHI_EUROPA Integration Layer
 * PDDLDomainParser.hh - Lightweight PDDL+ domain/problem reader
 *
 * Extracts the information needed to build Europa-compatible representations:
 *   - Type hierarchy
 *   - Object declarations
 *   - Durative-action schemas (name, parameters, duration bounds)
 *   - Initial state (Boolean predicates and numeric fluents)
 *   - Goal conditions
 *
 * NOTE: This is a structural parser, not a full semantic analyser.  It
 * captures enough information for the Europa bridge without reimplementing
 * the complete UPMurphi PDDL+ front-end.
 */

#ifndef INTEGRATION_PDDL_DOMAIN_PARSER_HH
#define INTEGRATION_PDDL_DOMAIN_PARSER_HH

#include <string>
#include <vector>
#include <map>
#include <set>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// Domain-level structures
// ---------------------------------------------------------------------------

/** A typed parameter, e.g. "?e - equipment" */
struct PDDLParam {
    std::string name;  ///< e.g. "?e"
    std::string type;  ///< e.g. "equipment"
};

/** Duration expression parsed from ":duration (= ?duration <expr>)" */
struct DurationExpr {
    bool     isFixed    = false;   ///< true if duration is a numeric literal
    double   fixedValue = 0.0;     ///< used when isFixed == true
    std::string fluent;            ///< fluent name when !isFixed (e.g. "fullprepare_durtime")
};

/**
 * Schema for a durative PDDL+ action extracted from the domain file.
 */
struct ActionSchema {
    std::string            name;
    std::vector<PDDLParam> parameters;
    DurationExpr           duration;
    std::vector<std::string> conditions; ///< raw condition strings (for reference)
    std::vector<std::string> effects;    ///< raw effect strings (for reference)
};

/** A process or event schema (name + parameters only – semantics handled by UPMurphi). */
struct ProcessSchema {
    std::string            name;
    std::vector<PDDLParam> parameters;
    bool                   isEvent = false;
};

/** Full domain model (structural). */
struct PDDLDomain {
    std::string                       name;
    std::vector<std::string>          types;
    std::map<std::string,std::string> typeParent; ///< child -> parent
    std::vector<std::string>          predicates;
    std::vector<std::string>          functions;
    std::vector<ActionSchema>         actions;
    std::vector<ProcessSchema>        processes;
    std::vector<ProcessSchema>        events;
};

// ---------------------------------------------------------------------------
// Problem-level structures
// ---------------------------------------------------------------------------

/** A typed object, e.g. "unit1 - equipment" */
struct PDDLObject {
    std::string name;
    std::string type;
};

/** An initial numeric assignment, e.g. "(= soc 93)" */
struct NumericInit {
    std::string fluent;
    double      value = 0.0;
};

/** Full problem model (structural). */
struct PDDLProblem {
    std::string                  name;
    std::string                  domainName;
    std::vector<PDDLObject>      objects;
    std::vector<std::string>     initPredicates;  ///< true Boolean predicates at t=0
    std::vector<NumericInit>     initFluents;     ///< numeric fluent initial values
    std::vector<std::string>     goalConditions;  ///< raw goal sub-expressions
    double                       metric = -1.0;   ///< -1 = unset, minimise total-time
};

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------

/**
 * Reads a PDDL+ domain and/or problem file and returns the structural model.
 * @throws std::runtime_error on file-open errors.
 */
class PDDLDomainParser {
public:
    static PDDLDomain  parseDomain (const std::string& filepath);
    static PDDLProblem parseProblem(const std::string& filepath);

private:
    // Tokenisation helpers
    static std::string readFile(const std::string& path);
    static std::string stripComments(const std::string& src);
    static std::vector<std::string> tokenise(const std::string& src);

    // S-expression navigation
    struct SExprView {
        const std::vector<std::string>& tokens;
        size_t pos = 0;

        bool atEnd()  const { return pos >= tokens.size(); }
        const std::string& peek() const { return tokens[pos]; }
        const std::string& consume();
        /** Read everything up to (but not including) the matching ')' as a string. */
        std::string readUntilClose();
        /** Skip a balanced S-expression. */
        void skipSExpr();
    };

    static PDDLParam         parseParam(const std::string& raw);
    static DurationExpr      parseDurationExpr(const std::string& raw);
    static std::vector<PDDLParam> parseParamList(SExprView& v);
};

} // namespace UPMEuropa

#endif // INTEGRATION_PDDL_DOMAIN_PARSER_HH
