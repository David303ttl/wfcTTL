cmake_minimum_required(VERSION 3.28)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

project(wfcTTL VERSION 0.1.0 LANGUAGES C CXX)
set(PRODUCT_NAME "wfcTTL")
set(WFCTTL_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/app/wfcTTL.ico")
configure_file(src/core/app_version.h.in generated/core/app_version.h @ONLY)
configure_file(src/app/wfcTTL.rc.in generated/wfcTTL.rc @ONLY)
include(CTest)
enable_testing()

if (NOT WIN32)
    message(FATAL_ERROR "wfcTTL is Windows standalone only.")
endif()

include(cmake/compile-options.cmake)

add_subdirectory(libs)

# JUCE module targets expose their sources through INTERFACE_SOURCES, so every
# consuming target would compile its own copy of the JUCE translation units.
# Compile them once here and link the result into all JUCE consumers.
set(WFCTTL_JUCE_MODULES
        juce_core
        juce_data_structures
        juce_events
        juce_graphics
        juce_gui_basics
        juce_audio_basics
        juce_audio_formats
        juce_audio_devices
)
set(WFCTTL_JUCE_SOURCES)
foreach(juce_module IN LISTS WFCTTL_JUCE_MODULES)
    get_target_property(juce_sources ${juce_module} INTERFACE_JUCE_MODULE_SOURCES)
    if (NOT juce_sources)
        message(FATAL_ERROR "${juce_module} does not expose JUCE module sources")
    endif()
    list(APPEND WFCTTL_JUCE_SOURCES ${juce_sources})
    set_property(TARGET ${juce_module} PROPERTY INTERFACE_SOURCES "")
endforeach()

add_library(${PROJECT_NAME}-juce STATIC ${WFCTTL_JUCE_SOURCES})
target_compile_definitions(${PROJECT_NAME}-juce PUBLIC
        JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CAMERA=disabled
        JUCE_MODAL_LOOPS_PERMITTED=0
        JUCE_COREGRAPHICS_DRAW_ASYNC=1
        JUCE_REPORT_APP_USAGE=0
        NOMINMAX
)
target_link_libraries(${PROJECT_NAME}-juce PUBLIC
        juce::juce_gui_basics
        juce::juce_audio_formats
        juce::juce_audio_devices
)

add_library(${PROJECT_NAME}-impl STATIC
        src/core/audio_buffer.cpp
        src/core/diagnostic_log.cpp
        src/core/enum_mapping.cpp
        src/core/id_generator.cpp
        src/core/input_limits.cpp
        src/core/json.cpp
        src/core/storage_utils.cpp
        src/core/validation_utils.cpp
        src/detection/detector.cpp
        src/detection/detector_pipeline_regions.cpp
        src/detection/detector_pipeline_parallel.cpp
        src/detection/detector_pipeline_orchestration.cpp
        src/detection/detector_telemetry.cpp
        src/detection/detection_method_adapters.cpp
        src/detection/pipeline_consensus.cpp
        src/detection/pipeline_refinement.cpp
        src/detection/pipeline_validation.cpp
        src/selection/selector.cpp
        src/selection/selector_preparation.cpp
        src/selection/selector_strategies.cpp
        src/selection/selector_validation.cpp
        src/export/packager.cpp
        src/export/packager_validation.cpp
        src/export/packager_manifest.cpp
        src/export/packager_preparation.cpp
        src/export/packager_writer.cpp
        src/export/normalization_policy.cpp
        src/processing/scanner_engine.cpp
        src/app/preview_controller.cpp
        src/app/session_manager.cpp
        src/pipeline/settings.cpp
        src/pipeline/settings_validator.cpp
        src/pipeline/settings/settings_path_utils.cpp
        src/pipeline/settings/settings_codec.cpp
        src/pipeline/settings/validators/detection_validator.cpp
        src/pipeline/settings/validators/selection_validator.cpp
        src/pipeline/settings/validators/export_validator.cpp
        src/pipeline/library/cycle_table.cpp
        src/pipeline/library/library_writer.cpp
        src/pipeline/library/indexer.cpp
        src/pipeline/library/collections.cpp
        src/pipeline/library/batch_operation_reporting.cpp
        src/pipeline/progress_messages.cpp
        src/pipeline/orchestrator.cpp
        src/pipeline/command_utils.cpp
        src/pipeline/commands/analyze_command.cpp
        src/pipeline/commands/select_command.cpp
        src/pipeline/commands/package_command.cpp
        src/dsp/simd.cpp
        src/dsp/primitives.cpp
        src/dsp/resampler.cpp
        src/dsp/signal_primitives.cpp
        src/dsp/cycle_similarity.cpp
        src/dsp/analysis.cpp
        src/dsp/fft.cpp
        src/dsp/loop_conditioning.cpp
        src/dsp/loop_preparation.cpp
        src/io/audio_file_loader.cpp
        src/io/report_writer.cpp
        src/app/app_paths.cpp
        src/app/preset_manager.cpp
        src/ui/app_editor.cpp
        src/ui/main_window.cpp
        src/ui/main-panel.cpp
        src/ui/main-panel_logic.cpp
        src/ui/main-panel_refresh.cpp
        src/ui/main-panel_preview.cpp
        src/ui/helpers/label_formatter.cpp
        src/ui/helpers/ui_setup_helpers.cpp
        src/ui/operations/operation_base.cpp
        src/ui/operations/analyze_operation.cpp
        src/ui/operations/export_operation.cpp
        src/ui/operations/save_cycles_operation.cpp
        src/ui/operations/operation_registry.cpp
        src/ui/operations/selection_operation.cpp
        src/ui/operations/reextract_operation.cpp
        src/ui/operations/worker_operation_factory.cpp
        src/ui/operations/operation_completion.cpp
        src/ui/helpers/view_state_manager.cpp
        src/ui/helpers/session_recovery_manager.cpp
        src/ui/preview_coordinator.cpp
        src/ui/worker_coordinator.cpp
        src/ui/helpers/folder_reveal.cpp
        src/ui/helpers/frame_view_helpers.cpp
        src/ui/helpers/data_helpers.cpp
        src/ui/helpers/runtime_settings_persistence.cpp
        src/ui/layout/layout_manager.cpp
        src/ui/tabs/import/import_model.cpp
        src/ui/tabs/import/import_view.cpp
        src/ui/tabs/settings/settings_controller.cpp
        src/ui/tabs/settings/settings_view.cpp
        src/ui/tabs/import/import_controller.cpp
        src/ui/tabs/detect/detect_model.cpp
        src/ui/tabs/detect/cycle_grid.cpp
        src/ui/tabs/detect/detect_view.cpp
        src/ui/tabs/detect/detect_view_setup.cpp
        src/ui/tabs/detect/detect_view_layout.cpp
        src/ui/tabs/detect/detect_view_callbacks.cpp
        src/ui/tabs/detect/detect_view_state.cpp
        src/ui/tabs/detect/detect_controller.cpp
        src/ui/tabs/library/library_model.cpp
        src/ui/tabs/library/library_view.cpp
        src/ui/tabs/library/library_controller.cpp
        src/ui/tabs/library/library_collections.cpp
        src/ui/tabs/export/export_model.cpp
        src/ui/tabs/export/export_view.cpp
        src/ui/tabs/export/export_controller.cpp
        src/ui/focus_outline.cpp
        src/ui/frame_view.cpp
        src/ui/min_max_pyramid.cpp
        src/ui/workflow_model.cpp
        src/ui/workflow_import_manager.cpp
        src/ui/workflow_preview_manager.cpp
        src/ui/workflow_viewport_manager.cpp
        src/ui/workflow_aux_state_manager.cpp
        src/ui/workflow_chain_types.cpp
        src/ui/workflow_chain_manager.cpp
        src/ui/workflow_settings_manager.cpp
        src/ui/workflow_history_manager.cpp
        src/ui/workflow_navigator.cpp
        src/ui/runtime_settings.cpp
)
target_include_directories(${PROJECT_NAME}-impl PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
# Compile-only use keeps impl from waiting on the JUCE build; consumers link JUCE.
target_link_libraries(${PROJECT_NAME}-impl
        PUBLIC $<COMPILE_ONLY:${PROJECT_NAME}-juce>
        INTERFACE ${PROJECT_NAME}-juce)
# JUCE headers dominate compile time in project translation units; parse them once.
target_precompile_headers(${PROJECT_NAME}-impl PRIVATE
        <juce_gui_basics/juce_gui_basics.h>
        <juce_audio_devices/juce_audio_devices.h>
        <juce_audio_formats/juce_audio_formats.h>
)
wfcttl_apply_warning_policy(${PROJECT_NAME}-impl)

add_executable(${PROJECT_NAME}-standalone WIN32 src/main.cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/wfcTTL.rc")
target_compile_definitions(${PROJECT_NAME}-standalone PRIVATE PRODUCT_NAME="${PRODUCT_NAME}")
target_link_libraries(${PROJECT_NAME}-standalone PRIVATE ${PROJECT_NAME}-impl)
wfcttl_apply_warning_policy(${PROJECT_NAME}-standalone)
set_target_properties(${PROJECT_NAME}-standalone PROPERTIES
        OUTPUT_NAME "${PRODUCT_NAME}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/dist"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/dist"
        RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_SOURCE_DIR}/dist"
        RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_SOURCE_DIR}/dist"
)

# The GPL text ships with the binary. A target, unlike POST_BUILD, also runs when nothing relinks.
add_custom_target(${PROJECT_NAME}-license
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/dist"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/LICENSE.md" "${CMAKE_SOURCE_DIR}/dist/LICENSE.md"
        VERBATIM
)
add_dependencies(${PROJECT_NAME}-standalone ${PROJECT_NAME}-license)

add_subdirectory(tests)
