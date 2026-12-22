add_library(macromate-logging STATIC src/logger.cpp)
target_include_directories(macromate-logging PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(macromate-logging PUBLIC
    macromate-build-options
    quill::quill
    Threads::Threads
)
