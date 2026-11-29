/*
 * backpatch.c — Implementação do back-patching
 *
 * INF01083 — Linguagens de Programação II / Compiladores — 2026/2
 * UFRGS / INF — Prof. Leandro Krug Wives (adaptado de Prof. Nicolas Maillard)
 */

#include <stdlib.h>
#include <string.h>
#include "backpatch.h"

/* Fornecida completa. */
patch_list_t *patch_list_make(tac_instr_t *instr)
{
    patch_list_t *p = calloc(1, sizeof(patch_list_t));
    if (!p) return NULL;
    p->instr = instr;
    p->next  = NULL;
    return p;
}

/*
 * TODO-E3-F: Una as duas listas de saltos pendentes em uma única lista.
 */
patch_list_t *patch_list_merge(patch_list_t *l1, patch_list_t *l2)
{
    if (!l1) return l2;
    if (!l2) return l1;
    patch_list_t *p = l1;
    while (p->next) {
        p = p->next;
    }
    p->next = l2;
    return l1;
}

/*
 * TODO-E3-E: Preencha todos os saltos pendentes da lista com o rótulo real.
 */
void patch_list_backpatch(patch_list_t *list, const char *label)
{
    patch_list_t *p = list;
    while (p) {
        if (p->instr) {
            free(p->instr->result);
            p->instr->result = strdup(label);
        }
        p = p->next;
    }
}

/* Fornecida completa. */
void patch_list_free(patch_list_t *list)
{
    while (list) {
        patch_list_t *next = list->next;
        free(list);
        list = next;
    }
}
