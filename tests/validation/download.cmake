# ts_download(<url> <file> <sha256>): fetch a file and keep it only if it is
# the one expected. A server that does not answer is asked again, twice; a
# file that is not the expected one is refused at once.
function(ts_download url file sha256)
    if(NOT DEFINED TS_DOWNLOAD_WAITS)
        set(TS_DOWNLOAD_WAITS 10 40)  # seconds before the second and third try
    endif()
    foreach(wait IN LISTS TS_DOWNLOAD_WAITS ITEMS last)
        file(DOWNLOAD "${url}" "${file}" STATUS status TIMEOUT 120)
        list(GET status 0 code)
        if(code EQUAL 0)
            break()
        endif()
        list(GET status 1 msg)
        file(REMOVE "${file}")
        # The system's own curl, where CMake's cannot find any server: so it
        # was with conda-forge's CMake on GitHub's Intel Macs (2026-12-31).
        if(EXISTS /usr/bin/curl)
            execute_process(COMMAND /usr/bin/curl -sSfL --max-time 120 -o "${file}" "${url}"
                            RESULT_VARIABLE code ERROR_VARIABLE curl_msg)
            if(code EQUAL 0)
                break()
            endif()
            file(REMOVE "${file}")
            string(STRIP "${msg}; ${curl_msg}" msg)
        endif()
        if(wait STREQUAL "last")
            message(FATAL_ERROR "could not fetch ${url}: ${msg}")
        endif()
        message(STATUS "${msg}; asking again in ${wait} s")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep ${wait})
    endforeach()
    file(SHA256 "${file}" have)
    if(NOT have STREQUAL sha256)
        file(REMOVE "${file}")
        message(FATAL_ERROR "${url} is not the file expected: SHA-256 ${have}, not ${sha256}")
    endif()
endfunction()
