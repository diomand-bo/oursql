#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-9010}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SERVER_LOG="$(mktemp)"
CLIENT_LOG="$(mktemp)"
DB_NAME="codex_stage2_$$"

cleanup() {
    if [[ -n "${SERVER_PID:-}" ]] && kill -0 "$SERVER_PID" 2>/dev/null; then
        kill "$SERVER_PID" 2>/dev/null || true
    fi
    rm -f "$SERVER_LOG" "$CLIENT_LOG"
}
trap cleanup EXIT

cd "$ROOT_DIR"

./build/oursql_server "$PORT" >"$SERVER_LOG" 2>&1 &
SERVER_PID=$!
sleep 1

{
    echo "create database ${DB_NAME};"
    echo 'show databases;'
    echo "use ${DB_NAME};"
    echo 'create table student (id int primary, name string);'
    echo 'show tables;'
    echo 'insert into student values (1, "Alice");'
    echo 'insert into student values (2, "Bob"), (3, "Cindy");'
    echo 'select name from student where id > 1;'
    echo "drop database ${DB_NAME};"
    echo 'exit'
} | ./build/oursql_client "$PORT" >"$CLIENT_LOG"

cat "$CLIENT_LOG"

grep -q '2 row(s) inserted' "$CLIENT_LOG"
grep -q "$DB_NAME" "$CLIENT_LOG"
grep -q 'student' "$CLIENT_LOG"
grep -q 'Bob' "$CLIENT_LOG"
grep -q 'Cindy' "$CLIENT_LOG"
grep -q 'bye' "$CLIENT_LOG"

echo 'smoke test passed'
