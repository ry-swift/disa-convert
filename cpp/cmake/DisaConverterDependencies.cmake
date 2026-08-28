include_guard(GLOBAL)

option(DISA_CONVERTER_CPP_FETCH_DEPS "Fetch pinned production dependencies when local packages are unavailable." OFF)

function(disa_converter_configure_production_deps)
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
      set(DISA_CONVERTER_CPP_PUGIXML_TARGET pugixml::static PARENT_SCOPE)
    else()
      set(DISA_CONVERTER_CPP_PUGIXML_TARGET pugixml::pugixml PARENT_SCOPE)
    endif()
    return()
  endif()

  if(NOT DISA_CONVERTER_CPP_FETCH_DEPS)
    message(FATAL_ERROR
      "Required C++ production dependencies were not found. "
      "Install nlohmann_json 3.12.0 and pugixml 1.15, or configure with "
      "-DDISA_CONVERTER_CPP_FETCH_DEPS=ON to fetch the pinned releases.")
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
    set(DISA_CONVERTER_CPP_PUGIXML_TARGET pugixml::static PARENT_SCOPE)
  else()
    set(DISA_CONVERTER_CPP_PUGIXML_TARGET pugixml::pugixml PARENT_SCOPE)
  endif()
endfunction()
