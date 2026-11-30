/*
 * asmgen.c — Gerador de Assembly x86-64 (ESQUELETO — Etapa 4)
 *
 * INF01083 — Linguagens de Programação II / Compiladores — 2026/2
 * UFRGS / INF — Prof. Leandro Krug Wives (adaptado de Prof. Nicolas Maillard)
 *
 * Traduz a lista de quádruplas TAC em código assembly GNU/AT&T para Linux x86-64.
 *
 * =====================================================================
 * TAREFAS DOS ALUNOS:
 *
 * TODO-E4-A: Em asmgen_instr(), implemente a tradução das operações
 *            aritméticas: TAC_ADD, TAC_SUB e TAC_MUL.
 *
 * TODO-E4-B: Em asmgen_instr(), implemente a tradução dos operadores
 *            relacionais: TAC_LT, TAC_GT, TAC_LE, TAC_GE, TAC_EQ e TAC_NE.
 *            (Dica: utilize a função relop_setcc fornecida).
 *
 * TODO-E4-C: Em asmgen_call(), implemente a convenção de chamadas System V ABI:
 *            passe os argumentos nos registradores da ABI (%rdi, %rsi, etc.)
 *            e recupere o retorno em %rax se houver resultado.
 * =====================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "asmgen.h"

/* Registradores para passagem de argumentos (ABI System V x86-64) */
static const char *arg_regs[] = {
    "%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"
};
static const int n_arg_regs = 6;

/* Mapeamento de operador relacional → instrução setcc (fornecido pronto) */
static const char *relop_setcc(tac_op_t op) __attribute__((unused));
static const char *relop_setcc(tac_op_t op)
{
    switch (op) {
        case TAC_LT: return "setl";
        case TAC_GT: return "setg";
        case TAC_LE: return "setle";
        case TAC_GE: return "setge";
        case TAC_EQ: return "sete";
        case TAC_NE: return "setne";
        default:     return "sete";
    }
}

/* -----------------------------------------------------------------------
 * asmgen_new / asmgen_free
 * ----------------------------------------------------------------------- */
asmgen_ctx_t *asmgen_new(FILE *out, symtab_t *symtab)
{
    asmgen_ctx_t *ctx = calloc(1, sizeof(asmgen_ctx_t));
    if (!ctx) return NULL;
    ctx->out          = out ? out : stdout;
    ctx->symtab       = symtab;
    ctx->var_capacity = 64;
    ctx->var_names    = calloc(ctx->var_capacity, sizeof(char *));
    ctx->var_offsets  = calloc(ctx->var_capacity, sizeof(int));
    return ctx;
}

void asmgen_free(asmgen_ctx_t *ctx)
{
    if (!ctx) return;
    for (int i = 0; i < ctx->var_count; i++)
        free(ctx->var_names[i]);
    free(ctx->var_names);
    free(ctx->var_offsets);
    free(ctx);
}

/* -----------------------------------------------------------------------
 * asmgen_var_register / asmgen_var_offset
 * ----------------------------------------------------------------------- */
void asmgen_var_register(asmgen_ctx_t *ctx, const char *name, int offset)
{
    for (int i = 0; i < ctx->var_count; i++)
        if (strcmp(ctx->var_names[i], name) == 0) {
            ctx->var_offsets[i] = offset;
            return;
        }
    if (ctx->var_count >= ctx->var_capacity) {
        ctx->var_capacity *= 2;
        ctx->var_names   = realloc(ctx->var_names,   ctx->var_capacity * sizeof(char *));
        ctx->var_offsets = realloc(ctx->var_offsets, ctx->var_capacity * sizeof(int));
    }
    ctx->var_names[ctx->var_count]   = strdup(name);
    ctx->var_offsets[ctx->var_count] = offset;
    ctx->var_count++;
}

int asmgen_var_offset(asmgen_ctx_t *ctx, const char *name)
{
    for (int i = 0; i < ctx->var_count; i++)
        if (strcmp(ctx->var_names[i], name) == 0)
            return ctx->var_offsets[i];
    return 0;
}

int asmgen_frame_offset(asmgen_ctx_t *ctx, int local_offset)
{
    (void)ctx;
    return -(local_offset + 8);
}

/* -----------------------------------------------------------------------
 * asmgen_operand — traduz nome TAC para representação AT&T
 * ----------------------------------------------------------------------- */
char *asmgen_operand(asmgen_ctx_t *ctx, const char *name)
{
    if (!name) return strdup("$0");

    /* Literal inteiro: "$N" */
    char *endptr;
    strtol(name, &endptr, 10);
    if (*endptr == '\0' && (isdigit((unsigned char)*name) || *name == '-')) {
        char *buf = malloc(strlen(name) + 3);
        sprintf(buf, "$%s", name);
        return buf;
    }

    /* Variável global: "nome(%rip)" */
    if (ctx->symtab) {
        sym_entry_t *e = symtab_lookup(ctx->symtab, name);
        if (e && e->scope == SYM_SCOPE_GLOBAL) {
            char *buf = malloc(strlen(name) + 10);
            sprintf(buf, "%s(%%rip)", name);
            return buf;
        }
    }

    /* Variável do sistema format strings */
    if (name[0] == '.') {
        char *buf = malloc(strlen(name) + 10);
        sprintf(buf, "%s(%%rip)", name);
        return buf;
    }

    /* Temporário ou variável local: offset no frame (%rbp) */
    int off = asmgen_var_offset(ctx, name);
    char *buf = malloc(32);
    sprintf(buf, "%d(%%rbp)", off);
    return buf;
}

/* -----------------------------------------------------------------------
 * asmgen_call — emite código para chamada de função (System V ABI)
 * ----------------------------------------------------------------------- */
static void asmgen_call(asmgen_ctx_t *ctx, const tac_instr_t *call_instr,
                        const char **params, int nparams)
{
    FILE *out = ctx->out;

    /*
     * TODO-E4-C: Carregue os primeiros argumentos nos registradores da ABI.
     *
     * A convenção do Linux x86-64 passa os primeiros 6 inteiros em:
     *   %rdi, %rsi, %rdx, %rcx, %r8, %r9 (disponíveis em arg_regs[i])
     *
     * Para cada i de 0 até min(nparams - 1, n_arg_regs - 1):
     *   1. Obtenha a representação do operando:
     *      char *src = asmgen_operand(ctx, params[i]);
     *   2. Emita instrução movq:
     *      fprintf(out, "    movq    %s, %s\n", src, arg_regs[i]);
     *   3. Libere src com free().
     */

    for (int i = 0; i < nparams && i < n_arg_regs; i++) {
        char *src = asmgen_operand(ctx, params[i]);
        fprintf(out, "    movq    %s, %s\n", src, arg_regs[i]);
        free(src);
    }

    /* Argumentos excedentes na pilha (fornecido pronto para funções com > 6 args) */
    int extra = nparams > n_arg_regs ? nparams - n_arg_regs : 0;
    if (extra % 2 != 0)
        fprintf(out, "    subq    $8, %%rsp\n");
    for (int i = nparams - 1; i >= n_arg_regs; i--) {
        char *src = asmgen_operand(ctx, params[i]);
        fprintf(out, "    pushq   %s\n", src);
        free(src);
    }

    /* Emite a chamada da função */
    fprintf(out, "    call    %s\n", call_instr->arg1);

    /* Limpeza de argumentos excedentes da pilha */
    if (extra > 0) {
        int cleanup = extra + (extra % 2 != 0 ? 1 : 0);
        fprintf(out, "    addq    $%d, %%rsp\n", cleanup * 8);
    }

    /*
     * TODO-E4-C: Se a chamada possui valor de retorno (call_instr->result != NULL):
     *   O resultado da função é devolvido pela ABI em %rax.
     *   Obtenha o operando de destino com asmgen_operand(ctx, call_instr->result),
     *   emita "    movq    %%rax, %s\n" e libere com free().
     */
    /* TODO-E4-C: implemente a recuperação de retorno aqui */

    if (call_instr->result != NULL) {
        char *dst = asmgen_operand(ctx, call_instr->result);
        fprintf(out, "    movq    %%rax, %s\n", dst);
        free(dst);
    }
}

/* -----------------------------------------------------------------------
 * asmgen_instr — traduz uma instrução TAC individual
 * ----------------------------------------------------------------------- */
void asmgen_instr(asmgen_ctx_t *ctx, const tac_instr_t *instr)
{
    FILE *out = ctx->out;
    if (!instr) return;

    switch (instr->op) {

        case TAC_DECL_LOCAL:
            break;

        case TAC_LABEL:
            fprintf(out, "%s:\n", instr->result);
            break;

        /* Exemplo fornecido pronto: Cópia simples (result = arg1) */
        case TAC_COPY: {
            char *src = asmgen_operand(ctx, instr->arg1);
            char *dst = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", src);
            fprintf(out, "    movq    %%rax, %s\n", dst);
            free(src); free(dst);
            break;
        }

        /* Exemplo fornecido pronto: Negação aritmética (result = -arg1) */
        case TAC_NEG: {
            char *src = asmgen_operand(ctx, instr->arg1);
            char *dst = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", src);
            fprintf(out, "    negq    %%rax\n");
            fprintf(out, "    movq    %%rax, %s\n", dst);
            free(src); free(dst);
            break;
        }

        /*
         * TODO-E4-A: Implemente TAC_ADD (result = arg1 + arg2)
         *
         * Emita:
         *   movq arg1, %rax
         *   addq arg2, %rax
         *   movq %rax, result
         *
         * Lembre-se de obter os operandos via asmgen_operand(ctx, ...)
         * e liberar a memória com free().
         */
        case TAC_ADD: {
            char *a = asmgen_operand(ctx, instr->arg1);
            char *b = asmgen_operand(ctx, instr->arg2);
            char *d = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", a);
            fprintf(out, "    addq    %s, %%rax\n", b);
            fprintf(out, "    movq    %%rax, %s\n", d);
            free(a); free(b); free(d);
            break;
        }

        /*
         * TODO-E4-A: Implemente TAC_SUB (result = arg1 - arg2)
         *
         * Emita:
         *   movq arg1, %rax
         *   subq arg2, %rax
         *   movq %rax, result
         */
        case TAC_SUB: {
            char *a = asmgen_operand(ctx, instr->arg1);
            char *b = asmgen_operand(ctx, instr->arg2);
            char *d = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", a);
            fprintf(out, "    subq    %s, %%rax\n", b);
            fprintf(out, "    movq    %%rax, %s\n", d);
            free(a); free(b); free(d);
            break;
        }

        /*
         * TODO-E4-A: Implemente TAC_MUL (result = arg1 * arg2)
         *
         * Emita:
         *   movq arg1, %rax
         *   movq arg2, %rcx
         *   imulq %rcx, %rax
         *   movq %rax, result
         */
        case TAC_MUL: {
            char *a = asmgen_operand(ctx, instr->arg1);
            char *b = asmgen_operand(ctx, instr->arg2);
            char *d = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", a);
            fprintf(out, "    movq    %s, %%rcx\n", b);
            fprintf(out, "    imulq   %%rcx, %%rax\n");
            fprintf(out, "    movq    %%rax, %s\n", d);
            free(a); free(b); free(d);
            break;
        }

        /* Fornecido pronto como referência de divisão inteira x86-64 */
        case TAC_DIV: {
            char *a = asmgen_operand(ctx, instr->arg1);
            char *b = asmgen_operand(ctx, instr->arg2);
            char *d = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", a);
            fprintf(out, "    movq    %s, %%rcx\n", b);
            fprintf(out, "    cqto\n");
            fprintf(out, "    idivq   %%rcx\n");
            fprintf(out, "    movq    %%rax, %s\n", d);
            free(a); free(b); free(d);
            break;
        }

        /* Fornecido pronto como referência de resto/módulo inteiro x86-64 */
        case TAC_MOD: {
            char *a = asmgen_operand(ctx, instr->arg1);
            char *b = asmgen_operand(ctx, instr->arg2);
            char *d = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", a);
            fprintf(out, "    movq    %s, %%rcx\n", b);
            fprintf(out, "    cqto\n");
            fprintf(out, "    idivq   %%rcx\n");
            fprintf(out, "    movq    %%rdx, %s\n", d);
            free(a); free(b); free(d);
            break;
        }

        /*
         * TODO-E4-B: Implemente os operadores relacionais:
         * TAC_LT, TAC_GT, TAC_LE, TAC_GE, TAC_EQ, TAC_NE
         *
         * Emita:
         *   movq arg1, %rax
         *   cmpq arg2, %rax          (compara %rax com arg2)
         *   <setcc> %al              (use relop_setcc(instr->op) para o setcc)
         *   movzbq %al, %rax         (estende para 64 bits)
         *   movq %rax, result
         */
        case TAC_LT:
        case TAC_GT: 
        case TAC_LE:
        case TAC_GE: 
        case TAC_EQ: 
        case TAC_NE: {
            char *a = asmgen_operand(ctx, instr->arg1);
            char *b = asmgen_operand(ctx, instr->arg2);
            char *d = asmgen_operand(ctx, instr->result);

            fprintf(out, "    movq    %s, %%rax\n", a);
            fprintf(out, "    cmpq    %s, %%rax\n", b);
            fprintf(out, "    %-7s %%al\n", relop_setcc(instr->op));
            fprintf(out, "    movzbq  %%al, %%rax\n");
            fprintf(out, "    movq    %%rax, %s\n", d);

            free(a); free(b); free(d);
            break;
        }

        case TAC_NOT: {
            char *src = asmgen_operand(ctx, instr->arg1);
            char *dst = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rax\n", src);
            fprintf(out, "    testq   %%rax, %%rax\n");
            fprintf(out, "    sete    %%al\n");
            fprintf(out, "    movzbq  %%al, %%rax\n");
            fprintf(out, "    movq    %%rax, %s\n", dst);
            free(src); free(dst);
            break;
        }

        case TAC_JUMP:
            fprintf(out, "    jmp     %s\n", instr->result);
            break;

        case TAC_JUMPF: {
            char *c = asmgen_operand(ctx, instr->arg1);
            fprintf(out, "    movq    %s, %%rax\n", c);
            fprintf(out, "    testq   %%rax, %%rax\n");
            fprintf(out, "    jz      %s\n", instr->result);
            free(c);
            break;
        }

        case TAC_JUMPT: {
            char *c = asmgen_operand(ctx, instr->arg1);
            fprintf(out, "    movq    %s, %%rax\n", c);
            fprintf(out, "    testq   %%rax, %%rax\n");
            fprintf(out, "    jnz     %s\n", instr->result);
            free(c);
            break;
        }

        case TAC_LOAD: {
            char *arr = instr->arg1;
            char *idx = asmgen_operand(ctx, instr->arg2);
            char *dst = asmgen_operand(ctx, instr->result);
            fprintf(out, "    movq    %s, %%rcx\n", idx);
            fprintf(out, "    leaq    %s(%%rip), %%rax\n", arr);
            fprintf(out, "    movq    (%%rax,%%rcx,8), %%rax\n");
            fprintf(out, "    movq    %%rax, %s\n", dst);
            free(idx); free(dst);
            break;
        }

        case TAC_STORE: {
            char *arr = instr->result;
            char *idx = asmgen_operand(ctx, instr->arg1);
            char *val = asmgen_operand(ctx, instr->arg2);
            fprintf(out, "    movq    %s, %%rax\n", val);
            fprintf(out, "    movq    %s, %%rcx\n", idx);
            fprintf(out, "    leaq    %s(%%rip), %%rdx\n", arr);
            fprintf(out, "    movq    %%rax, (%%rdx,%%rcx,8)\n");
            free(val); free(idx);
            break;
        }

        case TAC_RETURN: {
            char *val = asmgen_operand(ctx, instr->arg1);
            fprintf(out, "    movq    %s, %%rax\n", val);
            free(val);
            if (ctx->current_epilogue_label)
                fprintf(out, "    jmp     %s\n", ctx->current_epilogue_label);
            else {
                fprintf(out, "    movq    %%rbp, %%rsp\n");
                fprintf(out, "    popq    %%rbp\n");
                fprintf(out, "    ret\n");
            }
            break;
        }

        case TAC_RETURN_VOID:
            fprintf(out, "    xorq    %%rax, %%rax\n");
            if (ctx->current_epilogue_label)
                fprintf(out, "    jmp     %s\n", ctx->current_epilogue_label);
            else {
                fprintf(out, "    movq    %%rbp, %%rsp\n");
                fprintf(out, "    popq    %%rbp\n");
                fprintf(out, "    ret\n");
            }
            break;

        case TAC_PRINT: {
            char *v = asmgen_operand(ctx, instr->arg1);
            fprintf(out, "    movq    %s, %%rsi\n", v);
            fprintf(out, "    leaq    _fmt_int(%%rip), %%rdi\n");
            fprintf(out, "    xorq    %%rax, %%rax\n");
            fprintf(out, "    call    printf\n");
            free(v);
            break;
        }

        case TAC_READ: {
            char *dst = asmgen_operand(ctx, instr->result);
            fprintf(out, "    leaq    %s, %%rsi\n", dst);
            fprintf(out, "    leaq    _fmt_scanf(%%rip), %%rdi\n");
            fprintf(out, "    xorq    %%rax, %%rax\n");
            fprintf(out, "    call    __isoc99_scanf\n");
            free(dst);
            break;
        }

        default:
            break;
    }
}

/* -----------------------------------------------------------------------
 * asmgen_function — aloca variáveis/temporários e gera código da função
 * ----------------------------------------------------------------------- */
static void asmgen_function(asmgen_ctx_t *ctx, tac_instr_t *begin, tac_instr_t *end)
{
    FILE *out = ctx->out;
    const char *fname = begin->result ? begin->result : "main";

    for (int i = 0; i < ctx->var_count; i++)
        free(ctx->var_names[i]);
    ctx->var_count = 0;

    int cur_offset = 0;
    for (tac_instr_t *t = begin; t && t != end; t = t->next) {
        if (t->op == TAC_DECL_LOCAL && t->result) {
            cur_offset += 8;
            asmgen_var_register(ctx, t->result, -cur_offset);
        }
    }

    for (tac_instr_t *t = begin; t && t != end; t = t->next) {
        if (t->result && t->op != TAC_DECL_LOCAL &&
            t->op != TAC_LABEL      && t->op != TAC_JUMP &&
            t->op != TAC_JUMPT      && t->op != TAC_JUMPF &&
            t->op != TAC_BEGINFUNC  && t->op != TAC_ENDFUNC &&
            t->op != TAC_STORE) {
            if (asmgen_var_offset(ctx, t->result) == 0) {
                if (ctx->symtab) {
                    sym_entry_t *e = symtab_lookup(ctx->symtab, t->result);
                    if (e && e->scope == SYM_SCOPE_GLOBAL) continue;
                }
                cur_offset += 8;
                asmgen_var_register(ctx, t->result, -cur_offset);
            }
        }
    }

    int frame_size = (cur_offset + 15) & ~15;
    if (frame_size == 0) frame_size = 16;

    char epilogue_label[64];
    snprintf(epilogue_label, sizeof(epilogue_label), ".L_epi_%s", fname);
    ctx->current_epilogue_label = epilogue_label;

    /* Prólogo padrão x86-64 */
    fprintf(out, "    .globl  %s\n", fname);
    fprintf(out, "    .type   %s, @function\n", fname);
    fprintf(out, "%s:\n", fname);
    fprintf(out, "    pushq   %%rbp\n");
    fprintf(out, "    movq    %%rsp, %%rbp\n");
    fprintf(out, "    subq    $%d, %%rsp\n", frame_size);

    /* Descarrega parâmetros recebidos da ABI para seus offsets */
    int param_idx = 0;
    for (tac_instr_t *t = begin; t && t != end; t = t->next) {
        if (t->op == TAC_DECL_LOCAL) {
            sym_entry_t *e = ctx->symtab ? symtab_lookup(ctx->symtab, t->result) : NULL;
            if (e && e->scope == SYM_SCOPE_LOCAL && e->offset < 0) {
                int off = asmgen_var_offset(ctx, t->result);
                if (off != 0) {
                    if (param_idx < n_arg_regs) {
                        fprintf(out, "    movq    %s, %d(%%rbp)\n",
                                arg_regs[param_idx], off);
                    } else {
                        int caller_off = 16 + (param_idx - n_arg_regs) * 8;
                        fprintf(out, "    movq    %d(%%rbp), %%rax\n", caller_off);
                        fprintf(out, "    movq    %%rax, %d(%%rbp)\n", off);
                    }
                    param_idx++;
                }
            }
        }
    }

    /* Processa instruções da função (acumula TAC_PARAM até TAC_CALL) */
    int param_cap = 16;
    const char **param_buf = calloc(param_cap, sizeof(const char *));
    int param_count = 0;

    for (tac_instr_t *t = begin->next; t && t != end; t = t->next) {
        if (t->op == TAC_PARAM) {
            if (param_count >= param_cap) {
                param_cap *= 2;
                param_buf = realloc(param_buf, param_cap * sizeof(const char *));
            }
            param_buf[param_count++] = t->arg1;
        } else if (t->op == TAC_CALL) {
            asmgen_call(ctx, t, param_buf, param_count);
            param_count = 0;
        } else {
            asmgen_instr(ctx, t);
        }
    }
    free(param_buf);

    /* Epílogo padrão x86-64 */
    fprintf(out, "%s:\n", epilogue_label);
    fprintf(out, "    movq    %%rbp, %%rsp\n");
    fprintf(out, "    popq    %%rbp\n");
    fprintf(out, "    ret\n");
    fprintf(out, "    .size   %s, .-%s\n\n", fname, fname);

    ctx->current_epilogue_label = NULL;
}

/* -----------------------------------------------------------------------
 * asmgen_program — ponto de entrada do gerador de assembly
 * ----------------------------------------------------------------------- */
void asmgen_program(asmgen_ctx_t *ctx, tac_instr_t *code)
{
    FILE *out = ctx->out;

    fprintf(out, "    .file   \"compilador.lc\"\n");
    fprintf(out, "    .text\n\n");

    /* Emite variáveis globais (.comm) */
    if (ctx->symtab) {
        for (tac_instr_t *t = code; t; t = t->next) {
            if (t->op == TAC_DECL_GLOBAL && t->result) {
                int size = t->arg1 ? atoi(t->arg1) : 8;
                if (size <= 0) size = 8;
                fprintf(out, "    .comm   %s, %d, 8\n", t->result, size);
            }
        }
    }
    fprintf(out, "    .section .note.GNU-stack,\"\",@progbits\n\n");

    /* Strings de formato para I/O */
    fprintf(out, "    .section .rodata\n");
    fprintf(out, "_fmt_int:\n");
    fprintf(out, "    .string \"%%ld\\n\"\n");
    fprintf(out, "_fmt_scanf:\n");
    fprintf(out, "    .string \"%%ld\"\n");
    fprintf(out, "    .text\n\n");

    /* Processa funções */
    tac_instr_t *t = code;
    while (t) {
        if (t->op == TAC_BEGINFUNC) {
            tac_instr_t *begin = t;
            tac_instr_t *end = t->next;
            while (end && end->op != TAC_ENDFUNC)
                end = end->next;
            asmgen_function(ctx, begin, end);
            t = end ? end->next : NULL;
        } else {
            t = t->next;
        }
    }
}
