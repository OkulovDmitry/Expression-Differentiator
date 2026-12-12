#include "differentiator_ops.h"

#include <math.h>
#include <stdlib.h>

#include "string.h"
#include "tree_core.h"
#include "tree_defs.h"
#include "tree_dump.h"
#include "tree_ops.h"
#include "tree_validate.h"

Node* clone_into(const Node* src, Tree* dst, tree_err_t* err) {  // клонировать поддерево src в dest
    if (!src) return NULL;

    Node* left = clone_into(src->left, dst, err);
    CHECK_ERR();
    Node* right = clone_into(src->right, dst, err);
    CHECK_ERR();

    NodeElem d = src->data;

    Node* n = NULL;
    *err    = tree_alloc_node(dst, src->type, d, &n);
    CHECK_ERR();
    n->left = left;
    if (left) left->head = n;
    n->right = right;
    if (right) right->head = n;
    return n;
}

tree_err_t copy_vartable(const VarTable* src, VarTable* dst) {  // копируем одну таблицу переменных в другую
    if (!src || !dst) return TREE_OK;
    dst->size     = src->size;
    dst->capacity = src->capacity;
    dst->vars     = calloc(dst->capacity, sizeof(Variable));
    if (!dst->vars) return TREE_NO_MEM;
    memcpy(dst->vars, src->vars, dst->size * sizeof(Variable));
    return TREE_OK;
}

bool is_null(const Node* n) {
    return (n == NULL);
}

bool is_num(const Node* n) {
    return n && n->type == NUM_TYPE;
}

bool is_zero(const Node* n) {
    return is_num(n) && n->data.num_data < 1e-9;
}

bool is_one(const Node* n) {
    return is_num(n) && fabs(n->data.num_data - 1.0) < 1e-9;
}

bool is_mul(const Node* n) {
    return n && n->type == OP_TYPE && n->data.op_data == OP_MUL;
}

bool is_unary_operation(const Node* u, int op) {
    if (op == OP_COS || op == OP_SIN || op == OP_LN || (u == NULL && (op == OP_SUB || op == OP_ADD))) return true;
    return false;
}

bool is_binary_operation(int op) {
    if (op == OP_ADD || op == OP_SUB || op == OP_MUL || op == OP_DIV || op == OP_POW) return true;
    return false;
}

void unwrap_last_stmt(Node** root) {
    if (!root || !(*root)) return;

    //printf("%i\n", root->data.op_data);

    while ((*root)->type == OP_TYPE && (*root)->data.op_data == OP_SEQ)
        if ((*root)->right) *root = (*root)->right;

    //printf("%i\n", root->data.op_data);
}

bool is_diff_command(const char* word) {
    if (!strcmp(word, "diff")) return true;
    return false;
}