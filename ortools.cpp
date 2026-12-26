#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>
#include <thread>
#include <unordered_map>
#include <atomic>
#include "ortools/sat/model.h"
#include "ortools/sat/cp_model.h"
#include "ortools/sat/cp_model_solver.h"

extern "C" {
#include "php.h"
#include "ext/standard/info.h"
#include "Zend/zend_exceptions.h"
}

#if PHP_VERSION_ID < 80400 || SIZEOF_ZEND_LONG != 8
#error "ortools requires 64-bit PHP 8.4 or later"
#endif

namespace sat = operations_research::sat;
using operations_research::Domain;

namespace {

// Handles retain an identity token, so a freed model's address cannot be reused
// to validate an unrelated variable. The token does not retain the model itself.
struct Identity {};
using Token = std::shared_ptr<Identity>;
struct Model {
    Token owner = std::make_shared<Identity>();
    std::unordered_map<int, int> hintPositions;
    std::shared_ptr<sat::CpModelBuilder> builder = std::make_shared<sat::CpModelBuilder>();
};
struct Integer { Token owner; int index = -1; };
struct Boolean : Integer {};
struct Expression { Token owner; sat::LinearExpr expr; };
struct Conditional {
    Token owner;
    std::weak_ptr<sat::CpModelBuilder> builder;
    int index = -1;
};
struct Interval { Token owner; int index = -1; };
struct Solver {
    sat::SatParameters params;
    bool observing = false;
    bool stop = false;
    Solver() {
        params.set_max_time_in_seconds(30.0);
        params.set_num_workers(1);
    }
};
struct Result {
    Token owner;
    sat::CpSolverResponse response;
    bool hasObjective = false;
    bool feasible() const {
        return response.status() == sat::CpSolverStatus::FEASIBLE ||
               response.status() == sat::CpSolverStatus::OPTIMAL;
    }
};

template<class T> struct Box {
    T *state;
    zend_object object;
    static inline zend_class_entry *ce;
    static inline zend_object_handlers handlers;

    static Box *from(zend_object *obj) {
        return reinterpret_cast<Box *>(reinterpret_cast<char *>(obj) - offsetof(Box, object));
    }
    static zend_object *create(zend_class_entry *entry) {
        auto *box = static_cast<Box *>(zend_object_alloc(sizeof(Box), entry));
        box->state = nullptr;
        zend_object_std_init(&box->object, entry);
        object_properties_init(&box->object, entry);
        box->object.handlers = &handlers;
        try {
            box->state = new T();
        } catch (const std::exception &e) {
            zend_throw_error(nullptr, "%s", e.what());
        }
        return &box->object;
    }
    static void destroy(zend_object *obj) {
        delete from(obj)->state;
        zend_object_std_dtor(obj);
    }
    static void registerClass(const char *name, const zend_function_entry *methods) {
        zend_class_entry entry;
        INIT_CLASS_ENTRY_EX(entry, name, strlen(name), methods);
        ce = zend_register_internal_class(&entry);
        ce->ce_flags |= ZEND_ACC_FINAL | ZEND_ACC_NO_DYNAMIC_PROPERTIES | ZEND_ACC_NOT_SERIALIZABLE;
        ce->create_object = create;
        handlers = *zend_get_std_object_handlers();
        handlers.offset = offsetof(Box, object);
        handlers.free_obj = destroy;
        handlers.clone_obj = nullptr;
        handlers.compare = zend_objects_not_comparable;
    }
};

template<class T> T &state(zval *z) {
    return *Box<T>::from(Z_OBJ_P(z))->state;
}

template<class T> bool belongs(const Model &model, const T &handle) {
    if (model.owner == handle.owner) return true;
    zend_value_error("Variable belongs to a different CpModel");
    return false;
}

// Never unwind a C++ exception through the Zend VM.
template<class F> void guarded(F fn) {
    try {
        fn();
    } catch (const std::exception &e) {
        zend_throw_exception(zend_ce_exception, e.what(), 0);
    } catch (...) {
        zend_throw_error(nullptr, "Unexpected OR-Tools exception");
    }
}

ZEND_BEGIN_ARG_INFO_EX(noArgs, 0, 0, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(intArgs, 0, 2, OrTools\\IntVar, 0)
    ZEND_ARG_TYPE_INFO(0, lower, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, upper, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(intervalArgs, 0, 3, OrTools\\IntervalVar, 0)
    ZEND_ARG_OBJ_INFO(0, start, OrTools\\IntVar, 0)
    ZEND_ARG_TYPE_INFO(0, duration, IS_LONG, 0)
    ZEND_ARG_OBJ_INFO(0, end, OrTools\\IntVar, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(noOverlapArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, intervals, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(boolArgs, 0, 0, OrTools\\BoolVar, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(optionalArgs, 0, 4, OrTools\\IntervalVar, 0)
    ZEND_ARG_OBJ_INFO(0, start, OrTools\\IntVar, 0)
    ZEND_ARG_TYPE_INFO(0, duration, IS_LONG, 0)
    ZEND_ARG_OBJ_INFO(0, end, OrTools\\IntVar, 0)
    ZEND_ARG_OBJ_INFO(0, presence, OrTools\\BoolVar, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(exprArgs, 0, 1, OrTools\\LinearExpr, 0)
    ZEND_ARG_TYPE_INFO(0, variables, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, coefficients, IS_ARRAY, 0, "[]")
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, constant, IS_LONG, 0, "0")
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(orderArgs, 0, 2, OrTools\\Constraint, 0)
    ZEND_ARG_TYPE_INFO(0, left, IS_MIXED, 0)
    ZEND_ARG_TYPE_INFO(0, right, IS_MIXED, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(objectiveArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, variable, IS_MIXED, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(oneArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, literals, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(maxArgs, 0, 2, IS_VOID, 0)
    ZEND_ARG_OBJ_INFO(0, target, OrTools\\IntVar, 0)
    ZEND_ARG_TYPE_INFO(0, expressions, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(capacityArgs, 0, 3, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, intervals, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, demands, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, capacity, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(enforceArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_OBJ_INFO(0, literal, OrTools\\BoolVar, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(limitArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, seconds, IS_DOUBLE, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(workersArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, workers, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(gapArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, limit, IS_DOUBLE, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(seedArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, seed, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(metricArgs, 0, 0, IS_DOUBLE, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(timeArgs, 0, 0, IS_DOUBLE, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(countArgs, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(hintArgs, 0, 2, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, variable, IS_OBJECT, 0)
    ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(hintsArgs, 0, 2, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, variables, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, values, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(valuesArgs, 0, 1, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, variables, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(voidArgs, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(deterministicArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, limit, IS_DOUBLE, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(solveArgs, 0, 1, OrTools\\CpSolverResponse, 0)
    ZEND_ARG_OBJ_INFO(0, model, OrTools\\CpModel, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, onSolution, IS_CALLABLE, 1, "null")
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(statusArgs, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(feasibleArgs, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(valueArgs, 0, 1, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, variable, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Handle, __construct) {
    zend_throw_error(nullptr, "Use CpModel or CpSolver to create this object");
}

PHP_METHOD(CpModel, newIntVar) {
    zend_long lo, hi;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_LONG(lo)
        Z_PARAM_LONG(hi)
    ZEND_PARSE_PARAMETERS_END();
    if (lo > hi || lo < -INT64_MAX / 2 || hi > INT64_MAX / 2) {
        zend_value_error("Invalid CP-SAT integer domain");
        return;
    }
    auto &m = state<Model>(ZEND_THIS);
    object_init_ex(return_value, Box<Integer>::ce);
    if (EG(exception)) return;
    guarded([&] {
        state<Integer>(return_value) = {m.owner, m.builder->NewIntVar(Domain(lo, hi)).index()};
    });
}

PHP_METHOD(CpModel, newBoolVar) {
    ZEND_PARSE_PARAMETERS_NONE();
    auto &m = state<Model>(ZEND_THIS);
    object_init_ex(return_value, Box<Boolean>::ce);
    if (EG(exception)) return;
    guarded([&] {
        auto &b = state<Boolean>(return_value);
        b.owner = m.owner;
        b.index = m.builder->NewBoolVar().index();
    });
}

static void interval(INTERNAL_FUNCTION_PARAMETERS, bool optional) {
    zval *presence = nullptr;
    zval *start, *end;
    zend_long duration;
    ZEND_PARSE_PARAMETERS_START(optional ? 4 : 3, optional ? 4 : 3)
        Z_PARAM_OBJECT_OF_CLASS(start, Box<Integer>::ce)
        Z_PARAM_LONG(duration)
        Z_PARAM_OBJECT_OF_CLASS(end, Box<Integer>::ce)
        if (optional) {
            Z_PARAM_OBJECT_OF_CLASS(presence, Box<Boolean>::ce)
        }
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    auto &a = state<Integer>(start);
    auto &b = state<Integer>(end);
    if (!belongs(m, a) || !belongs(m, b)) return;
    if (presence && !belongs(m, state<Boolean>(presence))) return;
    if (duration < 0 || duration > INT64_MAX / 2) {
        zend_value_error("Duration must be between 0 and 2^62 - 1");
        return;
    }
    object_init_ex(return_value, Box<Interval>::ce);
    if (EG(exception)) return;
    guarded([&] {
        auto from = m.builder->GetIntVarFromProtoIndex(a.index);
        auto to = m.builder->GetIntVarFromProtoIndex(b.index);
        auto value = presence
            ? m.builder->NewOptionalIntervalVar(from, duration, to,
                  m.builder->GetBoolVarFromProtoIndex(state<Boolean>(presence).index))
            : m.builder->NewIntervalVar(from, duration, to);
        state<Interval>(return_value) = {m.owner, value.index()};
    });
}

PHP_METHOD(CpModel, newIntervalVar) { interval(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_METHOD(CpModel, newOptionalIntervalVar) { interval(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }

PHP_METHOD(CpModel, addNoOverlap) {
    HashTable *items;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ARRAY_HT(items)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    guarded([&] {
        std::vector<sat::IntervalVar> vars;
        vars.reserve(zend_hash_num_elements(items));
        zval *item;
        ZEND_HASH_FOREACH_VAL(items, item) {
            ZVAL_DEREF(item);
            if (Z_TYPE_P(item) != IS_OBJECT || Z_OBJCE_P(item) != Box<Interval>::ce) {
                zend_type_error("Expected an array of OrTools\\IntervalVar objects");
                return;
            }
            auto &var = state<Interval>(item);
            if (!belongs(m, var)) return;
            vars.push_back(m.builder->GetIntervalVarFromProtoIndex(var.index));
        } ZEND_HASH_FOREACH_END();
        m.builder->AddNoOverlap(vars);
    });
}

static Integer *variable(zval *z) {
    if (Z_TYPE_P(z) == IS_OBJECT) {
        if (Z_OBJCE_P(z) == Box<Integer>::ce) return &state<Integer>(z);
        if (Z_OBJCE_P(z) == Box<Boolean>::ce) return &state<Boolean>(z);
    }
    zend_type_error("Expected an IntVar or BoolVar");
    return nullptr;
}

static bool bounded(zend_long n) {
    if (n >= -INT64_MAX / 2 && n <= INT64_MAX / 2) return true;
    zend_value_error("Integer outside supported CP-SAT range");
    return false;
}

static bool expression(Model &m, zval *z, sat::LinearExpr &out) {
    if (Z_TYPE_P(z) == IS_LONG) {
        if (!bounded(Z_LVAL_P(z))) return false;
        out = sat::LinearExpr(Z_LVAL_P(z));
    } else if (Z_TYPE_P(z) == IS_OBJECT && Z_OBJCE_P(z) == Box<Expression>::ce) {
        auto &e = state<Expression>(z);
        if (!belongs(m, e)) return false;
        out = e.expr;
    } else {
        auto *v = variable(z);
        if (!v || !belongs(m, *v)) return false;
        out = sat::LinearExpr(m.builder->GetIntVarFromProtoIndex(v->index));
    }
    return true;
}

static bool paired(HashTable *items, HashTable *numbers) {
    if (zend_array_is_list(items) && zend_array_is_list(numbers) &&
        zend_hash_num_elements(items) == zend_hash_num_elements(numbers)) return true;
    zend_value_error("Expected two lists of the same length");
    return false;
}

static bool numberAt(HashTable *numbers, size_t i, zend_long &value) {
    zval *z = zend_hash_index_find(numbers, i);
    ZVAL_DEREF(z);
    if (Z_TYPE_P(z) != IS_LONG) {
        zend_type_error("Expected integer list entries");
        return false;
    }
    value = Z_LVAL_P(z);
    return bounded(value);
}

static bool validHint(Model &m, Integer &v, zend_long value) {
    if (!belongs(m, v)) return false;
    const auto &domain = m.builder->Proto().variables(v.index).domain();
    for (int i = 0; i + 1 < domain.size(); i += 2) {
        if (domain.Get(i) <= value && value <= domain.Get(i + 1)) return true;
    }
    zend_value_error("Hint outside variable domain");
    return false;
}

static void setHint(Model &m, int index, zend_long value) {
    // CP-SAT rejects repeated indices. Replace the previous value in place.
    auto *hint = m.builder->MutableProto()->mutable_solution_hint();
    auto [pos, inserted] = m.hintPositions.emplace(index, hint->vars_size());
    if (inserted) {
        hint->add_vars(index);
        hint->add_values(value);
    } else {
        hint->set_values(pos->second, value);
    }
}

PHP_METHOD(CpModel, addHint) {
    zval *z;
    zend_long value;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_OBJECT(z)
        Z_PARAM_LONG(value)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    auto *v = variable(z);
    if (!v || !validHint(m, *v, value)) return;
    guarded([&] { setHint(m, v->index, value); });
}

PHP_METHOD(CpModel, addHints) {
    HashTable *vars, *values;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_ARRAY_HT(vars)
        Z_PARAM_ARRAY_HT(values)
    ZEND_PARSE_PARAMETERS_END();
    if (!paired(vars, values)) return;
    auto &m = state<Model>(ZEND_THIS);
    guarded([&] {
        std::vector<std::pair<int, zend_long>> batch;
        batch.reserve(zend_hash_num_elements(vars));
        zval *z;
        ZEND_HASH_FOREACH_VAL(vars, z) {
            ZVAL_DEREF(z);
            auto *v = variable(z);
            zend_long value;
            if (!v || !numberAt(values, batch.size(), value) || !validHint(m, *v, value)) return;
            batch.emplace_back(v->index, value);
        } ZEND_HASH_FOREACH_END();
        for (auto [index, value] : batch) setHint(m, index, value);
    });
}

PHP_METHOD(CpModel, clearHints) {
    ZEND_PARSE_PARAMETERS_NONE();
    auto &m = state<Model>(ZEND_THIS);
    m.builder->ClearHints();
    m.hintPositions.clear();
}

PHP_METHOD(CpModel, linearExpr) {
    HashTable *items, *weights = nullptr;
    zend_long offset = 0;
    ZEND_PARSE_PARAMETERS_START(1, 3)
        Z_PARAM_ARRAY_HT(items)
        Z_PARAM_OPTIONAL
        Z_PARAM_ARRAY_HT(weights)
        Z_PARAM_LONG(offset)
    ZEND_PARSE_PARAMETERS_END();
    if (weights && !zend_hash_num_elements(weights)) weights = nullptr;
    if (!bounded(offset) || (weights && !paired(items, weights))) return;
    auto &m = state<Model>(ZEND_THIS);
    object_init_ex(return_value, Box<Expression>::ce);
    if (EG(exception)) return;
    guarded([&] {
        auto &e = state<Expression>(return_value);
        e.owner = m.owner;
        e.expr = sat::LinearExpr(offset);
        size_t i = 0;
        zval *z;
        ZEND_HASH_FOREACH_VAL(items, z) {
            ZVAL_DEREF(z);
            auto *v = variable(z);
            if (!v || !belongs(m, *v)) return;
            zend_long weight = 1;
            if (weights && !numberAt(weights, i++, weight)) return;
            e.expr += sat::LinearExpr::Term(m.builder->GetIntVarFromProtoIndex(v->index), weight);
        } ZEND_HASH_FOREACH_END();
    });
}

enum class Relation { Equal, LessEqual, GreaterEqual };

static void comparison(INTERNAL_FUNCTION_PARAMETERS, Relation relation) {
    zval *left, *right;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_ZVAL(left)
        Z_PARAM_ZVAL(right)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    object_init_ex(return_value, Box<Conditional>::ce);
    if (EG(exception)) return;
    guarded([&] {
        sat::LinearExpr a, b;
        if (!expression(m, left, a) || !expression(m, right, b)) return;
        auto &builder = *m.builder;
        auto &c = state<Conditional>(return_value);
        c = {m.owner, m.builder, builder.Proto().constraints_size()};
        switch (relation) {
            case Relation::Equal: builder.AddEquality(a, b); break;
            case Relation::LessEqual: builder.AddLessOrEqual(a, b); break;
            case Relation::GreaterEqual: builder.AddGreaterOrEqual(a, b); break;
        }
    });
}

PHP_METHOD(CpModel, addEquality) { comparison(INTERNAL_FUNCTION_PARAM_PASSTHRU, Relation::Equal); }
PHP_METHOD(CpModel, addLessOrEqual) { comparison(INTERNAL_FUNCTION_PARAM_PASSTHRU, Relation::LessEqual); }
PHP_METHOD(CpModel, addGreaterOrEqual) { comparison(INTERNAL_FUNCTION_PARAM_PASSTHRU, Relation::GreaterEqual); }

PHP_METHOD(Constraint, onlyEnforceIf) {
    zval *literal;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_OBJECT_OF_CLASS(literal, Box<Boolean>::ce)
    ZEND_PARSE_PARAMETERS_END();
    auto &c = state<Conditional>(ZEND_THIS);
    auto &b = state<Boolean>(literal);
    auto builder = c.builder.lock();
    if (!builder) {
        zend_throw_error(nullptr, "The constraint model has been released");
        return;
    }
    if (c.owner != b.owner) {
        zend_value_error("Literal belongs to a different CpModel");
        return;
    }
    guarded([&] {
        builder->MutableProto()->mutable_constraints(c.index)->add_enforcement_literal(b.index);
    });
}

static void objective(INTERNAL_FUNCTION_PARAMETERS, bool maximize) {
    zval *z;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ZVAL(z)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    guarded([&] {
        sat::LinearExpr expr;
        if (!expression(m, z, expr)) return;
        if (maximize) m.builder->Maximize(expr);
        else m.builder->Minimize(expr);
    });
}

PHP_METHOD(CpModel, minimize) { objective(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_METHOD(CpModel, maximize) { objective(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }

PHP_METHOD(CpModel, addExactlyOne) {
    HashTable *items;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ARRAY_HT(items)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    guarded([&] {
        std::vector<sat::BoolVar> literals;
        zval *z;
        ZEND_HASH_FOREACH_VAL(items, z) {
            ZVAL_DEREF(z);
            if (Z_TYPE_P(z) != IS_OBJECT || Z_OBJCE_P(z) != Box<Boolean>::ce) {
                zend_type_error("Expected BoolVar entries");
                return;
            }
            auto &b = state<Boolean>(z);
            if (!belongs(m, b)) return;
            literals.push_back(m.builder->GetBoolVarFromProtoIndex(b.index));
        } ZEND_HASH_FOREACH_END();
        m.builder->AddExactlyOne(literals);
    });
}

PHP_METHOD(CpModel, addMaxEquality) {
    zval *target;
    HashTable *items;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_OBJECT_OF_CLASS(target, Box<Integer>::ce)
        Z_PARAM_ARRAY_HT(items)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    auto &t = state<Integer>(target);
    if (!belongs(m, t)) return;
    if (!zend_hash_num_elements(items)) {
        zend_value_error("Maximum needs at least one expression");
        return;
    }
    guarded([&] {
        std::vector<sat::LinearExpr> values;
        zval *z;
        ZEND_HASH_FOREACH_VAL(items, z) {
            ZVAL_DEREF(z);
            if (!expression(m, z, values.emplace_back())) return;
        } ZEND_HASH_FOREACH_END();
        m.builder->AddMaxEquality(m.builder->GetIntVarFromProtoIndex(t.index), values);
    });
}

PHP_METHOD(CpModel, addCumulative) {
    HashTable *items, *demands;
    zend_long capacity;
    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_ARRAY_HT(items)
        Z_PARAM_ARRAY_HT(demands)
        Z_PARAM_LONG(capacity)
    ZEND_PARSE_PARAMETERS_END();
    if (!paired(items, demands) || !bounded(capacity)) return;
    if (capacity < 0) {
        zend_value_error("Capacity cannot be negative");
        return;
    }
    auto &m = state<Model>(ZEND_THIS);
    guarded([&] {
        // Validate every pair before mutating the model.
        std::vector<std::pair<sat::IntervalVar, zend_long>> pairs;
        zval *z;
        ZEND_HASH_FOREACH_VAL(items, z) {
            ZVAL_DEREF(z);
            if (Z_TYPE_P(z) != IS_OBJECT || Z_OBJCE_P(z) != Box<Interval>::ce) {
                zend_type_error("Expected IntervalVar entries");
                return;
            }
            auto &v = state<Interval>(z);
            zend_long demand;
            if (!belongs(m, v) || !numberAt(demands, pairs.size(), demand)) return;
            if (demand < 0) {
                zend_value_error("Demand cannot be negative");
                return;
            }
            pairs.emplace_back(m.builder->GetIntervalVarFromProtoIndex(v.index), demand);
        } ZEND_HASH_FOREACH_END();
        auto constraint = m.builder->AddCumulative(capacity);
        for (auto &[interval, demand] : pairs) constraint.AddDemand(interval, demand);
    });
}

PHP_METHOD(CpSolver, setTimeLimit) {
    double seconds;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_DOUBLE(seconds)
    ZEND_PARSE_PARAMETERS_END();
    if (!std::isfinite(seconds) || seconds <= 0) {
        zend_value_error("Time limit must be finite and positive");
        return;
    }
    state<Solver>(ZEND_THIS).params.set_max_time_in_seconds(seconds);
}

PHP_METHOD(CpSolver, setNumWorkers) {
    zend_long workers;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_LONG(workers)
    ZEND_PARSE_PARAMETERS_END();
    // Match CP-SAT 9.15 parameters_validation.cc. Zero selects automatic sizing.
    if (workers < 0 || workers > 10'000) {
        zend_value_error("Worker count must be between 0 and 10000");
        return;
    }
    state<Solver>(ZEND_THIS).params.set_num_workers(static_cast<int>(workers));
}

PHP_METHOD(CpSolver, setRandomSeed) {
    zend_long seed;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_LONG(seed)
    ZEND_PARSE_PARAMETERS_END();
    if (seed < INT32_MIN || seed > INT32_MAX) {
        zend_value_error("Random seed must fit a signed 32-bit integer");
        return;
    }
    state<Solver>(ZEND_THIS).params.set_random_seed(static_cast<int32_t>(seed));
}

PHP_METHOD(CpSolver, setRelativeGapLimit) {
    double limit;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_DOUBLE(limit)
    ZEND_PARSE_PARAMETERS_END();
    if (!std::isfinite(limit) || limit < 0) {
        zend_value_error("Relative gap limit must be finite and non-negative");
        return;
    }
    state<Solver>(ZEND_THIS).params.set_relative_gap_limit(limit);
}

PHP_METHOD(CpSolver, setMaxDeterministicTime) {
    double limit;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_DOUBLE(limit)
    ZEND_PARSE_PARAMETERS_END();
    if (!std::isfinite(limit) || limit <= 0) {
        zend_value_error("Deterministic time limit must be finite and positive");
        return;
    }
    state<Solver>(ZEND_THIS).params.set_max_deterministic_time(limit);
}

PHP_METHOD(CpSolver, stopSearch) {
    ZEND_PARSE_PARAMETERS_NONE();
    auto &solver = state<Solver>(ZEND_THIS);
    if (solver.observing) solver.stop = true;
}

PHP_METHOD(CpSolver, solve) {
    zval *model;
    zend_fcall_info callback{};
    zend_fcall_info_cache cache{};
    ZEND_PARSE_PARAMETERS_START(1, 2)
        Z_PARAM_OBJECT_OF_CLASS(model, Box<Model>::ce)
        Z_PARAM_OPTIONAL
        Z_PARAM_FUNC_OR_NULL(callback, cache)
    ZEND_PARSE_PARAMETERS_END();
    auto &solver = state<Solver>(ZEND_THIS);
    if (solver.observing) {
        zend_throw_error(nullptr, "Cannot re-enter an active solver");
        return;
    }
    if (callback.size && solver.params.num_workers() != 1) {
        zend_value_error("Solution callbacks require exactly one worker");
        return;
    }
    auto &m = state<Model>(model);
    object_init_ex(return_value, Box<Result>::ce);
    if (EG(exception)) return;
    guarded([&] {
        auto &result = state<Result>(return_value);
        result.owner = m.owner;
        result.hasObjective = m.builder->Proto().has_objective();
        if (!callback.size) {
            result.response = sat::SolveWithParameters(m.builder->Build(), solver.params);
            return;
        }
        // User code may modify the model during the callback.
        const auto snapshot = m.builder->Build();
        const auto caller = std::this_thread::get_id();
        std::atomic<bool> wrongThread{false};
        sat::Model search;
        search.Add(sat::NewSatParameters(solver.params));
        solver.stop = false;
        search.Add(sat::NewFeasibleSolutionObserver([&](const sat::CpSolverResponse &solution) {
            if (std::this_thread::get_id() != caller) {
                wrongThread = true;
                sat::StopSearch(&search);
                return;
            }
            if (solver.stop || EG(exception)) return;
            zval arg, retval;
            ZVAL_UNDEF(&retval);
            object_init_ex(&arg, Box<Result>::ce);
            if (!EG(exception)) {
                state<Result>(&arg) = {result.owner, solution, result.hasObjective};
                callback.retval = &retval;
                callback.params = &arg;
                callback.param_count = 1;
                zend_call_function(&callback, &cache);
            }
            zval_ptr_dtor(&retval);
            zval_ptr_dtor(&arg);
            if (solver.stop || EG(exception)) sat::StopSearch(&search);
        }));
        solver.observing = true;
        result.response = sat::SolveCpModel(snapshot, &search);
        if (wrongThread) zend_throw_error(nullptr, "Cannot invoke PHP on a solver thread");
    });
    solver.observing = false;
}

PHP_METHOD(CpSolverResponse, deterministicTime) {
    ZEND_PARSE_PARAMETERS_NONE();
    RETURN_DOUBLE(state<Result>(ZEND_THIS).response.deterministic_time());
}

PHP_METHOD(CpSolverResponse, status) {
    ZEND_PARSE_PARAMETERS_NONE();
    switch (state<Result>(ZEND_THIS).response.status()) {
        case sat::CpSolverStatus::OPTIMAL: RETURN_STRING("OPTIMAL");
        case sat::CpSolverStatus::FEASIBLE: RETURN_STRING("FEASIBLE");
        case sat::CpSolverStatus::INFEASIBLE: RETURN_STRING("INFEASIBLE");
        case sat::CpSolverStatus::MODEL_INVALID: RETURN_STRING("MODEL_INVALID");
        default: RETURN_STRING("UNKNOWN");
    }
}

PHP_METHOD(CpSolverResponse, hasSolution) {
    ZEND_PARSE_PARAMETERS_NONE();
    RETURN_BOOL(state<Result>(ZEND_THIS).feasible());
}

PHP_METHOD(CpSolverResponse, objectiveValue) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    if (!r.hasObjective || !r.feasible()) RETURN_NULL();
    const double value = r.response.objective_value();
    RETURN_DOUBLE(value == 0 ? 0.0 : value);
}

PHP_METHOD(CpSolverResponse, bestObjectiveBound) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    if (!r.hasObjective || !r.feasible()) RETURN_NULL();
    const double bound = r.response.best_objective_bound();
    RETURN_DOUBLE(bound == 0 ? 0.0 : bound);
}

PHP_METHOD(CpSolverResponse, absoluteGap) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    if (!r.hasObjective || !r.feasible()) RETURN_NULL();
    RETURN_DOUBLE(std::abs(r.response.objective_value() - r.response.best_objective_bound()));
}

PHP_METHOD(CpSolverResponse, relativeGap) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    if (!r.hasObjective || !r.feasible()) RETURN_NULL();
    const double value = r.response.objective_value();
    RETURN_DOUBLE(std::abs(value - r.response.best_objective_bound()) / std::max(1.0, std::abs(value)));
}

PHP_METHOD(CpSolverResponse, wallTime) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    RETURN_DOUBLE(r.response.wall_time());
}

PHP_METHOD(CpSolverResponse, numBranches) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    RETURN_LONG(r.response.num_branches());
}

PHP_METHOD(CpSolverResponse, numConflicts) {
    ZEND_PARSE_PARAMETERS_NONE();
    const auto &r = state<Result>(ZEND_THIS);
    RETURN_LONG(r.response.num_conflicts());
}

static Integer *solutionVariable(Result &r, zval *z) {
    auto *v = variable(z);
    if (!v) return nullptr;
    if (!r.feasible()) {
        zend_throw_error(nullptr, "No feasible solution available");
        return nullptr;
    }
    if (r.owner != v->owner || v->index < 0 || v->index >= r.response.solution_size()) {
        zend_value_error("Variable was not part of this solve");
        return nullptr;
    }
    return v;
}

PHP_METHOD(CpSolverResponse, value) {
    zval *var;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_OBJECT(var)
    ZEND_PARSE_PARAMETERS_END();
    auto &r = state<Result>(ZEND_THIS);
    auto *v = solutionVariable(r, var);
    if (!v) return;
    RETURN_LONG(r.response.solution(v->index));
}

PHP_METHOD(CpSolverResponse, values) {
    HashTable *vars;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ARRAY_HT(vars)
    ZEND_PARSE_PARAMETERS_END();
    auto &r = state<Result>(ZEND_THIS);
    array_init_size(return_value, zend_hash_num_elements(vars));
    zval *z;
    ZEND_HASH_FOREACH_VAL(vars, z) {
        ZVAL_DEREF(z);
        auto *v = solutionVariable(r, z);
        if (!v) return;
        add_next_index_long(return_value, r.response.solution(v->index));
    } ZEND_HASH_FOREACH_END();
}

const zend_function_entry modelMethods[] = {
    PHP_ME(CpModel, addHint, hintArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addHints, hintsArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, clearHints, voidArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, newBoolVar, boolArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, newOptionalIntervalVar, optionalArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, linearExpr, exprArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addExactlyOne, oneArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addEquality, orderArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addLessOrEqual, orderArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addMaxEquality, maxArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, maximize, objectiveArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addCumulative, capacityArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, newIntVar, intArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, newIntervalVar, intervalArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addNoOverlap, noOverlapArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addGreaterOrEqual, orderArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, minimize, objectiveArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};
const zend_function_entry solverMethods[] = {
    PHP_ME(CpSolver, setTimeLimit, limitArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, setNumWorkers, workersArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, setRandomSeed, seedArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, setRelativeGapLimit, gapArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, setMaxDeterministicTime, deterministicArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, stopSearch, voidArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, solve, solveArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};
const zend_function_entry handleMethods[] = {
    PHP_ME(Handle, __construct, noArgs, ZEND_ACC_PRIVATE)
    PHP_FE_END
};
const zend_function_entry constraintMethods[] = {
    PHP_ME(Handle, __construct, noArgs, ZEND_ACC_PRIVATE)
    PHP_ME(Constraint, onlyEnforceIf, enforceArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};
const zend_function_entry resultMethods[] = {
    PHP_ME(Handle, __construct, noArgs, ZEND_ACC_PRIVATE)
    PHP_ME(CpSolverResponse, status, statusArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, hasSolution, feasibleArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, objectiveValue, metricArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, bestObjectiveBound, metricArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, absoluteGap, metricArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, relativeGap, metricArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, wallTime, timeArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, numBranches, countArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, numConflicts, countArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, deterministicTime, timeArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, values, valuesArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, value, valueArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};

PHP_MINIT_FUNCTION(ortools) {
    Box<Boolean>::registerClass("OrTools\\BoolVar", handleMethods);
    Box<Expression>::registerClass("OrTools\\LinearExpr", handleMethods);
    Box<Conditional>::registerClass("OrTools\\Constraint", constraintMethods);
    Box<Model>::registerClass("OrTools\\CpModel", modelMethods);
    Box<Integer>::registerClass("OrTools\\IntVar", handleMethods);
    Box<Interval>::registerClass("OrTools\\IntervalVar", handleMethods);
    Box<Solver>::registerClass("OrTools\\CpSolver", solverMethods);
    Box<Result>::registerClass("OrTools\\CpSolverResponse", resultMethods);
    return SUCCESS;
}

PHP_MINFO_FUNCTION(ortools) {
    php_info_print_table_start();
    php_info_print_table_row(2, "OR-Tools CP-SAT", "enabled");
    php_info_print_table_end();
}
} // namespace

extern "C" {
zend_module_entry ortools_module_entry = {
    STANDARD_MODULE_HEADER,
    "ortools", nullptr, PHP_MINIT(ortools), nullptr, nullptr, nullptr, PHP_MINFO(ortools),
    "0.5.0", STANDARD_MODULE_PROPERTIES
};
#ifdef COMPILE_DL_ORTOOLS
ZEND_GET_MODULE(ortools)
#endif
}
