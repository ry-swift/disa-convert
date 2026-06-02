include_guard(GLOBAL)

function(kicad_interop_configure_gtest)
  find_package(GTest CONFIG QUIET)
  if(TARGET GTest::gtest_main)
    return()
  endif()

  if(NOT KICAD_INTEROP_CPP_FETCH_GTEST)
    message(STATUS "GoogleTest not found; using the offline CTest fallback. Set KICAD_INTEROP_CPP_FETCH_GTEST=ON to fetch GoogleTest.")
    return()
  endif()

  include(FetchContent)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG 5376968f6948923e2411081fd9372e71a59d8e77)
  FetchContent_MakeAvailable(googletest)
endfunction()

