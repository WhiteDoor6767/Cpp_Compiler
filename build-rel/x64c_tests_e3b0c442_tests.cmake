add_test([=[ArenaTest.MultiBlockAndAlignment]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=ArenaTest.MultiBlockAndAlignment]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[ArenaTest.MultiBlockAndAlignment]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:84]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[LexerTest.MaximalMunchAndInvalidNumbers]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=LexerTest.MaximalMunchAndInvalidNumbers]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[LexerTest.MaximalMunchAndInvalidNumbers]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:96]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[EndToEndTest.ArithmeticAndPrecedence]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=EndToEndTest.ArithmeticAndPrecedence]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[EndToEndTest.ArithmeticAndPrecedence]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:112]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[EndToEndTest.LocalsShadowingAndComparisons]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=EndToEndTest.LocalsShadowingAndComparisons]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[EndToEndTest.LocalsShadowingAndComparisons]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:118]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[EndToEndTest.ShortCircuitPreventsDivideByZero]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=EndToEndTest.ShortCircuitPreventsDivideByZero]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[EndToEndTest.ShortCircuitPreventsDivideByZero]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:134]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[DiagnosticsTest.RejectsSemanticErrors]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=DiagnosticsTest.RejectsSemanticErrors]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiagnosticsTest.RejectsSemanticErrors]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part1_test.cpp:147]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part2ControlFlow.IfElseAndElseIf]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part2ControlFlow.IfElseAndElseIf]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part2ControlFlow.IfElseAndElseIf]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part2_test.cpp:112]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part2ControlFlow.WhileLoopAndEarlyReturn]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part2ControlFlow.WhileLoopAndEarlyReturn]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part2ControlFlow.WhileLoopAndEarlyReturn]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part2_test.cpp:137]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part2FunctionsAndABI.RecursiveFibonacci]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part2FunctionsAndABI.RecursiveFibonacci]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part2FunctionsAndABI.RecursiveFibonacci]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part2_test.cpp:165]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part2FunctionsAndABI.SevenAndEightArgsStackAlignment]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part2FunctionsAndABI.SevenAndEightArgsStackAlignment]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part2FunctionsAndABI.SevenAndEightArgsStackAlignment]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part2_test.cpp:180]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part2ExternLibc.PrintfAndStringsWork]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part2ExternLibc.PrintfAndStringsWork]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part2ExternLibc.PrintfAndStringsWork]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part2_test.cpp:196]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part2Diagnostics.RejectsInvalidControlFlowAndCalls]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part2Diagnostics.RejectsInvalidControlFlowAndCalls]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part2Diagnostics.RejectsInvalidControlFlowAndCalls]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part2_test.cpp:214]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part3Optimizer.ConstantFoldBranchPruneAndDCE]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part3Optimizer.ConstantFoldBranchPruneAndDCE]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part3Optimizer.ConstantFoldBranchPruneAndDCE]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part3_test.cpp:102]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part3Optimizer.CopyPropRespectsOverwrite]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part3Optimizer.CopyPropRespectsOverwrite]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part3Optimizer.CopyPropRespectsOverwrite]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part3_test.cpp:131]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part3RegAlloc.TwelveLiveVariablesTriggerSpillsSafely]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part3RegAlloc.TwelveLiveVariablesTriggerSpillsSafely]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part3RegAlloc.TwelveLiveVariablesTriggerSpillsSafely]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part3_test.cpp:144]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part3Jit.LoopsRecursionSignedDivAndEightArgs]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part3Jit.LoopsRecursionSignedDivAndEightArgs]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part3Jit.LoopsRecursionSignedDivAndEightArgs]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part3_test.cpp:175]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[Part3Jit.ExternPrintfInsideMmapJit]=]  /home/larp/code/projects/compiler/build-rel/x64c_tests [==[--gtest_filter=Part3Jit.ExternPrintfInsideMmapJit]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[Part3Jit.ExternPrintfInsideMmapJit]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/larp/code/projects/compiler/tests/part3_test.cpp:203]==]
    WORKING_DIRECTORY [==[/home/larp/code/projects/compiler/build-rel]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
set(x64c_tests_TESTS [==[ArenaTest.MultiBlockAndAlignment]==] [==[LexerTest.MaximalMunchAndInvalidNumbers]==] [==[EndToEndTest.ArithmeticAndPrecedence]==] [==[EndToEndTest.LocalsShadowingAndComparisons]==] [==[EndToEndTest.ShortCircuitPreventsDivideByZero]==] [==[DiagnosticsTest.RejectsSemanticErrors]==] [==[Part2ControlFlow.IfElseAndElseIf]==] [==[Part2ControlFlow.WhileLoopAndEarlyReturn]==] [==[Part2FunctionsAndABI.RecursiveFibonacci]==] [==[Part2FunctionsAndABI.SevenAndEightArgsStackAlignment]==] [==[Part2ExternLibc.PrintfAndStringsWork]==] [==[Part2Diagnostics.RejectsInvalidControlFlowAndCalls]==] [==[Part3Optimizer.ConstantFoldBranchPruneAndDCE]==] [==[Part3Optimizer.CopyPropRespectsOverwrite]==] [==[Part3RegAlloc.TwelveLiveVariablesTriggerSpillsSafely]==] [==[Part3Jit.LoopsRecursionSignedDivAndEightArgs]==] [==[Part3Jit.ExternPrintfInsideMmapJit]==])
