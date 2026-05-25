# OurSQL 设计说明

## 总体架构

OurSQL 采用客户端/服务器架构：

```text
客户端 CLI
  -> 将 SQL 包装为 JSON
  -> 通过 TCP 发送给服务器
  -> 服务器解析 JSON 得到 SQL
  -> Lexer 词法分析
  -> Parser 语法分析
  -> Database 执行
  -> 文件系统读写
  -> 结果集序列化为 JSON
  -> 客户端解析 JSON 并显示 text 字段
```

默认监听地址：

```text
127.0.0.1:9000
```

## 模块结构

```text
src/client/main.cpp        客户端 CLI
src/server/main.cpp        TCP 服务器
src/common/protocol.h      长度前缀消息协议和 JSON 序列化
src/core/oursql_core.cpp   SQL 解析和数据库核心逻辑
src/core/oursql_core.h     Database 对外接口
src/containers/            自定义容器 OurString / OurVector
src/index/bplus_tree.h     动态 B+ 树
src/index/index.h          Index 索引包装类
tests/                     单元测试和 C/S 烟测
```

## 核心数据结构

项目中包含任务书建议的主要结构：

```cpp
struct Column;
struct Row;
struct Table;
struct ResultSet;
class Index;
class Database;
```

含义：

- `Column`：表中的列，保存列名、类型和主键标记。
- `Row`：表中的一行，内部是多个 `Value`。
- `Table`：表，包含列定义、行数据和主键索引。
- `ResultSet`：查询结果集，包含结果列、结果行和提示信息。
- `Index`：索引包装类，内部使用动态 B+ 树。
- `Database`：数据库执行入口。

## 自定义容器

为满足“不使用 STL 标准容器”的要求，项目实现了：

- `OurString`：动态字符串。
- `OurVector<T>`：动态数组模板。

核心代码中的字符串、列数组、行数组、表数组、SQL token 数组、索引条目数组等均使用自定义容器。

## 标识符规则

按照任务书要求，表名和列名必须满足：

```text
只包含小写英文字母 a-z
不包含下划线
不包含数字
不包含特殊字符
```

例如：

```sql
create table student (id int primary key, name string);
```

以下写法会报错：

```sql
create table student_info (id int);
create table Student (id int);
create table student (studentid int);
```

## 文件存储

每个数据库对应一个目录，每个表对应多个文件：

```text
data/<database>/<table>.schema
data/<database>/<table>.rows
data/<database>/<table>.PRIMARY.idx
```

说明：

- `.schema` 保存列名、类型和主键标记。
- `.rows` 保存表数据。
- `.PRIMARY.idx` 保存主键值到行号的映射。

当前 `.PRIMARY.idx` 不直接保存 B+ 树节点结构。服务器加载表时，会读取 `.PRIMARY.idx` 并重建内存中的 B+ 树。

## 数据类型

当前支持：

```text
int
double
string
bool
date
```

主键支持：

- `int`
- `double`
- `string`

主键不支持：

- `bool`
- `date`

默认值：

```text
int    -> 0
double -> 0.0
string -> null
bool   -> false
date   -> 1970-01-01
```

## 主键和索引

支持三种主键定义方式：

字段级主键：

```sql
create table student (id int primary key, name string);
```

建表时表级主键：

```sql
create table score (
  studentid int,
  courseid int,
  grade int,
  primary key (studentid, courseid)
);
```

建表后添加主键：

```sql
alter table teacher add primary key (id);
```

主键索引名称固定为 `PRIMARY`，对应文件：

```text
<table>.PRIMARY.idx
```

## B+ 树设计

当前索引使用内存动态 B+ 树，支持：

- 动态插入。
- 叶子节点分裂。
- 内部节点分裂。
- 动态删除。
- 删除后的借位。
- 删除后的合并。
- 根节点高度调整。
- 叶子链表范围扫描。

索引排序规则：

- `int` 主键按数值排序。
- `double` 主键按数值排序。
- `string` 主键按字典序排序。

## 查询优化

单列主键条件支持索引：

```sql
select * from student where id = 1;
select * from student where id >= 1;
select * from student where id <> 1;
```

支持的比较符：

```text
=
<
>
<=
>=
<>
```

联合主键在所有主键列都使用等值条件时可以走索引：

```sql
select * from score where studentid = 1001 and courseid = 2;
```

如果只提供联合主键的一部分，则退回全表扫描：

```sql
select * from score where studentid = 1001;
```

## JSON 通信协议

客户端请求：

```json
{
  "sql": "select * from student where id = 1;"
}
```

服务器成功响应：

```json
{
  "ok": true,
  "columns": ["id", "name"],
  "rows": [["1", "Alice"]],
  "message": "1 row(s)",
  "text": "id | name\n1 | Alice\n1 row(s)\n"
}
```

服务器错误响应：

```json
{
  "ok": false,
  "error": "duplicate primary key",
  "text": "ERROR: duplicate primary key\n"
}
```

调试 JSON：

```bash
./build/oursql_server 9000 --debug-json
./build/oursql_client 9000 --debug-json
```

## 当前限制

- 只支持 `AND`，不支持 `OR`。
- 不支持括号表达式。
- 不支持 `join`。
- 不支持事务。
- 不支持并发控制。
- 非主键列暂时没有独立索引。
- B+ 树节点结构暂时只保存在内存中。
