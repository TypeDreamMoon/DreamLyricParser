# DreamLyricParser DLL 使用说明

## 在其他程序中使用 DLL

### 1. 必需的设置

在使用 DLL 时，**必须**在调用程序中定义 `DREAMLYRICPARSER_BUILD_SHARED` 宏（但**不要**定义 `DREAMLYRICPARSER_EXPORTS`）。

#### 在 CMake 项目中：

```cmake
target_compile_definitions(YourTarget PRIVATE DREAMLYRICPARSER_BUILD_SHARED)
target_link_libraries(YourTarget PRIVATE DreamLyricParser::Shared)
```

#### 在 Visual Studio 项目中：

1. 右键项目 -> 属性
2. C/C++ -> 预处理器 -> 预处理器定义
3. 添加：`DREAMLYRICPARSER_BUILD_SHARED`

#### 在代码中（不推荐，但可以）：

```cpp
#define DREAMLYRICPARSER_BUILD_SHARED
#include "DreamLyricParser/DreamLyricParser.hpp"
```

### 2. 运行时库要求

- DLL 使用 `/MD`（动态运行时库）
- 调用程序也必须使用 `/MD`（动态运行时库）
- 确保两者使用相同版本的 Visual C++ 运行时库

### 3. 架构匹配

- 确保 DLL 和调用程序使用相同的架构（都是 x64 或都是 x86）

### 4. 文件部署

将以下文件复制到调用程序的输出目录：
- `DreamLyricParser.dll`
- `DreamLyricParser.lib`（链接时需要）
- 头文件目录 `include/DreamLyricParser/`

### 5. 依赖的运行时库

确保系统安装了 Visual C++ Redistributable：
- Visual C++ 2015-2022 Redistributable (x64) 或 (x86)

### 6. 常见问题

#### 问题：链接错误 "无法解析的外部符号"
**解决**：确保定义了 `DREAMLYRICPARSER_BUILD_SHARED` 宏

#### 问题：运行时错误 "找不到 DLL"
**解决**：
1. 确保 `DreamLyricParser.dll` 在程序目录或系统 PATH 中
2. 检查架构是否匹配（x64 vs x86）

#### 问题：运行时库不匹配错误
**解决**：确保调用程序也使用 `/MD`（动态运行时库）

#### 问题：链接错误 "无法解析的外部符号 __std_search_1"
**原因**：这是标准库内部符号，通常发生在标准库版本不匹配或链接配置不正确时。

**解决方案**：
1. **确保使用相同的编译器版本**：DLL 和调用程序必须使用相同版本的 Visual Studio 编译器
2. **确保运行时库匹配**：两者都必须使用 `/MD`（动态运行时库）
3. **对于 Unreal Engine 项目**：
   - 在 `.Build.cs` 文件中添加：
   ```csharp
   PublicDefinitions.Add("DREAMLYRICPARSER_BUILD_SHARED");
   PublicAdditionalLibraries.Add("DreamLyricParser.lib");
   RuntimeDependencies.Add("$(TargetOutputDir)/DreamLyricParser.dll");
   ```
   - 确保项目使用动态运行时库（在 `BuildConfiguration.xml` 中设置）
   - 将 `DreamLyricParser.dll` 复制到 Unreal 项目的 `Binaries` 目录

#### 问题：运行时错误 "EXCEPTION_ACCESS_VIOLATION" 在析构函数中
**原因**：这是跨 DLL 边界传递包含 STL 容器的结构体导致的内存管理问题。当结构体在 DLL 中创建，但在调用程序中销毁时，STL 容器可能尝试在不同的堆中释放内存。

**解决方案**：
1. **已修复**：库已经为所有包含 STL 容器的结构体添加了显式析构函数，确保在 DLL 中正确释放
2. **确保使用相同版本的运行时库**：DLL 和调用程序必须使用相同版本的 Visual C++ 运行时库
3. **对于 Unreal Engine**：
   - 确保 Unreal 项目使用与 DLL 相同的 Visual Studio 版本编译
   - 确保两者都使用 `/MD`（动态运行时库）
   - 如果问题仍然存在，考虑在 DLL 中提供清理函数，而不是直接传递结构体

### 7. Unreal Engine 集成

在 Unreal Engine 项目中使用 DLL 时，需要在模块的 `.Build.cs` 文件中进行以下配置：

```csharp
using UnrealBuildTool;

public class YourModule : ModuleRules
{
    public YourModule(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        
        // 定义宏
        PublicDefinitions.Add("DREAMLYRICPARSER_BUILD_SHARED");
        
        // 添加包含目录
        PublicIncludePaths.Add("path/to/DreamLyricParser/include");
        
        // 链接库
        PublicAdditionalLibraries.Add("path/to/DreamLyricParser.lib");
        
        // 确保 DLL 被复制到输出目录
        RuntimeDependencies.Add("$(TargetOutputDir)/DreamLyricParser.dll");
        
        // 确保使用动态运行时库
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            PublicDefinitions.Add("_CRT_SECURE_NO_WARNINGS");
        }
    }
}
```

**重要提示**：
- 确保 Unreal Engine 项目也使用 `/MD`（动态运行时库）
- 将 `DreamLyricParser.dll` 放在项目的 `Binaries/Win64/` 目录中
- 确保 DLL 和 Unreal 项目使用相同版本的 Visual Studio 编译器

### 8. 示例代码

```cpp
#define DREAMLYRICPARSER_BUILD_SHARED  // 必须定义
#include "DreamLyricParser/DreamLyricParser.hpp"

using namespace dream_lyric_parser;

int main() {
    auto parser = CreateParser(FParserFormat::LrcEsLyric);
    // ... 使用解析器
    return 0;
}
```

