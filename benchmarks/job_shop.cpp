#include <chrono>
#include <iostream>
#include <vector>
#include "ortools/sat/cp_model.h"
#include "ortools/sat/cp_model_solver.h"

using namespace operations_research;
using namespace operations_research::sat;
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    const auto reading = Clock::now();
    int count, machines, steps, horizon;
    if (!(std::cin >> count >> machines >> steps >> horizon)) return 1;
    std::vector<std::pair<int, int>> operations(count);
    for (auto &[machine, duration] : operations) {
        if (!(std::cin >> machine >> duration)) return 1;
    }
    const auto start = Clock::now();
    CpModelBuilder model;
    auto finish = model.NewIntVar(Domain(0, horizon));
    std::vector<std::vector<IntervalVar>> busy(machines);
    std::vector<std::pair<IntVar, IntVar>> tasks;
    tasks.reserve(count);
    for (int i = 0; i < count; ++i) {
        auto [machine, duration] = operations[i];
        auto a = model.NewIntVar(Domain(0, horizon));
        auto b = model.NewIntVar(Domain(0, horizon));
        busy.at(machine).push_back(model.NewIntervalVar(a, duration, b));
        if (i % steps) model.AddGreaterOrEqual(a, tasks.back().second);
        if ((i + 1) % steps == 0) model.AddGreaterOrEqual(finish, b);
        tasks.emplace_back(a, b);
    }
    for (auto &intervals : busy) if (!intervals.empty()) model.AddNoOverlap(intervals);
    model.Minimize(finish);
    SatParameters params;
    params.set_num_workers(1);
    params.set_random_seed(42);
    params.set_max_time_in_seconds(std::stod(argv[1]));
    const auto built = Clock::now();
    const auto result = SolveWithParameters(model.Build(), params);
    const auto solved = Clock::now();
    std::cout << std::chrono::duration<double>(start - reading).count() << " "
              << std::chrono::duration<double>(built - start).count() << " "
              << std::chrono::duration<double>(solved - built).count() << " "
              << CpSolverStatus_Name(result.status());
    if (result.status() != CpSolverStatus::FEASIBLE && result.status() != CpSolverStatus::OPTIMAL) {
        std::cout << "\n";
        return 0;
    }
    std::cout << " " << SolutionIntegerValue(result, finish) << " "
              << static_cast<int64_t>(result.best_objective_bound()) << "\n";
    for (auto &[a, b] : tasks) {
        std::cout << SolutionIntegerValue(result, a) << " " << SolutionIntegerValue(result, b) << "\n";
    }
}
