set(JUCE_MODULES_ONLY ON CACHE BOOL "Only add the JUCE module targets" FORCE)
add_subdirectory(JUCE EXCLUDE_FROM_ALL)

add_library(catch2 INTERFACE)
target_include_directories(catch2 INTERFACE catch2/include)
