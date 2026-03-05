# CMake generated Testfile for 
# Source directory: /workspace/integration
# Build directory: /workspace/build/integration
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(PlanParserTest "/workspace/build/integration/test_plan_parser")
set_tests_properties(PlanParserTest PROPERTIES  _BACKTRACE_TRIPLES "/workspace/integration/CMakeLists.txt;45;add_test;/workspace/integration/CMakeLists.txt;0;")
add_test(TemporalSolverTest "/workspace/build/integration/test_temporal_solver")
set_tests_properties(TemporalSolverTest PROPERTIES  _BACKTRACE_TRIPLES "/workspace/integration/CMakeLists.txt;49;add_test;/workspace/integration/CMakeLists.txt;0;")
add_test(IntegrationTest "/workspace/build/integration/test_integration")
set_tests_properties(IntegrationTest PROPERTIES  WORKING_DIRECTORY "/workspace/build/integration" _BACKTRACE_TRIPLES "/workspace/integration/CMakeLists.txt;53;add_test;/workspace/integration/CMakeLists.txt;0;")
