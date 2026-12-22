add_test([=[ArenaTest.MultiBlockAndAlignment]=]  /home/larp/code/projects/compiler/build/x64c_tests [==[--gtest_filter=ArenaTest.MultiBlockAndAlignment]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[ArenaTest.MultiBlockAndAlignment]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:72]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[LexerTest.MaximalMunchAndInvalidNumbers]=]  /home/larp/code/projects/compiler/build/x64c_tests [==[--gtest_filter=LexerTest.MaximalMunchAndInvalidNumbers]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[LexerTest.MaximalMunchAndInvalidNumbers]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:84]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[EndToEndTest.ArithmeticAndPrecedence]=]  /home/larp/code/projects/compiler/build/x64c_tests [==[--gtest_filter=EndToEndTest.ArithmeticAndPrecedence]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[EndToEndTest.ArithmeticAndPrecedence]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:100]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[EndToEndTest.LocalsShadowingAndComparisons]=]  /home/larp/code/projects/compiler/build/x64c_tests [==[--gtest_filter=EndToEndTest.LocalsShadowingAndComparisons]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[EndToEndTest.LocalsShadowingAndComparisons]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:106]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[EndToEndTest.ShortCircuitPreventsDivideByZero]=]  /home/larp/code/projects/compiler/build/x64c_tests [==[--gtest_filter=EndToEndTest.ShortCircuitPreventsDivideByZero]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[EndToEndTest.ShortCircuitPreventsDivideByZero]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:122]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[DiagnosticsTest.RejectsSemanticErrors]=]  /home/larp/code/projects/compiler/build/x64c_tests [==[--gtest_filter=DiagnosticsTest.RejectsSemanticErrors]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiagnosticsTest.RejectsSemanticErrors]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:135]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
set(x64c_tests_TESTS [==[ArenaTest.MultiBlockAndAlignment]==] [==[LexerTest.MaximalMunchAndInvalidNumbers]==] [==[EndToEndTest.ArithmeticAndPrecedence]==] [==[EndToEndTest.LocalsShadowingAndComparisons]==] [==[EndToEndTest.ShortCircuitPreventsDivideByZero]==] [==[DiagnosticsTest.RejectsSemanticErrors]==])
