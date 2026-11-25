# Installs Lens into a temporary folder, builds a small program against the installed package, and runs it.
# cmake -DBUILD_DIR=<build> -DCONSUMER_DIR=<tests/e2e/consumer> -DWORK_DIR=<scratch> [-DLOADER_DIR=<folder of the Vulkan loader>] [-DCONFIG=<Debug|Release>] -P InstallAndUse.cmake
foreach(variable BUILD_DIR CONSUMER_DIR WORK_DIR)
    if(NOT ${variable})
        message(FATAL_ERROR "${variable} is not set")
    endif()
endforeach()

file(REMOVE_RECURSE ${WORK_DIR})
set(prefix ${WORK_DIR}/install)
set(consumer_build ${WORK_DIR}/consumer)

set(config_arguments "")
if(CONFIG)
    set(config_arguments --config ${CONFIG})
endif()

function(run description)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${description} failed (${result}):\n${output}\n${error}")
    endif()
    set(last_output "${output}" PARENT_SCOPE)
endfunction()

run("installing Lens" ${CMAKE_COMMAND} --install ${BUILD_DIR} --prefix ${prefix} ${config_arguments})
if(NOT EXISTS ${prefix}/include/lens/lens.hpp)
    message(FATAL_ERROR "the public headers were not installed")
endif()

run("configuring the program that uses Lens" ${CMAKE_COMMAND} -S ${CONSUMER_DIR} -B ${consumer_build} -G Ninja
    -DCMAKE_PREFIX_PATH=${prefix} -DCMAKE_BUILD_TYPE=Release)
run("building the program that uses Lens" ${CMAKE_COMMAND} --build ${consumer_build})

# Where the system keeps the Vulkan loader: the installed library finds it there on a user's machine, and here it is said explicitly.
if(LOADER_DIR)
    set(ENV{DYLD_LIBRARY_PATH} "${LOADER_DIR}")
    set(ENV{LD_LIBRARY_PATH} "${LOADER_DIR}")
    set(ENV{PATH} "${LOADER_DIR};$ENV{PATH}")
endif()

find_program(consumer NAMES consumer PATHS ${consumer_build} NO_DEFAULT_PATH)
if(NOT consumer)
    message(FATAL_ERROR "the program that uses Lens was not built")
endif()
run("running the program that uses Lens" ${consumer})
if(NOT last_output MATCHES "consumer ok")
    message(FATAL_ERROR "the program did not say it worked:\n${last_output}")
endif()
message(STATUS "${last_output}")
