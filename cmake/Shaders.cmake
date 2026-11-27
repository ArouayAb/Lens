# The shaders and the font are compiled into the library: GLSL -> SPIR-V at build time, then the bytes become a C++ source file.
# The compiler (glslc) is needed to build Lens, never to run it: the library carries its shaders inside.
#
# Sets LENS_EMBEDDED_SHADERS_CPP and LENS_EMBEDDED_FONT_CPP, the generated sources of the library.

set(LENS_SHADER_SRC_DIR ${CMAKE_SOURCE_DIR}/resources/shaders)
set(LENS_SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders)

# Every .vert and .frag file in resources/shaders is a shader of the library: a new file needs no edit here. (Files that are only #included by
# shaders live in resources/shaders/include; editing one rebuilds all the shaders.)
file(GLOB LENS_SHADERS RELATIVE ${LENS_SHADER_SRC_DIR} CONFIGURE_DEPENDS ${LENS_SHADER_SRC_DIR}/*.vert ${LENS_SHADER_SRC_DIR}/*.frag)
list(SORT LENS_SHADERS)
file(GLOB LENS_SHADER_INCLUDES CONFIGURE_DEPENDS ${LENS_SHADER_SRC_DIR}/include/*.glsl)

set(LENS_SPIRV "")
foreach(shader ${LENS_SHADERS})
    add_custom_command(
        OUTPUT ${LENS_SHADER_OUT_DIR}/${shader}.spv
        COMMAND ${CMAKE_COMMAND} -E make_directory ${LENS_SHADER_OUT_DIR}
        COMMAND Vulkan::glslc -I ${LENS_SHADER_SRC_DIR}/include ${LENS_SHADER_SRC_DIR}/${shader} -o ${LENS_SHADER_OUT_DIR}/${shader}.spv
        DEPENDS ${LENS_SHADER_SRC_DIR}/${shader} ${LENS_SHADER_INCLUDES}
        COMMENT "Compiling ${shader}")
    list(APPEND LENS_SPIRV ${LENS_SHADER_OUT_DIR}/${shader}.spv)
endforeach()

set(LENS_EMBEDDED_SHADERS_CPP ${CMAKE_BINARY_DIR}/generated/EmbeddedShaderData.cpp)
string(REPLACE ";" "," LENS_SHADERS_ARGUMENT "${LENS_SHADERS}") # ';' cannot be passed through a command line
add_custom_command(
    OUTPUT ${LENS_EMBEDDED_SHADERS_CPP}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${LENS_EMBEDDED_SHADERS_CPP} -DSHADER_DIR=${LENS_SHADER_OUT_DIR}
            -DSHADERS=${LENS_SHADERS_ARGUMENT} -P ${CMAKE_SOURCE_DIR}/cmake/EmbedShaders.cmake
    DEPENDS ${LENS_SPIRV} ${CMAKE_SOURCE_DIR}/cmake/EmbedShaders.cmake
    COMMENT "Embedding shaders into the library")

# The overlay's font is embedded the same way (see resources/fonts/README.md for its licence).
set(LENS_FONT_FILE ${CMAKE_SOURCE_DIR}/resources/fonts/RobotoMono-Regular.ttf)
set(LENS_EMBEDDED_FONT_CPP ${CMAKE_BINARY_DIR}/generated/EmbeddedFontData.cpp)
add_custom_command(
    OUTPUT ${LENS_EMBEDDED_FONT_CPP}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${CMAKE_COMMAND} -DINPUT=${LENS_FONT_FILE} -DOUTPUT=${LENS_EMBEDDED_FONT_CPP} -DSYMBOL=embeddedFontData
            -P ${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake
    DEPENDS ${LENS_FONT_FILE} ${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake
    COMMENT "Embedding the overlay font into the library")
