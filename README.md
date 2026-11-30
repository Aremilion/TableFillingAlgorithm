# TableFillingAlgorithm

Minimises a DFA with the table-filling algorithm. Written in my first year of computer science at the University of Antwerp, for the course *Talen en Automaten* (2025-2026).

## Usage

```sh
cmake -B build
cmake --build build
./build/TableFillingAlgorithm   # reads ../input-tfa1.json
```

The input is a DFA in JSON (`type`, `alphabet`, `states`, `transitions`). The program prints the table of distinguishable state pairs and then the minimised DFA as JSON.

- `DFA::minimize()` returns the minimal DFA
- `DFA::printTable()` prints the filled-in table
- `DFA::operator==` checks whether two DFAs accept the same language
