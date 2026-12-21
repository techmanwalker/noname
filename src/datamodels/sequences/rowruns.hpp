#pragma once

#include <algorithm>
#include <concepts>
#include <vector>

/// Rows first..last, both inclusive.
struct RowRun
{
    int first;
    int last;

    int length () const { return last - first + 1; }
};

/// The maximal runs of consecutive rows in `rows`, ascending. Order and duplicates don't matter.
/// Whoever removes walks the result back to front so a removal never shifts the runs still to
/// come; whoever inserts walks it front to back.
template <std::integral T>
std::vector<RowRun>
contiguous_runs (std::vector<T> rows)
{
    std::ranges::sort(rows);
    const auto dupes = std::ranges::unique(rows);
    rows.erase(dupes.begin(), dupes.end());

    std::vector<RowRun> runs;
    for (const T row : rows) {
        const int r = static_cast<int>(row);
        if (!runs.empty() && runs.back().last + 1 == r) runs.back().last = r;
        else                                            runs.push_back({ r, r });
    }
    return runs;
}
