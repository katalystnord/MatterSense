# Fetch one file, verify its SHA-256, keep it. For reference files that are
# not committed (the PMD ontologies: 2.5 MB, and released upstream).
#
#   cmake -DURL=... -DSHA256=... -DDEST=<file> -P fetch_file.cmake

include("${CMAKE_CURRENT_LIST_DIR}/download.cmake")

foreach(v URL SHA256 DEST)
    if(NOT DEFINED ${v})
        message(FATAL_ERROR "fetch_file.cmake needs -D${v}=...")
    endif()
endforeach()
if(EXISTS "${DEST}")
    file(SHA256 "${DEST}" have)
    if(have STREQUAL SHA256)
        return()
    endif()
    file(REMOVE "${DEST}")
endif()
ts_download("${URL}" "${DEST}" ${SHA256})
