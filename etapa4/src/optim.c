/*
 * optim.c — Otimizações locais sobre TAC (ESQUELETO — Etapa 4)
 *
 * INF01083 — Linguagens de Programação II / Compiladores — 2026/2
 * UFRGS / INF — Prof. Leandro Krug Wives (adaptado de Prof. Nicolas Maillard)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "optim.h"

static cfg_t *cfg_new(void)
{
    cfg_t *cfg    = calloc(1, sizeof(cfg_t));
    cfg->capacity = 8;
    cfg->blocks   = calloc(cfg->capacity, sizeof(basic_block_t *));
    return cfg;
}

static basic_block_t *bb_new(int id, tac_instr_t *first)
{
    basic_block_t *b = calloc(1, sizeof(basic_block_t));
    b->id    = id;
    b->first = first;
    return b;
}

static void bb_add_succ(basic_block_t *from, basic_block_t *to)
{
    from->succ = realloc(from->succ, (from->n_succ + 1) * sizeof(basic_block_t *));
    from->succ[from->n_succ++] = to;
    to->pred   = realloc(to->pred,   (to->n_pred   + 1) * sizeof(basic_block_t *));
    to->pred[to->n_pred++] = from;
}

static basic_block_t *cfg_find_by_label(cfg_t *cfg, const char *label)
{
    if (!label) return NULL;
    for (int i = 0; i < cfg->n_blocks; i++) {
        tac_instr_t *f = cfg->blocks[i]->first;
        if (f && f->op == TAC_LABEL && f->result && strcmp(f->result, label) == 0)
            return cfg->blocks[i];
    }
    return NULL;
}

static int is_int_literal(const char *s) __attribute__((unused));
static int is_int_literal(const char *s)
{
    if (!s || !*s) return 0;
    if (*s == '-' || *s == '+') s++;
    if (!*s) return 0;
    while (*s) {
        if (!isdigit((unsigned char)*s)) return 0;
        s++;
    }
    return 1;
}

static char *int_to_str(long val) __attribute__((unused));
static char *int_to_str(long val)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "%ld", val);
    return strdup(buf);
}

void cfg_free(cfg_t *cfg)
{
    if (!cfg) return;
    for (int i = 0; i < cfg->n_blocks; i++) {
        basic_block_t *b = cfg->blocks[i];
        free(b->succ);
        free(b->pred);
        free(b);
    }
    free(cfg->blocks);
    free(cfg);
}

void cfg_print(cfg_t *cfg, FILE *out)
{
    if (!cfg) return;
    for (int i = 0; i < cfg->n_blocks; i++) {
        basic_block_t *b = cfg->blocks[i];
        fprintf(out, "  BB%d:\n", b->id);
        tac_instr_t *t = b->first;
        tac_instr_t *end = b->last ? b->last->next : NULL;
        while (t && t != end) {
            fprintf(out, "    [op=%d] res=%s arg1=%s arg2=%s\n",
                    t->op,
                    t->result ? t->result : "-",
                    t->arg1 ? t->arg1 : "-",
                    t->arg2 ? t->arg2 : "-");
            t = t->next;
        }
        fprintf(out, "    succ: [ ");
        for (int s = 0; s < b->n_succ; s++)
            fprintf(out, "BB%d ", b->succ[s]->id);
        fprintf(out, "]\n");
    }
}

/* -----------------------------------------------------------------------
 * cfg_build — Constrói o CFG de uma função
 * ----------------------------------------------------------------------- */
cfg_t *cfg_build(tac_instr_t *func_begin, tac_instr_t *func_end)
{
    cfg_t *cfg = cfg_new();
    if (!func_begin || func_begin == func_end) return cfg;

    tac_instr_t *curr = func_begin->next;
    basic_block_t *current_bb = NULL;
    tac_instr_t *prev = NULL;
    int is_next_leader = 1;

    while (curr && curr != func_end) {
        int is_leader = is_next_leader;
        if (curr->op == TAC_LABEL)
            is_leader = 1;

        if (is_leader) {
            if (current_bb) current_bb->last = prev;
            if (cfg->n_blocks >= cfg->capacity) {
                cfg->capacity *= 2;
                cfg->blocks = realloc(cfg->blocks, cfg->capacity * sizeof(basic_block_t *));
            }
            current_bb = bb_new(cfg->n_blocks, curr);
            cfg->blocks[cfg->n_blocks++] = current_bb;
        }

        if (curr->op == TAC_JUMP || curr->op == TAC_JUMPT || curr->op == TAC_JUMPF ||
            curr->op == TAC_RETURN || curr->op == TAC_RETURN_VOID) {
            is_next_leader = 1;
        } else {
            is_next_leader = 0;
        }

        prev = curr;
        curr = curr->next;
    }

    if (current_bb) current_bb->last = prev;

    for (int i = 0; i < cfg->n_blocks; i++) {
        basic_block_t *b = cfg->blocks[i];
        if (!b->last) continue;
        tac_op_t op = b->last->op;
        if (op == TAC_JUMP) {
            basic_block_t *target = cfg_find_by_label(cfg, b->last->result);
            if (target) bb_add_succ(b, target);
        } else if (op == TAC_JUMPT || op == TAC_JUMPF) {
            basic_block_t *target = cfg_find_by_label(cfg, b->last->result);
            if (target) bb_add_succ(b, target);
            if (i + 1 < cfg->n_blocks)
                bb_add_succ(b, cfg->blocks[i + 1]);
        } else if (op == TAC_RETURN || op == TAC_RETURN_VOID) {
            /* sem sucessor */
        } else {
            if (i + 1 < cfg->n_blocks)
                bb_add_succ(b, cfg->blocks[i + 1]);
        }
    }

    return cfg;
}

static void fold(tac_instr_t *tac, long res)
{
    free(tac->arg1);
    free(tac->arg2);
    tac->arg1 = int_to_str(res);
    tac->arg2 = NULL;
    tac->op = TAC_COPY;
}

/* -----------------------------------------------------------------------
 * bb_const_fold — Dobragem de constantes dentro de um bloco
 * ----------------------------------------------------------------------- */
int bb_const_fold(basic_block_t *bb)
{
    /* TODO-E4-D: Implemente a dobragem de constantes.
     *
     * Percorra as instrucoes do bloco (de bb->first ate bb->last).
     * Para cada operacao aritmetica (TAC_ADD, TAC_SUB, TAC_MUL, TAC_DIV, TAC_MOD):
     *   1. Teste se arg1 e arg2 sao literais inteiros (use is_int_literal).
     *   2. Calcule o resultado em tempo de compilacao (cuidado com divisao por zero).
     *   3. Substitua a instrucao por TAC_COPY:
     *        free(t->arg1); t->arg1 = int_to_str(res);
     *        free(t->arg2); t->arg2 = NULL;
     *        t->op = TAC_COPY;
     *   4. Incremente o total de dobramentos.
     * Retorne o total de instrucoes dobradas.
     */
    if (!bb || !bb->first || !bb->last) return 0;
    int total_folds = 0;
    for (tac_instr_t *tac = bb->first; tac; tac = tac->next) {
        switch (tac->op)
        {
        case TAC_ADD:
            if(is_int_literal(tac->arg1) && is_int_literal(tac->arg2)) {
                fold(tac, strtol(tac->arg1, NULL, 10) + strtol(tac->arg2, NULL, 10));
                total_folds++;
            }
            break;
        case TAC_SUB:
            if(is_int_literal(tac->arg1) && is_int_literal(tac->arg2)) {
                fold(tac, strtol(tac->arg1, NULL, 10) - strtol(tac->arg2, NULL, 10));
                total_folds++;
            }
            break;
        case TAC_MUL:
            if(is_int_literal(tac->arg1) && is_int_literal(tac->arg2)) {
                fold(tac, strtol(tac->arg1, NULL, 10) * strtol(tac->arg2, NULL, 10));
                total_folds++;
            }
            break;
        case TAC_DIV:
            if(is_int_literal(tac->arg1) && is_int_literal(tac->arg2)) {
                long arg2 = strtol(tac->arg2, NULL, 10);
                if (arg2 != 0) {
                    fold(tac, strtol(tac->arg1, NULL, 10) / arg2);
                    total_folds++;
                }
            }
            break;
        case TAC_MOD:
            if(is_int_literal(tac->arg1) && is_int_literal(tac->arg2)) {
                long arg2 = strtol(tac->arg2, NULL, 10);
                if (arg2 != 0) {
                    fold(tac, strtol(tac->arg1, NULL, 10) % arg2);
                    total_folds++;
                }
            }
            break;
        default:
            break;
        }
        if (tac == bb->last)
            break;
    };
    return total_folds;
}

int bb_copy_prop(basic_block_t *bb)
{
    (void)bb;
    return 0;
}

void optim_program(tac_instr_t *code)
{
    for (tac_instr_t *t = code; t; t = t->next) {
        if (t->op != TAC_BEGINFUNC) continue;
        tac_instr_t *end = t->next;
        while (end && end->op != TAC_ENDFUNC) end = end->next;
        if (!end) continue;
        cfg_t *cfg = cfg_build(t, end);
        if (cfg) {
            for (int i = 0; i < cfg->n_blocks; i++) {
                bb_const_fold(cfg->blocks[i]);
                bb_copy_prop(cfg->blocks[i]);
            }
            cfg_free(cfg);
        }
    }
}
