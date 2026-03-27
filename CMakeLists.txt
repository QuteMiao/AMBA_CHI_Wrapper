cmake_minimum_required(VERSION 3.10)
project(CHIWrapper VERSION 1.0 LANGUAGES CXX)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译器选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")

# 头文件目录
include_directories(${PROJECT_SOURCE_DIR}/include)

# 源文件
set(SOURCES
    src/chi_wrapper.cpp
    src/chi_module_a_impl.cpp
    src/chi_module_b_impl.cpp
)

# 可执行文件
add_executable(chi_wrapper_test
    test/chi_wrapper_test.cpp
    ${SOURCES}
)

# 目标属性
target_compile_options(chi_wrapper_test PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>
)

# 安装规则
install(TARGETS chi_wrapper_test
    RUNTIME DESTINATION bin
)

# 测试规则
enable_testing()
add_test(NAME chi_wrapper_test COMMAND chi_wrapper_test)

# 打印配置信息
message(STATUS "========================================")
message(STATUS "CHI Wrapper Build Configuration")
message(STATUS "========================================")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "========================================")
