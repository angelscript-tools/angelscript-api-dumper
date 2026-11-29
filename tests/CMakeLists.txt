set(ANGELSCRIPT_SDK "" CACHE PATH "Folder holding angelscript/ and add_on/ (see external/angelscript-engine/scripts/prepare-sdk.py)")
set(ANGELSCRIPT_API_DUMPER_DEFAULT_VERSION "2.39.0")

if(NOT ANGELSCRIPT_SDK)
    set(dumper_default_sdk "${CMAKE_BINARY_DIR}/sdk/${ANGELSCRIPT_API_DUMPER_DEFAULT_VERSION}/sdk")
    if(EXISTS "${dumper_default_sdk}/angelscript/include/angelscript.h")
        set(ANGELSCRIPT_SDK "${dumper_default_sdk}" CACHE PATH "AngelScript SDK folder" FORCE)
    else()
        set(dumper_prepare_script "${CMAKE_CURRENT_SOURCE_DIR}/../external/angelscript-engine/scripts/prepare-sdk.py")
        if(NOT EXISTS "${dumper_prepare_script}")
            message(FATAL_ERROR "Set ANGELSCRIPT_SDK or initialize external/angelscript-engine (git submodule update --init).")
        endif()
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" "${dumper_prepare_script}" "${ANGELSCRIPT_API_DUMPER_DEFAULT_VERSION}"
                    --out "${CMAKE_BINARY_DIR}/sdk"
            OUTPUT_VARIABLE dumper_prepare_out
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE dumper_prepare_status
        )
        if(NOT dumper_prepare_status EQUAL 0)
            message(FATAL_ERROR "prepare-sdk.py failed with exit code ${dumper_prepare_status}.")
        endif()
        string(REGEX MATCH "[^\r\n]+$" dumper_prepared_sdk "${dumper_prepare_out}")
        set(ANGELSCRIPT_SDK "${dumper_prepared_sdk}" CACHE PATH "AngelScript SDK folder" FORCE)
    endif()
endif()

# Mirror angelscript-engine/tests/smoke/CMakeLists.txt.
include("${CMAKE_CURRENT_SOURCE_DIR}/../external/angelscript-engine/cmake/AngelScriptEngine.cmake")

add_library(dumper_test_addons STATIC
    "${ANGELSCRIPT_SDK}/add_on/scriptstdstring/scriptstdstring.cpp"
    "${ANGELSCRIPT_SDK}/add_on/scriptarray/scriptarray.cpp"
)
angelscript_engine_force_legacy_std(dumper_test_addons)
angelscript_engine_relax_old_sources(dumper_test_addons)
target_include_directories(dumper_test_addons SYSTEM PUBLIC
    "${ANGELSCRIPT_SDK}/angelscript/include"
    "${ANGELSCRIPT_SDK}/add_on/scriptstdstring"
    "${ANGELSCRIPT_SDK}/add_on/scriptarray"
)
target_link_libraries(dumper_test_addons PUBLIC angelscript)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/doctest/doctest/doctest.h")
    message(FATAL_ERROR "tests/vendor/doctest is missing. Run: git submodule update --init")
endif()
# doctest is a single header; its own CMakeLists.txt asks for a CMake older than 3.5, which CMake 4 rejects.
add_library(doctest INTERFACE)
add_library(doctest::doctest ALIAS doctest)
target_include_directories(doctest SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/vendor/doctest")
if(MSVC)
    target_compile_options(doctest INTERFACE /wd5285)
endif()

add_executable(angelscript_api_dumper_tests host.cpp)
target_link_libraries(angelscript_api_dumper_tests PRIVATE
    angelscript-api-dumper
    dumper_test_addons
    doctest::doctest
)
angelscript_engine_force_legacy_std(angelscript_api_dumper_tests)
target_compile_features(angelscript_api_dumper_tests PRIVATE cxx_std_20)
set_target_properties(angelscript_api_dumper_tests PROPERTIES
    CXX_EXTENSIONS OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
target_compile_definitions(angelscript_api_dumper_tests PRIVATE
    ANGELSCRIPT_API_DUMPER_GOLDEN_FILE="${CMAKE_CURRENT_SOURCE_DIR}/golden/host.as.predefined"
    ANGELSCRIPT_API_DUMPER_GOLDEN_LEFT_FILE="${CMAKE_CURRENT_SOURCE_DIR}/golden/host.left.as.predefined"
    ANGELSCRIPT_API_DUMPER_GOLDEN_ATTACH_FILE="${CMAKE_CURRENT_SOURCE_DIR}/golden/host.attach.as.predefined"
)
if(MSVC)
    target_compile_definitions(angelscript_api_dumper_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(angelscript_api_dumper_tests PRIVATE /W4 /WX)
else()
    target_compile_options(angelscript_api_dumper_tests PRIVATE -Wall -Wextra -Werror)
endif()

add_test(NAME angelscript-api-dumper-tests COMMAND angelscript_api_dumper_tests)
