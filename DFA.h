#pragma once

#include <string>
#include <vector>
#include <map>
#include <set>
#include <functional>
#include <iostream>

class DFA {
public:
    struct State {
        std::string name;
        bool starting;
        bool accepting;
    };

    struct Transition {
        std::string from;
        std::string to;
        std::string input;
    };

    DFA() = default;
    explicit DFA(const std::string& filename);

    DFA minimize() const;
    void printTable() const;
    void print() const;

    bool operator==(const DFA& other) const;

private:
    std::string type;
    std::vector<std::string> alphabet;
    std::vector<State> states;
    std::vector<Transition> transitions;

    std::vector<std::string> getSortedStateNames() const;
    std::string delta(const std::string& state, const std::string& symbol) const;

    std::map<std::pair<std::string,std::string>, bool>
        tableFilling(
            const std::vector<std::string>& sortedStates,
            const std::vector<std::string>& alpha,
            std::function<std::string(const std::string&, const std::string&)> deltaFn,
            std::function<bool(const std::string&)> isAccepting) const;
};