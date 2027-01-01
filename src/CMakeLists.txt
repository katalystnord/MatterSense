# --- ms_analysis: the standards engine -------------------------------------
# Pure functions over arrays, Eigen only, NO Qt and no VTK (CLAUDE.md,
# settled decisions). It is the part every other target and every future
# binding stands on, and it must be usable without a GUI toolkit.
add_library(ms_analysis STATIC
    analysis/Curve.cpp
    analysis/Dynamic.cpp
    analysis/Models.cpp
    analysis/Primitives.cpp
    analysis/Statistics.cpp
    analysis/Tension.cpp
    analysis/Version.cpp
)
target_include_directories(ms_analysis PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ms_analysis PUBLIC Eigen3::Eigen)
target_compile_definitions(ms_analysis PRIVATE MS_VERSION="${PROJECT_VERSION}")

# Configure-time guard: refuse a Qt or VTK dependency on the engine outright.
# The test `analysis_headers_compile_without_qt` covers the other route, a
# header that includes Qt without the link line saying so.
get_target_property(ms_analysis_links ms_analysis LINK_LIBRARIES)
foreach(lib IN LISTS ms_analysis_links)
    if(lib MATCHES "^(Qt|VTK)")
        message(FATAL_ERROR
            "ms_analysis must not depend on Qt or VTK (found ${lib}). "
            "See CLAUDE.md, settled decisions.")
    endif()
endforeach()

# --- ms_core: record, profiles, calibration, sequencer ----------------------
add_library(ms_core STATIC
    core/Annotations.cpp
    core/Dmta.cpp
    core/Exports.cpp
    core/Preferences.cpp
    core/ApplicationInfo.cpp
    core/Import.cpp
    core/MaterialCard.cpp
    core/Methods.cpp
    core/Profile.cpp
    core/Record.cpp
    core/References.cpp
    core/Report.cpp
    core/Reported.cpp
    core/Results.cpp
    core/Session.cpp
    core/Specimen.cpp
)
target_include_directories(ms_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ms_core PUBLIC ms_analysis Qt6::Core PRIVATE yaml-cpp::yaml-cpp)

# The build identity written into every results file. Taken at configure
# time (tools/run-tests.sh and the hook configure on every run).
execute_process(COMMAND git describe --always --dirty --abbrev=12
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE MS_BUILD OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
# A source package has no git: its build says which commit it is.
set(MS_BUILD_ID "" CACHE STRING "The commit, where there is no git to ask")
if(MS_BUILD_ID)
    set(MS_BUILD "${MS_BUILD_ID}")
elseif(NOT MS_BUILD)
    set(MS_BUILD "unknown")
endif()
# The year MatterSense is cited by is its release's; until the release has
# a date, this year.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/CITATION.cff)
file(STRINGS ${CMAKE_SOURCE_DIR}/CITATION.cff MS_RELEASED REGEX "^date-released: ")
if(MS_RELEASED MATCHES "([0-9][0-9][0-9][0-9])-[0-9][0-9]-[0-9][0-9]")
    set(MS_CITATION_YEAR ${CMAKE_MATCH_1})
else()
    string(TIMESTAMP MS_CITATION_YEAR "%Y")
endif()
target_compile_definitions(ms_core PRIVATE MS_CITATION_YEAR="${MS_CITATION_YEAR}"
                                           MS_VERSION="${PROJECT_VERSION}"
                                           MS_BUILD="${MS_BUILD}")

# The profiles shipped with MatterSense, compiled in so the CLI and the GUI
# find them without an install step: loadProfile("iso-6892-1-2019").
file(GLOB MS_SHIPPED_PROFILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/profiles/*.json)
qt_add_resources(ms_core "shipped_profiles"
    PREFIX "/profiles"
    BASE ${CMAKE_SOURCE_DIR}/profiles
    FILES ${MS_SHIPPED_PROFILES})

# --- ms_gui: the application window -----------------------------------------
add_library(ms_gui STATIC
    gui/AnnotatedChart.cpp
    gui/CardView.cpp
    gui/ChartExport.cpp
    gui/DmtaView.cpp
    gui/Look.cpp
    gui/MainWindow.cpp
)
target_include_directories(ms_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ms_gui PUBLIC ms_core Qt6::Widgets Qt6::OpenGLWidgets Qt6::Svg
    ${VTK_LIBRARIES})
vtk_module_autoinit(TARGETS ms_gui MODULES ${VTK_LIBRARIES})
# The icons (where each set comes from: the README in its folder) and the
# logo, all as :/icons/<name>.svg.
file(GLOB MS_ICONS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/resources/icons/*/*.svg)
list(APPEND MS_ICONS ${CMAKE_SOURCE_DIR}/packaging/mattersense.svg
                     ${CMAKE_SOURCE_DIR}/packaging/mattersense-small.svg)
foreach(svg IN LISTS MS_ICONS)
    get_filename_component(name ${svg} NAME)
    set_source_files_properties(${svg} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
qt_add_resources(ms_gui "icons" PREFIX "/icons" FILES ${MS_ICONS})

add_executable(MatterSense gui/main.cpp)
target_link_libraries(MatterSense PRIVATE ms_gui)
vtk_module_autoinit(TARGETS MatterSense MODULES ${VTK_LIBRARIES})

# --- ms-analyze: the headless command line ----------------------------------
add_executable(ms-analyze cli/main.cpp)
target_link_libraries(ms-analyze PRIVATE ms_core)

# Windows: the window's program opens no console beside its window, each
# program carries UTF-8 as its code page (a path or a message with any
# letter in it passes as written), and MatterSense.exe its icon.
if(WIN32)
    set_target_properties(MatterSense PROPERTIES WIN32_EXECUTABLE TRUE)
    target_sources(MatterSense PRIVATE ${PROJECT_SOURCE_DIR}/resources/windows/mattersense.rc)
    foreach(program MatterSense ms-analyze)
        target_sources(${program} PRIVATE ${PROJECT_SOURCE_DIR}/resources/windows/utf8.manifest)
    endforeach()
endif()

# --- Installation: the application, the command line, the desktop entry ----
# With MS_INSTALL_RUNTIME (Windows, macOS) the programs' libraries join one
# set, installed by cmake/Packaging.cmake. On macOS the prefix is
# MatterSense.app/Contents and the programs go in its MacOS folder.
include(GNUInstallDirs)
set(ms_runtime_set)
set(ms_program_dir ${CMAKE_INSTALL_BINDIR})
if((WIN32 OR APPLE) AND MS_INSTALL_RUNTIME)
    set(ms_runtime_set RUNTIME_DEPENDENCY_SET ms_runtime)
endif()
if(APPLE AND MS_INSTALL_RUNTIME)
    set(ms_program_dir MacOS)
endif()
install(TARGETS MatterSense ms-analyze ${ms_runtime_set} RUNTIME DESTINATION ${ms_program_dir})
if(UNIX AND NOT APPLE)
    install(FILES ${CMAKE_SOURCE_DIR}/packaging/mattersense.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES ${CMAKE_SOURCE_DIR}/packaging/mattersense.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES ${CMAKE_SOURCE_DIR}/packaging/mattersense-small.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/16x16/apps RENAME mattersense.svg)
    install(FILES ${CMAKE_SOURCE_DIR}/packaging/man/MatterSense.1
                  ${CMAKE_SOURCE_DIR}/packaging/man/ms-analyze.1
            DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
endif()
# The same folder on every system. The third-party parts' license texts are
# kept once each; NOTICE lists the parts and which text is theirs.
set(ms_doc_dir share/doc/mattersense)
install(FILES ${CMAKE_SOURCE_DIR}/LICENSE ${CMAKE_SOURCE_DIR}/NOTICE DESTINATION ${ms_doc_dir})
install(DIRECTORY ${CMAKE_SOURCE_DIR}/licenses/ DESTINATION ${ms_doc_dir}/licenses)
# The icons are compiled in, so their licenses go with the program.
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/paraview/Copyright.txt
        DESTINATION ${ms_doc_dir} RENAME ParaView-icons-BSD-3-Clause.txt)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/freecad/LICENSE
        DESTINATION ${ms_doc_dir} RENAME FreeCAD-icon-LGPL-2.1.txt)
