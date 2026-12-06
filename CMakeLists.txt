cmake_minimum_required(VERSION 3.15)
project(Sentinel VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -- Header-only library target -----------------------------------------------
add_library(sentinel INTERFACE)
target_include_directories(sentinel INTERFACE include)

if(WIN32)
    target_link_libraries(sentinel INTERFACE dbghelp)
endif()

if(MSVC)
    target_compile_definitions(sentinel INTERFACE _CRT_SECURE_NO_WARNINGS)
    # 소스는 UTF-8 이다. 이걸 주지 않으면 MSVC 가 시스템 코드 페이지로
    # 읽는다. 한국어 Windows(CP949)에서는 한글 주석의 마지막 바이트가
    # 줄바꿈과 짝지어져 한 글자로 소비되는 일이 생기고, 그러면 // 주석이
    # 다음 줄까지 이어져 코드가 주석 안으로 사라진다. 경고 C4819 가 그
    # 신호인데 경고라서 그냥 지나치기 쉽다.
    target_compile_options(sentinel INTERFACE /utf-8)
    target_compile_options(sentinel INTERFACE /Zi /W4
        /wd4100   # unreferenced formal parameter
        /wd4702   # unreachable code
        /wd4717   # recursive on all control paths (stack overflow test)
    )
elseif(APPLE)
    target_compile_options(sentinel INTERFACE -g -Wall -Wextra)
endif()

# -- Unit tests (no operator new/delete override) -----------------------------
add_executable(test_main tests/test_main.cpp)
target_link_libraries(test_main PRIVATE sentinel)
target_include_directories(test_main PRIVATE tests)

# -- Crash tests (separate processes, each with SENTINEL_IMPLEMENTATION) ------
set(CRASH_TESTS
    crash_null_deref
    crash_cross_thread_free
    crash_double_free
    crash_buffer_overflow
    crash_use_after_free
    crash_stack_overflow
    crash_hostile_names
)

foreach(test ${CRASH_TESTS})
    add_executable(${test} tests/crash_tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE sentinel)
endforeach()

# -- Examples -----------------------------------------------------------------
set(EXAMPLES
    basic_usage
    multi_thread_demo
)

foreach(ex ${EXAMPLES})
    add_executable(${ex} examples/${ex}.cpp)
    target_link_libraries(${ex} PRIVATE sentinel)
endforeach()

# -- Debug symbols (essential for stack-trace resolution) ----------------------
if(MSVC)
    foreach(tgt test_main ${CRASH_TESTS} ${EXAMPLES})
        target_link_options(${tgt} PRIVATE /DEBUG)
    endforeach()
endif()
