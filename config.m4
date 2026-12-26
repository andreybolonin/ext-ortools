PHP_ARG_WITH([ortools], [for OR-Tools CP-SAT],
  [AS_HELP_STRING([--with-ortools=PREFIX], [OR-Tools C++ SDK prefix])], [yes])

if test "$PHP_ORTOOLS" != "no"; then
  PHP_REQUIRE_CXX()
  AC_ARG_VAR([ORTOOLS_ROOT], [OR-Tools C++ SDK prefix])
  AC_MSG_CHECKING([for the OR-Tools C++ SDK])
  AS_IF([test "$PHP_ORTOOLS" = "yes"], [
    PHP_ORTOOLS="$ORTOOLS_ROOT"
    AS_IF([test -z "$PHP_ORTOOLS"], [
      ortools_brew=""
      AS_IF([command -v brew >/dev/null 2>&1], [
        ortools_brew=$(brew --prefix or-tools 2>/dev/null || true)
      ])
      for prefix_dir in "$ortools_brew" /usr/local /usr /opt/ortools; do
        if test -n "$prefix_dir" && test -f "$prefix_dir/include/ortools/sat/cp_model.h"; then
          PHP_ORTOOLS="$prefix_dir"
          break
        fi
      done
    ])
  ])
  AC_MSG_RESULT([$PHP_ORTOOLS])
  AS_IF([test ! -f "$PHP_ORTOOLS/include/ortools/sat/cp_model.h"],
    [AC_MSG_ERROR([OR-Tools C++ SDK not found. Set ORTOOLS_ROOT or pass --with-ortools=PREFIX.])])
  PHP_ADD_INCLUDE([$PHP_ORTOOLS/include])
  PHP_ADD_LIBRARY_WITH_PATH([ortools], [$PHP_ORTOOLS/lib], [ORTOOLS_SHARED_LIBADD])
  ortools_protobuf="$PHP_ORTOOLS"
  AS_IF([test ! -f "$PHP_ORTOOLS/include/google/protobuf/message.h" && command -v brew >/dev/null 2>&1], [
    ortools_protobuf=$(brew --prefix protobuf)
    PHP_ADD_INCLUDE([$ortools_protobuf/include])
    PHP_ADD_INCLUDE([$(brew --prefix abseil)/include])
  ])
  PHP_ADD_LIBRARY_WITH_PATH([protobuf], [$ortools_protobuf/lib], [ORTOOLS_SHARED_LIBADD])
  PHP_SUBST([ORTOOLS_SHARED_LIBADD])
  PHP_NEW_EXTENSION([ortools], [ortools.cpp], [$ext_shared],, [-std=c++17 -DOR_PROTO_DLL=], [yes])
fi
