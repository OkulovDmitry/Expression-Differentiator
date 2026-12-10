#include "differentiator_count_func.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "differentiator_ops.h"
#include "tree_core.h"
#include "tree_defs.h"
#include "tree_dump.h"
#include "tree_ops.h"
#include <math.h>
#include "tree_validate.h"

#define L_(node) ((node)->left)
#define R_(node) ((node)->right)
#define OP_(node) ((node)->data.op_data)
#define VAL_(node) ((node)->data.num_data)
#define VAR_(node) (p->tree->var_table->vars[(node)->data.var_data].value)

typedef struct Counter {
    Tree* tree;
    tree_err_t err;  // первая возникшая ошибка
} Counter;

static void save_const_node(Node** node_ptr, Counter* p) {
    if (!(node_ptr) || !(*node_ptr) || !(p->err)) return;

    Node* n = *node_ptr;
    if (n->data.op_data == OP_ASS) {
        Node* u = L_(n);
        Node* v = R_(n);

        if (!u || !v) return;

        if (u->type != VAR_TYPE || v->type != NUM_TYPE) return;

        VAR_(u) = VAL_(v);
    }

    save_const_node(&(L_(*node_ptr)), p);
    save_const_node(&(R_(*node_ptr)), p);
}

static void save_consts(Counter* p) {
    if (!p) return;

    save_const_node(&(p->tree->root), p);
}

static double count_binary(OpType op, double a, double b) {
    switch (op) {
        case OP_ADD:
            return a + b;
        case OP_SUB:
            return a - b;
        case OP_MUL:
            return a * b;
        case OP_DIV:
            if (b == 0.0) return false;  // деление на ноль — не упрощаем
            return a / b;
        case OP_POW:
            return pow(a, b);
        default:
            return 0;
    }
}

static double count_unary(OpType op, double a) {
    switch (op) {
        case OP_ADD:
            return a;
            ;
        case OP_SUB:
            return -a;
            ;
        case OP_SIN:
            return sin(a);
            ;
        case OP_COS:
            return cos(a);
            ;
        case OP_LN:
            return log(a);
            ;
        default:
            return a;
    }
}

static double count_node(Counter* p, Node** cur_node) {
    Node* n = *cur_node;

    Node* u = L_(n);
    Node* v = R_(n);

    double left_val  = 0;
    double right_val = 0;

    if (u) left_val = count_node(p, &u);
    if (v) right_val = count_node(p, &v);

    if (n->type != OP_TYPE) {
        switch (n->type) {
            case NUM_TYPE:
                return VAL_(n);
            case VAR_TYPE:
                return VAR_(n);
        }
    } else {
        if (is_unary_operation(n, OP_(n))) return count_unary(OP_(n), right_val);
        else if (is_binary_operation(OP_(n))) return count_binary(OP_(n), left_val, right_val);
        return 0;
    }
}

tree_err_t tree_count_func(Tree* t) {
    if (!t) return TREE_OK;

    Counter p;
    p.err = TREE_OK;
    p.tree = t;

    save_consts(&p);
    if (p.err) return p.err;

    double count = count_node(&p, &(R_(t->root)));
    return count;
}