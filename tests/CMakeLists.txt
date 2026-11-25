FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(doctest)

# GLM is only a reference for checking our own math (see math_tests.cpp). Nothing else uses it.
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(glm)

# Most tests need neither a GPU nor a window: the engine runs against the null backend.
# gpu_tests.cpp is the exception: it renders headlessly with Vulkan and skips itself when there is no GPU.
add_executable(lens_tests engine_tests.cpp scene_tests.cpp script_tests.cpp platform_tests.cpp gpu_tests.cpp)
target_link_libraries(lens_tests PRIVATE Lens::engine Lens::platform Lens::backends Lens::rhi_null doctest::doctest)
lens_enable_warnings(lens_tests)
add_test(NAME lens_tests COMMAND lens_tests)

# Our own math types, checked against GLM. Needs only the core library (headers).
add_executable(lens_math_tests math_tests.cpp)
target_link_libraries(lens_math_tests PRIVATE Lens::core glm::glm doctest::doctest)
lens_enable_warnings(lens_math_tests)
add_test(NAME lens_math_tests COMMAND lens_math_tests)

# Every header of the core library must compile on its own (one that only works after another header was included is a
# bug), and must not need anything but the standard library: each is compiled in a file of its own that links only
# Lens::core. A header that pulls in GLM, a graphics API or a window library fails to build here.
file(GLOB LENS_CORE_HEADERS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/include/lens/core/*.hpp")
set(LENS_CORE_HEADER_CHECKS "")
foreach(header ${LENS_CORE_HEADERS})
    get_filename_component(header_name ${header} NAME_WE)
    set(check_file ${CMAKE_CURRENT_BINARY_DIR}/header_checks/check_${header_name}.cpp)
    file(GENERATE OUTPUT ${check_file} CONTENT "#include <lens/core/${header_name}.hpp>\n")
    list(APPEND LENS_CORE_HEADER_CHECKS ${check_file})
endforeach()
add_library(lens_core_header_checks OBJECT ${LENS_CORE_HEADER_CHECKS})
set_source_files_properties(${LENS_CORE_HEADER_CHECKS} PROPERTIES GENERATED TRUE)
target_link_libraries(lens_core_header_checks PRIVATE Lens::core)
lens_enable_warnings(lens_core_header_checks)
