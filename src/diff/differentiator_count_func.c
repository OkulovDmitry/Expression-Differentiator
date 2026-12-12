#include "differentiator_count_func.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "differentiator_diff.h"
#include "differentiator_ops.h"
#include "tree_core.h"
#include "tree_defs.h"
#include "tree_dump.h"
#include "tree_ops.h"
#include "tree_validate.h"

#define L_(node) ((node)->left)
#define R_(node) ((node)->right)
#define OP_(node) ((node)->data.op_data)
#define VAL_(node) ((node)->data.num_data)
#define VAR_(node) (p->tree->var_table->vars[(node)->data.var_data].value)
#define VAR_EXPR_(node) (p->tree->var_table->vars[(node)->data.var_data].expr)

typedef struct Counter {
    Tree* tree;
    tree_err_t err;  // первая возникшая ошибка
    bool can_count;
} Counter;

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
            printf("third zero\n");
            return 0;
    }
}

static double count_unary(OpType op, double a) {
    switch (op) {
        case OP_ADD:
            return a;
        case OP_SUB:
            return -a;
        case OP_SIN:
            return sin(a);
        case OP_COS:
            return cos(a);
        case OP_LN:
            return log(a);
        default:
            return a;
    }
}

static tree_err_t count_node(Counter* p, Node* n, double* count) {
    if (!n || !p || !count) return TREE_OK;
    if (p->err != TREE_OK) return p->err;

    if (n->type == NUM_TYPE) {
        *count = VAL_(n);
        return TREE_OK;
    }

    if (n->type == VAR_TYPE) {
        if (isnan(VAR_(n))) {
            p->can_count = false;
            return TREE_OK;
        }
        *count = VAR_(n);
        return TREE_OK;
    }

    if (n->type == OP_TYPE) {
        double left_val  = 0;
        double right_val = 0;
        if (L_(n)) {
            p->err = count_node(p, L_(n), &left_val);
            if (p->err || !p->can_count) return p->err;
        }
        if (R_(n)) {
            p->err = count_node(p, R_(n), &right_val);
            if (p->err || !p->can_count) return p->err;
        }

        if (is_unary_operation(L_(n), OP_(n))) {
            *count = count_unary(OP_(n), right_val);
            return TREE_OK;
        } else if (is_binary_operation(OP_(n))) {
            if (OP_(n) == OP_DIV && fabs(right_val) < 1e-12) {
                p->can_count = false;
                return TREE_OK;
            }
            *count = count_binary(OP_(n), left_val, right_val);
            return TREE_OK;
        }
    }

    return TREE_CORRYPTED;
}

static tree_err_t eval_stmt(Node** node_ptr, Counter* p, const char* tex_name) {
    if (!(node_ptr) || !(*node_ptr) || (p->err)) return TREE_OK;

    //print_data(stdout, *node_ptr, p->tree->var_table);
    //printf("\n");

    Node* n = *node_ptr;
    Node* u = L_(n);
    Node* v = R_(n);
    if (n->type == OP_TYPE && n->data.op_data == OP_SEQ) {
        p->err = eval_stmt(&(u), p);
        eval_stmt(&(v), p, tex_name);
        if (p->err) return p->err;
        return eval_stmt(&(u), p, tex_name);
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_ASS) {
        Node* var_node  = u;
        Node* expr_node = v;

        if (!var_node || !expr_node) {
            p->can_count = false;
            return TREE_CORRYPTED;
        }

        // если справа '=' стоит diff нужно вычислить производную
        if (expr_node->type == OP_TYPE && OP_(expr_node) == OP_DIFF) {
            p->err = eval_stmt(&R_(n), p, tex_name);
            if (p->err) return p->err;
            expr_node = R_(n);
        }

        VAR_EXPR_(var_node) = expr_node;

        double val = 0;
        Counter p_ass = { . tree = p->tree, .err = TREE_OK, .can_count = true};
        p->err = count_node(&p_ass, expr_node, &val);

        if (p_ass.can_count && p->err == TREE_OK) {
            VAR_(var_node) = val;
        }
        return p->err

    }
    
    if (n->type == OP_TYPE && n->data.op_data == OP_DIFF) {
        Node* expr = u;
        Node* var = v;

        if (!expr || !var || var->type != VAR_TYPE) {
            p->can_count = false;
            return TREE_CORRYPTED;
        }

        Tree temp_in = *p->tree;
        temp_in.root = n;

        Tree diff_res = {0};
        p->err = tree_diff(&temp_in, var->data.var_data, &diff_res);
        if (p->err != TREE_OK) return p->err;
        latex_tree_dump(tex_name, &diff_res, "randow_phrase");

        p->err = tree_simplify(&diff_res, "ALL", tex_name);
        if (p->err != TREE_OK) {
            tree_destroy(&diff_res);
            return p->err;
        }

        Node* new_subtree = clone_into(diff_res.root, p->tree, &p->err);
        tree_destroy(&diff_res);
        if (p->err != TREE_OK) return p->err;

        new_subtree->head = n->head;
        tree_node_destroy(n);
        *node_ptr = new_subtree;

        return TREE_OK;
    }

    return TREE_OK;
}

void fail_generation(Tree* t, const char* func_name) {
    printf("Something went wrong while generating the response. Please try again later.");
    fflush(stdout);
    tree_dump_graph_at("ERROR", &t, __FILE__, __LINE__, func_name);
    _Exit(1);
}

double diff_and_eval(Tree* t, FILE* dump) {
    if (!t) return TREE_OK;
    assert_set_hook(tree_dump_hook, &t);

    tree_err_t err = tree_simplify(&t, "ALL");
    if (err)
        fail_generation(t, "diff_and_eval");

    Counter p;
    p.err        = TREE_OK;
    p.tree       = t;
    p.can_count  = true;
    double count = 0;

    eval_stmt(&t->root, &p);

    Node* count_root = t->root;
    unwrap_last_stmt(&count_root);

    count_node(&p, &count_root, &count);
    return count;
}