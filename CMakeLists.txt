cmake_minimum_required(VERSION 3.20) # [MODIFIED] 推荐升级到 3.20 以更好地支持 C++20 和 vcpkg

# 定义项目名称、版本号以及使用的语言（C++）
project(DreamLyricParser VERSION 0.1.0 LANGUAGES CXX)

# ==============================================================================
# 依赖查找
# ==============================================================================
# 确保在运行 cmake 时指定了 -DCMAKE_TOOLCHAIN_FILE=.../scripts/buildsystems/vcpkg.cmake
find_package(lexy CONFIG REQUIRED)

# ==============================================================================
# C++ 标准设置
# ==============================================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ==============================================================================
# 源文件与头文件列表
# ==============================================================================
set(DREAMLYRICPARSER_HEADERS
        include/DreamLyricParser/Internal/RawTypes.hpp
        include/DreamLyricParser/Parsers/Parser_LRC.hpp
        include/DreamLyricParser/Parsers/Parser_ESLyric.hpp
        include/DreamLyricParser/Parsers/Parser_YRC.hpp
        include/DreamLyricParser/Parsers/Parser_QRC.hpp
        include/DreamLyricParser/Parsers/Parser_LYS.hpp
        include/DreamLyricParser/Parsers/Parser_TTML.hpp
        include/DreamLyricParser/Parsers/Parser_ASS.hpp
        include/DreamLyricParser/Parsers/Parser_DMPUL.hpp
        include/DreamLyricParser/Parser.hpp
        include/DreamLyricParser/Types.hpp
        include/DreamLyricParser/Utils.hpp
        include/DreamLyricParser/Export.hpp
)

set(DREAMLYRICPARSER_SOURCES
        src/Parser.cpp
        src/Types.cpp
        src/Parsers/Parser_LRC.cpp
        src/Parsers/Parser_ESLyric.cpp
        src/Parsers/Parser_LYS.cpp
        src/Parsers/Parser_QRC.cpp
        src/Parsers/Parser_YRC.cpp
)

# ==============================================================================
# 静态库目标 (Static Library)
# ==============================================================================
add_library(DreamLyricParserStatic STATIC ${DREAMLYRICPARSER_HEADERS} ${DREAMLYRICPARSER_SOURCES})
add_library(DreamLyricParser::Static ALIAS DreamLyricParserStatic)

target_include_directories(DreamLyricParserStatic
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# 链接 lexy 到静态库
# 使用 PRIVATE 是因为我们通常不在头文件中暴露 lexy 的类型给外部用户
target_link_libraries(DreamLyricParserStatic PRIVATE foonathan::lexy)

target_compile_features(DreamLyricParserStatic PUBLIC cxx_std_20)

set_target_properties(DreamLyricParserStatic PROPERTIES OUTPUT_NAME DreamLyricParser_static)

# ==============================================================================
# 动态库目标 (Shared Library)
# ==============================================================================
add_library(DreamLyricParserShared SHARED ${DREAMLYRICPARSER_HEADERS} ${DREAMLYRICPARSER_SOURCES})
add_library(DreamLyricParser::Shared ALIAS DreamLyricParserShared)

target_include_directories(DreamLyricParserShared
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# 链接 lexy 到动态库
target_link_libraries(DreamLyricParserShared PRIVATE foonathan::lexy)

target_compile_features(DreamLyricParserShared PUBLIC cxx_std_20)

set_target_properties(DreamLyricParserShared
        PROPERTIES
        OUTPUT_NAME DreamLyricParser
        POSITION_INDEPENDENT_CODE ON
        WINDOWS_EXPORT_ALL_SYMBOLS OFF
)

target_compile_definitions(DreamLyricParserShared
        PRIVATE DREAMLYRICPARSER_EXPORTS
        PUBLIC DREAMLYRICPARSER_BUILD_SHARED
)

# ==============================================================================
# 编译器选项与警告设置
# ==============================================================================
if (MSVC)
    target_compile_options(DreamLyricParserStatic PRIVATE /W4 /permissive- /utf-8)
    target_compile_options(DreamLyricParserShared PRIVATE /W4 /permissive- /utf-8)

    # [UE集成关键点]
    # UE 默认使用 /MD (MultiThreadedDLL)，所以这里显式设置是正确的。
    # 这样静态库链接进 UE 时不会出现 Runtime Library Mismatch 错误。
    set_property(TARGET DreamLyricParserShared PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    set_property(TARGET DreamLyricParserStatic PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
else ()
    target_compile_options(DreamLyricParserStatic PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(DreamLyricParserShared PRIVATE -Wall -Wextra -Wpedantic)
endif ()

# ==============================================================================
# 示例程序构建 (可选)
# ==============================================================================
option(DREAMLYRICPARSER_BUILD_EXAMPLES "Build DreamLyricParser examples" ON)

if (DREAMLYRICPARSER_BUILD_EXAMPLES)
    # 示例 1: 简单的测试程序
    add_executable(DreamLyricParserExample examples/simple.cpp)
    # 链接静态库版本的 Parsers
    target_link_libraries(DreamLyricParserExample PRIVATE DreamLyricParser::Static)
    target_compile_features(DreamLyricParserExample PRIVATE cxx_std_20)

    if (MSVC)
        target_compile_options(DreamLyricParserExample PRIVATE /W4 /permissive- /utf-8)
    else ()
        target_compile_options(DreamLyricParserExample PRIVATE -Wall -Wextra -Wpedantic)
    endif ()

    # 示例 2: 命令行工具
    add_executable(DreamLyricParserCLI examples/cli.cpp)
    target_link_libraries(DreamLyricParserCLI PRIVATE DreamLyricParser::Static)
    target_compile_features(DreamLyricParserCLI PRIVATE cxx_std_20)

    if (MSVC)
        target_compile_options(DreamLyricParserCLI PRIVATE /W4 /permissive- /utf-8)
    else ()
        target_compile_options(DreamLyricParserCLI PRIVATE -Wall -Wextra -Wpedantic)
    endif ()
endif ()