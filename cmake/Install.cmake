# The library file, the public headers and a CMake package.
#   cmake --install build --prefix /some/where
# Users then drop /some/where/lib/liblens.* next to their program (or use find_package(Lens) and link Lens::lens).
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS lens lens_main EXPORT LensTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
# The font inside the library has a licence that has to travel with it.
install(FILES cmake/LensGame.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Lens)
install(FILES resources/fonts/OFL.txt RENAME RobotoMono-OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/lens/licenses)
install(DIRECTORY include/lens DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN "*.hpp")
install(EXPORT LensTargets NAMESPACE Lens:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Lens)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/LensConfigVersion.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
configure_file(cmake/LensConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/LensConfig.cmake COPYONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/LensConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/LensConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Lens)
