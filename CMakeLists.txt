cmake_minimum_required(VERSION 3.20)
project(logical-ui VERSION 1.0.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

find_package(PkgConfig REQUIRED)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(PANGOCAIRO REQUIRED IMPORTED_TARGET pangocairo)

add_library(logical-ui SHARED
    src/Types.cpp
    src/Draw.cpp
    src/TextLayout.cpp
    src/LatexMath.cpp
    src/Markdown.cpp
    src/Widgets.cpp
)
add_library(logical-ui::logical-ui ALIAS logical-ui)

target_include_directories(logical-ui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(logical-ui PUBLIC cxx_std_20)
target_compile_definitions(logical-ui PRIVATE LUI_BUILDING_SHARED)
target_compile_options(logical-ui PRIVATE -Wall -Wextra -Wno-unused-parameter -O2)

set_target_properties(logical-ui PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    OUTPUT_NAME logical-ui
    EXPORT_NAME logical-ui
)

target_link_libraries(logical-ui PUBLIC
    PkgConfig::CAIRO
    PkgConfig::PANGOCAIRO
)

# ---------------------------------------------------------------- pkg-config
if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
    set(LUI_PC_LIBDIR "${CMAKE_INSTALL_LIBDIR}")
else()
    set(LUI_PC_LIBDIR "\${prefix}/${CMAKE_INSTALL_LIBDIR}")
endif()
if(IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
    set(LUI_PC_INCLUDEDIR "${CMAKE_INSTALL_INCLUDEDIR}")
else()
    set(LUI_PC_INCLUDEDIR "\${prefix}/${CMAKE_INSTALL_INCLUDEDIR}")
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/logical-ui.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/logical-ui.pc"
    @ONLY
)

# ---------------------------------------------------------------- install
set(LUI_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/logical-ui")

install(TARGETS logical-ui
    EXPORT logical-uiTargets
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/logical-ui"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/logical-ui.pc"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig"
)

install(EXPORT logical-uiTargets
    NAMESPACE logical-ui::
    DESTINATION "${LUI_CMAKE_DIR}"
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/logical-uiConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/logical-uiConfig.cmake"
    INSTALL_DESTINATION "${LUI_CMAKE_DIR}"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/logical-uiConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/logical-uiConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/logical-uiConfigVersion.cmake"
    DESTINATION "${LUI_CMAKE_DIR}"
)
