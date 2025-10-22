#pragma once
#include "tundra/table.h"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <vector>
#include <algorithm>

namespace tundra {

class PrettyPrinter {
public:
    static void print(const Table& table, std::ostream& os = std::cout,
                      size_t max_rows = 50) {
        auto& schema = table.schema();
        size_t cols = schema.column_count();
        size_t rows = std::min(table.row_count(), max_rows);

        // Single pass: format all cells once, cache strings, compute widths
        std::vector<size_t> widths(cols);
        std::vector<std::vector<std::string>> cell_cache(rows, std::vector<std::string>(cols));
        std::ostringstream oss;

        for (size_t c = 0; c < cols; ++c) {
            widths[c] = schema.column(c).name.size();
        }

        for (size_t r = 0; r < rows; ++r) {
            for (size_t c = 0; c < cols; ++c) {
                oss.str("");
                oss.clear();
                oss << table.get_value(r, c);
                cell_cache[r][c] = oss.str();
                widths[c] = std::max(widths[c], cell_cache[r][c].size());
            }
        }

        // Header
        print_separator(widths, os);
        os << "|";
        for (size_t c = 0; c < cols; ++c) {
            os << " " << std::setw(static_cast<int>(widths[c])) << std::left
               << schema.column(c).name << " |";
        }
        os << "\n";
        print_separator(widths, os);

        // Data rows — use cached strings
        for (size_t r = 0; r < rows; ++r) {
            os << "|";
            for (size_t c = 0; c < cols; ++c) {
                os << " " << std::setw(static_cast<int>(widths[c])) << std::left
                   << cell_cache[r][c] << " |";
            }
            os << "\n";
        }
        print_separator(widths, os);

        if (table.row_count() > max_rows) {
            os << "... " << (table.row_count() - max_rows) << " more rows\n";
        }
        os << "(" << table.row_count() << " rows)\n";
    }

private:
    static void print_separator(const std::vector<size_t>& widths, std::ostream& os) {
        os << "+";
        for (auto w : widths) {
            os << "-" << std::string(w, '-') << "-+";
        }
        os << "\n";
    }
};

} // namespace tundra
