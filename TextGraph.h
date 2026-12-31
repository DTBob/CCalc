#pragma once

#include "Graph.h"

#include <string>

// What the curves of a graph in the console are made of. All but Plain use ANSI colour codes.
enum class TextStyle
{
    Plain,   // ordinary characters, for a file or another program
    Blocks,  // half a character high, which every console can show
    Braille  // eight dots to a character
};

// Draws a graph with characters, with this many of them in a row and this many rows for the
// curves. The two lines of the x axis come below them, and the names of the curves above if
// there are several. It is wider if there would be no room for the curves beside the labels.
std::wstring textGraph(const Graph& graph, int columns, int rows, TextStyle style);
