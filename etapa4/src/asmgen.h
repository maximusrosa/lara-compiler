/*
 * asmgen.h — Interface do Gerador de Assembly x86-64
 *
 * INF01083 — Linguagens de Programação II / Compiladores — 2026/2
 * UFRGS / INF — Prof. Leandro Krug Wives (adaptado de Prof. Nicolas Maillard)
 */

#ifndef ASMGEN_H
#define ASMGEN_H

#include <stdio.h>
#include "tac.h"
#include "symtab.h"

/* -----------------------------------------------------------------------
 * Contexto do gerador de assembly
 * ----------------------------------------------------------------------- */
typedef struct {
    FILE       *out;                    /* arquivo de saída (.s)                    */
    symtab_t   *symtab;                /* tabela de símbolos                        */
    int         frame_size;            /* tamanho do frame atual (em bytes)          */
    int         temp_count;            /* número de temporários na função atual      */
    char      **var_names;             /* nomes das variáveis/temporários            */
    int        *var_offsets;           /* offsets correspondentes no frame (%rbp)    */
    int         var_count;             /* número de entradas no mapeamento           */
    int         var_capacity;          /* capacidade alocada                         */
    const char *current_epilogue_label; /* rótulo de saída/epílogo da função atual    */
} asmgen_ctx_t;

/* -----------------------------------------------------------------------
 * Interface pública
 * ----------------------------------------------------------------------- */

asmgen_ctx_t *asmgen_new(FILE *out, symtab_t *symtab);
void asmgen_free(asmgen_ctx_t *ctx);
void asmgen_program(asmgen_ctx_t *ctx, tac_instr_t *code);
void asmgen_instr(asmgen_ctx_t *ctx, const tac_instr_t *instr);
char *asmgen_operand(asmgen_ctx_t *ctx, const char *name);
int  asmgen_var_offset(asmgen_ctx_t *ctx, const char *name);
void asmgen_var_register(asmgen_ctx_t *ctx, const char *name, int offset);
int  asmgen_frame_offset(asmgen_ctx_t *ctx, int local_offset);

#endif /* ASMGEN_H */
