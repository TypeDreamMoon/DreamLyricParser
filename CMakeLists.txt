cmake_minimum_required(VERSION 3.16)

project(DreamLyricParser VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(DREAMLYRICPARSER_HEADERS
    include/DreamLyricParser/DreamLyricParser.hpp
    include/DreamLyricParser/DreamLyricParserConstant.hpp
    include/DreamLyricParser/Export.hpp
    include/DreamLyricParser/Parser_Ass.hpp
    include/DreamLyricParser/Parser_Interface.hpp
    include/DreamLyricParser/Parser_Lrc.hpp
    include/DreamLyricParser/Parser_Srt.hpp
    include/DreamLyricParser/Parser_TimeGroup.hpp
    include/DreamLyricParser/Types.hpp
    include/DreamLyricParser/Utils.hpp
)

set(DREAMLYRICPARSER_SOURCES
    src/Parser_Ass.cpp
    src/Parser_Factory.cpp
    src/Parser_Lrc.cpp
    src/Parser_Srt.cpp
    src/Parser_TimeGroup.cpp
    src/Types.cpp
)

add_library(DreamLyricParserStatic STATIC ${DREAMLYRICPARSER_HEADERS} ${DREAMLYRICPARSER_SOURCES})
add_library(DreamLyricParser::Static ALIAS DreamLyricParserStatic)

target_include_directories(DreamLyricParserStatic
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(DreamLyricParserStatic PUBLIC cxx_std_17)

set_target_properties(DreamLyricParserStatic PROPERTIES OUTPUT_NAME DreamLyricParser)

add_library(DreamLyricParserShared SHARED ${DREAMLYRICPARSER_HEADERS} ${DREAMLYRICPARSER_SOURCES})
add_library(DreamLyricParser::Shared ALIAS DreamLyricParserShared)

target_include_directories(DreamLyricParserShared
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(DreamLyricParserShared PUBLIC cxx_std_17)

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

if (MSVC)
    # Set UTF-8 encoding to suppress C4819 warnings for Chinese comments
    target_compile_options(DreamLyricParserStatic PRIVATE /W4 /permissive- /utf-8)
    target_compile_options(DreamLyricParserShared PRIVATE /W4 /permissive- /utf-8)
    
    # 设置运行时库为动态链接 (/MD)，确保与其他程序兼容
    # 这对于DLL和静态库都非常重要，因为静态链接运行时库(/MT)会导致ABI不兼容
    # 使用动态运行时库可以避免运行时库冲突，并且与大多数程序兼容
    set_property(TARGET DreamLyricParserShared PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    set_property(TARGET DreamLyricParserStatic PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    
    # 注意：标准库会自动链接，不需要显式链接
    # 如果遇到 __std_search_1 等标准库内部符号的链接错误，
    # 通常是因为调用程序使用了不同版本的标准库或不同的运行时库设置
    
    # 确保DLL导出所有必要的符号
    # 使用__declspec(dllexport)已经足够，不需要DEF文件
else ()
    target_compile_options(DreamLyricParserStatic PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(DreamLyricParserShared PRIVATE -Wall -Wextra -Wpedantic)
endif ()

option(DREAMLYRICPARSER_BUILD_EXAMPLES "Build DreamLyricParser examples" ON)

if (DREAMLYRICPARSER_BUILD_EXAMPLES)
    add_executable(DreamLyricParserExample examples/simple.cpp)
    target_link_libraries(DreamLyricParserExample PRIVATE DreamLyricParser::Static)
    target_compile_features(DreamLyricParserExample PRIVATE cxx_std_17)
    if (MSVC)
        target_compile_options(DreamLyricParserExample PRIVATE /W4 /permissive- /utf-8)
    else ()
        target_compile_options(DreamLyricParserExample PRIVATE -Wall -Wextra -Wpedantic)
    endif ()

    add_executable(DreamLyricParserCLI examples/cli.cpp)
    target_link_libraries(DreamLyricParserCLI PRIVATE DreamLyricParser::Static)
    target_compile_features(DreamLyricParserCLI PRIVATE cxx_std_17)
    if (MSVC)
        target_compile_options(DreamLyricParserCLI PRIVATE /W4 /permissive- /utf-8)
    else ()
        target_compile_options(DreamLyricParserCLI PRIVATE -Wall -Wextra -Wpedantic)
    endif ()
endif ()


