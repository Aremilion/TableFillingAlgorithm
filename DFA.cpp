#include "DFA.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <functional>
#include <stdexcept>
#include <iomanip>

// ─── Minimal JSON parser (no external libs) ───────────────────────────────────

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string stripQuotes(const std::string& s) {
    std::string t = trim(s);
    if (t.size() >= 2 && t.front() == '"' && t.back() == '"')
        return t.substr(1, t.size() - 2);
    return t;
}

// Extract the string value of a key in a flat JSON object string
static std::string jsonString(const std::string& obj, const std::string& key) {
    std::string search = "\"" + key + "\"";
    size_t pos = obj.find(search);
    if (pos == std::string::npos) return "";
    pos = obj.find(':', pos + search.size());
    if (pos == std::string::npos) return "";
    ++pos;
    while (pos < obj.size() && (obj[pos]==' '||obj[pos]=='\t')) ++pos;
    if (pos >= obj.size()) return "";
    if (obj[pos] == '"') {
        size_t e = obj.find('"', pos + 1);
        return obj.substr(pos + 1, e - pos - 1);
    }
    // bool / number
    size_t e = obj.find_first_of(",}", pos);
    return trim(obj.substr(pos, e - pos));
}

// Parse a JSON array of strings: ["a","b",...]
static std::vector<std::string> jsonStringArray(const std::string& src, const std::string& key) {
    std::vector<std::string> result;
    std::string search = "\"" + key + "\"";
    size_t pos = src.find(search);
    if (pos == std::string::npos) return result;
    pos = src.find('[', pos);
    if (pos == std::string::npos) return result;
    size_t end = src.find(']', pos);
    std::string arr = src.substr(pos + 1, end - pos - 1);
    std::istringstream ss(arr);
    std::string token;
    while (std::getline(ss, token, ',')) {
        std::string v = stripQuotes(trim(token));
        if (!v.empty()) result.push_back(v);
    }
    return result;
}

// Parse array of JSON objects (between '[' and matching ']')
static std::vector<std::string> jsonObjectArray(const std::string& src, const std::string& key) {
    std::vector<std::string> result;
    std::string search = "\"" + key + "\"";
    size_t pos = src.find(search);
    if (pos == std::string::npos) return result;
    pos = src.find('[', pos);
    if (pos == std::string::npos) return result;
    // Walk character by character to find objects
    int depth = 0;
    size_t objStart = std::string::npos;
    for (size_t i = pos + 1; i < src.size(); ++i) {
        if (src[i] == '[' && depth == 0) { /* skip */ }
        else if (src[i] == '{') {
            if (depth == 0) objStart = i;
            ++depth;
        } else if (src[i] == '}') {
            --depth;
            if (depth == 0 && objStart != std::string::npos) {
                result.push_back(src.substr(objStart, i - objStart + 1));
                objStart = std::string::npos;
            }
        } else if (src[i] == ']' && depth == 0) {
            break;
        }
    }
    return result;
}

// ─── DFA Constructor ──────────────────────────────────────────────────────────

DFA::DFA(const std::string& filename) {
    std::ifstream f(filename);
    if (!f) throw std::runtime_error("Cannot open " + filename);
    std::string src((std::istreambuf_iterator<char>(f)),
                     std::istreambuf_iterator<char>());

    type = jsonString(src, "type");
    alphabet = jsonStringArray(src, "alphabet");

    for (const auto& obj : jsonObjectArray(src, "states")) {
        State s;
        s.name      = jsonString(obj, "name");
        s.starting  = (jsonString(obj, "starting") == "true");
        s.accepting = (jsonString(obj, "accepting") == "true");
        states.push_back(s);
    }

    for (const auto& obj : jsonObjectArray(src, "transitions")) {
        Transition t;
        t.from  = jsonString(obj, "from");
        t.to    = jsonString(obj, "to");
        t.input = jsonString(obj, "input");
        transitions.push_back(t);
    }
}

// ─── Helpers ──────────────────────────────────────────────────────────────────

std::vector<std::string> DFA::getSortedStateNames() const {
    std::vector<std::string> names;
    for (const auto& s : states) names.push_back(s.name);
    std::sort(names.begin(), names.end());
    return names;
}

std::string DFA::delta(const std::string& state, const std::string& symbol) const {
    for (const auto& t : transitions)
        if (t.from == state && t.input == symbol) return t.to;
    return "";
}

// ─── Table Filling Algorithm ──────────────────────────────────────────────────
// Returns map: pair(p,q) (p < q lexicographically) -> distinguished?

std::map<std::pair<std::string,std::string>, bool>
DFA::tableFilling(
        const std::vector<std::string>& sortedStates,
        const std::vector<std::string>& alpha,
        std::function<std::string(const std::string&, const std::string&)> deltaFn,
        std::function<bool(const std::string&)> isAccepting) const
{
    // Canonical pair: always (smaller, larger) in lex order
    auto makePair = [](const std::string& a, const std::string& b)
            -> std::pair<std::string,std::string> {
        return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
    };

    std::map<std::pair<std::string,std::string>, bool> marked;
    // Initialise all pairs as unmarked
    for (size_t i = 0; i < sortedStates.size(); ++i)
        for (size_t j = i + 1; j < sortedStates.size(); ++j)
            marked[makePair(sortedStates[i], sortedStates[j])] = false;

    // Step 1: mark pairs (accepting, non-accepting)
    bool changed = true;
    for (size_t i = 0; i < sortedStates.size(); ++i)
        for (size_t j = i + 1; j < sortedStates.size(); ++j) {
            const std::string& p = sortedStates[i];
            const std::string& q = sortedStates[j];
            if (isAccepting(p) != isAccepting(q))
                marked[makePair(p, q)] = true;
        }

    // Step 2: iterate until no more marks
    while (changed) {
        changed = false;
        for (size_t i = 0; i < sortedStates.size(); ++i) {
            for (size_t j = i + 1; j < sortedStates.size(); ++j) {
                const std::string& p = sortedStates[i];
                const std::string& q = sortedStates[j];
                auto key = makePair(p, q);
                if (marked[key]) continue;
                for (const auto& sym : alpha) {
                    std::string dp = deltaFn(p, sym);
                    std::string dq = deltaFn(q, sym);
                    if (dp == dq) continue;
                    if (dp.empty() || dq.empty()) continue;
                    auto dkey = makePair(dp, dq);
                    if (marked.count(dkey) && marked[dkey]) {
                        marked[key] = true;
                        changed = true;
                        break;
                    }
                }
            }
        }
    }
    return marked;
}

// ─── printTable ───────────────────────────────────────────────────────────────

void DFA::printTable() const {
    auto sortedStates = getSortedStateNames();
    size_t n = sortedStates.size();

    // Build accepting lookup
    std::map<std::string, bool> acc;
    for (const auto& s : states) acc[s.name] = s.accepting;

    auto isAcc = [&](const std::string& name) { return acc.at(name); };
    auto deltaFn = [&](const std::string& s, const std::string& sym) {
        return delta(s, sym);
    };

    auto marked = tableFilling(sortedStates, alphabet, deltaFn, isAcc);

    auto makePair = [](const std::string& a, const std::string& b)
            -> std::pair<std::string,std::string> {
        return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
    };

    // Print table: rows = states[1..n-1], cols = states[0..n-2]
    // Row i (0-indexed from 1), col j (0-indexed from 0 to i-1)
    for (size_t i = 1; i < n; ++i) {
        std::cout << sortedStates[i];
        for (size_t j = 0; j < i; ++j) {
            auto key = makePair(sortedStates[i], sortedStates[j]);
            bool dist = marked.at(key);
            std::cout << "   " << (dist ? "X" : "-");
        }
        std::cout << "\n";
    }
    // Footer row: column headers
    std::cout << " ";
    for (size_t j = 0; j < n - 1; ++j)
        std::cout << "   " << sortedStates[j];
    std::cout << "\n";
}

// ─── minimize ─────────────────────────────────────────────────────────────────

DFA DFA::minimize() const {
    auto sortedStates = getSortedStateNames();

    std::map<std::string, bool> acc;
    std::map<std::string, bool> start;
    for (const auto& s : states) {
        acc[s.name]   = s.accepting;
        start[s.name] = s.starting;
    }

    auto isAcc  = [&](const std::string& n) { return acc.at(n); };
    auto deltaFn = [&](const std::string& s, const std::string& sym) {
        return delta(s, sym);
    };

    auto marked = tableFilling(sortedStates, alphabet, deltaFn, isAcc);

    auto makePair = [](const std::string& a, const std::string& b)
            -> std::pair<std::string,std::string> {
        return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
    };

    // Build equivalence classes (union-find via representative)
    std::map<std::string, std::string> rep; // state -> representative
    for (const auto& s : sortedStates) rep[s] = s;

    std::function<std::string(const std::string&)> find = [&](const std::string& x) -> std::string {
        if (rep[x] == x) return x;
        return rep[x] = find(rep[x]);
    };

    auto unite = [&](const std::string& a, const std::string& b) {
        std::string ra = find(a), rb = find(b);
        if (ra == rb) return;
        // Keep lexicographically smaller as representative
        if (ra < rb) rep[rb] = ra;
        else         rep[ra] = rb;
    };

    for (size_t i = 0; i < sortedStates.size(); ++i)
        for (size_t j = i + 1; j < sortedStates.size(); ++j) {
            const std::string& p = sortedStates[i];
            const std::string& q = sortedStates[j];
            if (!marked.at(makePair(p, q)))
                unite(p, q);
        }

    // Collect equivalence classes
    std::map<std::string, std::set<std::string>> classes; // rep -> members
    for (const auto& s : sortedStates)
        classes[find(s)].insert(s);

    // Build new state names: "{p, q, ...}" sorted members (space after comma)
    auto className = [&](const std::string& representative) -> std::string {
        const auto& members = classes.at(representative);
        std::string name = "{";
        bool first = true;
        for (const auto& m : members) {
            if (!first) name += ", ";
            name += m;
            first = false;
        }
        name += "}";
        return name;
    };

    DFA minDFA;
    minDFA.type     = type;
    minDFA.alphabet = alphabet;
    std::sort(minDFA.alphabet.begin(), minDFA.alphabet.end());

    // Create states for each class
    std::set<std::string> addedReps;
    // Sort representatives for deterministic output
    std::vector<std::string> reps;
    for (const auto& [r, _] : classes) reps.push_back(r);
    std::sort(reps.begin(), reps.end());

    for (const auto& r : reps) {
        State ns;
        ns.name = className(r);
        // Starting if any member is starting
        ns.starting = false;
        for (const auto& m : classes[r])
            if (start[m]) { ns.starting = true; break; }
        // Accepting if any member is accepting (all should be same)
        ns.accepting = isAcc(r);
        minDFA.states.push_back(ns);
    }

    // Create transitions
    for (const auto& r : reps) {
        for (const auto& sym : alphabet) {
            std::string dest = deltaFn(r, sym);
            if (dest.empty()) continue;
            std::string destRep = find(dest);
            Transition t;
            t.from  = className(r);
            t.to    = className(destRep);
            t.input = sym;
            minDFA.transitions.push_back(t);
        }
    }

    return minDFA;
}

// ─── print ────────────────────────────────────────────────────────────────────

void DFA::print() const {
    std::cout << "{\n";
    std::cout << "  \"type\": \"" << type << "\",\n";
    std::cout << "  \"alphabet\": [\n";
    for (size_t i = 0; i < alphabet.size(); ++i) {
        std::cout << "    \"" << alphabet[i] << "\"";
        if (i + 1 < alphabet.size()) std::cout << ",";
        std::cout << "\n";
    }
    std::cout << "  ],\n";
    std::cout << "  \"states\": [\n";
    for (size_t i = 0; i < states.size(); ++i) {
        std::cout << "    {\n";
        std::cout << "      \"accepting\": " << (states[i].accepting ? "true" : "false") << ",\n";
        std::cout << "      \"name\": \"" << states[i].name << "\",\n";
        std::cout << "      \"starting\": " << (states[i].starting ? "true" : "false") << "\n";
        std::cout << "    }";
        if (i + 1 < states.size()) std::cout << ",";
        std::cout << "\n";
    }
    std::cout << "  ],\n";
    std::cout << "  \"transitions\": [\n";
    for (size_t i = 0; i < transitions.size(); ++i) {
        std::cout << "    {\n";
        std::cout << "      \"from\": \"" << transitions[i].from << "\",\n";
        std::cout << "      \"input\": \"" << transitions[i].input << "\",\n";
        std::cout << "      \"to\": \"" << transitions[i].to << "\"\n";
        std::cout << "    }";
        if (i + 1 < transitions.size()) std::cout << ",";
        std::cout << "\n";
    }
    std::cout << "  ]\n";
    std::cout << "}\n";
}
// ─── operator== (equivalence via table filling on combined DFA) ───────────────

bool DFA::operator==(const DFA& other) const {
    // Merge both DFAs into one combined state space
    // States are prefixed to avoid collision: "A_" and "B_"
    // (Assumption: names are already different per assignment, but we use both anyway)

    std::vector<std::string> combinedStates;
    std::map<std::string, bool> combinedAcc;
    std::map<std::string, bool> combinedStart;

    auto addStates = [&](const DFA& dfa, const std::string& prefix) {
        for (const auto& s : dfa.states) {
            std::string n = prefix + s.name;
            combinedStates.push_back(n);
            combinedAcc[n]   = s.accepting;
            combinedStart[n] = s.starting;
        }
    };

    addStates(*this,  "A_");
    addStates(other,  "B_");
    std::sort(combinedStates.begin(), combinedStates.end());

    // Build combined transition function
    auto combinedDelta = [&](const std::string& state, const std::string& sym) -> std::string {
        // Determine which DFA this state belongs to
        if (state.substr(0, 2) == "A_") {
            std::string orig = state.substr(2);
            std::string dest = this->delta(orig, sym);
            return dest.empty() ? "" : "A_" + dest;
        } else {
            std::string orig = state.substr(2);
            std::string dest = other.delta(orig, sym);
            return dest.empty() ? "" : "B_" + dest;
        }
    };

    auto isAcc = [&](const std::string& n) { return combinedAcc.at(n); };

    // Run table filling on combined automaton
    auto marked = tableFilling(combinedStates, alphabet, combinedDelta, isAcc);

    // Print table for combined automaton
    auto makePair = [](const std::string& a, const std::string& b)
            -> std::pair<std::string,std::string> {
        return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
    };

    // Strip prefix (first 2 chars: "A_" or "B_") for display
    auto displayName = [](const std::string& s) -> std::string {
        return s.substr(2);
    };

    size_t n = combinedStates.size();
    for (size_t i = 1; i < n; ++i) {
        std::cout << displayName(combinedStates[i]);
        for (size_t j = 0; j < i; ++j) {
            auto key = makePair(combinedStates[i], combinedStates[j]);
            bool dist = marked.at(key);
            std::cout << "   " << (dist ? "X" : "-");
        }
        std::cout << "\n";
    }
    std::cout << " ";
    for (size_t j = 0; j < n - 1; ++j)
        std::cout << "   " << displayName(combinedStates[j]);
    std::cout << "\n";

    // DFAs are equivalent iff their start states are NOT distinguished
    std::string startA, startB;
    for (const auto& s : this->states)  if (s.starting) startA = "A_" + s.name;
    for (const auto& s : other.states)  if (s.starting) startB = "B_" + s.name;

    if (startA.empty() || startB.empty()) return false;
    auto key = makePair(startA, startB);
    return !marked.at(key);
}