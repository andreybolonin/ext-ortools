PHP_ARG_WITH([ortools], [for OR-Tools CP-SAT],
  [AS_HELP_STRING([--with-ortools=PREFIX], [OR-Tools C++ SDK prefix])], [no])

if test "$PHP_ORTOOLS" != "no"; then
  PHP_REQUIRE_CXX()
  AS_IF([test "$PHP_ORTOOLS" = "yes"], [PHP_ORTOOLS=/usr/local])
  AS_IF([test ! -f "$PHP_ORTOOLS/include/ortools/sat/cp_model.h"],
    [AC_MSG_ERROR([Expected the OR-Tools C++ SDK under $PHP_ORTOOLS])])
  PHP_ADD_INCLUDE([$PHP_ORTOOLS/include])
  PHP_ADD_LIBRARY_WITH_PATH([ortools], [$PHP_ORTOOLS/lib], [ORTOOLS_SHARED_LIBADD])
  PHP_ADD_LIBRARY_WITH_PATH([protobuf], [$PHP_ORTOOLS/lib], [ORTOOLS_SHARED_LIBADD])
  PHP_SUBST([ORTOOLS_SHARED_LIBADD])
  PHP_NEW_EXTENSION([ortools], [ortools.cpp], [$ext_shared],, [-std=c++17 -DOR_PROTO_DLL=], [yes])
fi
