# run_tests.sh —— 批量运行 tests/cases.txt 并比对 stdout
# 用法：bash tests/run_tests.sh   （或 make test）
#
# cases.txt 每行一条用例，格式：
#   名称 @@ 输入（多条命令用 \n 分隔）@@ 期望输出（\n 表示换行）
# 每条用例在独立的临时目录中运行，stderr 丢弃，只比对 stdout。

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BIN="$ROOT_DIR/minishell"
CASES="$SCRIPT_DIR/cases.txt"

if [ ! -x "$BIN" ]; then
    echo "[build] 未找到 $BIN，先执行 make ..."
    (cd "$ROOT_DIR" && make) || { echo "编译失败，无法测试"; exit 1; }
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

pass=0
fail=0
total=0

while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in
        ''|'#'*) continue ;;
    esac
    # 需要两个 " @@ " 分隔符
    if [[ "$line" != *" @@ "*" @@ "* ]]; then
        echo "跳过无法解析的行: $line"
        continue
    fi

    name="${line%% @@ *}"
    rest="${line#* @@ }"
    input="${rest%% @@ *}"
    expected_raw="${rest#* @@ }"

    total=$((total + 1))
    tdir="$WORK_DIR/t$total"
    mkdir -p "$tdir"

    expected="$(printf '%b' "$expected_raw")"
    actual="$(cd "$tdir" && printf '%b\n' "$input" | "$BIN" 2>/dev/null)"

    if [ "$actual" = "$expected" ]; then
        pass=$((pass + 1))
        echo "  PASS  $name"
    else
        fail=$((fail + 1))
        echo "  FAIL  $name"
        echo "        input    : $input"
        echo "        expected : $(printf '%q' "$expected")"
        echo "        actual   : $(printf '%q' "$actual")"
    fi
done < "$CASES"

echo "--------------------------------------------"
echo "结果: 通过 $pass / $total，失败 $fail"
[ "$fail" -eq 0 ]
