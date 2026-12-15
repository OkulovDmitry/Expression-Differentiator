#include "differentiator_count_func.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "differentiator_diff.h"
#include "differentiator_ops.h"
#include "differentiator_simplify.h"
#include "my_assert.h"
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
    tree_err_t err;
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
            if (b == 0.0) return false;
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
    if (p->err != TREE_OK) {
        return p->err;
    }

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
        if (n->data.op_data == OP_SEQ || n->data.op_data == OP_ASS || n->data.op_data == OP_DIFF) {
            p->can_count = false;
            return TREE_OK;
        }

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


    Node* n = *node_ptr;
    Node* u = L_(n);
    Node* v = R_(n);
    if (n->type == OP_TYPE && n->data.op_data == OP_SEQ) {
        p->err = eval_stmt(&L_(n), p, tex_name);
        if (p->err) return p->err;
        p->err = eval_stmt(&R_(n), p, tex_name);
        if (p->err) return p->err;
        return TREE_OK;
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_ASS) {
        Node* var_node  = u;
        Node* expr_node = v;

        if (!var_node || !expr_node) {
            p->can_count = false;
            return TREE_CORRYPTED;
        }

        if (expr_node->type == OP_TYPE && OP_(expr_node) == OP_DIFF) {
            p->err = eval_stmt(&R_(n), p, tex_name);
            if (p->err) return p->err;
            expr_node = R_(n);
        }

        VAR_EXPR_(var_node) = expr_node;

        double val    = 0;
        Counter p_ass = {.tree = p->tree, .err = TREE_OK, .can_count = true};
        p->err        = count_node(&p_ass, expr_node, &val);

        if (p_ass.can_count && p->err == TREE_OK) {
            VAR_(var_node) = val;
        }
        return p->err;
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_DIFF) {
        Node* expr = u;
        Node* var  = v;
        if (!expr || !var || var->type != VAR_TYPE) {
            p->can_count = false;
            return TREE_CORRYPTED;
        }

        if (tex_name != NULL) {
            Tree expr_view = *p->tree;
            expr_view.root = expr;
            char diff_msg[512];
            snprintf(diff_msg, sizeof(diff_msg), "Находим производную выражения по переменной $%s$:",
                     p->tree->var_table->vars[var->data.var_data].name);
            latex_tree_dump(tex_name, &expr_view, diff_msg);
        }

        Tree temp_in  = *p->tree;
        temp_in.root  = n;
        Tree diff_res = {0};

        p->err = tree_diff(&temp_in, var->data.var_data, &diff_res);
        if (p->err != TREE_OK) return p->err;

        if (tex_name != NULL) {
            char raw_diff_msg[512];
            snprintf(raw_diff_msg, sizeof(raw_diff_msg), "Сырая производная (до упрощений): %s", get_random_diff_phrase());
            latex_tree_dump(tex_name, &diff_res, raw_diff_msg);
        }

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

double diff_and_eval(Tree* t, const char* tex_name) {
    if (!t) return TREE_OK;
    assert_set_hook(tree_dump_hook, t);

    tree_err_t err = tree_simplify(t, "ALL", tex_name);
    if (err) {
        printf("first simplify fail\n");
        fail_generation("stdout", t, "diff_and_eval");
    }

    Counter p;
    p.err       = TREE_OK;
    p.tree      = t;
    p.can_count = true;

    p.err = eval_stmt(&t->root, &p, tex_name);
    if (p.err != TREE_OK) {
        printf("eval_stmt fail\n");
        fail_generation("stdout", t, "diff_and_eval");
    }

    p.err = tree_simplify(t, "ALL", tex_name);
    if (p.err != TREE_OK) {
        printf("last simplify failed\n");
        fail_generation("stdout", t, "diff_and_eval");
    }

    Node* last_expr = t->root;
    unwrap_last_stmt(&last_expr);

    if (last_expr->type == OP_TYPE && last_expr->data.op_data == OP_ASS) {
        last_expr = last_expr->right;
    }

    if (tex_name != NULL) {
        Tree final_view = *t;
        final_view.root = last_expr;
        latex_tree_dump(tex_name, &final_view, "Итоговое упрощенное выражение:");
    }


    double count = 0.0;
    p.can_count  = true;
    p.err        = count_node(&p, last_expr, &count);
    if (p.err != TREE_OK) {
        printf("count node failed: %i\n", p.err);
        fail_generation("stdout", t, "diff_and_eval");
    }

    if (!p.can_count) {
        if (tex_name != NULL) {
            FILE* f = fopen(tex_name, "a");
            if (f) {
                fprintf(f, "\\text{Численное значение не вычислено: в выражении остались неизвестные переменные.}\n\n");
                fclose(f);
            }
        }
        return NAN;
    }

    if (tex_name != NULL) {
        FILE* f = fopen(tex_name, "a");
        if (f) {
            fprintf(f, "\\textbf{Значение выражения в заданной точке:} $%g$\n\n", count);
            fclose(f);
        }
    }
    return count;
}