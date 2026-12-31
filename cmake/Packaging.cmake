# Packaging.cmake -- MatterSense's packages for Windows and macOS: an install
# tree that runs on its own (MS_INSTALL_RUNTIME), then CPack's installer,
# .zip and disk image made from it. Linux's are made by tools/make-appimage.sh
# and tools/make-deb.sh from the plain install rules in src.
#
# As GridForge's packages are made (its docs/windows-installer.md and
# docs/macos-installer.md say why each way was chosen, 2026-12): CMake's own
# install rules follow what each program loads, NOTICE must name every
# library installed, and the packages are not signed by a paid certificate.

if(NOT MS_INSTALL_RUNTIME OR NOT (WIN32 OR APPLE))
    return()
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Qt6 REQUIRED COMPONENTS Gui Svg)

# Qt's plugins: the system's windows, and SVG as icon and image (every icon
# here is SVG). Qt looks for them beside the program on Windows, and where
# qt.conf says on macOS.
if(WIN32)
    set(ms_platform QWindowsIntegrationPlugin)
    set(ms_plugins bin)
else()
    set(ms_platform QCocoaIntegrationPlugin)
    set(ms_plugins PlugIns)
endif()
foreach(plugin ${ms_platform} QSvgIconPlugin QSvgPlugin)
    if(NOT TARGET Qt6::${plugin})
        message(FATAL_ERROR "MS_INSTALL_RUNTIME: Qt's ${plugin} is not found")
    endif()
endforeach()
install(IMPORTED_RUNTIME_ARTIFACTS Qt6::${ms_platform}
        RUNTIME_DEPENDENCY_SET ms_runtime LIBRARY DESTINATION ${ms_plugins}/platforms)
install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QSvgIconPlugin
        RUNTIME_DEPENDENCY_SET ms_runtime LIBRARY DESTINATION ${ms_plugins}/iconengines)
install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QSvgPlugin
        RUNTIME_DEPENDENCY_SET ms_runtime LIBRARY DESTINATION ${ms_plugins}/imageformats)

if(WIN32)
    # Windows's own DLLs stay Windows's: the API sets, and System32's. The
    # MSVC runtime comes from Visual Studio itself.
    install(RUNTIME_DEPENDENCY_SET ms_runtime
            DESTINATION bin
            DIRECTORIES ${MS_RUNTIME_DIRS}
            PRE_EXCLUDE_REGEXES "^[Aa][Pp][Ii]-[Mm][Ss]-.*" "^[Ee][Xx][Tt]-[Mm][Ss]-.*"
            POST_EXCLUDE_REGEXES ".*[/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\\\].*")
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION bin)
    include(InstallRequiredSystemLibraries)
else()
    install(RUNTIME_DEPENDENCY_SET ms_runtime
            DESTINATION Frameworks
            PRE_EXCLUDE_REGEXES "^/usr/lib/" "^/System/"
            POST_EXCLUDE_REGEXES "^/usr/lib/" "^/System/")
    install(FILES resources/macos/qt.conf resources/macos/MatterSense.icns DESTINATION Resources)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        message(FATAL_ERROR "MS_INSTALL_RUNTIME: say the oldest macOS with CMAKE_OSX_DEPLOYMENT_TARGET")
    endif()
    set(MS_MACOS_MINIMUM "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    configure_file(resources/macos/Info.plist.in ${CMAKE_CURRENT_BINARY_DIR}/Info.plist @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Info.plist DESTINATION .)
    # Every file made to load only the app's own libraries, then signed ad hoc
    install(CODE "
        execute_process(COMMAND \"${Python3_EXECUTABLE}\" \"${PROJECT_SOURCE_DIR}/tools/macos/fix-bundle.py\"
                                \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/..\"
                        RESULT_VARIABLE ms_bundle)
        if(ms_bundle)
            message(FATAL_ERROR \"MatterSense.app loads a library it does not carry, or did not sign\")
        endif()")
endif()

install(CODE "
    execute_process(COMMAND \"${Python3_EXECUTABLE}\" \"${PROJECT_SOURCE_DIR}/tools/check-notice.py\"
                            \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}\" \"${PROJECT_SOURCE_DIR}/NOTICE\"
                    RESULT_VARIABLE ms_notice)
    if(ms_notice)
        message(FATAL_ERROR \"A library in the install is named by no part in NOTICE\")
    endif()")

set(CPACK_PACKAGE_NAME "MatterSense")
set(CPACK_PACKAGE_VENDOR "Katalyst Nord")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Open universal testing software")
if(WIN32)
    # cmake/nsis/NSIS.template.in is CPack's own script with one change: it
    # installs for all users or for the user alone.
    list(PREPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake/nsis")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "MatterSense ${PROJECT_VERSION}")
    set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "MatterSense ${PROJECT_VERSION}")
    set(CPACK_PACKAGE_FILE_NAME "MatterSense-${PROJECT_VERSION}-Windows-x86_64")
    set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
    set(CPACK_GENERATOR "NSIS;ZIP")
    set(CPACK_NSIS_DISPLAY_NAME "MatterSense ${PROJECT_VERSION}")
    set(CPACK_NSIS_PACKAGE_NAME "MatterSense ${PROJECT_VERSION}")
    set(CPACK_NSIS_COMPRESSOR "/SOLID lzma")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MANIFEST_DPI_AWARE ON)
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY "bin")
    set(CPACK_NSIS_MENU_LINKS "bin/MatterSense.exe" "MatterSense ${PROJECT_VERSION}")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "MatterSense.exe")
    set(CPACK_NSIS_MUI_ICON "${PROJECT_SOURCE_DIR}/resources/windows/mattersense.ico")
    set(CPACK_NSIS_MUI_UNIICON "${PROJECT_SOURCE_DIR}/resources/windows/mattersense.ico")
    # Four backslashes: CPack writes the value into its own config, read again.
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\MatterSense.exe")
    set(CPACK_NSIS_URL_INFO_ABOUT "https://github.com/katalystnord/MatterSense")
else()
    set(CPACK_PACKAGE_FILE_NAME "MatterSense-${PROJECT_VERSION}-macOS-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_GENERATOR "DragNDrop")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/MatterSense.app/Contents")
    set(CPACK_DMG_VOLUME_NAME "MatterSense ${PROJECT_VERSION}")
    set(CPACK_DMG_BACKGROUND_IMAGE "${PROJECT_SOURCE_DIR}/resources/macos/dmg-background.tiff")
    set(CPACK_DMG_DS_STORE_SETUP_SCRIPT "${PROJECT_SOURCE_DIR}/resources/macos/dmg-setup.scpt")
endif()
include(CPack)
