#include "differentiator_diff.h"

#include <stdbool.h>
#include <stdlib.h>

#include "differentiator_ops.h"
#include "tree_core.h"
#include "tree_defs.h"
#include "tree_dump.h"
#include "tree_ops.h"
#include "tree_validate.h"

/* ==================== Базовые конструкторы узлов ==================== */

static Node* new_num(Tree* t, double val, tree_err_t* err) {
    Node* n = NULL;
    *err    = tree_alloc_node(t, NUM_TYPE, (NodeElem){.num_data = val}, &n);
    CHECK_ERR();
    return n;
}

static Node* new_op(Tree* t, OpType op, Node* left, Node* right, bool is_unary, tree_err_t* err) {
    if ((!is_unary && !left) || !right) {
        tree_node_destroy(left);
        tree_node_destroy(right);
        if (*err == TREE_OK) *err = TREE_CORRYPTED;
        return NULL;
    }

    Node* n = NULL;
    *err    = tree_alloc_node(t, OP_TYPE, (NodeElem){.op_data = op}, &n);
    if (*err != TREE_OK) {
        tree_node_destroy(left);
        tree_node_destroy(right);
        return NULL;
    }

    if (left) {
        n->left    = left;
        left->head = n;
    }
    n->right    = right;
    right->head = n;
    return n;
}

/* ==================== DSL-макросы для построения дерева ==================== */
/* Ожидают в области видимости: Tree* result, tree_err_t* err (и size_t var_idx для DIFF_) */

#define L_(node) ((node)->left)
#define R_(node) ((node)->right)
#define VAL_(node) ((node)->data.num_data)
#define OP_(node) ((node)->data.op_data)

#define NUM_(val) new_num(result, (val), err)
#define CLONE_(node) clone_into((node), result, err)
#define DIFF_(node) diff_node((node), result, var_idx, err)

#define ADD_(lhs, rhs) new_op(result, OP_ADD, (lhs), (rhs), false, err)
#define SUB_(lhs, rhs) new_op(result, OP_SUB, (lhs), (rhs), false, err)
#define MUL_(lhs, rhs) new_op(result, OP_MUL, (lhs), (rhs), false, err)
#define DIV_(lhs, rhs) new_op(result, OP_DIV, (lhs), (rhs), false, err)
#define POW_(lhs, rhs) new_op(result, OP_POW, (lhs), (rhs), false, err)

#define SIN_(arg) new_op(result, OP_SIN, NULL, (arg), true, err)
#define COS_(arg) new_op(result, OP_COS, NULL, (arg), true, err)
#define LN_(arg) new_op(result, OP_LN, NULL, (arg), true, err)
#define NEG_(arg) new_op(result, OP_SUB, NULL, (arg), true, err)

/* ==================== Дифференцирование листьев и унарных операций ==================== */

static Node* diff_node(const Node* n, Tree* result, size_t var_idx, tree_err_t* err);

static Node* diff_factor(const Node* n, Tree* result, tree_err_t* err, size_t var_idx) {
    switch (n->type) {
        case NUM_TYPE:
            return NUM_(0.0);

        case VAR_TYPE:
            return NUM_((n->data.var_data == var_idx) ? 1.0 : 0.0);

        default:
            *err = TREE_WRONG_NODE_TYPE;
            return NULL;
    }
}

static Node* diff_unary_operation(const Node* n, Tree* result, tree_err_t* err, size_t var_idx) {
    const Node* v = n->right;
    if (n->left != NULL) {
        *err = TREE_IO_ERROR;
        return NULL;
    }

    switch (n->data.op_data) {
        case OP_SIN:
            return MUL_(COS_(CLONE_(v)), DIFF_(v));
        case OP_COS:
            return MUL_(NEG_(SIN_(CLONE_(v))), DIFF_(v));
        case OP_LN:
            return DIV_(DIFF_(v), CLONE_(v));
        case OP_SUB:
            return NEG_(DIFF_(v));
        case OP_ADD:
            return DIFF_(v);
        default:
            *err = TREE_IO_ERROR;
            return NULL;
    }
}

/* ==================== Дифференцирование бинарных операций ==================== */

static Node* diff_mul(const Node* n, Tree* result, Node* u_prime, Node* v_prime, tree_err_t* err) {
    // d/dx[u * v] = u'*v + u*v'
    return ADD_(
        MUL_(u_prime, CLONE_(n->right)),
        MUL_(CLONE_(n->left), v_prime));
}

static Node* diff_div(const Node* n, Tree* result, Node* u_prime, Node* v_prime, tree_err_t* err) {
    // d/dx[u / v] = (u'*v - u*v') / v^2
    Node* num = SUB_(
        MUL_(u_prime, CLONE_(n->right)),
        MUL_(CLONE_(n->left), v_prime));
    Node* den = POW_(CLONE_(n->right), NUM_(2.0));
    return DIV_(num, den);
}

static Node* diff_pow(const Node* n, Tree* result, Node* u_prime, Node* v_prime, tree_err_t* err) {
    // Общий случай: (u^v)' = u^v * (v'*ln(u) + v*u'/u)
    const Node* u = n->left;
    const Node* v = n->right;

    Node* log_term   = MUL_(v_prime, LN_(CLONE_(u)));
    Node* power_term = DIV_(MUL_(CLONE_(v), u_prime), CLONE_(u));
    Node* base_pow   = POW_(CLONE_(u), CLONE_(v));

    return MUL_(base_pow, ADD_(log_term, power_term));
}

static Node* diff_binary_operation(OpType op, const Node* n, Tree* result, tree_err_t* err, size_t var_idx) {
    Node* u_prime = DIFF_(n->left);
    if (*err) return NULL;

    Node* v_prime = DIFF_(n->right);
    if (*err) {
        tree_node_destroy(u_prime);
        return NULL;
    }

    switch (op) {
        case OP_ADD:
            return ADD_(u_prime, v_prime);
        case OP_SUB:
            return SUB_(u_prime, v_prime);
        case OP_MUL:
            return diff_mul(n, result, u_prime, v_prime, err);
        case OP_DIV:
            return diff_div(n, result, u_prime, v_prime, err);
        case OP_POW:
            return diff_pow(n, result, u_prime, v_prime, err);
        default:
            tree_node_destroy(u_prime);
            tree_node_destroy(v_prime);
            *err = TREE_WRONG_OP_CODE;
            return NULL;
    }
}

/* ==================== Диспетчер и точка входа ==================== */

static Node* diff_node(const Node* n, Tree* result, size_t var_idx, tree_err_t* err) {
    if (!n) return NULL;

    switch (n->type) {
        case NUM_TYPE:
        case VAR_TYPE:
            return diff_factor(n, result, err, var_idx);

        case OP_TYPE: {
            OpType op = n->data.op_data;
            if (is_unary_operation(n->left, op)) return diff_unary_operation(n, result, err, var_idx);
            if (is_binary_operation(op)) return diff_binary_operation(op, n, result, err, var_idx);

            //print_data(stdout, n, result->var_table);

            //printf("err in diff_node\n");
            *err = TREE_WRONG_OP_CODE;
            return NULL;
        }

        default:
            *err = TREE_WRONG_NODE_TYPE;
            return NULL;
    }
}

static tree_err_t init_diff_result(const Tree* t, Tree* result) {
    tree_err_t err = TREE_INIT(result);
    if (err != TREE_OK) return err;

    err = copy_vartable(t->var_table, result->var_table);
    if (err != TREE_OK) {
        tree_destroy(result);
        return err;
    }
    return TREE_OK;
}

tree_err_t tree_diff(const Tree* t, size_t var_idx, Tree* result) {
    if (!t || !result) return TREE_NULL_PTR;

    tree_err_t err = init_diff_result(t, result);
    if (err != TREE_OK) return err;

    Node* diff_root = t->root;
    unwrap_last_stmt(&diff_root);

    if (diff_root->type == OP_TYPE && diff_root->data.op_data == OP_DIFF) {
        Node* var = R_(diff_root);
        Node* expr = L_(diff_root);
        if (var->type != VAR_TYPE) {
            return TREE_CORRYPTED;
            tree_destroy(result);
        }
        var_idx = var->data.var_data;

        if (expr->type == VAR_TYPE && t->var_table->vars[expr->data.var_data].expr != NULL) {
            expr = t->var_table->vars[expr->data.var_data].expr;
        }

        result->root = diff_node(expr, result, var_idx, &err);
    } else {
        result->root = diff_node(diff_root, result, var_idx, &err);
    }

    //printf("%i\n", diff_root->data.op_data);

    if (err != TREE_OK) {
        tree_destroy(result);
        return err;
    }
    if (!result->root) {
        tree_destroy(result);
        return TREE_CORRYPTED;
    }

    tree_renumber(result);  
    return tree_verify(result);
}

/* ==================== Очистка DSL-макросов ==================== */

#undef NUM_
#undef CLONE_
#undef DIFF_
#undef ADD_
#undef SUB_
#undef MUL_
#undef DIV_
#undef POW_
#undef SIN_
#undef COS_
#undef LN_
#undef NEG_
