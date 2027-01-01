cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED MESDIS OR NOT DEFINED TEST_ROOT)
    message(FATAL_ERROR "MESDIS and TEST_ROOT are required")
endif()

string(RANDOM LENGTH 16 ALPHABET "0123456789abcdef" test_id)
set(test_dir "${TEST_ROOT}/${test_id}")
file(MAKE_DIRECTORY "${test_dir}/empty" "${test_dir}/mixed/ignored.mes")
file(WRITE "${test_dir}/ordinary.txt" "ordinary file")
file(WRITE "${test_dir}/mixed/selected.mes" "invalid MES fixture")
file(WRITE "${test_dir}/mixed/ignored.txt" "invalid MES fixture")

function(check_summary name path expected_result expected_output)
    execute_process(
        COMMAND "${MESDIS}" "${path}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE errors
        TIMEOUT 10)
    if(NOT "${result}" STREQUAL "${expected_result}")
        set(failures "${failures}${name} returned ${result}: ${output}${errors}\n" PARENT_SCOPE)
        return()
    endif()
    if(NOT "${output}${errors}" MATCHES "${expected_output}")
        set(failures "${failures}${name} produced unexpected output: ${output}${errors}\n" PARENT_SCOPE)
        return()
    endif()
    set(last_output "${output}${errors}" PARENT_SCOPE)
endfunction()

check_summary(missing "${test_dir}/missing" 1 "no [.]mes files|cannot list [.]mes files")
check_summary(empty "${test_dir}/empty" 1 "no [.]mes files")
check_summary(ordinary_file "${test_dir}/ordinary.txt" 1 "no [.]mes files|cannot list [.]mes files")
check_summary(mixed "${test_dir}/mixed" 0 "FAIL .*selected[.]mes: (bad label count|file too small)")
if(last_output MATCHES "ignored[.](mes|txt)")
    string(APPEND failures "Directory summary included an unrelated file or directory\n")
endif()

file(REMOVE_RECURSE "${test_dir}")
if(failures)
    message(FATAL_ERROR "${failures}")
endif()
