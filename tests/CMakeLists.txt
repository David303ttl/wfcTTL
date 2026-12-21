configure_file(test_paths.h.in "${CMAKE_BINARY_DIR}/generated/test_paths.h" @ONLY)

add_library(${PROJECT_NAME}-test-main OBJECT test_main.cpp)
target_link_libraries(${PROJECT_NAME}-test-main catch2)
wfcttl_apply_warning_policy(${PROJECT_NAME}-test-main)

add_library(${PROJECT_NAME}-test-real-audio-support STATIC real_audio_fixtures.cpp)
target_include_directories(${PROJECT_NAME}-test-real-audio-support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${PROJECT_NAME}-test-real-audio-support ${PROJECT_NAME}-impl)
wfcttl_apply_warning_policy(${PROJECT_NAME}-test-real-audio-support)

add_library(${PROJECT_NAME}-test-detection-corpus STATIC detection_corpus.cpp)
target_include_directories(${PROJECT_NAME}-test-detection-corpus PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${PROJECT_NAME}-test-detection-corpus ${PROJECT_NAME}-impl)
wfcttl_apply_warning_policy(${PROJECT_NAME}-test-detection-corpus)

function(add_wfcttl_test_target target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target}
            ${PROJECT_NAME}-test-main
            ${PROJECT_NAME}-test-detection-corpus
            ${PROJECT_NAME}-impl
            catch2)
    wfcttl_apply_warning_policy(${target})
endfunction()

function(register_wfcttl_test test_name target)
    add_test(NAME ${test_name} COMMAND ${target} ${ARGN})
    set_tests_properties(${test_name} PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endfunction()

function(set_wfcttl_test_labels test_name)
    if (ARGC GREATER 1)
        set_tests_properties(${test_name} PROPERTIES LABELS "${ARGN}")
    endif()
endfunction()

add_test(NAME unicode-path-source-scan
        COMMAND ${CMAKE_COMMAND}
        "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}/src"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/unicode_path_source_scan.cmake")
set_tests_properties(unicode-path-source-scan PROPERTIES
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        LABELS "fast;core")

set(WFCTTL_TEST_EXECUTABLE_TARGETS)

add_wfcttl_test_target(${PROJECT_NAME}-tests-unit
        audio_file_loader_tests.cpp
        analyze_operation_decode_window_tests.cpp
        workflow_operation_completion_tests.cpp
        core_types.cpp
        diagnostic_log_tests.cpp
        storage_utils_tests.cpp
        input_safety_tests.cpp
        sample_rate_tests.cpp
        numeric_utils_tests.cpp
        string_utils_tests.cpp
        enum_mapping_tests.cpp
        dsp_primitives.cpp
        loop_conditioning.cpp
        loop_preparation.cpp
        partial_failure_reporting_tests.cpp
        library_storage_tests.cpp
        settings_codec_tests.cpp
        simd_parity.cpp
        spectral_analysis.cpp)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-unit)
register_wfcttl_test(${PROJECT_NAME}-tests-unit ${PROJECT_NAME}-tests-unit)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-unit unit fast core)

add_wfcttl_test_target(${PROJECT_NAME}-tests-detection
        detection_engine.cpp)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-detection)
register_wfcttl_test(${PROJECT_NAME}-tests-detection ${PROJECT_NAME}-tests-detection)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-detection detection component fast core)

add_wfcttl_test_target(${PROJECT_NAME}-tests-selection
        selection_engine.cpp)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-selection)
register_wfcttl_test(${PROJECT_NAME}-tests-selection ${PROJECT_NAME}-tests-selection)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-selection selection component fast core)

add_wfcttl_test_target(${PROJECT_NAME}-tests-export
        export_packaging.cpp
        cancellation_support_tests.cpp)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-export)
register_wfcttl_test(${PROJECT_NAME}-tests-export ${PROJECT_NAME}-tests-export)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-export export component fast core)

add_wfcttl_test_target(${PROJECT_NAME}-tests-pipeline
        pipeline_integration.cpp)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-pipeline)
register_wfcttl_test(${PROJECT_NAME}-tests-pipeline ${PROJECT_NAME}-tests-pipeline)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-pipeline pipeline integration fast core)

add_wfcttl_test_target(${PROJECT_NAME}-tests-ui
        ui_workflow.cpp
        main_panel_interaction.cpp
        workflow_managers.cpp
        runtime_settings_validation.cpp
        ui_panel_ids_mapping_tests.cpp
        session_recovery_manager_tests.cpp
        view_state_manager_tests.cpp
        frame_view.cpp
        min_max_pyramid_tests.cpp
        per_file_workflow_state.cpp)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-ui)
register_wfcttl_test(${PROJECT_NAME}-tests-ui ${PROJECT_NAME}-tests-ui)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-ui ui fast core)

add_wfcttl_test_target(${PROJECT_NAME}-tests-real-audio-integration
        real_audio_pipeline_integration.cpp)
target_link_libraries(${PROJECT_NAME}-tests-real-audio-integration ${PROJECT_NAME}-test-real-audio-support)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-real-audio-integration)
register_wfcttl_test(${PROJECT_NAME}-tests-real-audio-integration ${PROJECT_NAME}-tests-real-audio-integration)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-real-audio-integration real-audio integration heavy)

add_wfcttl_test_target(${PROJECT_NAME}-tests-performance
        performance_regression.cpp)
target_link_libraries(${PROJECT_NAME}-tests-performance ${PROJECT_NAME}-test-real-audio-support)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-performance)
add_test(NAME ${PROJECT_NAME}-tests-performance
        CONFIGURATIONS Release
        COMMAND ${PROJECT_NAME}-tests-performance)
set_tests_properties(${PROJECT_NAME}-tests-performance PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_wfcttl_test_labels(${PROJECT_NAME}-tests-performance real-audio performance heavy timing)
set_tests_properties(${PROJECT_NAME}-tests-performance PROPERTIES RUN_SERIAL TRUE)

add_wfcttl_test_target(${PROJECT_NAME}-tests-stress
        stress_and_memory.cpp)
target_link_libraries(${PROJECT_NAME}-tests-stress ${PROJECT_NAME}-test-real-audio-support)
list(APPEND WFCTTL_TEST_EXECUTABLE_TARGETS ${PROJECT_NAME}-tests-stress)
register_wfcttl_test(${PROJECT_NAME}-tests-stress ${PROJECT_NAME}-tests-stress)
set_wfcttl_test_labels(${PROJECT_NAME}-tests-stress real-audio stress heavy)
set_tests_properties(${PROJECT_NAME}-tests-stress PROPERTIES RUN_SERIAL TRUE)

if (NOT EXISTS "${CMAKE_SOURCE_DIR}/input/SCWS-tests.wav")
    message(STATUS "input/SCWS-tests.wav is absent; the real-audio suites are disabled")
    set_tests_properties(
            ${PROJECT_NAME}-tests-real-audio-integration
            ${PROJECT_NAME}-tests-performance
            ${PROJECT_NAME}-tests-stress
            PROPERTIES DISABLED TRUE)
endif()

add_custom_target(${PROJECT_NAME}-tests
        DEPENDS ${WFCTTL_TEST_EXECUTABLE_TARGETS})
