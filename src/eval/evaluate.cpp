#include "src/eval/evaluate.hpp"
#include "src/configs.hpp"
#include "src/data/database.hpp"
#include "src/engine/defaults.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{

// Results the launcher shows
constexpr size_t SHOWN_RESULTS = 7;

struct LabelledQuery
{
    std::string m_type;
    std::string m_text;
    std::unordered_map<std::string, int> m_grades; // App name -> grade (3 = wanted, 2 = good, 1 = acceptable)
};

struct Outcome
{
    double m_ndcg{0.0};
    bool m_top1{false};
    double m_reciprocal_rank{0.0};
};

struct Totals
{
    size_t m_count{0};
    double m_ndcg{0.0};
    double m_top1{0.0};
    double m_mrr{0.0};

    void add(const Outcome& o)
    {
        ++m_count;
        m_ndcg += o.m_ndcg;
        m_top1 += o.m_top1 ? 1.0 : 0.0;
        m_mrr += o.m_reciprocal_rank;
    }
};

std::vector<std::string> split_tabs(const std::string& line)
{
    std::vector<std::string> fields;
    std::stringstream stream(line);
    std::string field;
    while (std::getline(stream, field, '\t')) { fields.push_back(field); }
    return fields;
}

// Returns false (after printing why) if the file can't be read or a line is malformed
bool load_queries(const std::filesystem::path& path, std::vector<LabelledQuery>& out)
{
    std::ifstream in(path);
    if (!in)
    {
        std::cerr << "Could not open " << path << '\n';
        return false;
    }
    std::string line;
    for (size_t line_no = 1; std::getline(in, line); ++line_no)
    {
        if (!line.empty() && line.back() == '\r') { line.pop_back(); }
        if (line.empty() || line.front() == '#') { continue; }

        const auto fields = split_tabs(line);
        if (fields.size() < 4 || fields.size() % 2 != 0)
        {
            std::cerr << path.string() << ':' << line_no
                      << ": expected <type> <query> then <app> <grade> pairs, tab separated\n";
            return false;
        }
        LabelledQuery query{.m_type = fields[0], .m_text = fields[1], .m_grades = {}};
        for (size_t i = 2; i + 1 < fields.size(); i += 2)
        {
            try
            {
                query.m_grades[fields[i]] = std::stoi(fields[i + 1]);
            }
            catch (const std::exception&)
            {
                std::cerr << path.string() << ':' << line_no << ": grade \"" << fields[i + 1] << "\" is not a number\n";
                return false;
            }
        }
        out.push_back(std::move(query));
    }
    return true;
}

double discount(size_t position) { return 1.0 / std::log2(static_cast<double>(position) + 2.0); } // 0-based
double gain(int grade) { return std::pow(2.0, grade) - 1.0; }

// `grades` holds only labels for apps that exist in the database
Outcome score_query(const std::vector<Result>& results, const std::unordered_map<std::string, int>& grades)
{
    int best_grade = 0;
    std::vector<int> ideal;
    for (const auto& [name, grade] : grades)
    {
        best_grade = std::max(best_grade, grade);
        ideal.push_back(grade);
    }
    std::ranges::sort(ideal, std::greater{});

    double ideal_dcg = 0.0;
    for (size_t i = 0; i < std::min(ideal.size(), SHOWN_RESULTS); ++i) { ideal_dcg += gain(ideal[i]) * discount(i); }

    Outcome outcome;
    double dcg = 0.0;
    for (size_t i = 0; i < std::min(results.size(), SHOWN_RESULTS); ++i)
    {
        const auto it = grades.find(results[i].m_file.m_name);
        const int grade = it == grades.end() ? 0 : it->second;
        dcg += gain(grade) * discount(i);
        if (grade == best_grade && outcome.m_reciprocal_rank == 0.0)
        {
            outcome.m_reciprocal_rank = 1.0 / static_cast<double>(i + 1);
            outcome.m_top1 = i == 0;
        }
    }
    outcome.m_ndcg = ideal_dcg > 0.0 ? dcg / ideal_dcg : 0.0;
    return outcome;
}

std::string type_label(const std::string& type)
{
    static const std::map<std::string, std::string> labels = {
        {"prefix", "Name prefix"},
        {"short", "1-2 letters"},
        {"abbrev", "Initials"},
        {"typo", "Typos"},
        {"mixed", "Name + word"},
        {"intent", "What it does"},
        {"games", "Game genre"},
    };
    const auto it = labels.find(type);
    return it == labels.end() ? type : it->second;
}

void print_row(const std::string& label, const Totals& t)
{
    const double n = static_cast<double>(std::max<size_t>(t.m_count, 1));
    std::printf("  %-14s %7zu %8.3f %6.1f%% %7.3f\n",
                label.c_str(),
                t.m_count,
                t.m_ndcg / n,
                100.0 * t.m_top1 / n,
                t.m_mrr / n);
}

// Scores every query against the database as it is aggregated now and prints the report under a title
void evaluate_pass(const Database& database,
                   const std::vector<LabelledQuery>& queries,
                   const std::filesystem::path& queries_path,
                   std::string_view title)
{
    std::unordered_set<std::string> names;
    for (const auto& file : database.files()) { names.insert(file.m_name); }

    std::vector<std::string> type_order;
    std::unordered_map<std::string, Totals> by_type;
    Totals overall;
    std::vector<std::string> misses;
    size_t skipped = 0;

    for (const auto& query : queries)
    {
        std::unordered_map<std::string, int> present;
        for (const auto& [name, grade] : query.m_grades)
        {
            if (grade > 0 && names.contains(name)) { present.emplace(name, grade); }
        }
        if (present.empty())
        {
            ++skipped;
            continue;
        }

        const auto results = database.get_best(query.m_text, SHOWN_RESULTS);
        const Outcome outcome = score_query(results, present);

        if (!by_type.contains(query.m_type)) { type_order.push_back(query.m_type); }
        by_type[query.m_type].add(outcome);
        overall.add(outcome);

        if (!outcome.m_top1)
        {
            std::string wanted;
            const int best = std::ranges::max(present | std::views::values);
            for (const auto& [name, grade] : present)
            {
                if (grade == best) { wanted += (wanted.empty() ? "" : " / ") + name; }
            }
            std::ostringstream line;
            line << "  [" << query.m_type << "] \"" << query.m_text << "\": got "
                 << (results.empty() ? std::string("nothing") : results.front().m_file.m_name) << ", wanted " << wanted;
            if (outcome.m_reciprocal_rank > 0.0)
            {
                line << " (#" << static_cast<int>(std::lround(1.0 / outcome.m_reciprocal_rank)) << ')';
            }
            else
            {
                line << " (not in top " << SHOWN_RESULTS << ')';
            }
            misses.push_back(line.str());
        }
    }

    std::cout << "\n== " << title << " ==\n";
    std::cout << "Evaluated " << overall.m_count << " queries from " << queries_path.string() << " against "
              << database.file_count() << " items";
    if (skipped > 0) { std::cout << " (" << skipped << " skipped: none of their labelled apps are installed)"; }
    std::cout << "\nSources:";
    for (const auto& [aggregator, enabled] : database.aggregators())
    {
        if (enabled && aggregator->check_applicable()) { std::cout << ' ' << aggregator->name(); }
    }
    std::cout << "\nRankers:";
    for (const auto& ranker : database.rankers())
    {
        if (ranker.active()) { std::cout << ' ' << ranker.m_ranker->name() << " (" << ranker.m_weight << ')'; }
    }
    std::cout << ", fusion power " << configs::FUSION_POWER << "\n\n";

    std::printf("  %-14s %7s %8s %7s %7s\n", "Query type", "Queries", "nDCG@7", "Top-1", "MRR");
    for (const auto& type : type_order) { print_row(type_label(type), by_type[type]); }
    print_row("All", overall);

    std::cout << "\nTop result wrong (" << misses.size() << "):\n";
    for (const auto& line : misses) { std::cout << line << '\n'; }
    std::cout << std::flush;
}

} // namespace

int run_evaluation(const std::filesystem::path& queries_path)
{
    std::vector<LabelledQuery> queries;
    if (!load_queries(queries_path, queries)) { return 1; }
    if (queries.empty())
    {
        std::cerr << "No queries in " << queries_path << '\n';
        return 1;
    }

    // An empty in-memory history: results must not depend on what this machine launched. Steam playtime still counts.
    Database database(make_default_rankers(std::make_shared<LaunchHistory>()), make_default_aggregators());
    database.reaggregate();
    evaluate_pass(database, queries, queries_path, "Default sources");

    // Same database again with every aggregator on; the semantic ranker's embedding cache carries over
    bool any_added = false;
    for (size_t i = 0; i < database.aggregators().size(); ++i)
    {
        const auto& [aggregator, enabled] = database.aggregators()[i];
        if (enabled || !aggregator->check_applicable()) { continue; }
        database.set_aggregator_enabled(i, true);
        any_added = true;
    }
    if (!any_added)
    {
        std::cout << "\n== All sources ==\nSkipped: every applicable source is already on by default\n";
        return 0;
    }
    database.reaggregate();
    evaluate_pass(database, queries, queries_path, "All sources");
    return 0;
}
