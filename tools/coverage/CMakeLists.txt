add_executable(tob_coverage coverage.cpp json_report.cpp serve.cpp upgrades_json.cpp)
target_compile_definitions(tob_coverage PRIVATE TOB_VERSION="${PROJECT_VERSION}-alpha")
target_link_libraries(tob_coverage PRIVATE tob_engine)
