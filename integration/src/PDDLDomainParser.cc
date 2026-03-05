/*
 * UPMURPHI_EUROPA Integration Layer
 * PDDLDomainParser.cc - Implementation
 *
 * Implements a lightweight, parenthesis-balanced tokeniser + recursive-descent
 * parser for PDDL+ domain and problem files.  Only structural elements needed
 * for the Europa integration are extracted; full semantic analysis is left
 * to UPMurphi's existing front-end.
 */

#include "PDDLDomainParser.hh"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <iostream>

namespace UPMEuropa {

// ---------------------------------------------------------------------------
// File I/O
// ---------------------------------------------------------------------------

std::string PDDLDomainParser::readFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open())
        throw std::runtime_error("PDDLDomainParser: cannot open '" + path + "'");
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// ---------------------------------------------------------------------------
// Comment stripping (';' to end-of-line)
// ---------------------------------------------------------------------------

std::string PDDLDomainParser::stripComments(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    bool inComment = false;
    for (char c : src) {
        if (c == ';') { inComment = true; }
        if (c == '\n') { inComment = false; out += ' '; continue; }
        if (!inComment) out += c;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Tokeniser: produces a flat list of tokens
//   '('  ')'  identifiers  numbers  ':keyword'
// ---------------------------------------------------------------------------

std::vector<std::string> PDDLDomainParser::tokenise(const std::string& src) {
    std::vector<std::string> tokens;
    size_t i = 0, n = src.size();
    while (i < n) {
        if (std::isspace((unsigned char)src[i])) { ++i; continue; }
        if (src[i] == '(' || src[i] == ')') {
            tokens.push_back(std::string(1, src[i++]));
            continue;
        }
        // Token: everything up to whitespace / parens
        size_t j = i;
        while (j < n && !std::isspace((unsigned char)src[j])
                     && src[j] != '(' && src[j] != ')')
            ++j;
        if (j > i) {
            std::string tok = src.substr(i, j - i);
            // Lower-case everything except ?-params (preserve them lower-cased too)
            std::transform(tok.begin(), tok.end(), tok.begin(), ::tolower);
            tokens.push_back(tok);
        }
        i = j;
    }
    return tokens;
}

// ---------------------------------------------------------------------------
// SExprView helpers
// ---------------------------------------------------------------------------

const std::string& PDDLDomainParser::SExprView::consume() {
    if (atEnd()) throw std::runtime_error("PDDLDomainParser: unexpected end of input");
    return tokens[pos++];
}

std::string PDDLDomainParser::SExprView::readUntilClose() {
    std::ostringstream oss;
    int depth = 0;
    while (!atEnd()) {
        const std::string& t = tokens[pos];
        if (t == "(") { depth++; oss << t << " "; pos++; }
        else if (t == ")") {
            if (depth == 0) break; // caller's closing paren
            depth--;
            oss << t << " ";
            pos++;
        } else {
            oss << t << " ";
            pos++;
        }
    }
    return oss.str();
}

void PDDLDomainParser::SExprView::skipSExpr() {
    if (atEnd()) return;
    if (peek() != "(") { pos++; return; }
    pos++; // consume '('
    int depth = 1;
    while (!atEnd() && depth > 0) {
        if (tokens[pos] == "(") depth++;
        else if (tokens[pos] == ")") depth--;
        pos++;
    }
}

// ---------------------------------------------------------------------------
// Parameter list parser: "(param1 param2 - type param3 - type2 ...)"
// Expects cursor just after the opening '('
// ---------------------------------------------------------------------------

std::vector<PDDLParam> PDDLDomainParser::parseParamList(SExprView& v) {
    std::vector<PDDLParam> params;
    std::vector<std::string> names;
    while (!v.atEnd() && v.peek() != ")") {
        const std::string& t = v.consume();
        if (t == "-") {
            // next token is the type
            if (v.atEnd()) break;
            std::string type = v.consume();
            for (auto& n : names)
                params.push_back({n, type});
            names.clear();
        } else if (t != "(") {
            names.push_back(t);
        }
    }
    // Parameters without explicit type
    for (auto& n : names)
        params.push_back({n, "object"});
    if (!v.atEnd()) v.consume(); // consume ')'
    return params;
}

// ---------------------------------------------------------------------------
// PDDLParam helper
// ---------------------------------------------------------------------------

PDDLParam PDDLDomainParser::parseParam(const std::string& raw) {
    // Simple format: "?name" or "?name-type"  (not used in parseParamList path)
    PDDLParam p;
    auto dash = raw.rfind('-');
    if (dash != std::string::npos && dash > 0) {
        p.name = raw.substr(0, dash);
        p.type = raw.substr(dash + 1);
    } else {
        p.name = raw;
        p.type = "object";
    }
    return p;
}

// ---------------------------------------------------------------------------
// Duration expression parser
// Handles: "(= ?duration <number>)" and "(= ?duration <fluent>)"
// ---------------------------------------------------------------------------

DurationExpr PDDLDomainParser::parseDurationExpr(const std::string& raw) {
    DurationExpr de;
    // Try to extract a number from the raw string
    // raw looks like "= ?duration 3.0" (already stripped of outer parens)
    std::istringstream ss(raw);
    std::string tok;
    std::vector<std::string> parts;
    while (ss >> tok) parts.push_back(tok);
    // parts[0] should be "=", parts[1] "?duration", parts[2] is value
    if (parts.size() >= 3) {
        const std::string& val = parts[2];
        bool isNumber = !val.empty() && (std::isdigit((unsigned char)val[0]) ||
                        (val[0] == '-' && val.size() > 1));
        if (isNumber) {
            try {
                de.fixedValue = std::stod(val);
                de.isFixed    = true;
            } catch (...) {}
        } else {
            de.fluent = val;
        }
    }
    return de;
}

// ---------------------------------------------------------------------------
// Domain parser
// ---------------------------------------------------------------------------

PDDLDomain PDDLDomainParser::parseDomain(const std::string& filepath) {
    std::string src = readFile(filepath);
    src = stripComments(src);
    auto tokens = tokenise(src);
    SExprView v{tokens, 0};

    PDDLDomain domain;

    // Expect: ( define ( domain <name> ) ... )
    if (v.atEnd() || v.consume() != "(")
        throw std::runtime_error("PDDLDomainParser: expected '(' at start of domain");
    if (v.consume() != "define")
        throw std::runtime_error("PDDLDomainParser: expected 'define'");
    // ( domain name )
    if (v.consume() != "(")
        throw std::runtime_error("PDDLDomainParser: expected '(' before 'domain'");
    v.consume(); // "domain"
    if (!v.atEnd() && v.peek() != ")")
        domain.name = v.consume();
    if (!v.atEnd() && v.peek() == ")")
        v.consume(); // ')'

    // Parse sections
    while (!v.atEnd() && v.peek() != ")") {
        if (v.consume() != "(") continue;
        if (v.atEnd()) break;
        const std::string& section = v.consume();

        if (section == ":requirements") {
            v.readUntilClose();
            if (!v.atEnd() && v.peek() == ")") v.consume();
        }
        else if (section == ":types") {
            // Build type hierarchy
            std::vector<std::string> names;
            while (!v.atEnd() && v.peek() != ")") {
                const std::string& t = v.consume();
                if (t == "-") {
                    if (!v.atEnd()) {
                        std::string parent = v.consume();
                        for (auto& n : names) {
                            domain.types.push_back(n);
                            domain.typeParent[n] = parent;
                        }
                        names.clear();
                    }
                } else {
                    names.push_back(t);
                }
            }
            for (auto& n : names) domain.types.push_back(n);
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":predicates") {
            while (!v.atEnd() && v.peek() != ")") {
                if (v.peek() == "(") {
                    v.consume(); // '('
                    std::string predName = v.atEnd() ? "" : v.consume();
                    domain.predicates.push_back(predName);
                    // skip params
                    while (!v.atEnd() && v.peek() != ")") v.consume();
                    if (!v.atEnd()) v.consume(); // ')'
                } else {
                    v.consume();
                }
            }
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":functions") {
            while (!v.atEnd() && v.peek() != ")") {
                if (v.peek() == "(") {
                    v.consume(); // '('
                    std::string fnName = v.atEnd() ? "" : v.consume();
                    domain.functions.push_back(fnName);
                    while (!v.atEnd() && v.peek() != ")") v.consume();
                    if (!v.atEnd()) v.consume(); // ')'
                } else {
                    v.consume();
                }
            }
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":durative-action") {
            ActionSchema schema;
            schema.name = v.atEnd() ? "" : v.consume();
            while (!v.atEnd() && v.peek() != ")") {
                const std::string& kw = v.consume();
                if (kw == ":parameters") {
                    if (!v.atEnd() && v.peek() == "(") {
                        v.consume(); // '('
                        schema.parameters = parseParamList(v);
                    }
                } else if (kw == ":duration") {
                    if (!v.atEnd() && v.peek() == "(") {
                        v.consume(); // '('
                        std::string raw = v.readUntilClose();
                        if (!v.atEnd()) v.consume(); // ')'
                        schema.duration = parseDurationExpr(raw);
                    }
                } else if (kw == ":condition") {
                    if (!v.atEnd() && v.peek() == "(") {
                        v.consume();
                        schema.conditions.push_back(v.readUntilClose());
                        if (!v.atEnd()) v.consume();
                    }
                } else if (kw == ":effect") {
                    if (!v.atEnd() && v.peek() == "(") {
                        v.consume();
                        schema.effects.push_back(v.readUntilClose());
                        if (!v.atEnd()) v.consume();
                    }
                }
            }
            if (!v.atEnd()) v.consume(); // closing ')' of durative-action
            domain.actions.push_back(schema);
        }
        else if (section == ":process" || section == ":event") {
            ProcessSchema ps;
            ps.isEvent = (section == ":event");
            ps.name    = v.atEnd() ? "" : v.consume();
            while (!v.atEnd() && v.peek() != ")") {
                const std::string& kw = v.consume();
                if (kw == ":parameters") {
                    if (!v.atEnd() && v.peek() == "(") {
                        v.consume();
                        ps.parameters = parseParamList(v);
                    }
                } else if (v.peek() == "(") {
                    v.skipSExpr(); // skip condition/effect bodies
                }
            }
            if (!v.atEnd()) v.consume();
            if (ps.isEvent) domain.events.push_back(ps);
            else            domain.processes.push_back(ps);
        }
        else {
            // Unknown section – skip its body
            int depth = 1;
            while (!v.atEnd() && depth > 0) {
                if (v.peek() == "(") depth++;
                else if (v.peek() == ")") depth--;
                if (depth > 0) v.consume();
            }
            if (!v.atEnd()) v.consume(); // final ')'
        }
    }

    return domain;
}

// ---------------------------------------------------------------------------
// Problem parser
// ---------------------------------------------------------------------------

PDDLProblem PDDLDomainParser::parseProblem(const std::string& filepath) {
    std::string src = readFile(filepath);
    src = stripComments(src);
    auto tokens = tokenise(src);
    SExprView v{tokens, 0};

    PDDLProblem prob;

    if (v.atEnd() || v.consume() != "(")
        throw std::runtime_error("PDDLDomainParser: expected '(' at start of problem");
    if (v.consume() != "define")
        throw std::runtime_error("PDDLDomainParser: expected 'define'");

    // ( problem name )
    if (v.consume() != "(") goto done;
    v.consume(); // "problem"
    if (!v.atEnd() && v.peek() != ")") prob.name = v.consume();
    if (!v.atEnd()) v.consume(); // ')'

    while (!v.atEnd() && v.peek() != ")") {
        if (v.consume() != "(") continue;
        if (v.atEnd()) break;
        const std::string& section = v.consume();

        if (section == ":domain") {
            if (!v.atEnd()) prob.domainName = v.consume();
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":objects") {
            std::vector<std::string> names;
            while (!v.atEnd() && v.peek() != ")") {
                const std::string& t = v.consume();
                if (t == "-") {
                    if (!v.atEnd()) {
                        std::string type = v.consume();
                        for (auto& n : names)
                            prob.objects.push_back({n, type});
                        names.clear();
                    }
                } else {
                    names.push_back(t);
                }
            }
            for (auto& n : names)
                prob.objects.push_back({n, "object"});
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":init") {
            while (!v.atEnd() && v.peek() != ")") {
                if (v.peek() != "(") { v.consume(); continue; }
                v.consume(); // '('
                if (v.atEnd()) break;
                const std::string& kw = v.peek();

                if (kw == "=") {
                    v.consume(); // "="
                    std::string fluent = v.atEnd() ? "" : v.consume();
                    std::string valStr = v.atEnd() ? "" : v.consume();
                    try {
                        NumericInit ni;
                        ni.fluent = fluent;
                        ni.value  = std::stod(valStr);
                        prob.initFluents.push_back(ni);
                    } catch (...) {}
                    if (!v.atEnd() && v.peek() == ")") v.consume();
                } else if (kw == "at") {
                    // Timed initial literal: skip for now
                    int d = 1;
                    while (!v.atEnd() && d > 0) {
                        if (v.peek() == "(") d++;
                        else if (v.peek() == ")") d--;
                        if (d > 0) v.consume();
                    }
                    if (!v.atEnd()) v.consume();
                } else if (kw == "not") {
                    // (not (pred ...)) → skip
                    v.skipSExpr();
                    if (!v.atEnd() && v.peek() == ")") v.consume();
                } else {
                    // Boolean predicate
                    std::string pred = v.consume(); // pred name is kw itself
                    std::string full = pred;
                    while (!v.atEnd() && v.peek() != ")")
                        full += " " + v.consume();
                    prob.initPredicates.push_back(full);
                    if (!v.atEnd()) v.consume(); // ')'
                }
            }
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":goal") {
            if (!v.atEnd() && v.peek() == "(") {
                v.consume();
                prob.goalConditions.push_back(v.readUntilClose());
                if (!v.atEnd()) v.consume();
            }
            if (!v.atEnd()) v.consume(); // ')'
        }
        else if (section == ":metric") {
            // ":metric minimize (total-time)"
            while (!v.atEnd() && v.peek() != ")") v.consume();
            if (!v.atEnd()) v.consume();
            prob.metric = 0.0; // minimize total-time
        }
        else {
            int depth = 1;
            while (!v.atEnd() && depth > 0) {
                if (v.peek() == "(") depth++;
                else if (v.peek() == ")") depth--;
                if (depth > 0) v.consume();
            }
            if (!v.atEnd()) v.consume();
        }
    }

done:
    return prob;
}

} // namespace UPMEuropa
