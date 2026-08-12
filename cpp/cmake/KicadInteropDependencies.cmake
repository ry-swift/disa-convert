include_guard(GLOBAL)

option(KICAD_INTEROP_CPP_FETCH_DEPS "Fetch pinned production dependencies when local packages are unavailable." OFF)

function(kicad_interop_configure_production_deps)
  if(MSVC AND NOT BUILD_SHARED_LIBS)
    set(PUGIXML_STATIC_CRT ON CACHE BOOL "Use the static MSVC runtime for pugixml." FORCE)
  endif()

  find_package(nlohmann_json 3.12.0 CONFIG QUIET)
  find_package(pugixml 1.15 CONFIG QUIET)

  if(NOT TARGET pugixml::pugixml AND TARGET pugixml)
    add_library(pugixml::pugixml ALIAS pugixml)
  endif()

  if(TARGET nlohmann_json::nlohmann_json AND TARGET pugixml::pugixml)
    if(NOT BUILD_SHARED_LIBS AND TARGET pugixml::shared AND NOT TARGET pugixml::static)
      message(FATAL_ERROR "BUILD_SHARED_LIBS=OFF requires a static pugixml package.")
    endif()
    if(NOT BUILD_SHARED_LIBS AND TARGET pugixml::static)
      set(KICAD_INTEROP_CPP_PUGIXML_TARGET pugixml::static PARENT_SCOPE)
    else()
      set(KICAD_INTEROP_CPP_PUGIXML_TARGET pugixml::pugixml PARENT_SCOPE)
    endif()
    return()
  endif()

  if(NOT KICAD_INTEROP_CPP_FETCH_DEPS)
    message(FATAL_ERROR
      "Required C++ production dependencies were not found. "
      "Install nlohmann_json 3.12.0 and pugixml 1.15, or configure with "
      "-DKICAD_INTEROP_CPP_FETCH_DEPS=ON to fetch the pinned releases.")
  endif()

  include(FetchContent)

  if(NOT TARGET nlohmann_json::nlohmann_json)
    FetchContent_Declare(
      nlohmann_json
      GIT_REPOSITORY https://github.com/nlohmann/json.git
      GIT_TAG v3.12.0)
    FetchContent_MakeAvailable(nlohmann_json)
  endif()

  if(NOT TARGET pugixml::pugixml)
    FetchContent_Declare(
      pugixml
      GIT_REPOSITORY https://github.com/zeux/pugixml.git
      GIT_TAG v1.15)
    FetchContent_MakeAvailable(pugixml)
  endif()

  if(NOT TARGET pugixml::pugixml AND TARGET pugixml)
    add_library(pugixml::pugixml ALIAS pugixml)
  endif()

  if(NOT TARGET nlohmann_json::nlohmann_json OR NOT TARGET pugixml::pugixml)
    message(FATAL_ERROR "Pinned production dependency targets were not created by FetchContent.")
  endif()
  if(NOT BUILD_SHARED_LIBS AND TARGET pugixml::static)
    set(KICAD_INTEROP_CPP_PUGIXML_TARGET pugixml::static PARENT_SCOPE)
  else()
    set(KICAD_INTEROP_CPP_PUGIXML_TARGET pugixml::pugixml PARENT_SCOPE)
  endif()
endfunction()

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
  set(gtest_force_shared_crt OFF CACHE BOOL "Match the project's static MSVC runtime." FORCE)
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG 5376968f6948923e2411081fd9372e71a59d8e77)
  FetchContent_MakeAvailable(googletest)
endfunction()
