# A test of the layer-order check itself, run with cmake -P: small trees in a scratch folder, and what cmake/CheckLayerOrder.cmake must say of each.
#   cmake -DSOURCE_DIR=<repository> -DWORK_DIR=<an empty scratch folder> -P cmake/TestLayerOrderCheck.cmake
cmake_minimum_required(VERSION 3.25)

if(NOT SOURCE_DIR OR NOT WORK_DIR)
    message(FATAL_ERROR "SOURCE_DIR and WORK_DIR are needed")
endif()

set(failures "")
set(case_number 0)

# A file `internal/m/<folder>/<name>.hpp` that includes the given headers (each "m/layer/Name.hpp").
function(add_header root folder name)
    set(text "")
    foreach(include ${ARGN})
        string(APPEND text "#include \"${include}\"\n")
    endforeach()
    file(MAKE_DIRECTORY ${root}/internal/m/${folder})
    file(WRITE ${root}/internal/m/${folder}/${name}.hpp "${text}")
endfunction()

function(expect description layers_text expect_pass expected_text)
    math(EXPR n "${case_number} + 1")
    set(case_number ${n} PARENT_SCOPE)
    set(root ${WORK_DIR}/case${n})
    file(WRITE ${root}/layers.txt "${layers_text}")
    execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${root} -DLAYERS=${root}/layers.txt -P ${SOURCE_DIR}/cmake/CheckLayerOrder.cmake
        RESULT_VARIABLE result ERROR_VARIABLE message OUTPUT_VARIABLE message_out)
    set(message "${message}${message_out}")
    set(ok TRUE)
    if(expect_pass AND NOT result EQUAL 0)
        set(ok FALSE)
    elseif(NOT expect_pass AND result EQUAL 0)
        set(ok FALSE)
    elseif(NOT expect_pass AND NOT "${expected_text}" STREQUAL "" AND NOT message MATCHES "${expected_text}")
        set(ok FALSE)
    endif()
    if(NOT ok)
        set(failures "${failures}\n  ${description}: expected ${expect_pass}, got result ${result} and message:\n${message}" PARENT_SCOPE)
    endif()
endfunction()

file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})
set(LAYERS_TEXT "# a note\n\ninternal/m: base < mid < left right\n")

# includes that go down or stay in the layer are fine, and so are the files at the top and includes of other modules
set(c ${WORK_DIR}/case1)
add_header(${c} base A)
add_header(${c} mid B m/base/A.hpp)
add_header(${c} left C m/mid/B.hpp m/base/A.hpp m/left/D.hpp other/Whatever.hpp)
add_header(${c} left D m/base/A.hpp)
add_header(${c} right E m/mid/B.hpp m/left/C.hpp)
file(WRITE ${c}/internal/m/Top.hpp "#include \"m/left/C.hpp\"\n#include \"m/right/E.hpp\"\n")
expect("includes that go down, stay, or go to a sibling are fine" "${LAYERS_TEXT}" TRUE "")

# an include that goes up
set(c ${WORK_DIR}/case2)
add_header(${c} base A m/mid/B.hpp)
add_header(${c} mid B)
add_header(${c} left C)
add_header(${c} right E)
expect("an include that goes up fails and says which" "${LAYERS_TEXT}" FALSE "m/base/A.hpp \\(layer base\\) includes m/mid/B.hpp: a layer may include its own, its siblings and lower layers, not a higher one")

# siblings on one rank may include each other, both ways
set(c ${WORK_DIR}/case3)
add_header(${c} base A)
add_header(${c} mid B)
add_header(${c} left C m/right/E.hpp)
add_header(${c} right E m/left/C.hpp)
expect("siblings on one rank may include each other" "${LAYERS_TEXT}" TRUE "")

# a folder that is not a layer, and a layer that is not a folder
set(c ${WORK_DIR}/case4)
add_header(${c} base A)
add_header(${c} mid B)
add_header(${c} left C)
add_header(${c} right E)
add_header(${c} extra F)
expect("a folder that is not in the list fails" "${LAYERS_TEXT}" FALSE "the folder extra is not in the layer list")
set(c ${WORK_DIR}/case5)
add_header(${c} base A)
add_header(${c} mid B)
add_header(${c} left C)
expect("a layer in the list with no folder fails" "${LAYERS_TEXT}" FALSE "the layer right is listed but internal/m/right is not a folder")

# an include of a folder that is not a layer
set(c ${WORK_DIR}/case6)
add_header(${c} base A m/ghost/G.hpp)
add_header(${c} mid B)
add_header(${c} left C)
add_header(${c} right E)
expect("an include of an unknown layer fails" "${LAYERS_TEXT}" FALSE "m/ghost/..., which is not a layer of internal/m")

# a line that cannot be read
set(c ${WORK_DIR}/case7)
add_header(${c} base A)
expect("a line that cannot be read fails" "internal/m base < mid\n" FALSE "cannot read the line")

# a public module (include/..., includes in angle brackets)
set(c ${WORK_DIR}/case8)
file(MAKE_DIRECTORY ${c}/include/pub/low ${c}/include/pub/high)
file(WRITE ${c}/include/pub/low/A.hpp "#include <pub/high/B.hpp>\n")
file(WRITE ${c}/include/pub/high/B.hpp "#include <pub/low/A.hpp>\n#include <pub/Base.hpp>\n")
file(WRITE ${c}/include/pub/Base.hpp "")
expect("a public module is checked with angle brackets, and an include that goes up fails" "include/pub: low < high\n" FALSE "pub/low/A.hpp.*includes pub/high/B.hpp")

file(REMOVE_RECURSE ${WORK_DIR})
if(failures)
    message(FATAL_ERROR "The layer-order check does not behave:${failures}")
endif()
