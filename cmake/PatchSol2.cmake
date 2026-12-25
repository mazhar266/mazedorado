# Run in the sol2 source directory after the download.
#
# sol2 3.5.0 does not compile with Clang 18 when a usertype has a plain member
# variable: Clang rejects taking the address of a function template whose noexcept
# depends on a class template parameter. The noexcept is not needed, so remove it.
# GCC then checks the bodies of the two operator() functions early and finds their
# missing template arguments, so add those.
set(file include/sol/function_types_stateless.hpp)
file(READ "${file}" text)
set(condition "noexcept(std::is_nothrow_copy_assignable_v<T>) {")
string(REGEX REPLACE "(operator\\(\\)\\(lua_State\\* L\\)) noexcept\\(std::is_nothrow_copy_assignable_v<T>\\) {([ \t\r\n]*)return call\\(L\\);"
    "\\1 {\\2return call<false, false>(L);" text "${text}")
string(REPLACE "${condition}" "{" text "${text}")
file(WRITE "${file}" "${text}")
