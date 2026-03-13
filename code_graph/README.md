# code_graph

`code_graph` 是一个用 C++ 编写的 C++ 代码库静态图构建器。

当前版本使用 Clang AST JSON 解析源码，但导入和查询已经全部切到原生 `mgclient`，并且依赖改成由 Conan 管理。也就是说：

- 代码解析：`clang++ -Xclang -ast-dump=json`
- 图写入：原生 `mgclient`
- 图查询：原生 `mgclient`
- 依赖管理：Conan
- 不再依赖本地 `mgclient` 源码目录或 `/tmp/mgclient-src`

## 功能

- 递归发现 C++ 翻译单元，或读取 `compile_commands.json`
- 提取文件、命名空间、类型、函数、字段
- 提取调用关系 `CALLS`
- 提取继承关系 `INHERITS`
- 通过 `mgclient` 直接写入 Memgraph
- 通过 `mgclient` 直接查询 Memgraph，并输出 JSON 或 CSV

## 构建

先安装 Conan。推荐直接装到当前用户环境，不会放在 `/tmp`：

```bash
python3 -m pip install --user conan
```

然后初始化 Conan profile：

```bash
~/.local/bin/conan profile detect --force
```

再安装依赖并生成 CMake toolchain：

```bash
~/.local/bin/conan install . \
  --output-folder=build \
  --build=missing \
  -s build_type=Release \
  -s compiler.cppstd=20
```

最后构建项目：

```bash
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=build/conan_toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Conan 默认把包缓存到用户目录，例如 Linux 下一般是：

```bash
~/.conan2/
```

所以不会像 `/tmp` 那样随时被系统清掉。

## 直接入库

将代码图直接导入 Memgraph：

```bash
./build/code_graph index \
  --source-root /path/to/cpp/project \
  --clear
```

如果项目有 `compile_commands.json`：

```bash
./build/code_graph index \
  --source-root /path/to/cpp/project \
  --compile-commands /path/to/cpp/project/build/compile_commands.json \
  --clear
```

如果需要补充编译参数：

```bash
./build/code_graph index \
  --source-root /path/to/cpp/project \
  --compile-arg -Iinclude \
  --compile-arg -DMY_FLAG=1
```

Memgraph 连接参数：

```bash
./build/code_graph index \
  --source-root /path/to/cpp/project \
  --memgraph-host 127.0.0.1 \
  --memgraph-port 7687 \
  --memgraph-user "" \
  --memgraph-password ""
```

## 直接查询

执行任意 Cypher 查询并输出 JSON。注意，这里的“查询语言”仍然是 Cypher，但执行通道已经是原生 `mgclient`，不是 `.cypher` 文件中转，也不是 `mgconsole`：

```bash
./build/code_graph query \
  --cypher 'MATCH (f:Function) RETURN f.qualified_name AS name ORDER BY name'
```

从文件读取查询：

```bash
./build/code_graph query \
  --query-file query.cypher
```

输出 CSV：

```bash
./build/code_graph query \
  --cypher 'MATCH (n) RETURN count(n) AS nodes' \
  --format csv
```

也支持 stdin，适合 agent：

```bash
printf 'MATCH (caller:Function)-[:CALLS]->(callee:Function) RETURN caller.qualified_name AS caller, callee.qualified_name AS callee LIMIT 10' \
  | ./build/code_graph query
```

## 当前图模型

节点标签：

- `File`
- `Namespace`
- `Type`
- `Function`
- `Field`

边类型：

- `CONTAINS`
- `DECLARES`
- `HAS_FIELD`
- `INHERITS`
- `CALLS`

## 示例查询

查询所有函数：

```bash
./build/code_graph query \
  --cypher 'MATCH (f:Function) RETURN f.qualified_name AS name, f.signature AS signature ORDER BY name'
```

查询 `demo::caller` 调用了谁：

```bash
./build/code_graph query \
  --cypher 'MATCH (caller:Function {qualified_name: "demo::caller"})-[:CALLS]->(callee:Function) RETURN callee.qualified_name AS callee ORDER BY callee'
```

查询继承关系：

```bash
./build/code_graph query \
  --cypher 'MATCH (child:Type)-[:INHERITS]->(base:Type) RETURN child.qualified_name AS child, base.qualified_name AS base'
```

## 当前限制

- 调用关系对重载函数仍然是“尽量解析”，不是完整语义绑定
- 解析阶段仍然使用 Clang JSON AST，不是 `libclang` / `clang tooling` 原生 AST API
- 构建机器需要先安装 Conan
