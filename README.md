# OurSQL

OurSQL 是一个使用 C++20 实现的微型关系型数据库管理系统课程项目。当前目标是对标 MySQL 的基本使用方式，实现 SQL 解析、文件存储、客户端/服务器通信、主键约束、B+ 树索引和基础查询优化。

## 当前进度

项目已经完成到第 7 步：

1. **基础 SQL 和文件存储**
   - 支持数据库创建、删除、切换和查看。
   - 支持表创建、删除和查看。
   - 支持 `insert`、`select`、`update`、`delete`。
   - 表结构保存为 `.schema` 文件。
   - 表数据保存为 `.rows` 文件。

2. **客户端 / 服务器架构**
   - `oursql_server` 负责接收 SQL、解析 SQL、执行数据库操作。
   - `oursql_client` 负责输入 SQL 并显示服务器返回结果。
   - 客户端和服务器通过 TCP 通信，默认端口为 `9000`。
   - 网络消息使用长度前缀传输，消息内容采用 JSON 格式。
   - 客户端请求格式包含 `sql` 字段，服务器响应包含 `ok`、`columns`、`rows`、`message`、`error`、`text` 等字段。

3. **自定义容器**
   - 已实现 `OurString`。
   - 已实现 `OurVector<T>`。
   - 核心代码已尽量使用自定义容器替代 STL 标准容器。

4. **主键约束和索引文件**
   - 支持 `primary key`。
   - 支持单列主键。
   - 支持联合主键。
   - 插入重复主键会报错。
   - 每张有主键的表会生成 `<table>.PRIMARY.idx`。

5. **动态 B+ 树索引**
   - 支持动态插入。
   - 支持节点分裂。
   - 支持动态删除。
   - 支持删除后的借位、合并和根节点高度调整。
   - `int` 主键按数值排序。
   - `double` 主键按数值排序。
   - `string` 主键按字典序排序。

6. **索引查询优化和 EXPLAIN**
   - 单列主键支持 `=`、`<`、`>`、`<=`、`>=`、`<>` 索引查询。
   - `select`、`update`、`delete` 都可以使用主键索引。
   - 支持 `explain` 判断查询是 `INDEX SCAN` 还是 `TABLE SCAN`。

7. **AND 条件和联合主键查询**
   - `where` 支持多个条件用 `and` 连接。
   - 联合主键在所有主键列都使用等值条件时可以走索引。
   - 示例：
     ```sql
     select * from favor where userid = 1 and productid = 2;
     ```

## 支持的数据类型

当前支持以下数据类型：

```text
int
double
string
bool
date
```

说明：

- `int` 可以做主键。
- `double` 可以做主键。
- `string` 可以做主键。
- `bool` 不能做主键。
- `date` 不能做主键。
- `bool` 支持 `true`、`false`、`1`、`0`，输出时统一显示为 `true` 或 `false`。
- `date` 格式必须是 `YYYY-MM-DD`。
- `alter table ... add <column> double;` 会给旧数据补默认值 `0.0`。

## 支持的 SQL

### 数据库操作

```sql
create database <dbname>;
drop database <dbname>;
show databases;
use <dbname>;
```

### 表操作

表名和列名必须只包含小写英文字母 `a-z`，不能包含下划线、数字和特殊字符。

```sql
create table <table> (
  <column> int,
  <column> string
);

create table <table> (
  id int primary key,
  name string
);

create table <table> (
  userid int,
  productid int,
  goods string,
  primary key (userid, productid)
);

alter table <table> add <column> <type>;
alter table <table> drop <column>;
alter table <table> add primary key (<column>, ...);

drop table <table>;
show tables;
```

### 插入

```sql
insert into <table> values (<value>, <value>);
insert into <table> values (<value>, <value>), (<value>, <value>);
insert into <table> (<column>, <column>) values (<value>, <value>);
```

如果指定了列名，未指定的列会使用默认值：

```text
int    -> 0
double -> 0.0
string -> null
bool   -> false
date   -> 1970-01-01
```

### 查询

```sql
select * from <table>;
select <column> from <table>;
select <column>, <column> from <table> where <condition>;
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

支持 `and`：

```sql
select * from score where studentid = 1001 and courseid = 2;
select * from product where price >= 10.0 and active = true;
```

### 更新

```sql
update <table> set <column> = <value>;
update <table> set <column> = <value> where <condition>;
update <table> set <column> = <value> where <condition> and <condition>;
```

### 删除

```sql
delete <table>;
delete <table> where <condition>;
delete from <table> where <condition>;
delete from <table> where <condition> and <condition>;
```

### 执行计划

```sql
explain select * from food where id = 8;
explain select * from food where name = 'apple';
explain select * from favor where userid = 1 and productid = 2;
```

可能输出：

```text
plan
INDEX SCAN food.PRIMARY
```

或：

```text
plan
TABLE SCAN food
```

## 文件存储

数据默认保存在 `data/` 目录下：

```text
data/
  <database>/
    <table>.schema
    <table>.rows
    <table>.PRIMARY.idx
```

说明：

- `.schema` 保存表结构。
- `.rows` 保存表数据。
- `.PRIMARY.idx` 保存主键值到行号的映射。

当前 B+ 树节点结构保存在服务器运行时的内存中，`.PRIMARY.idx` 并不直接保存 B+ 树节点、父子关系或叶子链表。服务器加载表时，会根据 `.PRIMARY.idx` 重建内存中的 B+ 树。

## 客户端 / 服务器 JSON 协议

客户端发送 SQL 时，会包装为 JSON：

```json
{
  "sql": "select * from student where id = 1;"
}
```

服务器返回成功结果：

```json
{
  "ok": true,
  "columns": ["id", "name"],
  "rows": [["1", "Alice"]],
  "message": "1 row(s)",
  "text": "id | name\n1 | Alice\n1 row(s)\n"
}
```

服务器返回错误：

```json
{
  "ok": false,
  "error": "duplicate primary key",
  "text": "ERROR: duplicate primary key\n"
}
```

客户端为了保持交互体验，会解析 JSON 后显示 `text` 字段。

如果需要在终端里直接查看 JSON，可以加 `--debug-json`：

```bash
./build/oursql_server 9000 --debug-json
./build/oursql_client 9000 --debug-json
```

开启后会额外显示：

```text
[raw request]
{"sql":"select * from student;\n"}

[raw response]
{"ok":true,"columns":["id","name"],"rows":[["1","Alice"]],"message":"1 row(s)","text":"id | name\n1 | Alice\n1 row(s)\n"}
```

## 构建和运行

在 WSL/Linux 环境下运行：

```bash
cmake -S . -B build
cmake --build build
```

启动服务器：

```bash
./build/oursql_server
```

另开一个终端启动客户端：

```bash
./build/oursql_client
```

退出客户端：

```text
exit
```

或：

```text
.exit
```

## 示例

```sql
create database trail;
use trail;

create table student (
  id int primary key,
  name string,
  score double,
  active bool,
  birthday date
);

insert into student values (1, 'Alice', 95.5, true, '2004-01-02');
insert into student values (2, 'Bob', 88.0, 1, '2003-12-18');

select name from student where id = 1;
select name from student where score >= 90.0 and active = true;

explain select name from student where id = 1;

update student set name = 'Bobby' where id = 2;
delete from student where id = 1;
```

联合主键示例：

```sql
create table favor (
  userid int,
  productid int,
  goods string,
  primary key (userid, productid)
);

insert into favor values (1, 100, 'milk');
insert into favor values (1, 101, 'bread');

explain select goods from favor where userid = 1 and productid = 100;
select goods from favor where userid = 1 and productid = 100;
```

## 测试

运行单元测试：

```bash
ctest --test-dir build --output-on-failure
```

运行客户端/服务器烟测：

```bash
tests/smoke_cs.sh 9028
```

常用完整验证流程：

```bash
cmake -S . -B build
cmake --build build -j2
ctest --test-dir build --output-on-failure
tests/smoke_cs.sh 9028
```

## 后续计划

后续可以继续实现：

- 非主键索引：`create index` / `drop index`。
- `order by`。
- `limit`。
- 聚合函数，例如 `count`。
- 页式存储，把行号升级为 `page_id + slot_id`。
- 磁盘级 B+ 树，把 B+ 树节点持久化到磁盘页。
- 简单事务：`begin`、`commit`、`rollback`。
