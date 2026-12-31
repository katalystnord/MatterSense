# Typed material cards in FreeCAD and CalculiX, as one CTest: the card test
# writes them, FreeCAD (flatpak org.freecad.FreeCAD) and its ccx read them.
#
#   cmake -DWRITER=<test_material_card> -DSCRIPT=... -DWORK=... -P run_card_check.cmake
#
# The throwaway home and OPENBLAS_CORETYPE: see run_check.cmake.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/home" "${WORK}/cards")
execute_process(COMMAND ${CMAKE_COMMAND} -E env "MS_CARD_OUT=${WORK}/cards" "${WRITER}"
                RESULT_VARIABLE rc OUTPUT_QUIET)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "the cards were not written")
endif()
execute_process(
    COMMAND flatpak run --command=FreeCADCmd
            "--filesystem=${WORK}" "--filesystem=${SCRIPT}"
            --env=OPENBLAS_CORETYPE=Haswell
            "--env=FREECAD_USER_HOME=${WORK}/home" "--env=FREECAD_USER_DATA=${WORK}/home"
            "--env=FREECAD_USER_TEMP=${WORK}/home/tmp"
            "--env=MS_CARDS=${WORK}/cards" "--env=MS_OUT=${WORK}/result.json"
            org.freecad.FreeCAD "${SCRIPT}"
    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
if(NOT EXISTS "${WORK}/result.json")
    message(FATAL_ERROR "FreeCAD wrote no result (exit ${rc})")
endif()
file(READ "${WORK}/result.json" result)
message(STATUS "${result}")
string(JSON ok GET "${result}" ok)
if(NOT ok)
    message(FATAL_ERROR "FreeCAD or CalculiX did not take the cards")
endif()
