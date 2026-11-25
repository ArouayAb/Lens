# Applies the project's compiler warnings to a target.
option(LENS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

function(lens_enable_warnings target)
    target_compile_options(${target} PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wshadow -Wold-style-cast -Wconversion -Wsign-conversion>
        $<$<AND:$<BOOL:${LENS_WARNINGS_AS_ERRORS}>,$<NOT:$<CXX_COMPILER_ID:MSVC>>>:-Werror>)
endfunction()
