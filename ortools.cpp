#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>
#include "ortools/sat/cp_model.h"
#include "ortools/sat/cp_model_solver.h"

extern "C" {
#include "php.h"
#include "ext/standard/info.h"
#include "Zend/zend_exceptions.h"
}

#if PHP_VERSION_ID < 80300 || SIZEOF_ZEND_LONG != 8
#error "ortools requires 64-bit PHP 8.3 or later"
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
    sat::CpModelBuilder builder;
};
struct Integer { Token owner; int index = -1; };
struct Interval { Token owner; int index = -1; };
struct Solver { double seconds = 30.0; };
struct Result {
    Token owner;
    sat::CpSolverResponse response;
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
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(orderArgs, 0, 2, IS_VOID, 0)
    ZEND_ARG_OBJ_INFO(0, left, OrTools\\IntVar, 0)
    ZEND_ARG_OBJ_INFO(0, right, OrTools\\IntVar, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(objectiveArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_OBJ_INFO(0, variable, OrTools\\IntVar, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(limitArgs, 0, 1, IS_VOID, 0)
    ZEND_ARG_TYPE_INFO(0, seconds, IS_DOUBLE, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(solveArgs, 0, 1, OrTools\\CpSolverResponse, 0)
    ZEND_ARG_OBJ_INFO(0, model, OrTools\\CpModel, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(statusArgs, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(feasibleArgs, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(valueArgs, 0, 1, IS_LONG, 0)
    ZEND_ARG_OBJ_INFO(0, variable, OrTools\\IntVar, 0)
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
        state<Integer>(return_value) = {m.owner, m.builder.NewIntVar(Domain(lo, hi)).index()};
    });
}

PHP_METHOD(CpModel, newIntervalVar) {
    zval *start, *end;
    zend_long duration;
    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_OBJECT_OF_CLASS(start, Box<Integer>::ce)
        Z_PARAM_LONG(duration)
        Z_PARAM_OBJECT_OF_CLASS(end, Box<Integer>::ce)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    auto &a = state<Integer>(start);
    auto &b = state<Integer>(end);
    if (!belongs(m, a) || !belongs(m, b)) return;
    if (duration < 0 || duration > INT64_MAX / 2) {
        zend_value_error("Duration must be between 0 and 2^62 - 1");
        return;
    }
    object_init_ex(return_value, Box<Interval>::ce);
    if (EG(exception)) return;
    guarded([&] {
        auto interval = m.builder.NewIntervalVar(m.builder.GetIntVarFromProtoIndex(a.index),
            duration, m.builder.GetIntVarFromProtoIndex(b.index));
        state<Interval>(return_value) = {m.owner, interval.index()};
    });
}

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
            vars.push_back(m.builder.GetIntervalVarFromProtoIndex(var.index));
        } ZEND_HASH_FOREACH_END();
        m.builder.AddNoOverlap(vars);
    });
}

PHP_METHOD(CpModel, addGreaterOrEqual) {
    zval *left, *right;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_OBJECT_OF_CLASS(left, Box<Integer>::ce)
        Z_PARAM_OBJECT_OF_CLASS(right, Box<Integer>::ce)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    auto &a = state<Integer>(left);
    auto &b = state<Integer>(right);
    if (!belongs(m, a) || !belongs(m, b)) return;
    guarded([&] {
        m.builder.AddGreaterOrEqual(m.builder.GetIntVarFromProtoIndex(a.index),
                                    m.builder.GetIntVarFromProtoIndex(b.index));
    });
}

PHP_METHOD(CpModel, minimize) {
    zval *var;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_OBJECT_OF_CLASS(var, Box<Integer>::ce)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(ZEND_THIS);
    auto &v = state<Integer>(var);
    if (!belongs(m, v)) return;
    guarded([&] { m.builder.Minimize(sat::LinearExpr(m.builder.GetIntVarFromProtoIndex(v.index))); });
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
    state<Solver>(ZEND_THIS).seconds = seconds;
}

PHP_METHOD(CpSolver, solve) {
    zval *model;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_OBJECT_OF_CLASS(model, Box<Model>::ce)
    ZEND_PARSE_PARAMETERS_END();
    auto &m = state<Model>(model);
    object_init_ex(return_value, Box<Result>::ce);
    if (EG(exception)) return;
    guarded([&] {
        sat::SatParameters params;
        params.set_max_time_in_seconds(state<Solver>(ZEND_THIS).seconds);
        params.set_num_workers(1);
        auto &result = state<Result>(return_value);
        result.owner = m.owner;
        result.response = sat::SolveWithParameters(m.builder.Build(), params);
    });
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

PHP_METHOD(CpSolverResponse, value) {
    zval *var;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_OBJECT_OF_CLASS(var, Box<Integer>::ce)
    ZEND_PARSE_PARAMETERS_END();
    auto &r = state<Result>(ZEND_THIS);
    auto &v = state<Integer>(var);
    if (!r.feasible()) {
        zend_throw_error(nullptr, "No feasible solution available");
        return;
    }
    if (r.owner != v.owner || v.index < 0 || v.index >= r.response.solution_size()) {
        zend_value_error("Variable was not part of this solve");
        return;
    }
    RETURN_LONG(r.response.solution(v.index));
}

const zend_function_entry modelMethods[] = {
    PHP_ME(CpModel, newIntVar, intArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, newIntervalVar, intervalArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addNoOverlap, noOverlapArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, addGreaterOrEqual, orderArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpModel, minimize, objectiveArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};
const zend_function_entry solverMethods[] = {
    PHP_ME(CpSolver, setTimeLimit, limitArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolver, solve, solveArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};
const zend_function_entry handleMethods[] = {
    PHP_ME(Handle, __construct, noArgs, ZEND_ACC_PRIVATE)
    PHP_FE_END
};
const zend_function_entry resultMethods[] = {
    PHP_ME(Handle, __construct, noArgs, ZEND_ACC_PRIVATE)
    PHP_ME(CpSolverResponse, status, statusArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, hasSolution, feasibleArgs, ZEND_ACC_PUBLIC)
    PHP_ME(CpSolverResponse, value, valueArgs, ZEND_ACC_PUBLIC)
    PHP_FE_END
};

PHP_MINIT_FUNCTION(ortools) {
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
    "0.1.0-dev", STANDARD_MODULE_PROPERTIES
};
#ifdef COMPILE_DL_ORTOOLS
ZEND_GET_MODULE(ortools)
#endif
}
