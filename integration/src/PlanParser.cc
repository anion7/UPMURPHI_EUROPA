/*
 * UPMURPHI_EUROPA Integration Layer
 * PlanParser.cc - Implementation
 */

#include "PlanParser.hh"

#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <regex>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// PlanAction helpers
// ---------------------------------------------------------------------------

std::string PlanAction::toString() const {
    std::ostringstream oss;
    oss << start << ": (" << name;
    for (auto& a : args) oss << " " << a;
    oss << ") [" << duration << "]";
    return oss.str();
}

// ---------------------------------------------------------------------------
// ParsedPlan helpers
// ---------------------------------------------------------------------------

std::vector<PlanAction> ParsedPlan::sortedByStart() const {
    auto sorted = actions;
    std::sort(sorted.begin(), sorted.end(),
              [](const PlanAction& a, const PlanAction& b) {
                  return a.start < b.start;
              });
    return sorted;
}

// ---------------------------------------------------------------------------
// PlanParser – file / string entry points
// ---------------------------------------------------------------------------

ParsedPlan PlanParser::parseFile(const std::string& filepath) {
    std::ifstream f(filepath);
    if (!f.is_open())
        throw std::runtime_error("PlanParser: cannot open file '" + filepath + "'");
    return parseStream(f);
}

ParsedPlan PlanParser::parseString(const std::string& content) {
    std::istringstream ss(content);
    return parseStream(ss);
}

// ---------------------------------------------------------------------------
// Internal stream parser
// ---------------------------------------------------------------------------

/*
 * UPMurphi plan format (from examples):
 *
 *   ; --Plan #00001--------------------------
 *   ; -- Discretisation: 0.100----------------
 *   ; ---------------------------------------
 *   0.000: ( fullprepare unit1) [3.000]
 *   3.001: ( observe2 unit1) [8.000]
 *   11.002: ( observe1 unit1) [7.000]
 *   ; ---------------------------------------
 *   ; --Plan duration: 18.002, weight: 0180----
 *   ; ---------------------------------------
 *
 * Action lines match the regex:
 *   <float> ":" "(" <name> [<args>...] ")" "[" <float> "]"
 *
 * Meta-comment lines carry plan statistics embedded in the ';' comment.
 */

ParsedPlan PlanParser::parseStream(std::istream& stream) {
    ParsedPlan result;
    std::string line;

    while (std::getline(stream, line)) {
        // Trim leading/trailing whitespace
        auto ltrim = [](std::string& s) {
            s.erase(s.begin(), std::find_if(s.begin(), s.end(),
                    [](unsigned char c){ return !std::isspace(c); }));
        };
        auto rtrim = [](std::string& s) {
            s.erase(std::find_if(s.rbegin(), s.rend(),
                    [](unsigned char c){ return !std::isspace(c); }).base(), s.end());
        };
        ltrim(line); rtrim(line);

        if (line.empty()) continue;

        if (line[0] == ';') {
            parseMetaComment(line, result.metadata);
            continue;
        }

        PlanAction action;
        if (parseActionLine(line, action))
            result.actions.push_back(action);
    }

    return result;
}

// ---------------------------------------------------------------------------
// Action line parser
// ---------------------------------------------------------------------------
/*
 * Parses lines of the form:
 *   <float>: ( <name> [<arg> ...]) [<float>]
 *
 * Note: UPMurphi sometimes inserts a space between "(" and the action name.
 */
bool PlanParser::parseActionLine(const std::string& line, PlanAction& out) {
    // Expected structure: "<start>: (<name> [<args>...]) [<duration>]"
    // Use a regex for robustness.
    // Matches: float, colon, space, '(', optional space, name, args, ')', space, '[', float, ']'
    static const std::regex re(
        R"(^\s*([\d]+\.?[\d]*)\s*:\s*\(\s*(\w[\w-]*)((?:\s+[\w?-]+)*)\s*\)\s*\[\s*([\d]+\.?[\d]*)\s*\]\s*$)"
    );
    std::smatch m;
    if (!std::regex_match(line, m, re))
        return false;

    out.start    = std::stod(m[1].str());
    out.duration = std::stod(m[4].str());
    out.name     = m[2].str();

    // Lower-case the action name for uniform comparison
    std::transform(out.name.begin(), out.name.end(), out.name.begin(), ::tolower);

    // Parse optional arguments
    std::string argStr = m[3].str();
    std::istringstream argStream(argStr);
    std::string arg;
    while (argStream >> arg) {
        std::transform(arg.begin(), arg.end(), arg.begin(), ::tolower);
        out.args.push_back(arg);
    }

    return true;
}

// ---------------------------------------------------------------------------
// Meta-comment parser
// ---------------------------------------------------------------------------
/*
 * UPMurphi embeds structured info in comment lines:
 *   "; --Plan #00001--------------------------"
 *   "; -- Discretisation: 0.100----------------"
 *   "; --Plan duration: 18.002, weight: 0180----"
 */
void PlanParser::parseMetaComment(const std::string& line, PlanMetadata& meta) {
    // Plan number
    {
        static const std::regex re(R"(Plan\s+#\s*(\d+))");
        std::smatch m;
        if (std::regex_search(line, m, re))
            meta.planNumber = std::stoi(m[1].str());
    }
    // Discretisation
    {
        static const std::regex re(R"([Dd]iscretis[ae]tion\s*:\s*([\d.]+))");
        std::smatch m;
        if (std::regex_search(line, m, re))
            meta.discretisation = std::stod(m[1].str());
    }
    // Plan duration
    {
        static const std::regex re(R"([Pp]lan\s+duration\s*:\s*([\d.]+))");
        std::smatch m;
        if (std::regex_search(line, m, re))
            meta.totalDuration = std::stod(m[1].str());
    }
    // Weight
    {
        static const std::regex re(R"(weight\s*:\s*(\d+))");
        std::smatch m;
        if (std::regex_search(line, m, re))
            meta.totalWeight = std::stoi(m[1].str());
    }
}

} // namespace UPMEuropa
