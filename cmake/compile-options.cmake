
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Never want shared if not specified")
if (${BUILD_SHARED_LIBS})
    message(WARNING "You have set BUILD_SHARED_LIBS to ON. This is an untested and unlikedly to work config")
endif()

set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)


if (WIN32)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS=1)
endif()

if (MSVC)
    add_compile_options(
            # Set source and executable charsets to UTF-8
            $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
            # Do *not* use the new, breaking char8_t UTF-8 bits in C++20.
            $<$<COMPILE_LANGUAGE:CXX>:/Zc:char8_t->
            # make msvc define __cplulsplus properly
            $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>
    )
    if (CMAKE_GENERATOR MATCHES "Visual Studio")
        # Compile translation units in parallel inside each project.
        add_compile_options(/MP)
    endif()
endif()

# Warning policy for project-owned targets. Third-party code under libs/ is not
# given these options. Headers under libs/ and angle-bracket includes are treated as
# external so that library headers do not report warnings in project translation units.
option(WFCTTL_WARNINGS_AS_ERRORS "Treat compiler warnings in project targets as errors" ON)

function(wfcttl_apply_warning_policy target)
    if (MSVC)
        target_compile_options(${target} PRIVATE
                /W4
                /external:anglebrackets
                /external:I "${CMAKE_SOURCE_DIR}/libs"
                /external:W0)
        if (WFCTTL_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    endif()
endfunction()
