#include <iostream>
#include <string>
#include <sstream>
#include <fstream>
#include <vector>
#include <algorithm>
#include "tundra/table.h"
#include "tundra/csv.h"
#include "tundra/expression.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/query.h"
#include "tundra/timer.h"
#include "tundra/pretty_print.h"
#include "tundra/sql_executor.h"
#include "tundra/column_stats.h"

using namespace tundra;

static void print_table(const Table& t, size_t max_rows = 20) {
    auto& s = t.schema();
    for (size_t c = 0; c < s.column_count(); ++c) {
        if (c > 0) std::cout << "\t";
        std::cout << s.column(c).name;
    }
    std::cout << "\n";
    for (size_t c = 0; c < s.column_count(); ++c) {
        if (c > 0) std::cout << "\t";
        std::cout << "--------";
    }
    std::cout << "\n";
    size_t rows = std::min(t.row_count(), max_rows);
    for (size_t r = 0; r < rows; ++r) {
        for (size_t c = 0; c < s.column_count(); ++c) {
            if (c > 0) std::cout << "\t";
            std::cout << t.get_value(r, c);
        }
        std::cout << "\n";
    }
    if (t.row_count() > max_rows) {
        std::cout << "... (" << t.row_count() - max_rows << " more rows)\n";
    }
    std::cout << "(" << t.row_count() << " rows)\n";
}

static void show_help() {
    std::cout << "VortexDB v1.0.0 — Columnar Analytics Engine\n\n"
              << "Commands:\n"
              << "  load <file.csv>          Load CSV file with auto-detected schema\n"
              << "  load <file.csv> <name>   Load CSV and register as named table\n"
              << "  schema                   Show current table schema\n"
              << "  count                    Count rows\n"
              << "  head [N]                 Show first N rows (default 10)\n"
              << "  sort <col> [asc|desc]    Sort by column\n"
              << "  project <col1,col2>      Select columns\n"
              << "  stats <col>              Show column statistics\n"
              << "  tables                   List registered tables\n"
              << "  sql                      Enter SQL mode\n"
              << "  SELECT ...               Execute SQL query directly\n"
              << "  help                     Show this help\n"
              << "  quit                     Exit\n";
}

int main(int argc, char* argv[]) {
    if (argc > 1) {
        std::string arg = argv[1];
        if (arg == "--help" || arg == "-h") {
            show_help();
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << "VortexDB v1.0.0\n";
            return 0;
        }
    }

    std::cout << "VortexDB v1.0.0 — Columnar Analytics Engine\n";
    std::cout << "Type 'help' for commands, 'quit' to exit.\n";
    std::cout << "SQL queries are supported (e.g. SELECT * FROM table_name)\n\n";

    SqlExecutor sql_exec;
    Table current_table;
    bool has_table = false;
    std::string current_table_name = "data";

    std::string line;
    while (true) {
        std::cout << "tundra> " << std::flush;
        if (!std::getline(std::cin, line)) break;
        if (line.empty()) continue;

        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        if (cmd == "quit" || cmd == "exit") break;
        if (cmd == "help") { show_help(); continue; }

        if (cmd == "load") {
            std::string path;
            iss >> path;
            if (path.empty()) {
                std::cerr << "Usage: load <file.csv>\n";
                continue;
            }
            try {
                std::ifstream f(path);
                if (!f.is_open()) {
                    std::cerr << "Cannot open: " << path << "\n";
                    continue;
                }
                // Auto-detect: read header, assume all STRING columns
                std::string header;
                std::getline(f, header);
                Schema s;
                std::istringstream hs(header);
                std::string col;
                while (std::getline(hs, col, ',')) {
                    s.add_column(col, DataType::STRING);
                }
                f.seekg(0);
                Timer t;
                t.start();
                current_table = CsvReader().read(f, s);
                t.stop();
                has_table = true;
                std::string table_name;
                iss >> table_name;
                if (!table_name.empty()) current_table_name = table_name;
                sql_exec.register_table(current_table_name, current_table);
                std::cout << "Loaded " << current_table.row_count()
                          << " rows, " << s.column_count()
                          << " columns as '" << current_table_name
                          << "' (" << t.elapsed_ms() << " ms)\n";
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << "\n";
            }
            continue;
        }

        if (!has_table) {
            std::cerr << "No table loaded. Use 'load <file.csv>' first.\n";
            continue;
        }

        if (cmd == "schema") {
            for (size_t i = 0; i < current_table.schema().column_count(); ++i) {
                auto& cd = current_table.schema().column(i);
                std::cout << "  " << cd.name << " : "
                          << data_type_name(cd.type) << "\n";
            }
        } else if (cmd == "count") {
            std::cout << current_table.row_count() << " rows\n";
        } else if (cmd == "head") {
            size_t n = 10;
            iss >> n;
            print_table(current_table, n);
        } else if (cmd == "sort") {
            std::string col;
            std::string order = "asc";
            iss >> col >> order;
            try {
                bool asc = (order != "desc");
                current_table.sort_by(col, asc);
                std::cout << "Sorted by " << col << " " << order << "\n";
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << "\n";
            }
        } else if (cmd == "project") {
            std::string cols_str;
            iss >> cols_str;
            std::vector<std::string> cols;
            std::istringstream cs(cols_str);
            std::string c;
            while (std::getline(cs, c, ',')) cols.push_back(c);
            try {
                auto proj = current_table.project(cols);
                print_table(proj);
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << "\n";
            }
        } else if (cmd == "stats") {
            std::string col;
            iss >> col;
            if (col.empty()) { std::cerr << "Usage: stats <column>\n"; continue; }
            try {
                int idx = current_table.schema().find_column(col);
                if (idx < 0) { std::cerr << "Column not found: " << col << "\n"; continue; }
                auto st = ColumnStats::compute_numeric(current_table.column(static_cast<size_t>(idx)));
                std::cout << "Column: " << col << "\n"
                          << "  Count: " << st.count << "\n"
                          << "  Nulls: " << st.null_count << "\n"
                          << "  Distinct: " << st.distinct_count << "\n"
                          << "  Sum: " << st.sum << "\n"
                          << "  Mean: " << st.mean << "\n"
                          << "  StdDev: " << st.stddev << "\n";
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << "\n";
            }
        } else if (cmd == "tables") {
            std::cout << "Registered tables:\n";
            if (has_table) std::cout << "  " << current_table_name << " (" << current_table.row_count() << " rows)\n";
        } else if (cmd == "SELECT" || cmd == "select") {
            try {
                Timer t;
                t.start();
                auto result = sql_exec.execute(line);
                t.stop();
                PrettyPrinter::print(result, std::cout, 50);
                std::cout << "(" << t.elapsed_ms() << " ms)\n";
            } catch (const std::exception& e) {
                std::cerr << "SQL Error: " << e.what() << "\n";
            }
        } else {
            std::cerr << "Unknown command: " << cmd << ". Type 'help'.\n";
        }
    }
    return 0;
}
