cmake_minimum_required(VERSION 4.2)
project(TableFillingAlgorithm)

set(CMAKE_CXX_STANDARD 20)

add_executable(TableFillingAlgorithm main.cpp
        DFA.cpp
        DFA.h)
