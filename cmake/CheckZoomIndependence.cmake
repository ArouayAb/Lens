# Zoom is engine-agnostic (decision: Zoom as its own module): no file under zoom/ includes the engine or anything of Lens. Run as a CTest test (see tests/CMakeLists.txt):
#   cmake -DSOURCE_DIR=<repository> -P cmake/CheckZoomIndependence.cmake
# Allowed: its own files ("zoom/..."), the standard library, the system and nlohmann/json. Refused: "engine/", "rhi/", "platform/", "util/", "backends/", "lens/" and <lens/...>.
cmake_minimum_required(VERSION 3.25)

if(NOT SOURCE_DIR)
    message(FATAL_ERROR "SOURCE_DIR is not set")
endif()

set(problems "")
file(GLOB_RECURSE files RELATIVE ${SOURCE_DIR} ${SOURCE_DIR}/zoom/*.cpp ${SOURCE_DIR}/zoom/*.hpp ${SOURCE_DIR}/zoom/*.h)
foreach(file ${files})
    file(STRINGS ${SOURCE_DIR}/${file} includes REGEX "^[ \t]*#[ \t]*include[ \t]+[<\"](engine|rhi|platform|util|backends|lens)/")
    foreach(include ${includes})
        string(STRIP "${include}" include)
        list(APPEND problems "${file}: ${include}")
    endforeach()
endforeach()

if(problems)
    list(JOIN problems "\n    " text)
    message(FATAL_ERROR "Zoom must not include the engine (it is used through an adapter, never the other way round):\n\n    ${text}\n")
endif()
