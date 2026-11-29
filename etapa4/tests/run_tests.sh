#!/usr/bin/env bash
# run_tests.sh — Testes de execução da Etapa 4 (Assembly x86-64)
# INF01083 — Linguagens de Programação II / Compiladores — 2026/2

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$SCRIPT_DIR/.."
COMPILER="$ROOT_DIR/lara"
[ ! -x "$COMPILER" ] && [ -x "$ROOT_DIR/compilador" ] && COMPILER="$ROOT_DIR/compilador"

if [ ! -x "$COMPILER" ]; then
    echo "Compilando 'lara'..."
    (cd "$ROOT_DIR" && make >/dev/null 2>&1)
    if [ ! -x "$COMPILER" ]; then
        echo "ERRO: compilador '$COMPILER' não encontrado. Execute 'make' primeiro."
        exit 1
    fi
fi

passed=0
failed=0
skipped=0

LINUX=0
[[ "$(uname)" == "Linux" ]] && LINUX=1

echo "========================================================"
echo "=== ETAPA 4: Testes de Geração de Assembly e Execução ==="
echo "========================================================"
echo ""

echo "--- Testes VÁLIDOS (Compilação para x86-64 e Execução) ---"
for f in "$SCRIPT_DIR/valid/"*.lc; do
    base="$(basename "$f")"
    expected="${f%.lc}.expected"
    actual_tmp="/tmp/_actual_e4_$$.txt"
    asm_tmp="/tmp/_test_e4_$$.s"
    bin_tmp="/tmp/_test_e4_$$.bin"

    if [ ! -f "$expected" ]; then
        echo "  [PULANDO] (sem .expected): $base"
        continue
    fi

    # 1. Gera código assembly
    "$COMPILER" < "$f" > "$asm_tmp" 2>/dev/null
    exit_code=$?
    if [ $exit_code -ne 0 ] || [ ! -s "$asm_tmp" ]; then
        echo "  [FALHOU] Compilação para assembly: $base"
        failed=$((failed + 1))
        rm -f "$asm_tmp"
        continue
    fi

    if [ "$LINUX" -eq 0 ]; then
        echo "  [PULADO] Execução requer Linux x86-64: $base"
        skipped=$((skipped + 1))
        rm -f "$asm_tmp"
        continue
    fi

    # 2. Monta e linka com GCC
    gcc "$asm_tmp" -o "$bin_tmp" -no-pie -z noexecstack 2>/dev/null
    if [ $? -ne 0 ]; then
        echo "  [FALHOU] Montagem/Linkagem (gcc): $base"
        failed=$((failed + 1))
        rm -f "$asm_tmp" "$bin_tmp"
        continue
    fi

    # 3. Executa binário e captura saída
    timeout 2s "$bin_tmp" > "$actual_tmp" 2>/dev/null
    exec_ret=$?
    if [ $exec_ret -eq 124 ]; then
        echo "  [FALHOU] Tempo limite excedido (loop infinito): $base"
        failed=$((failed + 1))
        rm -f "$asm_tmp" "$bin_tmp" "$actual_tmp"
        continue
    fi
    diff -u "$expected" "$actual_tmp" >/dev/null 2>&1
    if [ $? -eq 0 ]; then
        echo "  [OK] $base"
        passed=$((passed + 1))
    else
        echo "  [FALHOU] Saída incorreta: $base"
        echo "         Diferença:"
        diff -u "$expected" "$actual_tmp" | head -15 | sed 's/^/         /'
        failed=$((failed + 1))
    fi

    rm -f "$asm_tmp" "$bin_tmp" "$actual_tmp"
done

echo ""
echo "--- Testes INVÁLIDOS (Devem ser rejeitados pelo frontend) ---"
for f in "$SCRIPT_DIR/invalid/"*.lc; do
    base="$(basename "$f")"
    "$COMPILER" < "$f" > /dev/null 2>&1
    if [ $? -ne 0 ]; then
        echo "  [OK - Rejeitado com sucesso] $base"
        passed=$((passed + 1))
    else
        echo "  [FALHOU - Deveria ter sido rejeitado] $base"
        failed=$((failed + 1))
    fi
done

echo ""
echo "========================================================"
echo " Resultado: $passed passou(aram), $failed falhou(aram), $skipped pulado(s)"
echo "========================================================"

[ $failed -eq 0 ] && exit 0 || exit 1
