cmake_minimum_required(VERSION 3.21)
project(MatterSense VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # for editors (clangd); not used by the build

set(CMAKE_AUTOMOC ON)

# The sources are UTF-8; MSVC reads them in the system's own code page
# unless told.
if(MSVC)
    add_compile_options(/utf-8)
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)
endif()

# Address and undefined-behaviour sanitizers, for the class of defect no
# assertion can reach (an access one past the end changes nothing a test can
# see). Off by default and built in its own directory by tools/sanitize.sh,
# because the instrumentation changes the object code.
option(MS_SANITIZE "Build with address and undefined-behaviour sanitizers" OFF)
if(MS_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all
                        -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Eigen3 3.4 REQUIRED NO_MODULE)
# FreeCAD's material cards are YAML
find_package(yaml-cpp REQUIRED)
# Svg: drawing the exported chart into PDF reports as vectors, and into PNG.
find_package(Qt6 REQUIRED COMPONENTS Core Widgets OpenGLWidgets Svg Test)

# Ubuntu's VTK re-exports system libraries through its imported targets but
# leaves the consumer to locate them; found up front so VTK's own config
# succeeds (learned in SurView, same distro packages). MPI's C target only
# exists when the project enables C, hence LANGUAGES C CXX above: without it
# VTK::mpi names MPI::MPI_C and generation fails.
find_package(MPI QUIET)
find_package(jsoncpp QUIET)

find_package(VTK REQUIRED COMPONENTS
    CommonCore
    CommonDataModel
    RenderingCore
    RenderingOpenGL2          # OpenGL backend and object-factory overrides
    InteractionStyle
    GUISupportQt              # QVTKOpenGLNativeWidget: VTK inside a Qt widget
    # Charts are VTK's own, never Qt Charts: Qt Charts is GPL-3.0-only and
    # would force MatterSense's licence to GPL.
    ChartsCore                # vtkChartXY
    ViewsContext2D            # vtkContextView
    RenderingContextOpenGL2   # the 2D context's OpenGL backend
    IOExport                  # vtkSVGExporter: the chart as a vector figure
    IOXML                     # tests read exported .vtp back as ParaView would
)

# Packages that run on their own on Windows and macOS (cmake/Packaging.cmake)
option(MS_INSTALL_RUNTIME "Windows and macOS: install every library and Qt plugin the programs need" OFF)
set(MS_RUNTIME_DIRS "" CACHE STRING "Windows: folders the programs' DLLs are found in, for MS_INSTALL_RUNTIME")

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)

# After src: its install rules must have run before the checks here do.
include(cmake/Packaging.cmake)
