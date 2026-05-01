add_executable(test_parser test_parser.cpp)
target_link_libraries(test_parser PRIVATE iplusplusdme)

add_test(NAME parser_smoke_test COMMAND test_parser)

add_executable(test_integration test_integration.cpp)
target_link_libraries(test_integration PRIVATE iplusplusdme)

add_test(NAME integration_test COMMAND test_integration)
